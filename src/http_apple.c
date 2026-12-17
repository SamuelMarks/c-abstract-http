/*
 * @file http_apple.c
 * @brief Apple transport context lifecycle, Security.framework Keychain/PKCS#12
 * mTLS & CA materials, public `http_apple_*` dispatch, and challenge test
 * hooks.
 * @author Samuel Marks
 */

/* clang-format off */
#if defined(__APPLE__)
#ifndef OBJC_OLD_DISPATCH_PROTOTYPES
/** @brief Enforce non-variadic objc_msgSend declaration */
#define OBJC_OLD_DISPATCH_PROTOTYPES 0
#endif
#include <objc/message.h>
/** @brief Generic function pointer to `objc_msgSend` for ISO C89 typed dispatch */
void (*const cah_objc_msg_send)(void) = &objc_msgSend;
#endif
#include "http_apple_cfstream.h"
#include "http_apple_internal.h"
#include "http_apple_urlsession.h"
/* clang-format on */

/** @brief Non-empty translation unit anchor typedef */
typedef int cah_http_apple_tu_guard_t;

#if defined(__APPLE__)
/**
 * @brief Map an HttpMethod enum to a CoreFoundation HTTP method string.
 * @param method Input HTTP method enumerator.
 * @param out Output CFStringRef constant.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD c_abstract_http_error_t
cah_apple_method_cfstr(enum HttpMethod method, CFStringRef *out) {
  switch ((int)method) {
  case HTTP_GET:
    *out = CFSTR("GET");
    break;
  case HTTP_POST:
    *out = CFSTR("POST");
    break;
  case HTTP_PUT:
    *out = CFSTR("PUT");
    break;
  case HTTP_DELETE:
    *out = CFSTR("DELETE");
    break;
  case HTTP_PATCH:
    *out = CFSTR("PATCH");
    break;
  case HTTP_HEAD:
    *out = CFSTR("HEAD");
    break;
  case HTTP_OPTIONS:
    *out = CFSTR("OPTIONS");
    break;
  case HTTP_TRACE:
    *out = CFSTR("TRACE");
    break;
  case HTTP_CONNECT:
    *out = CFSTR("CONNECT");
    break;
  default:
    *out = CFSTR("GET");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Release a partially initialized response object and return error code.
 * @param res In/out response pointer.
 * @param orig_rc Primary error code to return if cleanup succeeds.
 * @return Cleanup error if cleanup failed, otherwise @p orig_rc.
 */
NO_DISCARD c_abstract_http_error_t cah_apple_cleanup_failed_res(
    struct HttpResponse **res, c_abstract_http_error_t orig_rc) {
  struct HttpResponse *tmp;
  c_abstract_http_error_t free_rc;
  if (!*res) {
    return orig_rc;
  }
  tmp = *res;
  *res = NULL;
  free_rc = http_response_free(tmp);
  if (free_rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(tmp);
    return free_rc;
  }
  free(tmp);
  return orig_rc;
}

/* ========================================================================== */
/* Public Apple Transport Interface                                           */
/* ========================================================================== */

