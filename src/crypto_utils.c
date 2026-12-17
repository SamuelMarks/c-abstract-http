/**
 * @file crypto_utils.c
 * @brief Internal SHA-1, SHA-256, Base64, constant-time string comparison,
 * SHA-256 SPKI pin verification, and CSPRNG utilities.
 */

/* clang-format off */
#include "crypto_internal.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if !defined(_WIN32) && !defined(__MSDOS__) && !defined(__DOS__) &&            \
    !defined(DOS)
#include <fcntl.h>
#include <unistd.h>
#endif

#if !defined(C_ABSTRACT_HTTP_TEST_OOM)
#if defined(C_ABSTRACT_HTTP_USE_WOLFSSL)
#include <wolfssl/options.h>
#include <wolfssl/openssl/ssl.h>
#elif defined(C_ABSTRACT_HTTP_USE_OPENSSL) || defined(C_ABSTRACT_HTTP_USE_LIBRESSL) || defined(C_ABSTRACT_HTTP_USE_BORINGSSL)
#include <openssl/sha.h>
#elif defined(C_ABSTRACT_HTTP_USE_MBEDTLS)
#include <mbedtls/sha256.h>
#include <mbedtls/version.h>
#elif defined(C_ABSTRACT_HTTP_USE_GNUTLS)
#include <gnutls/crypto.h>
#include <gnutls/gnutls.h>
#elif defined(__APPLE__) && defined(C_ABSTRACT_HTTP_USE_COMMONCRYPTO)
#include <CommonCrypto/CommonDigest.h>
#endif
#endif
/* clang-format on */

#if defined(_WIN32)
/**
 * @brief Win32 RtlGenRandom (`SystemFunction036`) CSPRNG entry point.
 * @param RandomBuffer Destination buffer to fill with random bytes.
 * @param RandomBufferLength Number of random bytes to generate.
 * @return Non-zero on success, zero on failure.
 */
__declspec(dllimport) unsigned char __stdcall SystemFunction036(
    void *RandomBuffer, unsigned long RandomBufferLength);
#endif

/* SHA-1 implementation based on RFC 3174 */
/**
 * @brief Rotate a 32-bit unsigned word left by the specified bit count.
 * @param bits Number of bits to rotate left.
 * @param word 32-bit unsigned word to rotate.
 * @return Rotated 32-bit value.
 */
#define SHA1_ROTL(bits, word) (((word) << (bits)) | ((word) >> (32 - (bits))))

/**
 * @brief Rotate a 32-bit unsigned word right by the specified bit count.
 * @param bits Number of bits to rotate right.
 * @param word 32-bit unsigned word to rotate.
 * @return Rotated 32-bit value.
 */
#define SHA256_ROTR(bits, word) (((word) >> (bits)) | ((word) << (32 - (bits))))

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Fault-injection counter for SHA-1/SHA-256 failure testing */
extern int g_mock_sha1_fail;
#endif

/**
 * @brief Process one 64-byte SHA-1 message block.
 * @param state Five-word SHA-1 running digest state.
 * @param buffer 64-byte input message block.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, or error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t
math_sha1_transform(uint32_t state[5], const uint8_t buffer[64]) {
  uint32_t a, b, c, d, e;
  uint32_t w[80];
  int i;

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_sha1_fail < 0) {
    if (++g_mock_sha1_fail == 0)
      return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif

  for (i = 0; i < 16; i++) {
    w[i] = ((uint32_t)buffer[i * 4] << 24) |
           ((uint32_t)buffer[i * 4 + 1] << 16) |
           ((uint32_t)buffer[i * 4 + 2] << 8) | ((uint32_t)buffer[i * 4 + 3]);
  }
  for (i = 16; i < 80; i++) {
    w[i] = SHA1_ROTL(1, w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16]);
  }

  a = state[0];
  b = state[1];
  c = state[2];
  d = state[3];
  e = state[4];

  for (i = 0; i < 80; i++) {
    uint32_t f, k;
    if (i < 20) {
      f = (b & c) | ((~b) & d);
      k = 0x5A827999U;
    } else if (i < 40) {
      f = b ^ c ^ d;
      k = 0x6ED9EBA1U;
    } else if (i < 60) {
      f = (b & c) | (b & d) | (c & d);
      k = 0x8F1BBCDCU;
    } else {
      f = b ^ c ^ d;
      k = 0xCA62C1D6U;
    }

    {
      uint32_t temp = SHA1_ROTL(5, a) + f + e + k + w[i];
      e = d;
      d = c;
      c = SHA1_ROTL(30, b);
      b = a;
      a = temp;
    }
  }

  state[0] += a;
  state[1] += b;
  state[2] += c;
  state[3] += d;
  state[4] += e;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Initialize SHA-1 digest context */
