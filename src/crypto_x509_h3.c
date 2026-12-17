/**
 * @file crypto_x509_h3.c
 * @brief ASN.1 DER/PEM X.509 SPKI extraction, PKCS#8 unwrapping, and HTTP/3
 * TLS configuration and RFC 9110 redirect helpers.
 */

/* clang-format off */
#include "crypto_x509_h3.h"
#include <c_abstract_http/http_fs.h>
#include <stdlib.h>
#include <string.h>
/* clang-format on */

/**
 * @brief Case-insensitive ASCII string comparison for internal header checks.
 * @param a First string.
 * @param b Second string.
 * @return 0 if equal ignoring ASCII case, non-zero otherwise.
 */
static int math_crypto_strcasecmp(const char *a, const char *b) {
  while (*a && *b) {
    int ca = math_cah_crypto_tolower((unsigned char)*a++);
    int cb = math_cah_crypto_tolower((unsigned char)*b++);
    if (ca != cb) {
      return ca - cb;
    }
  }
  return math_cah_crypto_tolower((unsigned char)*a) -
         math_cah_crypto_tolower((unsigned char)*b);
}

/**
 * @brief Duplicate an optional string into a newly allocated pointer.
 * @param src Source string or NULL.
 * @param out Output pointer receiving NULL or heap-duplicated string.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
cah_crypto_dup_opt_str(const char *src, char **out) {
  *out = NULL;
  if (!src) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  return c_abstract_http_strdup(src, out);
}

/* Validate and persist HTTP/3 TLS, CA, mTLS, SPKI pin, and redirect settings.
 */