NO_DISCARD c_abstract_http_error_t http_apple_global_init(void) {
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t http_apple_global_cleanup(void) {
  return C_ABSTRACT_HTTP_SUCCESS;
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Fault-injection flag for `apple_release_tls_handles` */
static int s_mock_apple_release_tls_fail = 0;
#endif

/**
 * @brief Release CoreFoundation / Security TLS handles stored on @p ctx.
 * @param ctx Apple transport context.
 * @return C_ABSTRACT_HTTP_SUCCESS or fault-injected error enum.
 */
NO_DISCARD static c_abstract_http_error_t
apple_release_tls_handles(struct HttpTransportContext *ctx) {
  if (ctx->client_identity) {
    CFRelease(ctx->client_identity);
    ctx->client_identity = NULL;
  }
  if (ctx->ca_anchors) {
    CFRelease(ctx->ca_anchors);
    ctx->ca_anchors = NULL;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (s_mock_apple_release_tls_fail) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
http_apple_context_init(struct HttpTransportContext **ctx) {
  LOG_DEBUG("http_apple_context_init: Entering");
  if (!ctx) {
    LOG_DEBUG("http_apple_context_init: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  *ctx = (struct HttpTransportContext *)malloc(
      sizeof(struct HttpTransportContext));
  if (!*ctx) {
    LOG_DEBUG("http_apple_context_init: Error ENOMEM");
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  {
    c_abstract_http_error_t rc = http_config_init(&(*ctx)->config);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(*ctx);
      *ctx = NULL;
      return rc;
    }
  }
  (*ctx)->use_nsurlsession = C_ABSTRACT_HTTP_APPLE_DEFAULT_NSURLSESSION;
  (*ctx)->ca_anchors = NULL;
  (*ctx)->client_identity = NULL;
  (*ctx)->tls_challenge_failed = 0;
#if C_ABSTRACT_HTTP_APPLE_HAVE_CFSTREAM
  pthread_mutex_init(&(*ctx)->cf_worker_lock, NULL);
  pthread_cond_init(&(*ctx)->cf_worker_cond, NULL);
  (*ctx)->active_cf_workers = 0;
#endif

  LOG_DEBUG("http_apple_context_init: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
http_apple_context_free(struct HttpTransportContext *ctx) {
  if (ctx) {
    c_abstract_http_error_t rch;
    c_abstract_http_error_t trc = C_ABSTRACT_HTTP_SUCCESS;
#if C_ABSTRACT_HTTP_APPLE_HAVE_CFSTREAM
    pthread_mutex_lock(&ctx->cf_worker_lock);
    while (ctx->active_cf_workers > 0) {
      pthread_cond_wait(&ctx->cf_worker_cond, &ctx->cf_worker_lock);
    }
    pthread_mutex_unlock(&ctx->cf_worker_lock);
#endif
    rch = http_config_free(&ctx->config);
    if (rch != C_ABSTRACT_HTTP_SUCCESS) {
      goto release_apple_tls;
    }
  release_apple_tls:;
    trc = apple_release_tls_handles(ctx);
    if (trc != C_ABSTRACT_HTTP_SUCCESS) {
      goto finish_apple_free;
    }
  finish_apple_free:;
#if C_ABSTRACT_HTTP_APPLE_HAVE_CFSTREAM
    pthread_cond_destroy(&ctx->cf_worker_cond);
    pthread_mutex_destroy(&ctx->cf_worker_lock);
#endif
    free(ctx);
    if (rch != C_ABSTRACT_HTTP_SUCCESS) {
      return rch;
    }
    if (trc != C_ABSTRACT_HTTP_SUCCESS) {
      return trc;
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Replace a heap-duplicated string field in `HttpConfig`.
 * @param dst Destination string pointer.
 * @param src Optional source string to duplicate.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t apple_replace_str(char **dst,
                                                            const char *src) {
  free(*dst);
  *dst = NULL;
  if (!src) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  return c_abstract_http_strdup(src, dst);
}

/**
 * @brief Decode PEM/DER certificate bytes and append `SecCertificateRef` to
 * @p arr.
 * @param arr Mutable CFArray of `SecCertificateRef` anchors.
 * @param raw Raw PEM or DER bytes.
 * @param raw_len Byte length of @p raw.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
apple_append_ca_anchor(CFMutableArrayRef arr, const unsigned char *raw,
                       size_t raw_len) {
  unsigned char *der = NULL;
  size_t der_len = 0;
  CFDataRef cf_der;
  CahSecCertificateRef cert;
  c_abstract_http_error_t rc;

  rc = c_abstract_http_pem_or_der_decode(raw, raw_len, &der, &der_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  cf_der = CFDataCreate(kCFAllocatorDefault, der, (CFIndex)der_len);
  free(der);
  cert = SecCertificateCreateWithData(kCFAllocatorDefault, cf_der);
  CFRelease(cf_der);
  if (!cert) {
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }
  CFArrayAppendValue(arr, cert);
  CFRelease(cert);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Probe importing a PKCS#12 `.p12`/`.pfx` archive using @p pass_bytes.
 * @param pfx_data Raw PKCS#12 archive `CFDataRef`.
 * @param pass_bytes UTF-8 passphrase byte slice.
 * @param pass_len Byte length of @p pass_bytes.
 * @param out_id Receives retained `SecIdentityRef` on match, else NULL.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
apple_try_p12_import(CFDataRef pfx_data, const char *pass_bytes,
                     size_t pass_len, CahSecIdentityRef *out_id) {
  char *pw_copy;
  CFMutableDictionaryRef opts;
  CFStringRef pw_cf;
  CFArrayRef items = NULL;
  OSStatus st;

  *out_id = NULL;
  pw_copy = (char *)malloc(pass_len + 1U);
  if (!pw_copy) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  if (pass_len > 0U) {
    memcpy(pw_copy, pass_bytes, pass_len);
  }
  pw_copy[pass_len] = '\0';
  pw_cf = CFStringCreateWithCString(kCFAllocatorDefault, pw_copy,
                                    kCFStringEncodingUTF8);
  free(pw_copy);
  if (pw_cf) {
    opts = CFDictionaryCreateMutable(kCFAllocatorDefault, 1,
                                     &kCFTypeDictionaryKeyCallBacks,
                                     &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(opts, kSecImportExportPassphrase, pw_cf);
    st = SecPKCS12Import(pfx_data, opts, &items);
    CFRelease(opts);
    CFRelease(pw_cf);
    if (st == 0 && items) {
      if (CFArrayGetCount(items) > 0) {
        CFDictionaryRef d0 = (CFDictionaryRef)CFArrayGetValueAtIndex(items, 0);
        CahSecIdentityRef ident =
            (CahSecIdentityRef)CFDictionaryGetValue(d0, kSecImportItemIdentity);
        if (ident) {
          CFRetain(ident);
          *out_id = ident;
        }
      }
    }
    if (items) {
      CFRelease(items);
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Convert RFC 5915 SEC1 P-256 `ECPrivateKey` DER into 97-byte X9.63
 * `04 || X(32) || Y(32) || D(32)` format expected by `SecKeyCreateWithData`.
 * @param der Input SEC1 DER buffer.
 * @param der_len Byte length of @p der.
 * @param out_x963 Output 97-byte buffer.
 * @return 1 if P-256 SEC1 components were extracted, 0 otherwise.
 */
static int math_apple_sec1_to_x963(const unsigned char *der, size_t der_len,
                                   unsigned char out_x963[97]) {
  size_t i;
  size_t priv_off = 0;
  int found_priv = 0;
  size_t pub_off = 0;
  int found_pub = 0;

  for (i = 0; i + 34U <= der_len; ++i) {
    if (!found_priv && der[i] == 0x04U && der[i + 1U] == 0x20U) {
      priv_off = i + 2U;
      found_priv = 1;
    }
    if (!found_pub && i + 68U <= der_len && der[i] == 0x03U &&
        der[i + 1U] == 0x42U && der[i + 2U] == 0x00U && der[i + 3U] == 0x04U) {
      pub_off = i + 3U;
      found_pub = 1;
    }
  }
  if (!found_priv || !found_pub) {
    return 0;
  }
  memcpy(out_x963, der + pub_off, 65U);
  memcpy(out_x963 + 65U, der + priv_off, 32U);
  return 1;
}

/**
 * @brief Materialize custom CA anchors and mTLS client identity on @p ctx.
 * @param ctx Apple transport context.
 * @param config Caller-supplied HTTP configuration.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
apple_apply_tls_materials(struct HttpTransportContext *ctx,
                          const struct HttpConfig *config) {
  CFMutableArrayRef anchors = NULL;
  c_abstract_http_error_t rc;

  if ((config->client_cert_path && !config->client_key_path) ||
      (!config->client_cert_path && config->client_key_path) ||
      (config->ca_buffer_len > 0U && !config->ca_buffer)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  rc = apple_release_tls_handles(ctx);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  rc = apple_replace_str(&ctx->config.ca_path, config->ca_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  free(ctx->config.ca_buffer);
  ctx->config.ca_buffer = NULL;
  ctx->config.ca_buffer_len = 0;
  if (config->ca_buffer && config->ca_buffer_len > 0U) {
    ctx->config.ca_buffer = (unsigned char *)malloc(config->ca_buffer_len);
    if (!ctx->config.ca_buffer) {
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    memcpy(ctx->config.ca_buffer, config->ca_buffer, config->ca_buffer_len);
    ctx->config.ca_buffer_len = config->ca_buffer_len;
  }
  rc = apple_replace_str(&ctx->config.client_cert_path,
                         config->client_cert_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = apple_replace_str(&ctx->config.client_key_path, config->client_key_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = apple_replace_str(&ctx->config.cert_pin_sha256, config->cert_pin_sha256);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  if (config->ca_path || (config->ca_buffer && config->ca_buffer_len > 0U)) {
    anchors =
        CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (config->ca_path) {
      unsigned char *fbuf = NULL;
      size_t flen = 0;
      rc = c_abstract_http_read_file_bytes(config->ca_path, &fbuf, &flen);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      rc = apple_append_ca_anchor(anchors, fbuf, flen);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        free(fbuf);
        goto cleanup;
      }
      free(fbuf);
    }
    if (config->ca_buffer && config->ca_buffer_len > 0U) {
      rc = apple_append_ca_anchor(anchors, config->ca_buffer,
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
    CFDataRef pfx_cf;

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

    pfx_cf = CFDataCreate(kCFAllocatorDefault, cbuf, (CFIndex)clen);
    {
      size_t pw_len = klen;
      while (pw_len > 0U &&
             (kbuf[pw_len - 1U] == '\n' || kbuf[pw_len - 1U] == '\r')) {
        --pw_len;
      }
      rc = apple_try_p12_import(pfx_cf, (const char *)kbuf, pw_len,
                                &ctx->client_identity);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        CFRelease(pfx_cf);
        free(cbuf);
        free(kbuf);
        goto cleanup;
      }
      if (!ctx->client_identity) {
        rc = apple_try_p12_import(pfx_cf, "", 0U, &ctx->client_identity);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          CFRelease(pfx_cf);
          free(cbuf);
          free(kbuf);
          goto cleanup;
        }
      }
    }
    CFRelease(pfx_cf);

    if (ctx->client_identity) {
      free(cbuf);
      free(kbuf);
    } else {
      unsigned char *cder = NULL;
      size_t cder_len = 0;
      unsigned char *kder = NULL;
      size_t kder_len = 0;
      const unsigned char *ukey = NULL;
      size_t ukey_len = 0;
      CFDataRef cert_cf;
      CFDataRef key_cf;
      CahSecCertificateRef cert_ref;
      CFMutableDictionaryRef kattrs;
      CahSecKeyRef key_ref;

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
      rc = c_abstract_http_pkcs8_unwrap_key(kder, kder_len, &ukey, &ukey_len);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        free(kder);
        free(cder);
        goto cleanup;
      }

      cert_cf = CFDataCreate(kCFAllocatorDefault, cder, (CFIndex)cder_len);
      key_cf = CFDataCreate(kCFAllocatorDefault, ukey, (CFIndex)ukey_len);
      free(cder);
      free(kder);

      cert_ref = SecCertificateCreateWithData(kCFAllocatorDefault, cert_cf);
      CFRelease(cert_cf);
      if (!cert_ref) {
        CFRelease(key_cf);
        rc = C_ABSTRACT_HTTP_ERR_ACCES;
        goto cleanup;
      }

      kattrs = CFDictionaryCreateMutable(kCFAllocatorDefault, 2,
                                         &kCFTypeDictionaryKeyCallBacks,
                                         &kCFTypeDictionaryValueCallBacks);
      CFDictionarySetValue(kattrs, kSecAttrKeyType, kSecAttrKeyTypeRSA);
      CFDictionarySetValue(kattrs, kSecAttrKeyClass, kSecAttrKeyClassPrivate);
      key_ref = SecKeyCreateWithData(key_cf, kattrs, NULL);
      if (!key_ref) {
        unsigned char x963[97];
        CFDictionarySetValue(kattrs, kSecAttrKeyType,
                             kSecAttrKeyTypeECSECPrimeRandom);
        if (math_apple_sec1_to_x963(CFDataGetBytePtr(key_cf),
                                    (size_t)CFDataGetLength(key_cf), x963)) {
          CFDataRef ec_cf = CFDataCreate(kCFAllocatorDefault, x963, 97);
          key_ref = SecKeyCreateWithData(ec_cf, kattrs, NULL);
          CFRelease(ec_cf);
        } else {
          key_ref = SecKeyCreateWithData(key_cf, kattrs, NULL);
        }
      }
      CFRelease(kattrs);
      CFRelease(key_cf);
      if (!key_ref) {
        CFRelease(cert_ref);
        rc = C_ABSTRACT_HTTP_ERR_ACCES;
        goto cleanup;
      }
      ctx->client_identity =
          SecIdentityCreate(kCFAllocatorDefault, cert_ref, key_ref);
      CFRelease(key_ref);
      CFRelease(cert_ref);
      if (!ctx->client_identity) {
        rc = C_ABSTRACT_HTTP_ERR_ACCES;
        goto cleanup;
      }
    }
  }
  ctx->ca_anchors = anchors;
  return C_ABSTRACT_HTTP_SUCCESS;

cleanup:
  if (anchors) {
    CFRelease(anchors);
  }
  free(ctx->config.ca_path);
  ctx->config.ca_path = NULL;
  free(ctx->config.ca_buffer);
  ctx->config.ca_buffer = NULL;
  ctx->config.ca_buffer_len = 0;
  free(ctx->config.client_cert_path);
  ctx->config.client_cert_path = NULL;
  free(ctx->config.client_key_path);
  ctx->config.client_key_path = NULL;
  free(ctx->config.cert_pin_sha256);
  ctx->config.cert_pin_sha256 = NULL;
  return rc;
}

NO_DISCARD c_abstract_http_error_t http_apple_config_apply(
    struct HttpTransportContext *ctx, const struct HttpConfig *config) {
  c_abstract_http_error_t rc;
  LOG_DEBUG("http_apple_config_apply: Entering");
  if (!ctx || !config) {
    LOG_DEBUG("http_apple_config_apply: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (config->proxy_url && strstr(config->proxy_url, "://") == NULL) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  rc = apple_apply_tls_materials(ctx, config);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = apple_replace_str(&ctx->config.user_agent, config->user_agent);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = apple_replace_str(&ctx->config.proxy_url, config->proxy_url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = apple_replace_str(&ctx->config.proxy_username, config->proxy_username);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = apple_replace_str(&ctx->config.proxy_password, config->proxy_password);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  ctx->config.verify_peer = config->verify_peer ? 1 : 0;
  ctx->config.verify_host = config->verify_host ? 1 : 0;
  ctx->config.timeout_ms = config->timeout_ms;
  ctx->config.connect_timeout_ms = config->connect_timeout_ms;
  ctx->config.read_timeout_ms = config->read_timeout_ms;
  ctx->config.write_timeout_ms = config->write_timeout_ms;
  ctx->config.follow_redirects = config->follow_redirects;
  ctx->config.cookie_jar = config->cookie_jar;
  ctx->config.version_mask = config->version_mask;
  ctx->config.tls_version_mask = config->tls_version_mask;
  ctx->config.http3_fallback = config->http3_fallback;
  LOG_DEBUG("http_apple_config_apply: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
http_apple_set_use_nsurlsession(struct HttpTransportContext *ctx, int enabled) {
  if (!ctx) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#if !C_ABSTRACT_HTTP_APPLE_HAVE_CFSTREAM
  if (!enabled) {
    return C_ABSTRACT_HTTP_ERR_NOTSUP;
  }
#endif
  ctx->use_nsurlsession = enabled ? 1 : 0;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Clean up flattened request scratch state after `http_apple_send`.
 * @param flat_req Scratch flattened request.
 * @param flattened Non-zero when `flat_req` owns allocations.
 * @param res In/out response pointer (freed on cleanup failure).
 * @param orig_rc Primary send result.
 * @return Final status enum.
 */
NO_DISCARD static c_abstract_http_error_t
apple_finish_send(struct HttpRequest *flat_req, int flattened,
                  struct HttpResponse **res, c_abstract_http_error_t orig_rc) {
  c_abstract_http_error_t cl_rc;
  cl_rc = cah_apple_cleanup_effective_request(flat_req, flattened);
  if (cl_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return cah_apple_cleanup_failed_res(res, cl_rc);
  }
  if (orig_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return cah_apple_cleanup_failed_res(res, orig_rc);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
http_apple_send(struct HttpTransportContext *ctx, const struct HttpRequest *req,
                struct HttpResponse **res) {
  struct HttpRequest flat_req;
  const struct HttpRequest *eff_req = NULL;
  int flattened = 0;
  c_abstract_http_error_t rc;

  LOG_DEBUG("http_apple_send: Entering");
  if (!ctx || !req || !res) {
    LOG_DEBUG("http_apple_send: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *res = NULL;
  rc =
      cah_apple_prepare_effective_request(req, &flat_req, &flattened, &eff_req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
#if C_ABSTRACT_HTTP_APPLE_HAVE_CFSTREAM
  if (!ctx->use_nsurlsession) {
    rc = cah_http_apple_cfstream_send(ctx, eff_req, res);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return apple_finish_send(&flat_req, flattened, res, rc);
    }
    return apple_finish_send(&flat_req, flattened, res,
                             C_ABSTRACT_HTTP_SUCCESS);
  }
#endif
  rc = cah_http_apple_nsurlsession_send(ctx, eff_req, res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return apple_finish_send(&flat_req, flattened, res, rc);
  }
  return apple_finish_send(&flat_req, flattened, res, C_ABSTRACT_HTTP_SUCCESS);
}

#if C_ABSTRACT_HTTP_APPLE_HAVE_CFSTREAM
/**
 * @brief Decrement active CFStream worker count and percolate worker status.
 * @param parent_ctx Owning Apple transport context.
 * @param rc Worker status enum.
 * @return @p rc unchanged.
 */
NO_DISCARD static c_abstract_http_error_t
apple_multi_worker_finish(struct HttpTransportContext *parent_ctx,
                          c_abstract_http_error_t rc) {
  pthread_mutex_lock(&parent_ctx->cf_worker_lock);
  parent_ctx->active_cf_workers--;
  if (parent_ctx->active_cf_workers == 0) {
    pthread_cond_broadcast(&parent_ctx->cf_worker_cond);
  }
  pthread_mutex_unlock(&parent_ctx->cf_worker_lock);
  return rc;
}

/**
 * @brief Background worker entry point dispatching legacy CFStream batch.
 * @param arg Pointer to struct AppleMultiWorkerCtx.
 * @return NULL.
 */
static void *apple_multi_worker(void *arg) {
  struct AppleMultiWorkerCtx *wctx = (struct AppleMultiWorkerCtx *)arg;
  struct HttpTransportContext *parent_ctx = wctx->ctx;
  c_abstract_http_error_t rc = apple_multi_worker_finish(
      parent_ctx, cah_apple_cfstream_multi_worker_impl(wctx));
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("apple_multi_worker: completed with %d", (int)rc);
    return (void *)((size_t)(int)rc * 0);
  }
  return NULL;
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Thread spawn wrapper supporting deterministic synchronous test
 * execution */
#define PTHREAD_CREATE_APPLE(a, b, c, d)                                       \
  (g_mock_pthread_create_sync ? ((*(void *(*)(void *))(c))(d), 0)              \
                              : pthread_create(a, b, c, d))
#else
/** @brief Thread spawn wrapper */
#define PTHREAD_CREATE_APPLE pthread_create
#endif
#endif /* C_ABSTRACT_HTTP_APPLE_HAVE_CFSTREAM */

NO_DISCARD c_abstract_http_error_t http_apple_send_multi(
    struct HttpTransportContext *ctx, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *multi, struct HttpFuture **futures) {
  size_t i;
  LOG_DEBUG("http_apple_send_multi: Entering");
  if (!ctx || !multi || !futures || (multi->count > 0 && !multi->requests)) {
    LOG_DEBUG("http_apple_send_multi: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  for (i = 0; i < multi->count; ++i) {
    if (!futures[i]) {
      LOG_DEBUG("http_apple_send_multi: Error EINVAL (null future)");
      return C_ABSTRACT_HTTP_ERR_INVAL;
    }
  }

  if (ctx->use_nsurlsession) {
    return cah_apple_nsurlsession_send_multi_async(ctx, loop, multi, futures);
  }

#if C_ABSTRACT_HTTP_APPLE_HAVE_CFSTREAM
  {
    pthread_t thread;
    struct AppleMultiWorkerCtx *wctx = (struct AppleMultiWorkerCtx *)malloc(
        sizeof(struct AppleMultiWorkerCtx));
    if (!wctx) {
      LOG_DEBUG("http_apple_send_multi: Error ENOMEM");
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    wctx->ctx = ctx;
    wctx->loop = loop;
    wctx->multi = multi;
    wctx->futures = futures;

    pthread_mutex_lock(&ctx->cf_worker_lock);
    ctx->active_cf_workers++;
    pthread_mutex_unlock(&ctx->cf_worker_lock);

    if (PTHREAD_CREATE_APPLE(&thread, NULL, apple_multi_worker, wctx) != 0) {
      LOG_DEBUG("http_apple_send_multi: Error pthread_create failed");
      pthread_mutex_lock(&ctx->cf_worker_lock);
      ctx->active_cf_workers--;
      pthread_mutex_unlock(&ctx->cf_worker_lock);
      free(wctx);
      return C_ABSTRACT_HTTP_ERR_IO;
    }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (!g_mock_pthread_create_sync)
#endif
      pthread_detach(thread);
    return C_ABSTRACT_HTTP_SUCCESS;
  }
#else
  return C_ABSTRACT_HTTP_ERR_NOTSUP;
#endif
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Opaque Apple Security.framework policy handle */
typedef struct __SecPolicy *CahSecPolicyRef;
/** @cond INTERNAL */
extern CahSecPolicyRef SecPolicyCreateBasicX509(void);
extern OSStatus SecTrustCreateWithCertificates(CFTypeRef certificates,
                                               CFTypeRef policies,
                                               CahSecTrustRef *trust);
/** @endcond */

/** @brief Associated-object key for mock challenge authentication method */
static char g_cah_mock_auth_method_key = 0;
/** @brief Associated-object key for mock challenge SecTrustRef */
static char g_cah_mock_server_trust_key = 0;
/** @brief One-time registration guard for `CAHMockChallenge` */
static pthread_once_t g_cah_mock_chal_once = PTHREAD_ONCE_INIT;

/** @brief Test completion block recording disposition and credential presence
 */
struct CahTestAuthRecordBlock {
  struct CahObjcAuthBlock hdr; /**< Standard Apple block ABI header */
  long disposition;   /**< Recorded NSURLSessionAuthChallengeDisposition */
  int has_credential; /**< 1 if non-nil credential passed, else 0 */
};

/**
 * @brief Objective-C IMP returning `self` as `protectionSpace` on mock
 * challenge.
 * @param self Receiver.
 * @param _cmd Selector.
 * @return `self`.
 */
static id cah_mock_chal_protection_space(id self, SEL _cmd) {
  if (_cmd) {
  }
  return self;
}

/**
 * @brief Objective-C IMP returning `authenticationMethod` on mock space.
 * @param self Receiver.
 * @param _cmd Selector.
 * @return Associated `CFStringRef`.
 */
static id cah_mock_chal_auth_method(id self, SEL _cmd) {
  if (_cmd) {
  }
  return objc_getAssociatedObject(self, &g_cah_mock_auth_method_key);
}

/**
 * @brief Objective-C IMP returning `serverTrust` on mock space.
 * @param self Receiver.
 * @param _cmd Selector.
 * @return Associated `SecTrustRef`.
 */
static id cah_mock_chal_server_trust(id self, SEL _cmd) {
  if (_cmd) {
  }
  return objc_getAssociatedObject(self, &g_cah_mock_server_trust_key);
}

/**
 * @brief Register `CAHMockChallenge` Objective-C class once (`pthread_once`
 * ABI).
 */
static void cah_register_mock_challenge_cls(void) {
  Class sup = objc_getClass("NSObject");
  Class cls = objc_allocateClassPair(sup, "CAHMockChallenge", 0);
  class_addMethod(cls, sel_registerName("protectionSpace"),
                  (IMP)cah_mock_chal_protection_space, "@@:");
  class_addMethod(cls, sel_registerName("authenticationMethod"),
                  (IMP)cah_mock_chal_auth_method, "@@:");
  class_addMethod(cls, sel_registerName("serverTrust"),
                  (IMP)cah_mock_chal_server_trust, "@@:");
  objc_registerClassPair(cls);
}

/**
 * @brief Invoke callback for `struct CahTestAuthRecordBlock`.
 * @param blk_ptr Block pointer.
 * @param disp Challenge disposition.
 * @param cred Optional `NSURLCredential`.
 */
static void cah_test_auth_block_invoke(void *blk_ptr, long disp, id cred) {
  struct CahTestAuthRecordBlock *rec = (struct CahTestAuthRecordBlock *)blk_ptr;
  rec->disposition = disp;
  rec->has_credential = (cred != (id)0) ? 1 : 0;
}

/**
 * @brief Test entry point exercising `CAHURLSessionDelegate` TLS challenge and
 * completion error mapping paths.
 * @param ctx Associated Apple transport context (may be NULL).
 * @param mode `1`=`didCompleteWithError:` `-1202`, `2`=`-999` after challenge
 * cancel, `3`=enable `s_mock_apple_release_tls_fail`, `4`=reset fault flag,
 * `5`=detached nil-state delegate callbacks, `6`=SPKI pin guard checks,
 * `10`=ServerTrust challenge, `11`=ClientCertificate challenge, `12`=HTTPBasic.
 * @param cert_der Optional DER X.509 certificate for `SecTrustRef` (`mode 10`).
 * @param cert_der_len Byte length of @p cert_der.
 * @param out_disp Optional output disposition (`0`/`1`/`2`).
 * @param out_has_cred Optional output flag (`1` when credential != nil).
 * @return C_ABSTRACT_HTTP_SUCCESS or mapped error enum.
 */
NO_DISCARD c_abstract_http_error_t c_abstract_http_test_apple_tls_challenge(
    struct HttpTransportContext *ctx, int mode, const unsigned char *cert_der,
    size_t cert_der_len, long *out_disp, int *out_has_cred);

NO_DISCARD c_abstract_http_error_t c_abstract_http_test_apple_tls_challenge(
    struct HttpTransportContext *ctx, int mode, const unsigned char *cert_der,
    size_t cert_der_len, long *out_disp, int *out_has_cred) {
  if (mode == 3) {
    s_mock_apple_release_tls_fail = 1;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (mode == 4) {
    s_mock_apple_release_tls_fail = 0;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (mode == 1 || mode == 2 || mode == 5) {
    struct AppleURLSessionState st;
    struct HttpResponse dummy_res;
    pthread_mutex_t init_mtx = PTHREAD_MUTEX_INITIALIZER;
    pthread_cond_t init_cv = PTHREAD_COND_INITIALIZER;
    id pool;
    id fake_sess;
    CFErrorRef cferr = NULL;
    c_abstract_http_error_t rc;

    memset(&st, 0, sizeof(st));
    memset(&dummy_res, 0, sizeof(dummy_res));
    st.ctx = ctx;
    st.res = &dummy_res;
    st.mtx = init_mtx;
    st.cv = init_cv;
    if (ctx && mode == 2) {
      ctx->tls_challenge_failed = 1;
    }
    pool = ((id(*)(id, SEL))objc_msgSend)(
        ((id(*)(Class, SEL))objc_msgSend)(objc_getClass("NSAutoreleasePool"),
                                          sel_registerName("alloc")),
        sel_registerName("init"));
    fake_sess = ((id(*)(Class, SEL, id))objc_msgSend)(
        objc_getClass("NSURLSession"),
        sel_registerName("sessionWithConfiguration:"),
        ((id(*)(Class, SEL))objc_msgSend)(
            objc_getClass("NSURLSessionConfiguration"),
            sel_registerName("ephemeralSessionConfiguration")));
    if (mode != 5) {
      cferr = CFErrorCreate(kCFAllocatorDefault, kCFErrorDomainCFNetwork,
                            mode == 1 ? (CFIndex)-1202 : (CFIndex)-999, NULL);
    } else {
      cah_urlsession_did_receive_data((id)0, (SEL)0, fake_sess, (id)0, (id)0);
      cah_urlsession_did_complete((id)0, (SEL)0, fake_sess, (id)0, (id)0);
    }
    rc = cah_urlsession_handle_complete(&st, fake_sess, (id)0, cferr);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup_mode125;
    }
  cleanup_mode125:
    if (cferr) {
      CFRelease(cferr);
    }
    ((void (*)(id, SEL))objc_msgSend)(pool, sel_registerName("drain"));
    pthread_mutex_destroy(&st.mtx);
    pthread_cond_destroy(&st.cv);
    return rc;
  }
  if (mode == 6) {
    if (cert_der) {
      return cah_apple_verify_cert_der_pin(cert_der, cert_der_len,
                                           "sha256/AAAA");
    }
    return cah_apple_verify_trust_spki_pin((CahSecTrustRef)0, "sha256/AAAA");
  }
  {
    struct CahTestAuthRecordBlock rec_blk;
    id pool;
    id del;
    id chal;
    CahSecTrustRef trust_ref = NULL;
    CFStringRef auth_m =
        mode == 10
            ? CFSTR("NSURLAuthenticationMethodServerTrust")
            : (mode == 11 ? CFSTR("NSURLAuthenticationMethodClientCertificate")
                          : CFSTR("NSURLAuthenticationMethodHTTPBasic"));

    memset(&rec_blk, 0, sizeof(rec_blk));
    rec_blk.hdr.invoke = cah_test_auth_block_invoke;
    rec_blk.disposition = -1L;

    pthread_once(&g_cah_urlsession_once, cah_register_urlsession_delegate);
    pthread_once(&g_cah_mock_chal_once, cah_register_mock_challenge_cls);

    if (mode == 10 && cert_der && cert_der_len > 0U) {
      CFDataRef cd =
          CFDataCreate(kCFAllocatorDefault, cert_der, (CFIndex)cert_der_len);
      CahSecCertificateRef cref =
          SecCertificateCreateWithData(kCFAllocatorDefault, cd);
      CahSecPolicyRef pol = SecPolicyCreateBasicX509();
      CFRelease(cd);
      SecTrustCreateWithCertificates((CFTypeRef)cref, (CFTypeRef)pol,
                                     &trust_ref);
      CFRelease(pol);
      CFRelease(cref);
    }

    pool = ((id(*)(id, SEL))objc_msgSend)(
        ((id(*)(Class, SEL))objc_msgSend)(objc_getClass("NSAutoreleasePool"),
                                          sel_registerName("alloc")),
        sel_registerName("init"));
    del = ((id(*)(id, SEL))objc_msgSend)(
        ((id(*)(Class, SEL))objc_msgSend)(
            objc_getClass("CAHURLSessionDelegate"), sel_registerName("alloc")),
        sel_registerName("init"));
    chal = ((id(*)(id, SEL))objc_msgSend)(
        ((id(*)(Class, SEL))objc_msgSend)(objc_getClass("CAHMockChallenge"),
                                          sel_registerName("alloc")),
        sel_registerName("init"));
    objc_setAssociatedObject(del, &g_cah_urlsession_ctx_key, (id)(void *)ctx,
                             OBJC_ASSOCIATION_ASSIGN);
    {
      id auth_obj = (id)0;
      memcpy(&auth_obj, &auth_m, sizeof(auth_obj));
      objc_setAssociatedObject(chal, &g_cah_mock_auth_method_key, auth_obj,
                               OBJC_ASSOCIATION_ASSIGN);
    }
    objc_setAssociatedObject(chal, &g_cah_mock_server_trust_key,
                             (id)(void *)trust_ref, OBJC_ASSOCIATION_ASSIGN);
    ((void (*)(id, SEL, id, id, id))objc_msgSend)(
        del,
        sel_registerName("URLSession:didReceiveChallenge:completionHandler:"),
        (id)0, chal, (id)(void *)&rec_blk);
    ((void (*)(id, SEL))objc_msgSend)(chal, sel_registerName("release"));
    ((void (*)(id, SEL))objc_msgSend)(del, sel_registerName("release"));
    if (trust_ref) {
      CFRelease(trust_ref);
    }
    ((void (*)(id, SEL))objc_msgSend)(pool, sel_registerName("drain"));
    *out_disp = rec_blk.disposition;
    *out_has_cred = rec_blk.has_credential;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

#endif /* defined(__APPLE__) */