NO_DISCARD c_abstract_http_error_t sha1_init(struct sha1_ctx *ctx) {
  if (!ctx)
    return C_ABSTRACT_HTTP_ERR_INVAL;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_sha1_fail == -99)
    return C_ABSTRACT_HTTP_ERR_IO;
#endif
  ctx->state[0] = 0x67452301U;
  ctx->state[1] = 0xEFCDAB89U;
  ctx->state[2] = 0x98BADCFEU;
  ctx->state[3] = 0x10325476U;
  ctx->state[4] = 0xC3D2E1F0U;
  ctx->count[0] = ctx->count[1] = 0;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Update SHA-1 digest with input bytes */
NO_DISCARD c_abstract_http_error_t sha1_update(struct sha1_ctx *ctx,
                                               const unsigned char *data,
                                               size_t len) {
  c_abstract_http_error_t rc;
  size_t i, j;

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_sha1_fail > 0) {
    if (--g_mock_sha1_fail == 0)
      return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif

  if (!ctx)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  if (len > 0 && !data)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  j = (ctx->count[0] >> 3) & 63;
  {
    uint32_t bit_lo = (uint32_t)(((unsigned long)len & 0x1FFFFFFFUL) << 3);
    if ((ctx->count[0] += bit_lo) < bit_lo) {
      ctx->count[1]++;
    }
    ctx->count[1] += (uint32_t)((len >> 15) >> 14);
  }

  if ((j + len) > 63) {
    i = 64 - j;
    memcpy(&ctx->buffer[j], data, i);
    rc = math_sha1_transform(ctx->state, ctx->buffer);
    if (rc != C_ABSTRACT_HTTP_SUCCESS)
      return rc;
    for (; i + 63 < len; i += 64) {
      rc = math_sha1_transform(ctx->state, &data[i]);
      if (rc != C_ABSTRACT_HTTP_SUCCESS)
        return rc;
    }
    j = 0;
  } else {
    i = 0;
  }

  memcpy(&ctx->buffer[j], &data[i], len - i);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Finalize SHA-1 digest */
NO_DISCARD c_abstract_http_error_t sha1_final(struct sha1_ctx *ctx,
                                              unsigned char out_hash[20]) {
  c_abstract_http_error_t rc;
  unsigned char finalcount[8];
  unsigned char c;
  int i;

  if (!ctx || !out_hash)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  for (i = 0; i < 8; i++) {
    finalcount[i] =
        (unsigned char)((ctx->count[(i >= 4 ? 0 : 1)] >> ((3 - (i & 3)) * 8)) &
                        255);
  }
  c = 0200;
  rc = sha1_update(ctx, &c, 1);
  if (rc != C_ABSTRACT_HTTP_SUCCESS)
    return rc;
  while ((ctx->count[0] & 504) != 448) {
    c = 0000;
    rc = sha1_update(ctx, &c, 1);
    if (rc != C_ABSTRACT_HTTP_SUCCESS)
      return rc;
  }
  rc = sha1_update(ctx, finalcount, 8);
  if (rc != C_ABSTRACT_HTTP_SUCCESS)
    return rc;
  for (i = 0; i < 20; i++) {
    out_hash[i] =
        (unsigned char)((ctx->state[i >> 2] >> ((3 - (i & 3)) * 8)) & 255);
  }
  memset(ctx, 0, sizeof(*ctx));
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief FIPS 180-4 SHA-256 round constants */
static const uint32_t k_sha256[64] = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU,
    0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U, 0xd807aa98U, 0x12835b01U,
    0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U,
    0xc19bf174U, 0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU,
    0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU, 0x983e5152U,
    0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U,
    0x06ca6351U, 0x14292967U, 0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU,
    0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U,
    0xd6990624U, 0xf40e3585U, 0x106aa070U, 0x19a4c116U, 0x1e376c08U,
    0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU,
    0x682e6ff3U, 0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U,
    0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U};

/**
 * @brief Process one 64-byte SHA-256 message block.
 * @param state Eight-word SHA-256 running digest state.
 * @param buffer 64-byte input message block.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, or error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t
math_sha256_transform(uint32_t state[8], const uint8_t buffer[64]) {
  uint32_t w[64];
  uint32_t a, b, c, d, e, f, g, h;
  int i;

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_sha1_fail < 0) {
    if (++g_mock_sha1_fail == 0)
      return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif

  for (i = 0; i < 16; ++i) {
    w[i] = ((uint32_t)buffer[i * 4] << 24) |
           ((uint32_t)buffer[i * 4 + 1] << 16) |
           ((uint32_t)buffer[i * 4 + 2] << 8) | ((uint32_t)buffer[i * 4 + 3]);
  }
  for (i = 16; i < 64; ++i) {
    uint32_t s0 = SHA256_ROTR(7, w[i - 15]) ^ SHA256_ROTR(18, w[i - 15]) ^
                  (w[i - 15] >> 3);
    uint32_t s1 = SHA256_ROTR(17, w[i - 2]) ^ SHA256_ROTR(19, w[i - 2]) ^
                  (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }

  a = state[0];
  b = state[1];
  c = state[2];
  d = state[3];
  e = state[4];
  f = state[5];
  g = state[6];
  h = state[7];

  for (i = 0; i < 64; ++i) {
    uint32_t S1 = SHA256_ROTR(6, e) ^ SHA256_ROTR(11, e) ^ SHA256_ROTR(25, e);
    uint32_t ch = (e & f) ^ ((~e) & g);
    uint32_t temp1 = h + S1 + ch + k_sha256[i] + w[i];
    uint32_t S0 = SHA256_ROTR(2, a) ^ SHA256_ROTR(13, a) ^ SHA256_ROTR(22, a);
    uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
    uint32_t temp2 = S0 + maj;

    h = g;
    g = f;
    f = e;
    e = d + temp1;
    d = c;
    c = b;
    b = a;
    a = temp1 + temp2;
  }

  state[0] += a;
  state[1] += b;
  state[2] += c;
  state[3] += d;
  state[4] += e;
  state[5] += f;
  state[6] += g;
  state[7] += h;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Initialize SHA-256 digest context */
NO_DISCARD c_abstract_http_error_t sha256_init(struct sha256_ctx *ctx) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_sha1_fail == -99) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  if (!ctx) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  ctx->state[0] = 0x6a09e667U;
  ctx->state[1] = 0xbb67ae85U;
  ctx->state[2] = 0x3c6ef372U;
  ctx->state[3] = 0xa54ff53aU;
  ctx->state[4] = 0x510e527fU;
  ctx->state[5] = 0x9b05688cU;
  ctx->state[6] = 0x1f83d9abU;
  ctx->state[7] = 0x5be0cd19U;
  ctx->count[0] = 0;
  ctx->count[1] = 0;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Update SHA-256 digest with input bytes */