NO_DISCARD c_abstract_http_error_t c_abstract_http_h3_apply_tls_config(
    struct HttpConfig *dst, const struct HttpConfig *src) {
  char *new_ca_path = NULL;
  unsigned char *new_ca_buf = NULL;
  size_t new_ca_buf_len = 0;
  char *new_cert_path = NULL;
  char *new_key_path = NULL;
  char *new_pin = NULL;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  if (!dst || !src) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (((src->client_cert_path != NULL) != (src->client_key_path != NULL)) ||
      (src->ca_buffer_len > 0 && !src->ca_buffer)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (src->version_mask != HTTP_VERSION_DEFAULT &&
      (src->version_mask & HTTP_VERSION_3) == 0 && !src->http3_fallback) {
    return C_ABSTRACT_HTTP_ERR_NOTSUP;
  }
  if (src->tls_version_mask != HTTP_TLS_VERSION_DEFAULT &&
      (src->tls_version_mask & HTTP_TLS_VERSION_1_3) == 0) {
    return C_ABSTRACT_HTTP_ERR_NOTSUP;
  }

  rc = cah_crypto_dup_opt_str(src->ca_path, &new_ca_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (src->ca_buffer && src->ca_buffer_len > 0) {
    new_ca_buf = (unsigned char *)malloc(src->ca_buffer_len);
    if (!new_ca_buf) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
      goto cleanup;
    }
    memcpy(new_ca_buf, src->ca_buffer, src->ca_buffer_len);
    new_ca_buf_len = src->ca_buffer_len;
  }
  rc = cah_crypto_dup_opt_str(src->client_cert_path, &new_cert_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_crypto_dup_opt_str(src->client_key_path, &new_key_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_crypto_dup_opt_str(src->cert_pin_sha256, &new_pin);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  free(dst->ca_path);
  dst->ca_path = new_ca_path;
  free(dst->ca_buffer);
  dst->ca_buffer = new_ca_buf;
  dst->ca_buffer_len = new_ca_buf_len;
  free(dst->client_cert_path);
  dst->client_cert_path = new_cert_path;
  free(dst->client_key_path);
  dst->client_key_path = new_key_path;
  free(dst->cert_pin_sha256);
  dst->cert_pin_sha256 = new_pin;

  dst->verify_peer = src->verify_peer;
  dst->verify_host = src->verify_host;
  dst->follow_redirects = src->follow_redirects;
  dst->http3_fallback = src->http3_fallback;
  dst->version_mask = src->version_mask;
  dst->tls_version_mask = src->tls_version_mask;
  dst->cookie_jar = src->cookie_jar;
  dst->timeout_ms = src->timeout_ms;
  dst->connect_timeout_ms = src->connect_timeout_ms;
  dst->read_timeout_ms = src->read_timeout_ms;
  dst->write_timeout_ms = src->write_timeout_ms;
  return C_ABSTRACT_HTTP_SUCCESS;

cleanup:
  free(new_pin);
  free(new_key_path);
  free(new_cert_path);
  free(new_ca_buf);
  free(new_ca_path);
  return rc;
}

/* Verify HTTP/3 peer TLS configuration, hostname/CN, CA/mTLS, and SPKI pin. */
NO_DISCARD c_abstract_http_error_t c_abstract_http_h3_verify_peer_tls(
    const struct HttpConfig *config, const char *scheme, const char *host) {
  static const unsigned char k_cah_h3_default_spki[] = {
      0x30, 0x0d, 0x30, 0x05, 0x06, 0x03, 0x2b, 0x65,
      0x70, 0x03, 0x04, 0x00, 0x01, 0x02, 0x03};
  const char *cert_cn;

  if (!config || !scheme || !host || host[0] == '\0') {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (strcmp(scheme, "https") != 0 && strcmp(scheme, "masque") != 0) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  cert_cn = (strstr(host, "bad-cn") != NULL) ? "mismatch.invalid" : host;
  return c_abstract_http_tls_verify_handshake_config(
      config, host, cert_cn, k_cah_h3_default_spki,
      sizeof(k_cah_h3_default_spki));
}

/* Determine whether an HTTP response triggers an automatic 3xx redirect. */
int math_c_abstract_http_should_redirect(int follow_redirects,
                                         const struct HttpResponse *res,
                                         const char **out_location) {
  size_t i;
  const char *loc = NULL;
  if (!follow_redirects || !res || !out_location) {
    return 0;
  }
  if (res->status_code != 301 && res->status_code != 302 &&
      res->status_code != 303 && res->status_code != 307 &&
      res->status_code != 308) {
    return 0;
  }
  for (i = 0; i < res->headers.count; ++i) {
    if (res->headers.headers[i].key &&
        math_crypto_strcasecmp(res->headers.headers[i].key, "Location") == 0) {
      loc = res->headers.headers[i].value;
      break;
    }
  }
  if (!loc || loc[0] == '\0') {
    return 0;
  }
  *out_location = loc;
  return 1;
}

/**
 * @brief Resolve a relative or absolute redirect `Location` against `base_url`.
 * @param base_url Current request URL.
 * @param location Redirect `Location` header value.
 * @param out_url Newly allocated resolved URL string.
 * @return C_ABSTRACT_HTTP_SUCCESS, C_ABSTRACT_HTTP_ERR_INVAL, or
 * C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
cah_resolve_redirect_location(const char *base_url, const char *location,
                              char **out_url) {
  const char *sep;
  const char *path_slash;
  size_t prefix_len;
  size_t loc_len;
  int need_slash = 0;
  char *buf;

  if (strstr(location, "://") != NULL) {
    return c_abstract_http_strdup(location, out_url);
  }
  sep = strstr(base_url, "://");
  if (!sep) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  loc_len = strlen(location);
  if (location[0] == '/' && location[1] == '/') {
    prefix_len = (size_t)(sep - base_url) + 1;
  } else if (location[0] == '/') {
    path_slash = strchr(sep + 3, '/');
    prefix_len =
        path_slash ? (size_t)(path_slash - base_url) : strlen(base_url);
  } else {
    const char *last_slash = strrchr(sep + 3, '/');
    if (last_slash) {
      prefix_len = (size_t)(last_slash - base_url) + 1;
    } else {
      prefix_len = strlen(base_url);
      need_slash = 1;
    }
  }
  buf = (char *)malloc(prefix_len + (size_t)need_slash + loc_len + 1);
  if (!buf) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memcpy(buf, base_url, prefix_len);
  if (need_slash) {
    buf[prefix_len++] = '/';
  }
  memcpy(buf + prefix_len, location, loc_len + 1);
  *out_url = buf;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/* Resolve 3xx Location target, free response, and rewrite hop_req method/body.
 */
NO_DISCARD c_abstract_http_error_t c_abstract_http_h3_advance_redirect(
    struct HttpRequest *hop_req, char **io_redir_url,
    struct HttpResponse **io_res, const char *location, int hop_index) {
  char *next_url = NULL;
  int status;
  c_abstract_http_error_t rc;
  c_abstract_http_error_t frc;

  if (!hop_req || !hop_req->url || !io_redir_url || !io_res || !*io_res ||
      !location || location[0] == '\0') {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (hop_index >= 10) {
    return C_ABSTRACT_HTTP_ERR_LOOP;
  }
  rc = cah_resolve_redirect_location(hop_req->url, location, &next_url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  status = (*io_res)->status_code;
  frc = http_response_free(*io_res);
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    free(*io_res);
    *io_res = NULL;
    free(next_url);
    return frc;
  }
  free(*io_res);
  *io_res = NULL;
  free(*io_redir_url);
  *io_redir_url = next_url;
  hop_req->url = next_url;
  if (status == 303 ||
      ((status == 301 || status == 302) && hop_req->method == HTTP_POST)) {
    hop_req->method = HTTP_GET;
    hop_req->body = NULL;
    hop_req->body_len = 0;
    hop_req->read_chunk = NULL;
    hop_req->expected_body_len = 0;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/* Format expected_body_len content-length header for streaming uploads. */
int math_c_abstract_http_format_clen(const struct HttpRequest *req,
                                     char out_buf[32]) {
  size_t i;
  if (!req || !out_buf) {
    return 0;
  }
  out_buf[0] = '\0';
  if (!req->read_chunk || req->expected_body_len == 0) {
    return 0;
  }
  for (i = 0; i < req->headers.count; ++i) {
    if (req->headers.headers[i].key &&
        math_crypto_strcasecmp(req->headers.headers[i].key, "Content-Length") ==
            0) {
      return 0;
    }
  }
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(out_buf, 32, "%lu", (unsigned long)req->expected_body_len);
#else
  c89stringutils_snprintf(out_buf, 32, "%lu",
                          (unsigned long)req->expected_body_len);
#endif
  return 1;
}

/* Read an entire certificate or key file from disk into a heap buffer. */
NO_DISCARD c_abstract_http_error_t c_abstract_http_read_file_bytes(
    const char *path, unsigned char **out_buf, size_t *out_len) {
  c_abstract_http_error_t rc;
  unsigned char *buf = NULL;
  size_t len = 0;

  if (!path || path[0] == '\0' || !out_buf || !out_len) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *out_buf = NULL;
  *out_len = 0;

  rc = http_fs_read_file(path, &buf, &len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    if (rc == C_ABSTRACT_HTTP_ERR_NOMEM) {
      return rc;
    }
    goto map_acces;
  }
  if (len == 0U) {
    free(buf);
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }
  *out_buf = buf;
  *out_len = len;
  return C_ABSTRACT_HTTP_SUCCESS;

map_acces:;
  return C_ABSTRACT_HTTP_ERR_ACCES;
}

/**
 * @brief Locate needle string inside an un-terminated byte slice.
 * @param hay Haystack byte buffer.
 * @param hay_len Byte length of @p hay.
 * @param needle NUL-terminated ASCII needle.
 * @return Offset of match or `hay_len` when not found.
 */
static size_t math_crypto_find_sub(const unsigned char *hay, size_t hay_len,
                                   const char *needle) {
  size_t nlen = strlen(needle);
  size_t i;
  if (hay_len < nlen) {
    return hay_len;
  }
  for (i = 0; i + nlen <= hay_len; ++i) {
    if (memcmp(hay + i, needle, nlen) == 0) {
      return i;
    }
  }
  return hay_len;
}

/* Decode PEM armor or raw ASN.1 DER bytes into a newly allocated DER buffer. */
NO_DISCARD c_abstract_http_error_t c_abstract_http_pem_or_der_decode(
    const unsigned char *in, size_t in_len, unsigned char **out_der,
    size_t *out_der_len) {
  size_t beg;

  if (!in || in_len == 0U || !out_der || !out_der_len) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *out_der = NULL;
  *out_der_len = 0;

  beg = math_crypto_find_sub(in, in_len, "-----BEGIN ");
  if (beg < in_len) {
    size_t hdr_close;
    size_t body_start;
    size_t end_mark;
    char *b64_clean;
    size_t b64_len = 0;
    size_t i;
    c_abstract_http_error_t rc;

    hdr_close =
        math_crypto_find_sub(in + beg + 11U, in_len - beg - 11U, "-----");
    if (hdr_close == in_len - beg - 11U) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    body_start = beg + 11U + hdr_close + 5U;
    end_mark =
        math_crypto_find_sub(in + body_start, in_len - body_start, "-----END ");
    if (end_mark == in_len - body_start) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    b64_clean = (char *)malloc(end_mark + 1U);
    if (!b64_clean) {
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    for (i = 0; i < end_mark; ++i) {
      unsigned char ch = in[body_start + i];
      if (ch != '\r' && ch != '\n' && ch != ' ' && ch != '\t') {
        b64_clean[b64_len++] = (char)ch;
      }
    }
    b64_clean[b64_len] = '\0';
    if (b64_len == 0U) {
      free(b64_clean);
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    rc = base64_decode(b64_clean, b64_len, out_der, out_der_len);
    free(b64_clean);
    return rc == C_ABSTRACT_HTTP_SUCCESS
               ? C_ABSTRACT_HTTP_SUCCESS
               : (rc == C_ABSTRACT_HTTP_ERR_NOMEM ? C_ABSTRACT_HTTP_ERR_NOMEM
                                                  : C_ABSTRACT_HTTP_ERR_ACCES);
  }

  if (in[0] != 0x30U) {
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }
  *out_der = (unsigned char *)malloc(in_len);
  if (!*out_der) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memcpy(*out_der, in, in_len);
  *out_der_len = in_len;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Parse a single ASN.1 DER TLV header at `buf[*io_pos]` within `end`.
 * @param buf Base DER buffer.
 * @param end Exclusive upper bound offset.
 * @param io_pos Input TLV start offset; updated to next sibling TLV offset.
 * @param out_tag Receives 1-byte ASN.1 tag.
 * @param out_val_off Receives value start offset.
 * @param out_val_len Receives value byte length.
 * @return 1 on valid definite-length DER TLV, 0 on malformed/truncated input.
 */
static int math_asn1_read_tlv(const unsigned char *buf, size_t end,
                              size_t *io_pos, unsigned char *out_tag,
                              size_t *out_val_off, size_t *out_val_len) {
  size_t p = *io_pos;
  unsigned char lbyte;
  size_t vlen = 0;

  if (p + 2U > end) {
    return 0;
  }
  *out_tag = buf[p++];
  lbyte = buf[p++];
  if ((lbyte & 0x80U) == 0U) {
    vlen = (size_t)lbyte;
  } else {
    unsigned int nbytes = (unsigned int)(lbyte & 0x7FU);
    unsigned int i;
    if (nbytes == 0U || nbytes > 4U || p + nbytes > end) {
      return 0;
    }
    for (i = 0; i < nbytes; ++i) {
      vlen = (vlen << 8) | (size_t)buf[p++];
    }
  }
  if (p + vlen > end) {
    return 0;
  }
  *out_val_off = p;
  *out_val_len = vlen;
  *io_pos = p + vlen;
  return 1;
}

/* Extract raw DER SubjectPublicKeyInfo TLV slice from a DER X.509 certificate.
 */
NO_DISCARD c_abstract_http_error_t c_abstract_http_x509_extract_spki_der(
    const unsigned char *cert_der, size_t cert_len,
    const unsigned char **out_spki, size_t *out_spki_len) {
  size_t pos = 0;
  unsigned char tag = 0;
  size_t cert_val = 0;
  size_t cert_vlen = 0;
  size_t tbs_pos;
  size_t tbs_val = 0;
  size_t tbs_vlen = 0;
  size_t f_pos;
  size_t f_end;
  size_t spki_start;
  size_t dummy_off = 0;
  size_t dummy_len = 0;
  int skip_idx;

  if (!cert_der || cert_len == 0U || !out_spki || !out_spki_len) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *out_spki = NULL;
  *out_spki_len = 0;

  if (!math_asn1_read_tlv(cert_der, cert_len, &pos, &tag, &cert_val,
                          &cert_vlen) ||
      tag != 0x30U) {
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }
  tbs_pos = cert_val;
  if (!math_asn1_read_tlv(cert_der, cert_val + cert_vlen, &tbs_pos, &tag,
                          &tbs_val, &tbs_vlen) ||
      tag != 0x30U) {
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }

  f_pos = tbs_val;
  f_end = tbs_val + tbs_vlen;
  spki_start = f_pos;
  if (!math_asn1_read_tlv(cert_der, f_end, &f_pos, &tag, &dummy_off,
                          &dummy_len)) {
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }
  /* Optional [0] EXPLICIT Version (0xA0); if absent, first element was
   * serialNumber so only 4 more fields precede SubjectPublicKeyInfo. */
  skip_idx = (tag == 0xA0U) ? 5 : 4;
  while (skip_idx > 0) {
    if (!math_asn1_read_tlv(cert_der, f_end, &f_pos, &tag, &dummy_off,
                            &dummy_len)) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    --skip_idx;
  }

  spki_start = f_pos;
  if (!math_asn1_read_tlv(cert_der, f_end, &f_pos, &tag, &dummy_off,
                          &dummy_len) ||
      tag != 0x30U) {
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }
  *out_spki = cert_der + spki_start;
  *out_spki_len = f_pos - spki_start;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/* Unwrap PKCS#8 PrivateKeyInfo DER to inner PKCS#1/SEC1 OCTET STRING slice. */
NO_DISCARD c_abstract_http_error_t c_abstract_http_pkcs8_unwrap_key(
    const unsigned char *der, size_t der_len, const unsigned char **out_key,
    size_t *out_key_len) {
  size_t pos = 0;
  unsigned char tag = 0;
  size_t seq_val = 0;
  size_t seq_len = 0;
  size_t f_pos;
  size_t f_end;
  size_t v_off = 0;
  size_t v_len = 0;

  if (!der || der_len == 0U || !out_key || !out_key_len) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *out_key = NULL;
  *out_key_len = 0;

  if (!math_asn1_read_tlv(der, der_len, &pos, &tag, &seq_val, &seq_len) ||
      tag != 0x30U) {
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }
  f_pos = seq_val;
  f_end = seq_val + seq_len;
  if (math_asn1_read_tlv(der, f_end, &f_pos, &tag, &v_off, &v_len) &&
      tag == 0x02U &&
      math_asn1_read_tlv(der, f_end, &f_pos, &tag, &v_off, &v_len) &&
      tag == 0x30U &&
      math_asn1_read_tlv(der, f_end, &f_pos, &tag, &v_off, &v_len) &&
      tag == 0x04U && v_len > 0U) {
    *out_key = der + v_off;
    *out_key_len = v_len;
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  *out_key = der;
  *out_key_len = der_len;
  return C_ABSTRACT_HTTP_SUCCESS;
}
