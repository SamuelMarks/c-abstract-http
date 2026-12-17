/**
 * @file win_http_common.c
 * @brief Shared UTF-8/UTF-16 wide-character marshaling, CRLF header-block
 * builder, and CryptoAPI (`wincrypt`) CA/mTLS/SPKI verification helpers for
 * WinHTTP and WinINet transports.
 */

/* clang-format off */
#include <stdlib.h>
#include <string.h>

#include "crypto_utils.h"
#include "win_http_common.h"

#if !defined(_WIN32) && defined(C_ABSTRACT_HTTP_TEST_OOM)
#include "mock_stubs/mock_wincrypt.h"
#endif
/* clang-format on */

NO_DISCARD c_abstract_http_error_t
cah_win_ascii_to_wide(const char *s, wchar_t *ws, size_t buf_cap,
                      size_t *out_len, int *io_fail_countdown) {
  size_t si = 0;
  size_t wi = 0;
  if (!s || !ws || buf_cap == 0 || !out_len) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (io_fail_countdown && *io_fail_countdown > 0 &&
      --(*io_fail_countdown) == 0) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#else
  (void)io_fail_countdown;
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

NO_DISCARD c_abstract_http_error_t
cah_win_wide_to_ascii(const wchar_t *ws, char *s, size_t buf_cap,
                      size_t *out_len, int *io_fail_countdown) {
  size_t wi = 0;
  size_t si = 0;
  if (!ws || !s || buf_cap == 0 || !out_len) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (io_fail_countdown && *io_fail_countdown > 0 &&
      --(*io_fail_countdown) == 0) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#else
  (void)io_fail_countdown;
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

NO_DISCARD c_abstract_http_error_t cah_win_method_to_wide(
    enum HttpMethod method, const wchar_t **out, int *io_fail_countdown) {
  if (!out) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (io_fail_countdown && *io_fail_countdown > 0 &&
      --(*io_fail_countdown) == 0) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#else
  (void)io_fail_countdown;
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

NO_DISCARD c_abstract_http_error_t cah_win_headers_to_wide_block(
    const struct HttpHeaders *headers, wchar_t **out, int *io_fail_countdown) {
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
    c_abstract_http_error_t rc = cah_win_ascii_to_wide(
        headers->headers[i].key, p, total_wchars - (size_t)(p - buf), &written,
        io_fail_countdown);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(buf);
      return rc;
    }
    p += written;
    p[0] = L':';
    p[1] = L' ';
    p += 2;
    rc = cah_win_ascii_to_wide(headers->headers[i].value, p,
                               total_wchars - (size_t)(p - buf), &written,
                               io_fail_countdown);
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

NO_DISCARD c_abstract_http_error_t cah_win_release_tls_handles(
    void **io_ca_store, void **io_client_store,
    CAH_CERT_CONTEXT **io_client_cert, int *io_release_fail) {
  if (*io_client_cert) {
    CertFreeCertificateContext(*io_client_cert);
    *io_client_cert = NULL;
  }
  if (*io_client_store) {
    CertCloseStore(*io_client_store, 0);
    *io_client_store = NULL;
  }
  if (*io_ca_store) {
    CertCloseStore(*io_ca_store, 0);
    *io_ca_store = NULL;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (io_release_fail &&
      (*io_release_fail > 0 ||
       (*io_release_fail < 0 && ++(*io_release_fail) == 0))) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#else
  (void)io_release_fail;
#endif
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Replace an optional heap string pointer on `HttpConfig`.
 * @param dst Target string pointer slot.
 * @param src Optional source string (may be NULL).
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t cah_win_opt_strdup(char **dst,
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
cah_win_add_ca_blob(void *store, const unsigned char *raw, size_t raw_len) {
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

NO_DISCARD c_abstract_http_error_t cah_win_apply_tls_materials(
    struct HttpConfig *dst_cfg, const struct HttpConfig *src_cfg,
    void **io_ca_store, void **io_client_store,
    CAH_CERT_CONTEXT **io_client_cert, int *io_release_fail) {
  c_abstract_http_error_t rc;

  if ((src_cfg->client_cert_path && !src_cfg->client_key_path) ||
      (!src_cfg->client_cert_path && src_cfg->client_key_path) ||
      (src_cfg->ca_buffer_len > 0U && !src_cfg->ca_buffer)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  rc = cah_win_release_tls_handles(io_ca_store, io_client_store, io_client_cert,
                                   io_release_fail);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  dst_cfg->verify_peer = src_cfg->verify_peer;
  dst_cfg->verify_host = src_cfg->verify_host;
  rc = cah_win_opt_strdup(&dst_cfg->ca_path, src_cfg->ca_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  free(dst_cfg->ca_buffer);
  dst_cfg->ca_buffer = NULL;
  dst_cfg->ca_buffer_len = 0;
  if (src_cfg->ca_buffer && src_cfg->ca_buffer_len > 0U) {
    dst_cfg->ca_buffer = (unsigned char *)malloc(src_cfg->ca_buffer_len);
    if (!dst_cfg->ca_buffer) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
      goto cleanup;
    }
    memcpy(dst_cfg->ca_buffer, src_cfg->ca_buffer, src_cfg->ca_buffer_len);
    dst_cfg->ca_buffer_len = src_cfg->ca_buffer_len;
  }
  rc =
      cah_win_opt_strdup(&dst_cfg->client_cert_path, src_cfg->client_cert_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_win_opt_strdup(&dst_cfg->client_key_path, src_cfg->client_key_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_win_opt_strdup(&dst_cfg->cert_pin_sha256, src_cfg->cert_pin_sha256);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (src_cfg->ca_path || (src_cfg->ca_buffer && src_cfg->ca_buffer_len > 0U)) {
    *io_ca_store = CertOpenStore(CAH_CERT_STORE_PROV_MEMORY, 0, 0, 0, NULL);
    if (!*io_ca_store) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
      goto cleanup;
    }
    if (src_cfg->ca_path) {
      unsigned char *fbuf = NULL;
      size_t flen = 0;
      rc = c_abstract_http_read_file_bytes(src_cfg->ca_path, &fbuf, &flen);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      rc = cah_win_add_ca_blob(*io_ca_store, fbuf, flen);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        free(fbuf);
        goto cleanup;
      }
      free(fbuf);
    }
    if (src_cfg->ca_buffer && src_cfg->ca_buffer_len > 0U) {
      rc = cah_win_add_ca_blob(*io_ca_store, src_cfg->ca_buffer,
                               src_cfg->ca_buffer_len);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
    }
  }

  if (src_cfg->client_cert_path && src_cfg->client_key_path) {
    unsigned char *cbuf = NULL;
    size_t clen = 0;
    unsigned char *kbuf = NULL;
    size_t klen = 0;
    CAH_CRYPTOAPI_BLOB pfx_blob;

    rc = c_abstract_http_read_file_bytes(src_cfg->client_cert_path, &cbuf,
                                         &clen);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    rc =
        c_abstract_http_read_file_bytes(src_cfg->client_key_path, &kbuf, &klen);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(cbuf);
      goto cleanup;
    }

    pfx_blob.cbData = (DWORD)clen;
    pfx_blob.pbData = cbuf;
    *io_client_store = PFXImportCertStore(&pfx_blob, L"", 0);
    if (*io_client_store) {
      *io_client_cert = CertEnumCertificatesInStore(*io_client_store, 0);
      free(cbuf);
      free(kbuf);
      if (!*io_client_cert) {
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
      *io_client_cert = CertCreateCertificateContext(CAH_X509_PKCS7_ENCODING,
                                                     cder, (DWORD)cder_len);
      free(cder);
      if (!*io_client_cert) {
        rc = C_ABSTRACT_HTTP_ERR_ACCES;
        goto cleanup;
      }
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;

cleanup: {
  c_abstract_http_error_t rel_rc = cah_win_release_tls_handles(
      io_ca_store, io_client_store, io_client_cert, io_release_fail);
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
cah_win_require_cert_in_store(void *store, const CAH_CERT_CONTEXT *target) {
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

NO_DISCARD c_abstract_http_error_t cah_win_verify_peer_leaf_cert(
    void *ca_store, int verify_peer, const char *cert_pin_sha256,
    CAH_CERT_CONTEXT *leaf_cert) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  if (ca_store && verify_peer) {
    CAH_CERT_CHAIN_PARA chain_para;
    CAH_CERT_CHAIN_CONTEXT *chain_ctx = NULL;
    const CAH_CERT_SIMPLE_CHAIN *sc;
    const CAH_CERT_CONTEXT *root_cert;
    DWORD err_mask;

    memset(&chain_para, 0, sizeof(chain_para));
    chain_para.cbSize = (DWORD)sizeof(chain_para);
    if (!CertGetCertificateChain(NULL, leaf_cert, NULL, ca_store, &chain_para,
                                 CAH_CERT_CHAIN_CACHE_ONLY_URL_RETRIEVAL, NULL,
                                 &chain_ctx) ||
        !chain_ctx) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    if (chain_ctx->cChain == 0U || !chain_ctx->rgpChain[0] ||
        chain_ctx->rgpChain[0]->cElement == 0U) {
      CertFreeCertificateChain(chain_ctx);
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    sc = chain_ctx->rgpChain[0];
    root_cert = sc->rgpElement[sc->cElement - 1U]->pCertContext;
    err_mask = chain_ctx->TrustStatus.dwErrorStatus &
               ~CAH_CERT_TRUST_IS_UNTRUSTED_ROOT;
    if (err_mask != 0UL) {
      CertFreeCertificateChain(chain_ctx);
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    rc = cah_win_require_cert_in_store(ca_store, root_cert);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      CertFreeCertificateChain(chain_ctx);
      return rc;
    }
    CertFreeCertificateChain(chain_ctx);
  }

  if (cert_pin_sha256) {
    const unsigned char *spki_der = NULL;
    size_t spki_len = 0;
    rc = c_abstract_http_x509_extract_spki_der(leaf_cert->pbCertEncoded,
                                               (size_t)leaf_cert->cbCertEncoded,
                                               &spki_der, &spki_len);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    rc = c_abstract_http_verify_spki_pin_sha256(spki_der, spki_len,
                                                cert_pin_sha256);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD c_abstract_http_error_t cah_win_test_conv_null_guards(int mode) {
  wchar_t wbuf[8];
  char cbuf[8];
  size_t len = 0;
  if (mode == 2) {
    return cah_win_ascii_to_wide(NULL, wbuf, 8, &len, NULL);
  }
  if (mode == 3) {
    return cah_win_ascii_to_wide("a", NULL, 8, &len, NULL);
  }
  if (mode == 4) {
    return cah_win_ascii_to_wide("a", wbuf, 0, &len, NULL);
  }
  if (mode == 5) {
    return cah_win_ascii_to_wide("a", wbuf, 8, NULL, NULL);
  }
  if (mode == 6) {
    return cah_win_wide_to_ascii(NULL, cbuf, 8, &len, NULL);
  }
  if (mode == 7) {
    return cah_win_wide_to_ascii(L"a", NULL, 8, &len, NULL);
  }
  if (mode == 8) {
    return cah_win_wide_to_ascii(L"a", cbuf, 0, &len, NULL);
  }
  if (mode == 9) {
    return cah_win_wide_to_ascii(L"a", cbuf, 8, NULL, NULL);
  }
  return cah_win_method_to_wide(HTTP_GET, NULL, NULL);
}

NO_DISCARD c_abstract_http_error_t
cah_win_set_wincrypt_fault(int kind, int val, int *out_release_fail) {
  if (kind == 6) {
    *out_release_fail = val;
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