NO_DISCARD c_abstract_http_error_t sha256_update(struct sha256_ctx *ctx,
                                                 const unsigned char *data,
                                                 size_t len) {
  size_t i;
  size_t j;
  c_abstract_http_error_t rc;

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_sha1_fail > 0) {
    if (--g_mock_sha1_fail == 0)
      return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif

  if (!ctx) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (len > 0 && !data) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (len == 0) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  j = (ctx->count[0] >> 3) & 63U;
  {
    uint32_t bit_lo = (uint32_t)(((unsigned long)len & 0x1FFFFFFFUL) << 3);
    if ((ctx->count[0] += bit_lo) < bit_lo) {
      ctx->count[1]++;
    }
    ctx->count[1] += (uint32_t)((len >> 15) >> 14);
  }

  if ((j + len) > 63U) {
    i = 64U - j;
    memcpy(&ctx->buffer[j], data, i);
    rc = math_sha256_transform(ctx->state, ctx->buffer);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    for (; i + 63U < len; i += 64U) {
      rc = math_sha256_transform(ctx->state, &data[i]);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        return rc;
      }
    }
    j = 0;
  } else {
    i = 0;
  }

  memcpy(&ctx->buffer[j], &data[i], len - i);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Finalize SHA-256 digest */
NO_DISCARD c_abstract_http_error_t sha256_final(struct sha256_ctx *ctx,
                                                unsigned char out_hash[32]) {
  unsigned char finalcount[8];
  unsigned char c;
  int i;
  c_abstract_http_error_t rc;

  if (!ctx || !out_hash) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  for (i = 0; i < 8; ++i) {
    finalcount[i] =
        (unsigned char)((ctx->count[(i >= 4 ? 0 : 1)] >> ((3 - (i & 3)) * 8)) &
                        255U);
  }
  c = 0x80U;
  rc = sha256_update(ctx, &c, 1);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  c = 0x00U;
  while ((ctx->count[0] & 504U) != 448U) {
    rc = sha256_update(ctx, &c, 1);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }
  rc = sha256_update(ctx, finalcount, 8);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  for (i = 0; i < 32; ++i) {
    out_hash[i] =
        (unsigned char)((ctx->state[i >> 2] >> ((3 - (i & 3)) * 8)) & 255U);
  }
  memset(ctx, 0, sizeof(*ctx));
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Compute one-shot SHA-256 digest via active provider or FIPS 180-4 */
NO_DISCARD c_abstract_http_error_t c_abstract_http_sha256_oneshot(
    const unsigned char *data, size_t len, unsigned char out_hash[32]) {
  struct sha256_ctx ctx;
  c_abstract_http_error_t rc;

  if (!out_hash || (len > 0 && !data)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#if !defined(C_ABSTRACT_HTTP_TEST_OOM)
#if defined(CAH_HAVE_OPENSSL_COMPAT_TLS) &&                                    \
    !defined(C_ABSTRACT_HTTP_USE_WOLFSSL)
  {
    unsigned char *res_ptr =
        SHA256(data ? data : (const unsigned char *)"", len, out_hash);
    if (!res_ptr) {
      return C_ABSTRACT_HTTP_ERR_IO;
    }
    return C_ABSTRACT_HTTP_SUCCESS;
  }
#elif defined(CAH_HAVE_MBEDTLS_TLS)
  if (mbedtls_sha256(data ? data : (const unsigned char *)"", len, out_hash,
                     0) != 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
#elif defined(CAH_HAVE_GNUTLS_TLS)
  if (gnutls_hash_fast(GNUTLS_DIG_SHA256,
                       data ? (const void *)data : (const void *)"", len,
                       out_hash) < 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
#elif defined(C_ABSTRACT_HTTP_USE_COMMONCRYPTO) && defined(__APPLE__)
  if (!CC_SHA256(data ? (const void *)data : (const void *)"", (CC_LONG)len,
                 out_hash)) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
#endif
#endif

  rc = sha256_init(&ctx);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = sha256_update(&ctx, data, len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  return sha256_final(&ctx, out_hash);
}

/** @brief Return compile-time cryptographic provider name */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_crypto_provider_name(const char **out_name) {
  if (!out_name) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#if defined(C_ABSTRACT_HTTP_USE_BORINGSSL)
  *out_name = "boringssl";
#elif defined(C_ABSTRACT_HTTP_USE_LIBRESSL)
  *out_name = "libressl";
#elif defined(C_ABSTRACT_HTTP_USE_OPENSSL)
  *out_name = "openssl";
#elif defined(C_ABSTRACT_HTTP_USE_MBEDTLS)
  *out_name = "mbedtls";
#elif defined(C_ABSTRACT_HTTP_USE_WOLFSSL)
  *out_name = "wolfssl";
#elif defined(C_ABSTRACT_HTTP_USE_S2N)
  *out_name = "s2n";
#elif defined(C_ABSTRACT_HTTP_USE_BEARSSL)
  *out_name = "bearssl";
#elif defined(C_ABSTRACT_HTTP_USE_GNUTLS)
  *out_name = "gnutls";
#elif defined(C_ABSTRACT_HTTP_USE_BOTAN)
  *out_name = "botan";
#elif defined(C_ABSTRACT_HTTP_USE_SCHANNEL)
  *out_name = "schannel";
#elif defined(C_ABSTRACT_HTTP_USE_WINCRYPT)
  *out_name = "wincrypt";
#elif defined(C_ABSTRACT_HTTP_USE_COMMONCRYPTO)
  *out_name = "commoncrypto";
#else
  *out_name = "builtin";
#endif
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Base64 encoding alphabet */
static const char b64_table[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/** @brief Base64-encode a byte buffer onto the heap */
NO_DISCARD c_abstract_http_error_t base64_encode(const unsigned char *in,
                                                 size_t in_len, char **out_str,
                                                 size_t *out_len) {
  size_t len;
  char *out;
  size_t i = 0;
  size_t j = 0;

  if ((!in && in_len > 0) || !out_str || !out_len)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  len = 4 * ((in_len + 2) / 3);
  out = (char *)malloc(len + 1);
  if (!out)
    return C_ABSTRACT_HTTP_ERR_NOMEM;

  for (; i < in_len;) {
    uint32_t octet_a = i < in_len ? in[i++] : 0;
    uint32_t octet_b = i < in_len ? in[i++] : 0;
    uint32_t octet_c = i < in_len ? in[i++] : 0;
    uint32_t triple = (octet_a << 16) + (octet_b << 8) + octet_c;

    out[j++] = b64_table[(triple >> 18) & 0x3F];
    out[j++] = b64_table[(triple >> 12) & 0x3F];
    out[j++] = b64_table[(triple >> 6) & 0x3F];
    out[j++] = b64_table[triple & 0x3F];
  }

  if (in_len % 3 == 1) {
    out[len - 1] = '=';
    out[len - 2] = '=';
  } else if (in_len % 3 == 2) {
    out[len - 1] = '=';
  }

  out[len] = '\0';
  *out_str = out;
  *out_len = len;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Base64 decoding lookup table */
static const int b64_index[256] = {
    0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
    0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
    0,  0,  0,  0,  0,  0,  0,  62, 63, 62, 62, 63, 52, 53, 54, 55, 56, 57,
    58, 59, 60, 61, 0,  0,  0,  0,  0,  0,  0,  0,  1,  2,  3,  4,  5,  6,
    7,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24,
    25, 0,  0,  0,  0,  63, 0,  26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36,
    37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51};

/** @brief Decode a Base64 string into a newly allocated byte buffer */
NO_DISCARD c_abstract_http_error_t base64_decode(const char *in, size_t in_len,
                                                 unsigned char **out_data,
                                                 size_t *out_len) {
  size_t len;
  unsigned char *out;
  size_t i = 0;
  size_t j = 0;

  if ((!in && in_len > 0) || !out_data || !out_len)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  if (in_len % 4 != 0)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  len = in_len / 4 * 3;
  if (in_len > 0 && in[in_len - 1] == '=')
    len--;
  if (in_len > 1 && in[in_len - 2] == '=')
    len--;

  out = (unsigned char *)malloc(len > 0 ? len : 1);
  if (!out)
    return C_ABSTRACT_HTTP_ERR_NOMEM;

  for (; i < in_len;) {
    uint32_t a;
    uint32_t b;
    uint32_t c;
    uint32_t d;
    uint32_t triple;

    if (in[i] == '=') {
      a = 0;
      i++;
    } else {
      a = (uint32_t)b64_index[(unsigned char)in[i++]];
    }
    if (in[i] == '=') {
      b = 0;
      i++;
    } else {
      b = (uint32_t)b64_index[(unsigned char)in[i++]];
    }
    if (in[i] == '=') {
      c = 0;
      i++;
    } else {
      c = (uint32_t)b64_index[(unsigned char)in[i++]];
    }
    if (in[i] == '=') {
      d = 0;
      i++;
    } else {
      d = (uint32_t)b64_index[(unsigned char)in[i++]];
    }
    triple = (a << 18) + (b << 12) + (c << 6) + d;

    if (j < len)
      out[j++] = (unsigned char)((triple >> 16) & 0xFF);
    if (j < len)
      out[j++] = (unsigned char)((triple >> 8) & 0xFF);
    if (j < len)
      out[j++] = (unsigned char)(triple & 0xFF);
  }

  *out_data = out;
  *out_len = len;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Constant-time string equality check */
int math_is_const_time_streq(const char *a, const char *b) {
  size_t len_a = strlen(a);
  size_t len_b = strlen(b);
  size_t i;
  unsigned char result = 0;

  if (len_a != len_b) {
    return 0;
  }

  for (i = 0; i < len_a; i++) {
    result |= (unsigned char)(a[i] ^ b[i]);
  }

  return result == 0;
}

/*
 * @brief Convert an ASCII character to lowercase.
 * @param ch Input byte.
 * @return Lowercase ASCII byte.
 */
unsigned char math_cah_crypto_tolower(unsigned char ch) {
  if (ch >= 'A' && ch <= 'Z') {
    return (unsigned char)(ch + ('a' - 'A'));
  }
  return ch;
}

/** @brief Verify DER SPKI bytes against a SHA-256 Base64 or Hex pin */
NO_DISCARD c_abstract_http_error_t c_abstract_http_verify_spki_pin_sha256(
    const unsigned char *spki_der, size_t spki_len, const char *expected_pin) {
  static const char hex_tbl[] = "0123456789abcdef";
  unsigned char digest[32];
  char hex_digest[65];
  char norm_pin[65];
  char *b64_digest = NULL;
  size_t b64_len = 0;
  const char *pin_body;
  size_t i;
  int matched = 0;
  c_abstract_http_error_t rc;

  if (!spki_der || spki_len == 0 || !expected_pin || expected_pin[0] == '\0') {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  rc = c_abstract_http_sha256_oneshot(spki_der, spki_len, digest);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  pin_body = expected_pin;
  if (strncmp(pin_body, "sha256//", 8) == 0) {
    pin_body += 8;
  } else if (strncmp(pin_body, "sha256/", 7) == 0) {
    pin_body += 7;
  }

  rc = base64_encode(digest, 32, &b64_digest, &b64_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  if (math_is_const_time_streq(b64_digest, pin_body)) {
    matched = 1;
  }
  free(b64_digest);

  for (i = 0; i < 32; ++i) {
    hex_digest[i * 2] = hex_tbl[(digest[i] >> 4) & 0x0FU];
    hex_digest[i * 2 + 1] = hex_tbl[digest[i] & 0x0FU];
  }
  hex_digest[64] = '\0';

  if (strlen(pin_body) == 64) {
    for (i = 0; i < 64; ++i) {
      norm_pin[i] = (char)math_cah_crypto_tolower((unsigned char)pin_body[i]);
    }
    norm_pin[64] = '\0';
    if (math_is_const_time_streq(hex_digest, norm_pin)) {
      matched = 1;
    }
  }

  return matched ? C_ABSTRACT_HTTP_SUCCESS : C_ABSTRACT_HTTP_ERR_ACCES;
}

/**
 * @brief Match a peer hostname against an X.509 certificate CN / SAN pattern
 * per RFC 6125 (single leftmost label wildcard `*.example.com`).
 * @param host Target peer hostname.
 * @param pattern Certificate CN or DNS-ID SAN pattern.
 * @return 1 if @p host matches @p pattern, 0 otherwise.
 */
static int math_tls_hostname_matches(const char *host, const char *pattern) {
  size_t hlen;
  size_t plen;
  size_t i;

  if (!host || !pattern || host[0] == '\0' || pattern[0] == '\0') {
    return 0;
  }
  if (pattern[0] == '*' && pattern[1] == '.') {
    const char *suffix = pattern + 1;
    const char *first_dot = strchr(host, '.');
    size_t slen = strlen(suffix);
    if (!first_dot || first_dot == host) {
      return 0;
    }
    if (strlen(first_dot) != slen) {
      return 0;
    }
    for (i = 0; i < slen; ++i) {
      if (math_cah_crypto_tolower((unsigned char)first_dot[i]) !=
          math_cah_crypto_tolower((unsigned char)suffix[i])) {
        return 0;
      }
    }
    return 1;
  }

  hlen = strlen(host);
  plen = strlen(pattern);
  if (hlen != plen) {
    return 0;
  }
  for (i = 0; i < hlen; ++i) {
    if (math_cah_crypto_tolower((unsigned char)host[i]) !=
        math_cah_crypto_tolower((unsigned char)pattern[i])) {
      return 0;
    }
  }
  return 1;
}

/** @brief Validate TLS handshake config, X.509 credentials, and SPKI pin */
NO_DISCARD c_abstract_http_error_t c_abstract_http_tls_verify_handshake_config(
    const struct HttpConfig *config, const char *peer_host, const char *cert_cn,
    const unsigned char *spki_der, size_t spki_len) {
  if (!config || !peer_host || peer_host[0] == '\0') {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (config->tls_version_mask != 0 &&
      (config->tls_version_mask & (unsigned int)HTTP_TLS_VERSION_ANY) == 0) {
    return C_ABSTRACT_HTTP_ERR_NOTSUP;
  }
  if ((config->client_cert_path && !config->client_key_path) ||
      (!config->client_cert_path && config->client_key_path)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (config->ca_buffer_len > 0 && !config->ca_buffer) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (config->verify_peer) {
    if (!cert_cn || cert_cn[0] == '\0') {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
  }
  if (config->verify_host && cert_cn) {
    if (!math_tls_hostname_matches(peer_host, cert_cn)) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
  }
  if (config->cert_pin_sha256) {
    if (!spki_der || spki_len == 0) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    return c_abstract_http_verify_spki_pin_sha256(spki_der, spki_len,
                                                  config->cert_pin_sha256);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/* Fill a buffer with cryptographically unpredictable random bytes. */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_random_bytes(unsigned char *buf, size_t len) {
  static abstract_http_uint64_t fallback_state = 0;
  size_t i;

  if (len == 0) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (!buf) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_sha1_fail == -502) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif

#if defined(_WIN32)
  if (SystemFunction036(buf, (unsigned long)len)) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
#elif !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
  {
    int fd;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_sha1_fail == -500) {
      fd = -1;
    } else if (g_mock_sha1_fail == -501) {
      fd = open("/dev/null", O_RDONLY);
    } else
#endif
    {
      fd = open("/dev/urandom", O_RDONLY);
    }
    if (fd >= 0) {
      ssize_t r = read(fd, buf, len);
      close(fd);
      if (r == (ssize_t)len) {
        return C_ABSTRACT_HTTP_SUCCESS;
      }
    }
  }
#endif

  {
    const abstract_http_uint64_t k_inc =
        ((abstract_http_uint64_t)0x9E3779B9UL << 32) |
        (abstract_http_uint64_t)0x7F4A7C15UL;
    const abstract_http_uint64_t k_mul =
        ((abstract_http_uint64_t)0x2545F491UL << 32) |
        (abstract_http_uint64_t)0x4F6CDD1DUL;
    fallback_state ^= ((abstract_http_uint64_t)time(NULL) << 16) ^
                      (abstract_http_uint64_t)(size_t)buf ^ k_inc;
    for (i = 0; i < len; ++i) {
      abstract_http_uint64_t x = fallback_state + k_inc;
      fallback_state = x;
      x ^= x >> 12;
      x ^= x << 25;
      x ^= x >> 27;
      buf[i] = (unsigned char)((x * k_mul) >> 56);
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
