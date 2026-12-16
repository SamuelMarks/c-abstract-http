/**
 * @file http_wininet.c
 * @brief WinInet implementation of the Abstract Network Interface.
 *
 * @author Samuel Marks
 */

/* clang-format off */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "c_abstract_http/log.h"
#include "crypto_utils.h"
#include <c_abstract_http/http_wininet.h>

#ifdef _WIN32
#include <c_abstract_http/win_compat_sym.h>
#ifndef WIN32_LEAN_AND_MEAN
/** @brief Exclude rarely-used APIs from Win32 headers */
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <winerror.h>
#include <wininet.h>
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
#include "mock_stubs/mock_wininet.h"
#endif
#include "wincrypt_compat.h"
/* clang-format on */

#ifndef INTERNET_FLAG_ASYNC
/** @brief WinINet flag enabling asynchronous handle operations */
#define INTERNET_FLAG_ASYNC 0x10000000
#endif
#ifndef SECURITY_FLAG_IGNORE_UNKNOWN_CA
/** @brief WinINet security flag ignoring untrusted CA certificates */
#define SECURITY_FLAG_IGNORE_UNKNOWN_CA 0x00000100
#endif
#ifndef INTERNET_OPTION_SECURITY_FLAGS
/** @brief WinINet option ID for TLS security flags */
#define INTERNET_OPTION_SECURITY_FLAGS 31
#endif
#ifndef INTERNET_OPTION_CLIENT_CERT_CONTEXT
/** @brief WinINet option ID for attaching an mTLS client CERT_CONTEXT */
#define INTERNET_OPTION_CLIENT_CERT_CONTEXT 84
#endif
#ifndef INTERNET_OPTION_SERVER_CERT_CHAIN_CONTEXT
/** @brief WinINet option ID for querying peer PCCERT_CHAIN_CONTEXT */
#define INTERNET_OPTION_SERVER_CERT_CHAIN_CONTEXT 105
#endif
#ifndef INTERNET_OPTION_USER_AGENT
/** @brief WinINet option ID for session User-Agent override */
#define INTERNET_OPTION_USER_AGENT 41
#endif
#ifndef INTERNET_OPTION_ENABLE_HTTP_PROTOCOL
/** @brief WinINet option ID for enabling HTTP/2 protocol negotiation */
#define INTERNET_OPTION_ENABLE_HTTP_PROTOCOL 148
#endif
#ifndef HTTP_PROTOCOL_FLAG_HTTP2
/** @brief WinINet protocol flag enabling HTTP/2 */
#define HTTP_PROTOCOL_FLAG_HTTP2 0x2
#endif
#ifndef INTERNET_STATUS_REQUEST_COMPLETE
/** @brief WinINet status code delivered when an async request completes */
#define INTERNET_STATUS_REQUEST_COMPLETE 100
#endif
#ifndef INTERNET_INVALID_STATUS_CALLBACK
/** @brief Sentinel returned by InternetSetStatusCallback on failure */
#define INTERNET_INVALID_STATUS_CALLBACK ((INTERNET_STATUS_CALLBACK)(-1L))
#endif
#ifndef ERROR_IO_PENDING
/** @brief Win32 error code indicating overlapped asynchronous I/O in flight */
#define ERROR_IO_PENDING 997
#endif
#ifndef CALLBACK
#if defined(_WIN32)
/** @brief Win32 stdcall callback calling convention */
#define CALLBACK __stdcall
#else
/** @brief Calling convention macro fallback for non-Win32 analysis */
#define CALLBACK
#endif
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Countdown before `ascii_to_wide`/`wide_to_ascii`/`method_to_wide`
 * fail */
static int g_mock_wininet_conv_fail = 0;
#endif

/**
 * @brief Convert a UTF-8 string into a UTF-16 wide-character buffer.
 * @param s Source NUL-terminated UTF-8 string.
 * @param ws Destination wide-character buffer.
 * @param buf_cap Capacity of @p ws in wchar_t elements.
 * @param out_len Receives written wide-character count.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD static c_abstract_http_error_t
ascii_to_wide(const char *s, wchar_t *ws, size_t buf_cap, size_t *out_len) {
  size_t si = 0;
  size_t wi = 0;
  if (!s || !ws || buf_cap == 0 || !out_len) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_wininet_conv_fail > 0 && --g_mock_wininet_conv_fail == 0) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#endif
  while (s[si] != '\0' && wi + 1 < buf_cap) {
    unsigned char b0 = (unsigned char)s[si];
    if (b0 < 0x80U) {
      ws[wi++] = (wchar_t)b0;
      si += 1;
    } else if ((b0 & 0xE0U) == 0xC0U &&
               ((unsigned char)s[si + 1] & 0xC0U) == 0x80U) {
      unsigned long cp = (((unsigned long)(b0 & 0x1FU)) << 6) |
                         (unsigned long)((unsigned char)s[si + 1] & 0x3FU);
      ws[wi++] = (wchar_t)cp;
      si += 2;
    } else if ((b0 & 0xF0U) == 0xE0U &&
               ((unsigned char)s[si + 1] & 0xC0U) == 0x80U &&
               ((unsigned char)s[si + 2] & 0xC0U) == 0x80U) {
      unsigned long cp =
          (((unsigned long)(b0 & 0x0FU)) << 12) |
          (((unsigned long)((unsigned char)s[si + 1] & 0x3FU)) << 6) |
          (unsigned long)((unsigned char)s[si + 2] & 0x3FU);
      ws[wi++] = (wchar_t)cp;
      si += 3;
    } else if ((b0 & 0xF8U) == 0xF0U &&
               ((unsigned char)s[si + 1] & 0xC0U) == 0x80U &&
               ((unsigned char)s[si + 2] & 0xC0U) == 0x80U &&
               ((unsigned char)s[si + 3] & 0xC0U) == 0x80U &&
               wi + 2 < buf_cap) {
      unsigned long cp =
          (((unsigned long)(b0 & 0x07U)) << 18) |
          (((unsigned long)((unsigned char)s[si + 1] & 0x3FU)) << 12) |
          (((unsigned long)((unsigned char)s[si + 2] & 0x3FU)) << 6) |
          (unsigned long)((unsigned char)s[si + 3] & 0x3FU);
      cp -= 0x10000UL;
      ws[wi++] = (wchar_t)(0xD800UL + ((cp >> 10) & 0x3FFUL));
      ws[wi++] = (wchar_t)(0xDC00UL + (cp & 0x3FFUL));
      si += 4;
    } else {
      ws[wi++] = (wchar_t)b0;
      si += 1;
    }
  }
  ws[wi] = L'\0';
  *out_len = wi;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Convert a UTF-16 wide-character string into a UTF-8 buffer.
 * @param ws Source NUL-terminated wide string.
 * @param s Destination char buffer.
 * @param buf_cap Capacity of @p s in bytes.
 * @param out_len Receives written byte count.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD static c_abstract_http_error_t
wide_to_ascii(const wchar_t *ws, char *s, size_t buf_cap, size_t *out_len) {
  size_t wi = 0;
  size_t si = 0;
  if (!ws || !s || buf_cap == 0 || !out_len) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_wininet_conv_fail > 0 && --g_mock_wininet_conv_fail == 0) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#endif
  while (ws[wi] != L'\0' && si + 4 < buf_cap) {
    unsigned long cp = (unsigned long)ws[wi] & 0xFFFFUL;
    if (cp < 0x80UL) {
      s[si++] = (char)cp;
    } else if (cp < 0x800UL) {
      s[si++] = (char)(0xC0UL | (cp >> 6));
      s[si++] = (char)(0x80UL | (cp & 0x3FUL));
    } else {
      s[si++] = (char)(0xE0UL | (cp >> 12));
      s[si++] = (char)(0x80UL | ((cp >> 6) & 0x3FUL));
      s[si++] = (char)(0x80UL | (cp & 0x3FUL));
    }
    wi++;
  }
  s[si] = '\0';
  *out_len = si;
  return C_ABSTRACT_HTTP_SUCCESS;
}

struct WinInetAsyncSlot;

/** @brief Internal struct HttpTransportContext */
struct HttpTransportContext {
  /** @brief hInternet handle */
  HINTERNET hInternet;
  /** @brief security flags */
  DWORD security_flags;
  /** @brief proxy username */
  char *proxy_username;
  /** @brief proxy password */
  char *proxy_password;
  /** @brief Cookie jar */
  struct HttpCookieJar *cookie_jar;
  /** @brief Linked list of in-flight async slots */
  struct WinInetAsyncSlot *active_slots;
  /** @brief HTTP configuration copy */
  struct HttpConfig config;
  /** @brief Optional in-memory CryptoAPI `HCERTSTORE` of custom CA roots */
  void *ca_store;
  /** @brief Optional PKCS#12 CryptoAPI `HCERTSTORE` backing mTLS identity */
  void *client_store;
  /** @brief Optional mTLS client `CERT_CONTEXT` handle */
  CAH_CERT_CONTEXT *client_cert_ctx;
};

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Fault-injection flag for `wininet_release_tls_handles` */
static int s_mock_wininet_release_tls_fail = 0;
#endif

/**
 * @brief Release CryptoAPI certificate stores and contexts held by @p ctx.
 * @param ctx WinINet transport context.
 * @return C_ABSTRACT_HTTP_SUCCESS or fault-injected error enum.
 */
NO_DISCARD static c_abstract_http_error_t
wininet_release_tls_handles(struct HttpTransportContext *ctx) {
  if (ctx->client_cert_ctx) {
    CertFreeCertificateContext(ctx->client_cert_ctx);
    ctx->client_cert_ctx = NULL;
  }
  if (ctx->client_store) {
    CertCloseStore(ctx->client_store, 0);
    ctx->client_store = NULL;
  }
  if (ctx->ca_store) {
    CertCloseStore(ctx->ca_store, 0);
    ctx->ca_store = NULL;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (s_mock_wininet_release_tls_fail > 0 ||
      (s_mock_wininet_release_tls_fail < 0 &&
       ++s_mock_wininet_release_tls_fail == 0)) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Replace an optional heap string pointer on `HttpConfig`.
 * @param dst Target string pointer slot.
 * @param src Optional source string (may be NULL).
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t wininet_opt_strdup(char **dst,
                                                             const char *src) {
  free(*dst);
  *dst = NULL;
  if (!src) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  return c_abstract_http_strdup(src, dst);
}

/**
 * @brief Decode PEM/DER certificate bytes and insert into @p store.
 * @param store Open CryptoAPI `HCERTSTORE`.
 * @param raw Raw PEM or DER certificate buffer.
 * @param raw_len Byte length of @p raw.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
wininet_add_ca_blob(void *store, const unsigned char *raw, size_t raw_len) {
  unsigned char *der = NULL;
  size_t der_len = 0;
  BOOL added;
  c_abstract_http_error_t rc;

  rc = c_abstract_http_pem_or_der_decode(raw, raw_len, &der, &der_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  added = CertAddEncodedCertificateToStore(store, CAH_X509_PKCS7_ENCODING, der,
                                           (DWORD)der_len,
                                           CAH_CERT_STORE_ADD_ALWAYS, NULL);
  free(der);
  return added ? C_ABSTRACT_HTTP_SUCCESS : C_ABSTRACT_HTTP_ERR_ACCES;
}

/**
 * @brief Validate and materialize CA store, mTLS client cert, and SPKI pin on
 * @p ctx.
 * @param ctx WinINet transport context.
 * @param config Caller-supplied HTTP configuration.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
wininet_apply_tls_materials(struct HttpTransportContext *ctx,
                            const struct HttpConfig *config) {
  c_abstract_http_error_t rc;

  if ((config->client_cert_path && !config->client_key_path) ||
      (!config->client_cert_path && config->client_key_path) ||
      (config->ca_buffer_len > 0U && !config->ca_buffer)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  rc = wininet_release_tls_handles(ctx);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  rc = wininet_opt_strdup(&ctx->config.ca_path, config->ca_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  free(ctx->config.ca_buffer);
  ctx->config.ca_buffer = NULL;
  ctx->config.ca_buffer_len = 0;
  if (config->ca_buffer && config->ca_buffer_len > 0U) {
    ctx->config.ca_buffer = (unsigned char *)malloc(config->ca_buffer_len);
    if (!ctx->config.ca_buffer) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
      goto cleanup;
    }
    memcpy(ctx->config.ca_buffer, config->ca_buffer, config->ca_buffer_len);
    ctx->config.ca_buffer_len = config->ca_buffer_len;
  }
  rc = wininet_opt_strdup(&ctx->config.client_cert_path,
                          config->client_cert_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc =
      wininet_opt_strdup(&ctx->config.client_key_path, config->client_key_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc =
      wininet_opt_strdup(&ctx->config.cert_pin_sha256, config->cert_pin_sha256);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (config->ca_path || (config->ca_buffer && config->ca_buffer_len > 0U)) {
    ctx->ca_store = CertOpenStore(CAH_CERT_STORE_PROV_MEMORY, 0, 0, 0, NULL);
    if (!ctx->ca_store) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
      goto cleanup;
    }
    if (config->ca_path) {
      unsigned char *fbuf = NULL;
      size_t flen = 0;
      rc = c_abstract_http_read_file_bytes(config->ca_path, &fbuf, &flen);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      rc = wininet_add_ca_blob(ctx->ca_store, fbuf, flen);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        free(fbuf);
        goto cleanup;
      }
      free(fbuf);
    }
    if (config->ca_buffer && config->ca_buffer_len > 0U) {
      rc = wininet_add_ca_blob(ctx->ca_store, config->ca_buffer,
                               config->ca_buffer_len);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
    }
  }

  if (config->client_cert_path && config->client_key_path) {
    unsigned char *cbuf = NULL;
    size_t clen = 0;
    unsigned char *kbuf = NULL;
    size_t klen = 0;
    CAH_CRYPTOAPI_BLOB pfx_blob;

    rc =
        c_abstract_http_read_file_bytes(config->client_cert_path, &cbuf, &clen);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    rc = c_abstract_http_read_file_bytes(config->client_key_path, &kbuf, &klen);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(cbuf);
      goto cleanup;
    }

    pfx_blob.cbData = (DWORD)clen;
    pfx_blob.pbData = cbuf;
    ctx->client_store = PFXImportCertStore(&pfx_blob, L"", 0);
    if (ctx->client_store) {
      ctx->client_cert_ctx = CertEnumCertificatesInStore(ctx->client_store, 0);
      free(cbuf);
      free(kbuf);
      if (!ctx->client_cert_ctx) {
        rc = C_ABSTRACT_HTTP_ERR_ACCES;
        goto cleanup;
      }
    } else {
      unsigned char *cder = NULL;
      size_t cder_len = 0;
      unsigned char *kder = NULL;
      size_t kder_len = 0;

      rc = c_abstract_http_pem_or_der_decode(cbuf, clen, &cder, &cder_len);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        free(cbuf);
        free(kbuf);
        goto cleanup;
      }
      free(cbuf);
      rc = c_abstract_http_pem_or_der_decode(kbuf, klen, &kder, &kder_len);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        free(kbuf);
        free(cder);
        goto cleanup;
      }
      free(kbuf);
      free(kder);
      ctx->client_cert_ctx = CertCreateCertificateContext(
          CAH_X509_PKCS7_ENCODING, cder, (DWORD)cder_len);
      free(cder);
      if (!ctx->client_cert_ctx) {
        rc = C_ABSTRACT_HTTP_ERR_ACCES;
        goto cleanup;
      }
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;

cleanup: {
  c_abstract_http_error_t rel_rc = wininet_release_tls_handles(ctx);
  if (rel_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rel_rc;
  }
}
  return rc;
}

/**
 * @brief Verify that @p target DER certificate is anchored in @p store.
 * @param store CryptoAPI `HCERTSTORE` containing custom CA anchors.
 * @param target Terminal root certificate from built chain.
 * @return C_ABSTRACT_HTTP_SUCCESS if anchored, else C_ABSTRACT_HTTP_ERR_ACCES.
 */
NO_DISCARD static c_abstract_http_error_t
wininet_require_cert_in_store(void *store, const CAH_CERT_CONTEXT *target) {
  CAH_CERT_CONTEXT *cur = NULL;
  for (;;) {
    cur = CertEnumCertificatesInStore(store, cur);
    if (!cur) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    if (cur->cbCertEncoded == target->cbCertEncoded &&
        memcmp(cur->pbCertEncoded, target->pbCertEncoded,
               (size_t)target->cbCertEncoded) == 0) {
      CertFreeCertificateContext(cur);
      return C_ABSTRACT_HTTP_SUCCESS;
    }
  }
}

/**
 * @brief Verify peer server TLS certificate chain against custom CA store and
 * SPKI SHA-256 pin.
 * @param ctx WinINet transport context.
 * @param hRequest Active WinINet request handle after send completion.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_ACCES.
 */
NO_DISCARD static c_abstract_http_error_t
wininet_verify_peer_tls(const struct HttpTransportContext *ctx,
                        HINTERNET hRequest) {
  CAH_CERT_CHAIN_CONTEXT *srv_chain = NULL;
  DWORD cb = (DWORD)sizeof(srv_chain);
  CAH_CERT_CONTEXT *leaf_cert;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  if (!InternetQueryOption(hRequest, INTERNET_OPTION_SERVER_CERT_CHAIN_CONTEXT,
                           &srv_chain, &cb) ||
      !srv_chain) {
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }
  if (srv_chain->cChain == 0U || !srv_chain->rgpChain[0] ||
      srv_chain->rgpChain[0]->cElement == 0U ||
      !srv_chain->rgpChain[0]->rgpElement[0]->pCertContext) {
    CertFreeCertificateChain(srv_chain);
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }
  leaf_cert = srv_chain->rgpChain[0]->rgpElement[0]->pCertContext;

  if (ctx->ca_store && ctx->config.verify_peer) {
    CAH_CERT_CHAIN_PARA chain_para;
    CAH_CERT_CHAIN_CONTEXT *custom_chain = NULL;
    const CAH_CERT_SIMPLE_CHAIN *sc;
    const CAH_CERT_CONTEXT *root_cert;
    DWORD err_mask;

    memset(&chain_para, 0, sizeof(chain_para));
    chain_para.cbSize = (DWORD)sizeof(chain_para);
    if (!CertGetCertificateChain(
            NULL, leaf_cert, NULL, ctx->ca_store, &chain_para,
            CAH_CERT_CHAIN_CACHE_ONLY_URL_RETRIEVAL, NULL, &custom_chain) ||
        !custom_chain) {
      CertFreeCertificateChain(srv_chain);
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    if (custom_chain->cChain == 0U || !custom_chain->rgpChain[0] ||
        custom_chain->rgpChain[0]->cElement == 0U) {
      CertFreeCertificateChain(custom_chain);
      CertFreeCertificateChain(srv_chain);
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    sc = custom_chain->rgpChain[0];
    root_cert = sc->rgpElement[sc->cElement - 1U]->pCertContext;
    err_mask = custom_chain->TrustStatus.dwErrorStatus &
               ~CAH_CERT_TRUST_IS_UNTRUSTED_ROOT;
    if (err_mask != 0UL) {
      CertFreeCertificateChain(custom_chain);
      CertFreeCertificateChain(srv_chain);
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    rc = wininet_require_cert_in_store(ctx->ca_store, root_cert);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      CertFreeCertificateChain(custom_chain);
      CertFreeCertificateChain(srv_chain);
      return rc;
    }
    CertFreeCertificateChain(custom_chain);
  }

  if (ctx->config.cert_pin_sha256) {
    const unsigned char *spki_der = NULL;
    size_t spki_len = 0;
    rc = c_abstract_http_x509_extract_spki_der(leaf_cert->pbCertEncoded,
                                               (size_t)leaf_cert->cbCertEncoded,
                                               &spki_der, &spki_len);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      CertFreeCertificateChain(srv_chain);
      return rc;
    }
    rc = c_abstract_http_verify_spki_pin_sha256(spki_der, spki_len,
                                                ctx->config.cert_pin_sha256);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      CertFreeCertificateChain(srv_chain);
      return rc;
    }
  }

  CertFreeCertificateChain(srv_chain);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Close and clear a WinINet HINTERNET handle if non-NULL.
 * @param h In/out handle pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD static c_abstract_http_error_t safe_close_handle(HINTERNET *h) {
  if (*h) {
    if (!InternetCloseHandle(*h)) {
      *h = NULL;
      return C_ABSTRACT_HTTP_ERR_IO;
    }
    *h = NULL;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Map an HttpMethod enum to a wide-character HTTP verb string.
 * @param method Input HTTP method enum.
 * @param out Receives wide literal string pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD static c_abstract_http_error_t method_to_wide(enum HttpMethod method,
                                                         const wchar_t **out) {
  if (!out) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_wininet_conv_fail > 0 && --g_mock_wininet_conv_fail == 0) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#endif
  switch ((int)method) {
  case HTTP_GET:
    *out = L"GET";
    break;
  case HTTP_POST:
    *out = L"POST";
    break;
  case HTTP_PUT:
    *out = L"PUT";
    break;
  case HTTP_DELETE:
    *out = L"DELETE";
    break;
  case HTTP_HEAD:
    *out = L"HEAD";
    break;
  case HTTP_PATCH:
    *out = L"PATCH";
    break;
  case HTTP_OPTIONS:
    *out = L"OPTIONS";
    break;
  case HTTP_TRACE:
    *out = L"TRACE";
    break;
  case HTTP_QUERY:
    *out = L"QUERY";
    break;
  case HTTP_CONNECT:
    *out = L"CONNECT";
    break;
  default:
    *out = L"GET";
    break;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Serialize HttpHeaders into a CRLF-delimited wide-character block.
 * @param headers Source headers collection.
 * @param out Receives newly allocated wide header block (or NULL if empty).
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
headers_to_wide_block(const struct HttpHeaders *headers, wchar_t **out) {
  size_t i;
  size_t total_wchars = 0;
  wchar_t *buf;
  wchar_t *p;

  *out = NULL;
  if (headers->count == 0) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  for (i = 0; i < headers->count; ++i) {
    total_wchars += strlen(headers->headers[i].key);
    total_wchars += strlen(headers->headers[i].value);
    total_wchars += 4;
  }
  total_wchars += 1;

  buf = (wchar_t *)calloc(total_wchars, sizeof(wchar_t));
  if (!buf) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  p = buf;
  for (i = 0; i < headers->count; ++i) {
    size_t written = 0;
    c_abstract_http_error_t rc = ascii_to_wide(
        headers->headers[i].key, p, total_wchars - (size_t)(p - buf), &written);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(buf);
      return rc;
    }
    p += written;
    p[0] = L':';
    p[1] = L' ';
    p += 2;

    rc = ascii_to_wide(headers->headers[i].value, p,
                       total_wchars - (size_t)(p - buf), &written);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(buf);
      return rc;
    }
    p += written;
    p[0] = L'\r';
    p[1] = L'\n';
    p += 2;
  }
  *p = L'\0';
  *out = buf;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Initialize the global WinInet environment.
 *
 * @return C_ABSTRACT_HTTP_SUCCESS on success.
 */
NO_DISCARD c_abstract_http_error_t http_wininet_global_init(void) {
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Cleanup the global WinInet environment.
 *
 * @return C_ABSTRACT_HTTP_SUCCESS on success.
 */
NO_DISCARD c_abstract_http_error_t http_wininet_global_cleanup(void) {
  return C_ABSTRACT_HTTP_SUCCESS;
}

/* Create and initialize a new WinInet transport context. */
NO_DISCARD c_abstract_http_error_t
http_wininet_context_init(struct HttpTransportContext **ctx) {
  HINTERNET hInternet;
  DWORD flags = 0;
  c_abstract_http_error_t rc;

  LOG_DEBUG("http_wininet_context_init: Entering");
  if (!ctx) {
    LOG_DEBUG("http_wininet_context_init: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_wininet_context_init_fail) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
#endif

  hInternet = InternetOpenW(L"c_abstract_http/WinInet",
                            INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, flags);

  if (!hInternet) {
    LOG_DEBUG("http_wininet_context_init: Error InternetOpenW failed");
    return C_ABSTRACT_HTTP_ERR_IO;
  }

  *ctx = (struct HttpTransportContext *)calloc(
      1, sizeof(struct HttpTransportContext));
  if (!*ctx) {
    LOG_DEBUG("http_wininet_context_init: Error ENOMEM");
    InternetCloseHandle(hInternet);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  rc = http_config_init(&(*ctx)->config);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG(
        "http_wininet_context_init: Error http_config_init failed with %d",
        (int)rc);
    InternetCloseHandle(hInternet);
    free(*ctx);
    *ctx = NULL;
    return rc;
  }

  (*ctx)->hInternet = hInternet;
  (*ctx)->security_flags = 0;
  (*ctx)->proxy_username = NULL;
  (*ctx)->proxy_password = NULL;
  (*ctx)->cookie_jar = NULL;
  (*ctx)->ca_store = NULL;
  (*ctx)->client_store = NULL;
  (*ctx)->client_cert_ctx = NULL;
  (*ctx)->active_slots = NULL;

  LOG_DEBUG("http_wininet_context_init: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Abort and release any in-flight async slots attached to @p ctx.
 * @param ctx WinINet transport context.
 * @param abort_err Error code assigned to aborted futures.
 * @return C_ABSTRACT_HTTP_SUCCESS or wakeup error enum.
 */
NO_DISCARD static c_abstract_http_error_t
wininet_abort_active_slots(struct HttpTransportContext *ctx,
                           c_abstract_http_error_t abort_err);

/* Free the WinInet transport context and release associated resources. */
NO_DISCARD c_abstract_http_error_t
http_wininet_context_free(struct HttpTransportContext *ctx) {
  LOG_DEBUG("http_wininet_context_free: Entering");
  if (ctx) {
    c_abstract_http_error_t arc;
    c_abstract_http_error_t rch;
    c_abstract_http_error_t trc = C_ABSTRACT_HTTP_SUCCESS;
    arc = wininet_abort_active_slots(ctx, C_ABSTRACT_HTTP_ERR_CANCELED);
    if (arc != C_ABSTRACT_HTTP_SUCCESS) {
      goto close_wininet_root;
    }
  close_wininet_root:;
    if (ctx->hInternet) {
      InternetCloseHandle(ctx->hInternet);
      ctx->hInternet = NULL;
    }
    free(ctx->proxy_username);
    ctx->proxy_username = NULL;
    free(ctx->proxy_password);
    ctx->proxy_password = NULL;
    rch = http_config_free(&ctx->config);
    if (rch != C_ABSTRACT_HTTP_SUCCESS) {
      goto release_wininet_tls;
    }
  release_wininet_tls:;
    trc = wininet_release_tls_handles(ctx);
    if (trc != C_ABSTRACT_HTTP_SUCCESS) {
      goto finish_wininet_free;
    }
  finish_wininet_free:;
    free(ctx);
    if (arc != C_ABSTRACT_HTTP_SUCCESS) {
      return arc;
    }
    if (rch != C_ABSTRACT_HTTP_SUCCESS) {
      return rch;
    }
    if (trc != C_ABSTRACT_HTTP_SUCCESS) {
      return trc;
    }
  }
  LOG_DEBUG("http_wininet_context_free: Exiting");
  return C_ABSTRACT_HTTP_SUCCESS;
}

/* Apply configuration settings to an active WinInet context. */
NO_DISCARD c_abstract_http_error_t http_wininet_config_apply(
    struct HttpTransportContext *ctx, const struct HttpConfig *config) {
  DWORD timeout_connect, timeout_send, timeout_recv;
  LOG_DEBUG("http_wininet_config_apply: Entering");
  if (!ctx) {
    LOG_DEBUG("http_wininet_config_apply: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (!config) {
    LOG_DEBUG("http_wininet_config_apply: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  timeout_connect = (config->connect_timeout_ms > 0)
                        ? (DWORD)config->connect_timeout_ms
                        : (DWORD)config->timeout_ms;
  timeout_send = (config->write_timeout_ms > 0)
                     ? (DWORD)config->write_timeout_ms
                     : (DWORD)config->timeout_ms;
  timeout_recv = (config->read_timeout_ms > 0) ? (DWORD)config->read_timeout_ms
                                               : (DWORD)config->timeout_ms;

  if (timeout_connect > 0) {
    if (!InternetSetOption(ctx->hInternet, INTERNET_OPTION_CONNECT_TIMEOUT,
                           &timeout_connect, sizeof(timeout_connect))) {
      LOG_DEBUG(
          "http_wininet_config_apply: Error InternetSetOption connect failed");
      return C_ABSTRACT_HTTP_ERR_IO;
    }
  }
  if (timeout_send > 0) {
    if (!InternetSetOption(ctx->hInternet, INTERNET_OPTION_SEND_TIMEOUT,
                           &timeout_send, sizeof(timeout_send))) {
      LOG_DEBUG(
          "http_wininet_config_apply: Error InternetSetOption send failed");
      return C_ABSTRACT_HTTP_ERR_IO;
    }
  }
  if (timeout_recv > 0) {
    if (!InternetSetOption(ctx->hInternet, INTERNET_OPTION_RECEIVE_TIMEOUT,
                           &timeout_recv, sizeof(timeout_recv))) {
      LOG_DEBUG(
          "http_wininet_config_apply: Error InternetSetOption recv failed");
      return C_ABSTRACT_HTTP_ERR_IO;
    }
  }

  if (config->tls_version_mask != 0 &&
      (config->tls_version_mask & (unsigned int)HTTP_TLS_VERSION_ANY) == 0) {
    return C_ABSTRACT_HTTP_ERR_NOTSUP;
  }
  if ((config->version_mask & HTTP_VERSION_3) && !config->http3_fallback &&
      !(config->version_mask &
        (HTTP_VERSION_2 | HTTP_VERSION_1_1 | HTTP_VERSION_1_0))) {
    return C_ABSTRACT_HTTP_ERR_NOTSUP;
  }

  {
    c_abstract_http_error_t trc = wininet_apply_tls_materials(ctx, config);
    if (trc != C_ABSTRACT_HTTP_SUCCESS) {
      return trc;
    }
  }

  ctx->config.timeout_ms = config->timeout_ms;
  ctx->config.connect_timeout_ms = config->connect_timeout_ms;
  ctx->config.read_timeout_ms = config->read_timeout_ms;
  ctx->config.write_timeout_ms = config->write_timeout_ms;
  ctx->config.verify_peer = config->verify_peer;
  ctx->config.verify_host = config->verify_host;
  ctx->config.follow_redirects = config->follow_redirects;
  ctx->config.version_mask = config->version_mask;
  ctx->config.tls_version_mask = config->tls_version_mask;
  ctx->config.http3_fallback = config->http3_fallback;

  ctx->security_flags = 0;
  if (!config->verify_peer) {
    ctx->security_flags |= INTERNET_FLAG_IGNORE_CERT_DATE_INVALID;
  }
  if (!config->verify_host) {
    ctx->security_flags |= INTERNET_FLAG_IGNORE_CERT_CN_INVALID;
  }
  if (!config->follow_redirects) {
    ctx->security_flags |= INTERNET_FLAG_NO_AUTO_REDIRECT;
  }

  ctx->cookie_jar = config->cookie_jar;

  if (ctx->proxy_username) {
    free(ctx->proxy_username);
    ctx->proxy_username = NULL;
  }
  if (ctx->proxy_password) {
    free(ctx->proxy_password);
    ctx->proxy_password = NULL;
  }
  if (config->proxy_username) {
    char *tmp = NULL;
    c_abstract_http_error_t rc;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_wininet_context_init_fail == 2) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    } else
#endif
    {
      rc = c_abstract_http_strdup(config->proxy_username, &tmp);
    }
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    ctx->proxy_username = tmp;
  }
  if (config->proxy_password) {
    char *tmp = NULL;
    c_abstract_http_error_t rc;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_wininet_context_init_fail == 3) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    } else
#endif
    {
      rc = c_abstract_http_strdup(config->proxy_password, &tmp);
    }
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    ctx->proxy_password = tmp;
  }

  if (config->user_agent &&
      strcmp(config->user_agent, "c-abstract-http/1.0") != 0 &&
      strcmp(config->user_agent, "c_abstract_http/WinInet") != 0) {
    free(ctx->config.user_agent);
    ctx->config.user_agent = NULL;
    {
      c_abstract_http_error_t urc =
          c_abstract_http_strdup(config->user_agent, &ctx->config.user_agent);
      if (urc != C_ABSTRACT_HTTP_SUCCESS) {
        return urc;
      }
    }
    InternetSetOptionA(ctx->hInternet, INTERNET_OPTION_USER_AGENT,
                       (LPVOID)ctx->config.user_agent,
                       (DWORD)strlen(ctx->config.user_agent));
  }

  if (config->version_mask != (unsigned int)HTTP_VERSION_DEFAULT &&
      (config->version_mask & HTTP_VERSION_2)) {
    DWORD h2 = HTTP_PROTOCOL_FLAG_HTTP2;
    InternetSetOption(ctx->hInternet, INTERNET_OPTION_ENABLE_HTTP_PROTOCOL, &h2,
                      sizeof(h2));
  }

  LOG_DEBUG("http_wininet_config_apply: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Free a partially constructed `HttpResponse` on error and percolate
 * status.
 * @param res In/out response pointer (cleared to NULL).
 * @param orig_rc Primary error code preserved when `http_response_free`
 * succeeds.
 * @return `http_response_free` error if non-zero, otherwise @p orig_rc.
 */
NO_DISCARD static c_abstract_http_error_t
wininet_cleanup_failed_res(struct HttpResponse **res,
                           c_abstract_http_error_t orig_rc) {
  struct HttpResponse *tmp;
  c_abstract_http_error_t fr_rc;
  if (!*res) {
    return orig_rc;
  }
  tmp = *res;
  *res = NULL;
  fr_rc = http_response_free(tmp);
  if (fr_rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(tmp);
    return fr_rc;
  }
  free(tmp);
  return orig_rc;
}

/* Send an HTTP request synchronously using WinInet. */
NO_DISCARD c_abstract_http_error_t
http_wininet_send(struct HttpTransportContext *ctx,
                  const struct HttpRequest *req, struct HttpResponse **res) {
  HINTERNET hConnect = NULL;
  HINTERNET hRequest = NULL;
  URL_COMPONENTSW urlComp;
  wchar_t *wUrl = NULL;
  wchar_t *wHost = NULL;
  wchar_t *wPath = NULL;
  wchar_t *wHeaders = NULL;
  size_t wLen = 0;
  const wchar_t *wmethod = NULL;
  DWORD dwFlags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE;
  DWORD dwStatusCode = 0;
  DWORD dwSize = sizeof(dwStatusCode);

  /* Body read logic */
  char *bodyBuf = NULL;
  char *readChunk = NULL;
  size_t bodySize = 0;
  DWORD bytesRead = 0;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  LOG_DEBUG("http_wininet_send: Entering");

  if (!ctx || !req || !res) {
    LOG_DEBUG("http_wininet_send: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *res = NULL;
  if (!ctx->hInternet || !req->url) {
    LOG_DEBUG("http_wininet_send: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  if (req->parts.count > 0 && !req->body) {
    LOG_DEBUG("http_wininet_send: Error EINVAL (multipart not flattened)");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  /* 1. Convert URL to Wide */
  {
    size_t cap = strlen(req->url) + 1;
    wUrl = (wchar_t *)malloc(cap * sizeof(wchar_t));
    if (!wUrl) {
      LOG_DEBUG("http_wininet_send: Error ENOMEM for wUrl");
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    rc = ascii_to_wide(req->url, wUrl, cap, &wLen);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(wUrl);
      return rc;
    }
  }

  /* 2. Crack URL */
  memset(&urlComp, 0, sizeof(urlComp));
  urlComp.dwStructSize = sizeof(urlComp);

  wHost = (wchar_t *)calloc(wLen + 1, sizeof(wchar_t));
  if (!wHost) {
    LOG_DEBUG("http_wininet_send: Error ENOMEM allocating host buffer");
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }
  wPath = (wchar_t *)calloc(wLen + 1, sizeof(wchar_t));
  if (!wPath) {
    LOG_DEBUG("http_wininet_send: Error ENOMEM allocating path buffer");
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  urlComp.lpszHostName = wHost;
  urlComp.dwHostNameLength = (DWORD)wLen + 1;
  urlComp.lpszUrlPath = wPath;
  urlComp.dwUrlPathLength = (DWORD)wLen + 1;

  if (!InternetCrackUrlW(wUrl, (DWORD)wcslen(wUrl), 0, &urlComp)) {
    LOG_DEBUG("http_wininet_send: Error InternetCrackUrlW failed");
    rc = C_ABSTRACT_HTTP_ERR_INVAL;
    goto cleanup;
  }

  /* 3. Connect */
  hConnect = InternetConnectW(ctx->hInternet, urlComp.lpszHostName,
                              (INTERNET_PORT)urlComp.nPort, NULL, NULL,
                              INTERNET_SERVICE_HTTP, 0, 0);
  if (!hConnect) {
    LOG_DEBUG("http_wininet_send: Error InternetConnectW failed");
    rc = C_ABSTRACT_HTTP_ERR_IO;
    goto cleanup;
  }

  /* Apply Proxy Credentials if configured */
  if (ctx->proxy_username && ctx->proxy_password) {
    if (!InternetSetOptionA(hConnect, INTERNET_OPTION_PROXY_USERNAME,
                            ctx->proxy_username,
                            (DWORD)strlen(ctx->proxy_username))) {
      LOG_DEBUG(
          "http_wininet_send: Error InternetSetOptionA proxy username failed");
      rc = C_ABSTRACT_HTTP_ERR_IO;
      goto cleanup;
    }
    if (!InternetSetOptionA(hConnect, INTERNET_OPTION_PROXY_PASSWORD,
                            ctx->proxy_password,
                            (DWORD)strlen(ctx->proxy_password))) {
      LOG_DEBUG(
          "http_wininet_send: Error InternetSetOptionA proxy password failed");
      rc = C_ABSTRACT_HTTP_ERR_IO;
      goto cleanup;
    }
  }

  /* 4. Open Request */
  if (urlComp.nScheme == INTERNET_SCHEME_HTTPS) {
    dwFlags |= INTERNET_FLAG_SECURE;
    dwFlags |= ctx->security_flags;
  }

  rc = method_to_wide(req->method, &wmethod);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  hRequest = HttpOpenRequestW(hConnect, wmethod, urlComp.lpszUrlPath, NULL,
                              NULL, NULL, dwFlags, 0);
  if (!hRequest) {
    LOG_DEBUG("http_wininet_send: Error HttpOpenRequestW failed");
    rc = C_ABSTRACT_HTTP_ERR_IO;
    goto cleanup;
  }

  if (urlComp.nScheme == INTERNET_SCHEME_HTTPS) {
    if (!ctx->config.verify_peer || ctx->ca_store) {
      DWORD sec_opt = SECURITY_FLAG_IGNORE_UNKNOWN_CA;
      InternetSetOption(hRequest, INTERNET_OPTION_SECURITY_FLAGS, &sec_opt,
                        sizeof(sec_opt));
    }
    if (ctx->client_cert_ctx) {
      if (!InternetSetOption(hRequest, INTERNET_OPTION_CLIENT_CERT_CONTEXT,
                             ctx->client_cert_ctx,
                             (DWORD)sizeof(CAH_CERT_CONTEXT))) {
        rc = C_ABSTRACT_HTTP_ERR_ACCES;
        goto cleanup;
      }
    }
  }

  /* Set cookies from jar before headers */
  if (ctx->cookie_jar && ctx->cookie_jar->count > 0) {
    size_t i;
    for (i = 0; i < ctx->cookie_jar->count; ++i) {
      char cbuf[4096];
      wchar_t wcbuf[4096];
      size_t written = 0;
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
      sprintf_s(cbuf, sizeof(cbuf), "Cookie: %s=%s\r\n",
                ctx->cookie_jar->cookies[i].name,
                ctx->cookie_jar->cookies[i].value);
#else
      c89stringutils_snprintf(cbuf, sizeof(cbuf), "Cookie: %s=%s\r\n",
                              ctx->cookie_jar->cookies[i].name,
                              ctx->cookie_jar->cookies[i].value);
#endif

      rc = ascii_to_wide(cbuf, wcbuf, 4096, &written);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      HttpAddRequestHeadersW(hRequest, wcbuf, (DWORD)-1L, HTTP_ADDREQ_FLAG_ADD);
    }
  }

  /* 5. Headers */
  rc = headers_to_wide_block(&req->headers, &wHeaders);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("http_wininet_send: Error in headers_to_wide_block");
    goto cleanup;
  }
  if (wHeaders) {
    if (!HttpAddRequestHeadersW(hRequest, wHeaders, (DWORD)-1L,
                                HTTP_ADDREQ_FLAG_ADD |
                                    HTTP_ADDREQ_FLAG_REPLACE)) {
      LOG_DEBUG("http_wininet_send: Error HttpAddRequestHeadersW failed");
      rc = C_ABSTRACT_HTTP_ERR_IO;
      goto cleanup;
    }
  }

  /* 6. Send */
  if (req->read_chunk) {
    INTERNET_BUFFERSW ib;
    memset(&ib, 0, sizeof(ib));
    ib.dwStructSize = sizeof(ib);
    ib.dwBufferTotal = (DWORD)req->expected_body_len;

    if (!HttpSendRequestExW(hRequest, &ib, NULL, 0, 0)) {
      LOG_DEBUG("http_wininet_send: Error HttpSendRequestExW failed");
      rc = C_ABSTRACT_HTTP_ERR_IO;
      goto cleanup;
    }

    for (;;) {
      char chunkBuf[8192];
      size_t out_read = 0;
      DWORD dwWritten = 0;
      rc = req->read_chunk(req->read_chunk_user_data, chunkBuf,
                           sizeof(chunkBuf), &out_read);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        LOG_DEBUG("http_wininet_send: Error read_chunk failed with %d",
                  (int)rc);
        goto cleanup;
      }
      if (out_read == 0) {
        break; /* EOF */
      }

      if (!InternetWriteFile(hRequest, chunkBuf, (DWORD)out_read, &dwWritten)) {
        LOG_DEBUG("http_wininet_send: Error InternetWriteFile failed");
        rc = C_ABSTRACT_HTTP_ERR_IO;
        goto cleanup;
      }
    }

    if (!HttpEndRequestW(hRequest, NULL, 0, 0)) {
      LOG_DEBUG("http_wininet_send: Error HttpEndRequestW failed");
      rc = C_ABSTRACT_HTTP_ERR_IO;
      goto cleanup;
    }
  } else {
    if (!HttpSendRequestW(hRequest, NULL, 0, req->body, (DWORD)req->body_len)) {
      LOG_DEBUG("http_wininet_send: Error HttpSendRequestW failed");
      rc = C_ABSTRACT_HTTP_ERR_IO;
      goto cleanup;
    }
  }

  if (urlComp.nScheme == INTERNET_SCHEME_HTTPS &&
      ((ctx->ca_store && ctx->config.verify_peer) ||
       ctx->config.cert_pin_sha256)) {
    rc = wininet_verify_peer_tls(ctx, hRequest);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  /* 7. Query Info (Status Code) */
  if (!HttpQueryInfoW(hRequest, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER,
                      &dwStatusCode, &dwSize, NULL)) {
    LOG_DEBUG("http_wininet_send: Error HttpQueryInfoW (status_code) failed");
    rc = C_ABSTRACT_HTTP_ERR_IO;
    goto cleanup;
  }

  /* Extract Set-Cookie into Jar */
  if (ctx->cookie_jar) {
    DWORD dwIndex = 0;
    DWORD cbCookie = 0;

    HttpQueryInfoW(hRequest, HTTP_QUERY_SET_COOKIE, NULL, &cbCookie, &dwIndex);

    while (GetLastError() == ERROR_INSUFFICIENT_BUFFER) {
      wchar_t *pwszCookie = (wchar_t *)malloc(cbCookie);
      if (!pwszCookie) {
        rc = C_ABSTRACT_HTTP_ERR_NOMEM;
        goto cleanup;
      }
      HttpQueryInfoW(hRequest, HTTP_QUERY_SET_COOKIE, pwszCookie, &cbCookie,
                     &dwIndex);
      {
        char cbuf[4096];
        size_t cwritten = 0;
        rc = wide_to_ascii(pwszCookie, cbuf, sizeof(cbuf), &cwritten);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          free(pwszCookie);
          goto cleanup;
        }
        {
          char *eq = strchr(cbuf, '=');
          if (eq) {
            const char *name = cbuf;
            const char *val = eq + 1;
            char *semi = strchr(val, ';');
            *eq = '\0';
            if (semi) {
              *semi = '\0';
            }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
            if (g_mock_wininet_cookie_set_fail) {
              LOG_DEBUG("http_wininet_send: mock http_cookie_jar_set failure");
            } else
#endif
            {
              rc = http_cookie_jar_set(ctx->cookie_jar, name, val);
              if (rc != C_ABSTRACT_HTTP_SUCCESS) {
                LOG_DEBUG(
                    "http_wininet_send: http_cookie_jar_set failed with %d",
                    (int)rc);
                free(pwszCookie);
                goto cleanup;
              }
            }
          }
        }
      }
      free(pwszCookie);
      cbCookie = 0;
      HttpQueryInfoW(hRequest, HTTP_QUERY_SET_COOKIE, NULL, &cbCookie,
                     &dwIndex);
    }
  }

  /* 8. Read Response Body */
  readChunk = (char *)malloc(4096);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_wininet_read_chunk_alloc_fail) {
    free(readChunk);
    readChunk = NULL;
  }
#endif
  if (!readChunk) {
    LOG_DEBUG("http_wininet_send: Error ENOMEM allocating readChunk");
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  for (;;) {
    if (!InternetReadFile(hRequest, readChunk, 4096, &bytesRead)) {
      LOG_DEBUG("http_wininet_send: Error InternetReadFile failed");
      rc = C_ABSTRACT_HTTP_ERR_IO;
      goto cleanup;
    }
    if (bytesRead == 0) {
      break;
    }

    if (req->on_chunk) {
      rc = req->on_chunk(req->on_chunk_user_data, readChunk, bytesRead);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        LOG_DEBUG("http_wininet_send: Error on_chunk failed %d", (int)rc);
        goto cleanup;
      }
    } else {
      char *new_buf;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
      if (g_mock_wininet_body_realloc_fail > 0 &&
          --g_mock_wininet_body_realloc_fail == 0) {
        new_buf = NULL;
      } else
#endif
      {
        new_buf = (char *)realloc(bodyBuf, bodySize + bytesRead + 1);
      }
      if (!new_buf) {
        LOG_DEBUG("http_wininet_send: Error ENOMEM reallocating body");
        rc = C_ABSTRACT_HTTP_ERR_NOMEM;
        goto cleanup;
      }
      bodyBuf = new_buf;
      memcpy(bodyBuf + bodySize, readChunk, bytesRead);
      bodySize += bytesRead;
      bodyBuf[bodySize] = '\0';
    }
  }

  /* 9. Construct Response */
  *res = (struct HttpResponse *)calloc(1, sizeof(struct HttpResponse));
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_wininet_res_alloc_fail) {
    free(*res);
    *res = NULL;
  }
#endif
  if (!*res) {
    LOG_DEBUG("http_wininet_send: Error ENOMEM allocating new_res");
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_wininet_response_init_fail) {
    free(*res);
    *res = NULL;
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }
#endif
  rc = http_response_init(*res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("http_wininet_send: Error http_response_init failed with %d",
              (int)rc);
    free(*res);
    *res = NULL;
    goto cleanup;
  }
  (*res)->status_code = (int)dwStatusCode;
  (*res)->body = bodyBuf;
  (*res)->body_len = bodySize;
  bodyBuf = NULL;

cleanup: {
  c_abstract_http_error_t saved_rc = rc;

  rc = safe_close_handle(&hRequest);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    if (saved_rc == C_ABSTRACT_HTTP_SUCCESS) {
      saved_rc = rc;
    }
    goto close_wininet_conn;
  }
close_wininet_conn:;
  rc = safe_close_handle(&hConnect);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    if (saved_rc == C_ABSTRACT_HTTP_SUCCESS) {
      saved_rc = rc;
    }
    goto free_wininet_bufs;
  }
free_wininet_bufs:;
  if (saved_rc != C_ABSTRACT_HTTP_SUCCESS) {
    rc = saved_rc;
  }
  free(bodyBuf);
  free(readChunk);
  free(wUrl);
  free(wHost);
  free(wPath);
  free(wHeaders);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("http_wininet_send: Error returning %d", (int)rc);
    return wininet_cleanup_failed_res(res, rc);
  }
}
  LOG_DEBUG("http_wininet_send: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Per-slot state for asynchronous `InternetSetStatusCallbackW` dispatch
 */
struct WinInetAsyncSlot {
  struct HttpTransportContext *ctx; /**< Transport context */
  struct WinInetAsyncSlot *next;  /**< Next active slot in ctx->active_slots */
  struct ModalityEventLoop *loop; /**< Optional event loop to wake */
  const struct HttpRequest *req;  /**< Originating HTTP request */
  struct HttpFuture *future;      /**< Output future */
  HINTERNET hAsyncRoot;           /**< Async WinINet root handle */
  HINTERNET hConnect;             /**< Connection handle */
  HINTERNET hRequest;             /**< Request handle */
  wchar_t *wHeaders;              /**< Wide request headers */
  int is_https;                   /**< Non-zero for HTTPS targets */
  int refcount;                   /**< Reference count guarding free */
  volatile int finished;          /**< Non-zero once settled */
};

/**
 * @brief Unlink @p slot from `slot->ctx->active_slots`.
 * @param slot Slot to unlink.
 * @return C_ABSTRACT_HTTP_SUCCESS, or C_ABSTRACT_HTTP_ERR_INVAL if invalid.
 */
NO_DISCARD static c_abstract_http_error_t
wininet_unlink_slot(struct WinInetAsyncSlot *slot) {
  struct WinInetAsyncSlot **pp;
  if (!slot || !slot->ctx) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  pp = &slot->ctx->active_slots;
  while (*pp) {
    if (*pp == slot) {
      *pp = slot->next;
      slot->next = NULL;
      break;
    }
    pp = &(*pp)->next;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Decrement reference count on @p slot, free when zero, and forward
 * @p status.
 * @param slot Non-NULL async slot.
 * @param status Status enum to return.
 * @return @p status unchanged.
 */
NO_DISCARD static c_abstract_http_error_t
wininet_slot_release_with_rc(struct WinInetAsyncSlot *slot,
                             c_abstract_http_error_t status) {
#if defined(_WIN32) && !defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (InterlockedDecrement((LONG *)&slot->refcount) == 0) {
    free(slot);
  }
#else
  slot->refcount--;
  if (slot->refcount <= 0) {
    free(slot);
  }
#endif
  return status;
}

/**
 * @brief Finalize and release an async WinINet slot with a terminal status.
 * @param slot Active async slot (released).
 * @param res Completed response or NULL on error.
 * @param status Terminal error code.
 * @return Terminal status or wakeup error.
 */
NO_DISCARD static c_abstract_http_error_t
wininet_async_settle_and_free(struct WinInetAsyncSlot *slot,
                              struct HttpResponse *res,
                              c_abstract_http_error_t status) {
  c_abstract_http_error_t urc = wininet_unlink_slot(slot);
  if (urc != C_ABSTRACT_HTTP_SUCCESS) {
    return urc;
  }
  if (slot->hAsyncRoot) {
    InternetSetStatusCallbackW(slot->hAsyncRoot, NULL);
  }
  if (slot->hRequest) {
    InternetCloseHandle(slot->hRequest);
    slot->hRequest = NULL;
  }
  if (slot->hConnect) {
    InternetCloseHandle(slot->hConnect);
    slot->hConnect = NULL;
  }
  if (slot->hAsyncRoot) {
    InternetCloseHandle(slot->hAsyncRoot);
    slot->hAsyncRoot = NULL;
  }
  free(slot->wHeaders);
  slot->wHeaders = NULL;

  slot->future->response = res;
  slot->future->error_code = status;
  slot->future->is_ready = 1;
  if (slot->loop) {
    c_abstract_http_error_t wrc = http_loop_wakeup(slot->loop);
    if (wrc != C_ABSTRACT_HTTP_SUCCESS) {
      return wininet_slot_release_with_rc(slot, wrc);
    }
  }
  return wininet_slot_release_with_rc(slot, status);
}

/**
 * @brief Read completed response from `slot->hRequest`, populate future, and
 * wake loop.
 * @param slot Active async slot (freed before returning).
 * @param send_err Terminal send error if request failed before reading.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD static c_abstract_http_error_t
wininet_async_finish_slot(struct WinInetAsyncSlot *slot,
                          c_abstract_http_error_t send_err) {
  struct HttpResponse *res = NULL;
  char *body = NULL;
  size_t body_len = 0;
  DWORD status_code = 0;
  DWORD sz = sizeof(status_code);
  c_abstract_http_error_t final_rc = send_err;

  if (!slot || slot->finished) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  slot->finished = 1;

  if (final_rc == C_ABSTRACT_HTTP_SUCCESS && slot->is_https &&
      ((slot->ctx->ca_store && slot->ctx->config.verify_peer) ||
       slot->ctx->config.cert_pin_sha256)) {
    c_abstract_http_error_t vrc =
        wininet_verify_peer_tls(slot->ctx, slot->hRequest);
    if (vrc != C_ABSTRACT_HTTP_SUCCESS) {
      return wininet_async_settle_and_free(slot, NULL, vrc);
    }
  }

  if (final_rc == C_ABSTRACT_HTTP_SUCCESS) {
    if (!HttpQueryInfoW(slot->hRequest,
                        HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER,
                        &status_code, &sz, NULL)) {
      final_rc = C_ABSTRACT_HTTP_ERR_IO;
    } else {
      char chunk[4096];
      for (;;) {
        DWORD nread = 0;
        if (!InternetReadFile(slot->hRequest, chunk, sizeof(chunk), &nread)) {
          final_rc = C_ABSTRACT_HTTP_ERR_IO;
          break;
        }
        if (nread == 0) {
          break;
        }
        if (slot->req->on_chunk) {
          c_abstract_http_error_t crc =
              slot->req->on_chunk(slot->req->on_chunk_user_data, chunk, nread);
          if (crc != C_ABSTRACT_HTTP_SUCCESS) {
            free(body);
            return wininet_async_settle_and_free(slot, NULL, crc);
          }
        } else {
          char *nb = (char *)realloc(body, body_len + (size_t)nread + 1);
          if (!nb) {
            final_rc = C_ABSTRACT_HTTP_ERR_NOMEM;
            break;
          }
          body = nb;
          memcpy(body + body_len, chunk, nread);
          body_len += (size_t)nread;
          body[body_len] = '\0';
        }
      }
    }
  }

  if (final_rc == C_ABSTRACT_HTTP_SUCCESS) {
    res = (struct HttpResponse *)calloc(1, sizeof(*res));
    if (!res) {
      final_rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    } else {
      c_abstract_http_error_t irc = http_response_init(res);
      if (irc != C_ABSTRACT_HTTP_SUCCESS) {
        free(res);
        free(body);
        return wininet_async_settle_and_free(slot, NULL, irc);
      }
      res->status_code = (int)status_code;
      res->body = body;
      res->body_len = body_len;
      body = NULL;
    }
  }

  free(body);
  return wininet_async_settle_and_free(slot, res, final_rc);
}

NO_DISCARD static c_abstract_http_error_t
wininet_abort_active_slots(struct HttpTransportContext *ctx,
                           c_abstract_http_error_t abort_err) {
  c_abstract_http_error_t first_err = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t arc = C_ABSTRACT_HTTP_SUCCESS;
  while (ctx->active_slots) {
    struct WinInetAsyncSlot *s = ctx->active_slots;
    arc = wininet_async_finish_slot(s, abort_err);
    if (arc != C_ABSTRACT_HTTP_SUCCESS && arc != abort_err) {
      if (first_err == C_ABSTRACT_HTTP_SUCCESS) {
        first_err = arc;
      }
      goto next_wininet_abort;
    }
  next_wininet_abort:;
    arc = C_ABSTRACT_HTTP_SUCCESS;
  }
  return (first_err != C_ABSTRACT_HTTP_SUCCESS) ? first_err : arc;
}

/**
 * @brief Dispatch an enum-returning WinINet helper inside a void Win32
 * callback.
 * @param expr Expression returning `c_abstract_http_error_t`.
 */
#define WININET_VOID_CB_DISPATCH(expr)                                         \
  do {                                                                         \
    c_abstract_http_error_t _cb_rc = (expr);                                   \
    if (_cb_rc != C_ABSTRACT_HTTP_SUCCESS) {                                   \
      LOG_DEBUG("wininet_status_callback: error %d", (int)_cb_rc);             \
    }                                                                          \
  } while (0)

/**
 * @brief `INTERNET_STATUS_CALLBACK` handling
 * `INTERNET_STATUS_REQUEST_COMPLETE`.
 * @param hInternet Handle generating notification.
 * @param dwContext Pointer to `struct WinInetAsyncSlot`.
 * @param dwInternetStatus WinINet status event.
 * @param lpvStatusInformation Pointer to `INTERNET_ASYNC_RESULT`.
 * @param dwStatusInformationLength Byte length of @p lpvStatusInformation.
 */
#if defined(_WIN32)
static void CALLBACK wininet_status_callback(HINTERNET hInternet,
#else
static void wininet_status_callback(HINTERNET hInternet,
#endif
                                             DWORD_PTR dwContext,
                                             DWORD dwInternetStatus,
                                             LPVOID lpvStatusInformation,
                                             DWORD dwStatusInformationLength) {
  struct WinInetAsyncSlot *slot = (struct WinInetAsyncSlot *)dwContext;
  (void)hInternet;
  (void)dwStatusInformationLength;
  if (!slot || slot->finished) {
    return;
  }
  if (dwInternetStatus == INTERNET_STATUS_REQUEST_COMPLETE) {
    INTERNET_ASYNC_RESULT *ar = (INTERNET_ASYNC_RESULT *)lpvStatusInformation;
    if (!ar || ar->dwResult == 0) {
      WININET_VOID_CB_DISPATCH(
          wininet_async_finish_slot(slot, C_ABSTRACT_HTTP_ERR_IO));
    } else {
      WININET_VOID_CB_DISPATCH(
          wininet_async_finish_slot(slot, C_ABSTRACT_HTTP_SUCCESS));
    }
  }
}

/**
 * @brief Submit one asynchronous WinINet request via
 * `InternetSetStatusCallbackW`.
 * @param ctx Transport context.
 * @param loop Optional `ModalityEventLoop` to wake on completion.
 * @param req HTTP request to dispatch.
 * @param future Output future.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD static c_abstract_http_error_t wininet_submit_async_slot(
    struct HttpTransportContext *ctx, struct ModalityEventLoop *loop,
    const struct HttpRequest *req, struct HttpFuture *future) {
  struct WinInetAsyncSlot *slot = NULL;
  URL_COMPONENTSW urlComp;
  wchar_t *wUrl = NULL;
  wchar_t *wHost = NULL;
  wchar_t *wPath = NULL;
  const wchar_t *wmethod = NULL;
  DWORD dwFlags =
      INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | ctx->security_flags;
  size_t wLen = 0;
  size_t cap = 0;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  if (!req || !req->url) {
    rc = C_ABSTRACT_HTTP_ERR_INVAL;
    goto cleanup;
  }

  slot = (struct WinInetAsyncSlot *)calloc(1, sizeof(*slot));
  if (!slot) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }
  slot->ctx = ctx;
  slot->loop = loop;
  slot->req = req;
  slot->future = future;
  slot->refcount = 1;

  slot->hAsyncRoot =
      InternetOpenW(L"c_abstract_http/WinInet", INTERNET_OPEN_TYPE_PRECONFIG,
                    NULL, NULL, INTERNET_FLAG_ASYNC);
  if (!slot->hAsyncRoot) {
    rc = C_ABSTRACT_HTTP_ERR_IO;
    goto cleanup;
  }
  if (InternetSetStatusCallbackW(slot->hAsyncRoot, wininet_status_callback) ==
      INTERNET_INVALID_STATUS_CALLBACK) {
    rc = C_ABSTRACT_HTTP_ERR_IO;
    goto cleanup;
  }

  cap = strlen(req->url) + 1;
  wUrl = (wchar_t *)malloc(cap * sizeof(wchar_t));
  if (!wUrl) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }
  rc = ascii_to_wide(req->url, wUrl, cap, &wLen);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  memset(&urlComp, 0, sizeof(urlComp));
  urlComp.dwStructSize = sizeof(urlComp);
  wHost = (wchar_t *)calloc(wLen + 1, sizeof(wchar_t));
  wPath = (wchar_t *)calloc(wLen + 1, sizeof(wchar_t));
  if (!wHost || !wPath) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }
  urlComp.lpszHostName = wHost;
  urlComp.dwHostNameLength = (DWORD)wLen + 1;
  urlComp.lpszUrlPath = wPath;
  urlComp.dwUrlPathLength = (DWORD)wLen + 1;

  if (!InternetCrackUrlW(wUrl, (DWORD)wcslen(wUrl), 0, &urlComp)) {
    rc = C_ABSTRACT_HTTP_ERR_INVAL;
    goto cleanup;
  }

  if (urlComp.nScheme == INTERNET_SCHEME_HTTPS) {
    slot->is_https = 1;
    dwFlags |= INTERNET_FLAG_SECURE;
  }
  dwFlags |= ctx->security_flags;

  {
    DWORD tc = ctx->config.connect_timeout_ms > 0
                   ? (DWORD)ctx->config.connect_timeout_ms
                   : (DWORD)ctx->config.timeout_ms;
    DWORD ts = ctx->config.write_timeout_ms > 0
                   ? (DWORD)ctx->config.write_timeout_ms
                   : (DWORD)ctx->config.timeout_ms;
    DWORD tr = ctx->config.read_timeout_ms > 0
                   ? (DWORD)ctx->config.read_timeout_ms
                   : (DWORD)ctx->config.timeout_ms;
    if (tc > 0) {
      InternetSetOption(slot->hAsyncRoot, INTERNET_OPTION_CONNECT_TIMEOUT, &tc,
                        sizeof(tc));
    }
    if (ts > 0) {
      InternetSetOption(slot->hAsyncRoot, INTERNET_OPTION_SEND_TIMEOUT, &ts,
                        sizeof(ts));
    }
    if (tr > 0) {
      InternetSetOption(slot->hAsyncRoot, INTERNET_OPTION_RECEIVE_TIMEOUT, &tr,
                        sizeof(tr));
    }
  }

  slot->hConnect = InternetConnectW(slot->hAsyncRoot, urlComp.lpszHostName,
                                    (INTERNET_PORT)urlComp.nPort, NULL, NULL,
                                    INTERNET_SERVICE_HTTP, 0, (DWORD_PTR)slot);
  rc = method_to_wide(req->method, &wmethod);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (!slot->hConnect) {
    rc = C_ABSTRACT_HTTP_ERR_IO;
    goto cleanup;
  }

  slot->hRequest =
      HttpOpenRequestW(slot->hConnect, wmethod, urlComp.lpszUrlPath, NULL, NULL,
                       NULL, dwFlags, (DWORD_PTR)slot);
  free(wUrl);
  wUrl = NULL;
  free(wHost);
  wHost = NULL;
  free(wPath);
  wPath = NULL;
  if (!slot->hRequest) {
    rc = C_ABSTRACT_HTTP_ERR_IO;
    goto cleanup;
  }
  if (ctx->config.version_mask & HTTP_VERSION_2) {
    DWORD h2 = HTTP_PROTOCOL_FLAG_HTTP2;
    InternetSetOption(slot->hRequest, INTERNET_OPTION_ENABLE_HTTP_PROTOCOL, &h2,
                      sizeof(h2));
  }
  if (slot->is_https) {
    if (!ctx->config.verify_peer || ctx->ca_store) {
      DWORD sec_opt = SECURITY_FLAG_IGNORE_UNKNOWN_CA;
      InternetSetOption(slot->hRequest, INTERNET_OPTION_SECURITY_FLAGS,
                        &sec_opt, sizeof(sec_opt));
    }
    if (ctx->client_cert_ctx) {
      if (!InternetSetOption(
              slot->hRequest, INTERNET_OPTION_CLIENT_CERT_CONTEXT,
              ctx->client_cert_ctx, (DWORD)sizeof(CAH_CERT_CONTEXT))) {
        rc = C_ABSTRACT_HTTP_ERR_ACCES;
        goto cleanup;
      }
    }
  }

  rc = headers_to_wide_block(&req->headers, &slot->wHeaders);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (slot->wHeaders) {
    HttpAddRequestHeadersW(slot->hRequest, slot->wHeaders, (DWORD)-1L,
                           HTTP_ADDREQ_FLAG_ADD | HTTP_ADDREQ_FLAG_REPLACE);
  }

  slot->next = ctx->active_slots;
  ctx->active_slots = slot;
  slot->refcount = 2;
  if (HttpSendRequestW(slot->hRequest, NULL, 0,
                       req->body ? (LPVOID)req->body : NULL,
                       (DWORD)req->body_len)) {
    return wininet_slot_release_with_rc(
        slot, wininet_async_finish_slot(slot, C_ABSTRACT_HTTP_SUCCESS));
  }
  if (!slot->finished && GetLastError() != ERROR_IO_PENDING) {
    return wininet_slot_release_with_rc(
        slot, wininet_async_finish_slot(slot, C_ABSTRACT_HTTP_ERR_IO));
  }
  return wininet_slot_release_with_rc(slot, C_ABSTRACT_HTTP_SUCCESS);

cleanup:
  free(wUrl);
  free(wHost);
  free(wPath);
  if (slot) {
    free(slot->wHeaders);
    if (slot->hAsyncRoot) {
      InternetSetStatusCallbackW(slot->hAsyncRoot, NULL);
    }
    if (slot->hRequest) {
      InternetCloseHandle(slot->hRequest);
    }
    if (slot->hConnect) {
      InternetCloseHandle(slot->hConnect);
    }
    if (slot->hAsyncRoot) {
      InternetCloseHandle(slot->hAsyncRoot);
    }
    free(slot);
  }
  future->response = NULL;
  future->error_code = (int)rc;
  future->is_ready = 1;
  return rc;
}

/* Asynchronous multi-request dispatcher via InternetSetStatusCallbackW +
 * ModalityEventLoop. */
NO_DISCARD c_abstract_http_error_t http_wininet_send_multi(
    struct HttpTransportContext *ctx, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *multi, struct HttpFuture **futures) {
  size_t i;
  size_t j;
  if (!ctx || !multi || !futures || (multi->count > 0 && !multi->requests)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  for (i = 0; i < multi->count; ++i) {
    if (!futures[i]) {
      return C_ABSTRACT_HTTP_ERR_INVAL;
    }
  }
  if (multi->count == 0) {
    if (loop) {
      return http_loop_wakeup(loop);
    }
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  for (i = 0; i < multi->count; ++i) {
    c_abstract_http_error_t rc =
        wininet_submit_async_slot(ctx, loop, multi->requests[i], futures[i]);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      c_abstract_http_error_t arc;
      for (j = i + 1; j < multi->count; ++j) {
        futures[j]->response = NULL;
        futures[j]->error_code = (int)rc;
        futures[j]->is_ready = 1;
      }
      arc = wininet_abort_active_slots(ctx, rc);
      if (arc != C_ABSTRACT_HTTP_SUCCESS) {
        return arc;
      }
      return rc;
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/**
 * @brief Exercise `wininet_async_finish_slot` and wide-conversion guards for
 * tests.
 * @param mode 0=NULL slot, 1=finished slot, 2=conversion NULL guards,
 * <0=arm `g_mock_wininet_conv_fail = -mode` (`-999` resets to 0).
 * @return C_ABSTRACT_HTTP_SUCCESS or expected error code.
 */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_wininet_slot_guard(int mode);

NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_wininet_slot_guard(int mode) {
  struct WinInetAsyncSlot dummy;
  if (mode < 0) {
    g_mock_wininet_conv_fail = (mode == -999) ? 0 : -mode;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (mode == 0) {
    return wininet_async_finish_slot(NULL, C_ABSTRACT_HTTP_SUCCESS);
  }
  if (mode == 12) {
    memset(&dummy, 0, sizeof(dummy));
    return wininet_async_settle_and_free(&dummy, NULL, C_ABSTRACT_HTTP_SUCCESS);
  }
  if (mode >= 2 && mode <= 10) {
    wchar_t wbuf[8];
    char cbuf[8];
    size_t len = 0;
    if (mode == 2) {
      return ascii_to_wide(NULL, wbuf, 8, &len);
    }
    if (mode == 3) {
      return ascii_to_wide("a", NULL, 8, &len);
    }
    if (mode == 4) {
      return ascii_to_wide("a", wbuf, 0, &len);
    }
    if (mode == 5) {
      return ascii_to_wide("a", wbuf, 8, NULL);
    }
    if (mode == 6) {
      return wide_to_ascii(NULL, cbuf, 8, &len);
    }
    if (mode == 7) {
      return wide_to_ascii(L"a", NULL, 8, &len);
    }
    if (mode == 8) {
      return wide_to_ascii(L"a", cbuf, 0, &len);
    }
    if (mode == 9) {
      return wide_to_ascii(L"a", cbuf, 8, NULL);
    }
    return method_to_wide(HTTP_GET, NULL);
  }
  {
    struct HttpTransportContext dctx;
    struct WinInetAsyncSlot s1;
    c_abstract_http_error_t grc;
    memset(&dctx, 0, sizeof(dctx));
    memset(&s1, 0, sizeof(s1));
    memset(&dummy, 0, sizeof(dummy));
    dctx.active_slots = &s1;
    s1.ctx = &dctx;
    s1.next = &dummy;
    if (mode != 11) {
      dummy.ctx = &dctx;
    }
    grc = wininet_unlink_slot(mode == 13 ? NULL : &dummy);
    if (grc != C_ABSTRACT_HTTP_SUCCESS) {
      return grc;
    }
  }
  memset(&dummy, 0, sizeof(dummy));
  dummy.finished = 1;
  return wininet_async_finish_slot(&dummy, C_ABSTRACT_HTTP_SUCCESS);
}

/**
 * @brief Configure CryptoAPI mock fault-injection flags for WinINet unit tests.
 * @param kind Fault selector (`1`=open_store, `2`=add_cert, `3`=create_cert,
 * `4`=chain_mode, `5`=query_cert_mode, `6`=release_tls_fail).
 * @param val Value to assign.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_wininet_wincrypt_fault(int kind, int val);

NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_wininet_wincrypt_fault(int kind, int val) {
  if (kind == 6) {
    s_mock_wininet_release_tls_fail = val;
  }
#if !defined(_WIN32)
  else if (kind == 1) {
    s_mock_wincrypt_open_store_fail = val;
  } else if (kind == 2) {
    s_mock_wincrypt_add_cert_fail = val;
  } else if (kind == 3) {
    s_mock_wincrypt_create_cert_fail = val;
  } else if (kind == 4) {
    s_mock_wincrypt_chain_mode = val;
  } else if (kind == 5) {
    s_mock_wincrypt_query_cert_mode = val;
  }
#else
  else if (val) {
  }
#endif
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif
