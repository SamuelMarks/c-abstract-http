/**
 * @file http_apple_urlsession.c
 * @brief Modern Apple NSURLSession pure-C89 Objective-C runtime bridge,
 * SPKI challenge handler, and pipe-notified ModalityEventLoop batch engine.
 */

/* clang-format off */
#include "http_apple_urlsession.h"
/* clang-format on */

/** @brief Non-empty translation unit anchor typedef */
typedef int cah_http_apple_urlsession_tu_guard_t;

#if defined(__APPLE__)
/* ========================================================================== */
/* Modern Apple NSURLSession Pure-C89 Objective-C Runtime Bridge              */
/* ========================================================================== */

/** @brief Unique address key for Objective-C associated delegate state */
static char g_cah_urlsession_state_key = 0;
/** @brief Unique address key for Objective-C associated transport context */
char g_cah_urlsession_ctx_key = 0;

/** @brief One-time delegate class registration guard */
pthread_once_t g_cah_urlsession_once = PTHREAD_ONCE_INIT;

/**
 * @brief Free partially built `flat_req` on multipart preparation failure.
 * @param flat_req Scratch request structure.
 * @param orig_rc Primary error enum.
 * @return Cleanup error if `http_headers_free` fails, otherwise `orig_rc`.
 */
NO_DISCARD static c_abstract_http_error_t
apple_fail_flat_req(struct HttpRequest *flat_req,
                    c_abstract_http_error_t orig_rc) {
  c_abstract_http_error_t frc;
  free(flat_req->body);
  flat_req->body = NULL;
  frc = http_headers_free(&flat_req->headers);
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
  return orig_rc;
}

/*
 * @brief Flatten `req->parts` into `flat_req` when multipart parts are set.
 * @param req Input request.
 * @param flat_req Scratch request struct receiving flattened body/headers.
 * @param out_flattened Set to 1 if `flat_req` owns allocated buffers.
 * @param out_eff Output pointer to effective request to transmit.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_apple_prepare_effective_request(
    const struct HttpRequest *req, struct HttpRequest *flat_req,
    int *out_flattened, const struct HttpRequest **out_eff) {
  size_t i;
  c_abstract_http_error_t rc;

  *out_flattened = 0;
  *out_eff = req;
  if (req->parts.count == 0 || req->body || req->read_chunk) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (!req->parts.parts) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  memset(flat_req, 0, sizeof(*flat_req));
  flat_req->method = req->method;
  flat_req->url = req->url;
  flat_req->parts = req->parts;
  flat_req->on_chunk = req->on_chunk;
  flat_req->on_chunk_user_data = req->on_chunk_user_data;

  for (i = 0; i < req->headers.count; ++i) {
    rc = http_headers_add(&flat_req->headers, req->headers.headers[i].key,
                          req->headers.headers[i].value);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return apple_fail_flat_req(flat_req, rc);
    }
  }
  rc = http_request_flatten_parts(flat_req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return apple_fail_flat_req(flat_req, rc);
  }
  *out_flattened = 1;
  *out_eff = flat_req;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Release flattened multipart buffers in `flat_req` when active.
 * @param flat_req Scratch request struct.
 * @param flattened Non-zero when `flat_req` owns flattened allocations.
 * @return C_ABSTRACT_HTTP_SUCCESS or cleanup error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_apple_cleanup_effective_request(
    struct HttpRequest *flat_req, int flattened) {
  if (!flattened) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  free(flat_req->body);
  flat_req->body = NULL;
  return http_headers_free(&flat_req->headers);
}

/**
 * @brief Build a `Basic <base64>` Proxy-Authorization value.
 * @param user Proxy username.
 * @param pass Optional proxy password.
 * @param out_hdr Output allocated header value.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
apple_build_proxy_auth(const char *user, const char *pass, char **out_hdr) {
  const char *pw = pass ? pass : "";
  size_t ulen = strlen(user);
  size_t plen = strlen(pw);
  char *raw;
  char *b64 = NULL;
  size_t b64_len = 0;
  char *hdr;
  c_abstract_http_error_t rc;

  raw = (char *)malloc(ulen + 1U + plen + 1U);
  if (!raw) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memcpy(raw, user, ulen);
  raw[ulen] = ':';
  memcpy(raw + ulen + 1U, pw, plen);
  raw[ulen + 1U + plen] = '\0';

  rc = base64_encode((const unsigned char *)raw, ulen + 1U + plen, &b64,
                     &b64_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(raw);
    return rc;
  }
  free(raw);

  hdr = (char *)malloc(6U + b64_len + 1U);
  if (!hdr) {
    free(b64);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memcpy(hdr, "Basic ", 6U);
  memcpy(hdr + 6U, b64, b64_len);
  hdr[6U + b64_len] = '\0';
  free(b64);
  *out_hdr = hdr;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Apply `HttpConfig` session-level timeouts, TLS version, and proxy
 * dictionary onto `NSURLSessionConfiguration`.
 * @param cfg Active `HttpConfig`.
 * @param scfg `NSURLSessionConfiguration` Objective-C object.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t
apple_configure_session_only(const struct HttpConfig *cfg, id scfg) {
  long req_ms = cfg->read_timeout_ms > 0
                    ? cfg->read_timeout_ms
                    : (cfg->connect_timeout_ms > 0 ? cfg->connect_timeout_ms
                                                   : cfg->timeout_ms);
  long res_ms = cfg->timeout_ms > 0
                    ? cfg->timeout_ms
                    : (cfg->connect_timeout_ms + cfg->read_timeout_ms +
                       cfg->write_timeout_ms);
  if (req_ms > 0) {
    ((void (*)(id, SEL, double))objc_msgSend)(
        scfg, sel_registerName("setTimeoutIntervalForRequest:"),
        (double)req_ms / 1000.0);
  }
  if (res_ms > 0) {
    ((void (*)(id, SEL, double))objc_msgSend)(
        scfg, sel_registerName("setTimeoutIntervalForResource:"),
        (double)res_ms / 1000.0);
  }
  if (cfg->tls_version_mask != HTTP_TLS_VERSION_DEFAULT) {
    SEL tls_sel = sel_registerName("setTLSMinimumSupportedProtocolVersion:");
    if (((BOOL(*)(id, SEL, SEL))objc_msgSend)(
            scfg, sel_registerName("respondsToSelector:"), tls_sel)) {
      uint16_t min_ver = (cfg->tls_version_mask == HTTP_TLS_VERSION_1_3)
                             ? (uint16_t)0x0304
                             : (uint16_t)0x0303;
      ((void (*)(id, SEL, uint16_t))objc_msgSend)(scfg, tls_sel, min_ver);
    }
  }
  if (cfg->proxy_url) {
    const char *p = strstr(cfg->proxy_url, "://");
    const char *host_s = p ? (p + 3) : "";
    const char *colon = strchr(host_s, ':');
    const char *slash = strchr(host_s, '/');
    size_t hlen = colon && (!slash || colon < slash)
                      ? (size_t)(colon - host_s)
                      : (slash ? (size_t)(slash - host_s) : strlen(host_s));
    int pport = colon && (!slash || colon < slash) ? atoi(colon + 1) : 8080;
    char hbuf[256];
    CFStringRef hcf;
    if (!p || hlen == 0 || hlen >= sizeof(hbuf)) {
      return C_ABSTRACT_HTTP_ERR_INVAL;
    }
    memcpy(hbuf, host_s, hlen);
    hbuf[hlen] = '\0';
    hcf = CFStringCreateWithCString(kCFAllocatorDefault, hbuf,
                                    kCFStringEncodingUTF8);
    if (!hcf) {
      return C_ABSTRACT_HTTP_ERR_INVAL;
    }
    {
      CFMutableDictionaryRef pdict = CFDictionaryCreateMutable(
          kCFAllocatorDefault, 4, &kCFTypeDictionaryKeyCallBacks,
          &kCFTypeDictionaryValueCallBacks);
      CFNumberRef pnum =
          CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &pport);
      int one = 1;
      CFNumberRef en_num =
          CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &one);
      CFDictionarySetValue(pdict, kCFNetworkProxiesHTTPEnable, en_num);
      CFDictionarySetValue(pdict, kCFNetworkProxiesHTTPProxy, hcf);
      CFDictionarySetValue(pdict, kCFNetworkProxiesHTTPPort, pnum);
      ((void (*)(id, SEL, CFDictionaryRef))objc_msgSend)(
          scfg, sel_registerName("setConnectionProxyDictionary:"), pdict);
      CFRelease(en_num);
      CFRelease(pnum);
      CFRelease(hcf);
      CFRelease(pdict);
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Apply `HttpConfig` per-request options onto `NSMutableURLRequest`.
 * @param cfg Active `HttpConfig`.
 * @param nsreq `NSMutableURLRequest` Objective-C object.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
apple_apply_nsurl_options(const struct HttpConfig *cfg, id nsreq) {
  long req_ms = cfg->read_timeout_ms > 0
                    ? cfg->read_timeout_ms
                    : (cfg->connect_timeout_ms > 0 ? cfg->connect_timeout_ms
                                                   : cfg->timeout_ms);

  if (req_ms > 0) {
    ((void (*)(id, SEL, double))objc_msgSend)(
        nsreq, sel_registerName("setTimeoutInterval:"),
        (double)req_ms / 1000.0);
  }
  if (cfg->user_agent) {
    CFStringRef ua_k = CFSTR("User-Agent");
    CFStringRef ua_v = CFStringCreateWithCString(
        kCFAllocatorDefault, cfg->user_agent, kCFStringEncodingUTF8);
    if (ua_v) {
      ((void (*)(id, SEL, CFTypeRef, CFTypeRef))objc_msgSend)(
          nsreq, sel_registerName("setValue:forHTTPHeaderField:"), ua_v, ua_k);
      CFRelease(ua_v);
    }
  }
  if (cfg->proxy_username) {
    char *auth_val = NULL;
    c_abstract_http_error_t arc;
    arc = apple_build_proxy_auth(cfg->proxy_username, cfg->proxy_password,
                                 &auth_val);
    if (arc != C_ABSTRACT_HTTP_SUCCESS) {
      return arc;
    }
    {
      CFStringRef pk = CFSTR("Proxy-Authorization");
      CFStringRef pv = CFStringCreateWithCString(kCFAllocatorDefault, auth_val,
                                                 kCFStringEncodingUTF8);
      free(auth_val);
      if (pv) {
        ((void (*)(id, SEL, CFTypeRef, CFTypeRef))objc_msgSend)(
            nsreq, sel_registerName("setValue:forHTTPHeaderField:"), pv, pk);
        CFRelease(pv);
      }
    }
  }
  if ((cfg->version_mask & HTTP_VERSION_3) && !cfg->http3_fallback) {
    SEL h3_sel = sel_registerName("setAssumesHTTP3Capable:");
    if (((BOOL(*)(id, SEL, SEL))objc_msgSend)(
            nsreq, sel_registerName("respondsToSelector:"), h3_sel)) {
      ((void (*)(id, SEL, BOOL))objc_msgSend)(nsreq, h3_sel, (BOOL)1);
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Copy NSHTTPURLResponse allHeaderFields dictionary into HttpHeaders.
 * @param hdrs Toll-free bridged CFDictionaryRef of response headers.
 * @param out_headers Destination HttpHeaders collection.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
cah_copy_nshttp_headers(CFDictionaryRef hdrs, struct HttpHeaders *out_headers) {
  CFIndex count;
  const void **keys;
  const void **vals;
  CFIndex i;

  if (!hdrs) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  count = CFDictionaryGetCount(hdrs);

  keys = (const void **)malloc(((size_t)count + 1U) * sizeof(const void *));
  if (!keys) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  vals = (const void **)malloc(((size_t)count + 1U) * sizeof(const void *));
  if (!vals) {
    free((void *)keys);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  CFDictionaryGetKeysAndValues(hdrs, keys, vals);
  for (i = 0; i < count; ++i) {
    char kbuf[512];
    char vbuf[2048];
    kbuf[0] = '\0';
    vbuf[0] = '\0';
    CFStringGetCString((CFStringRef)keys[i], kbuf, (CFIndex)sizeof(kbuf),
                       kCFStringEncodingUTF8);
    CFStringGetCString((CFStringRef)vals[i], vbuf, (CFIndex)sizeof(vbuf),
                       kCFStringEncodingUTF8);
    {
      c_abstract_http_error_t rc = http_headers_add(out_headers, kbuf, vbuf);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        free((void *)keys);
        free((void *)vals);
        return rc;
      }
    }
  }
  free((void *)keys);
  free((void *)vals);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Process a received NSData payload chunk for an NSURLSession task.
 * @param st Active task state.
 * @param data_task Objective-C NSURLSessionDataTask handle.
 * @param data Toll-free bridged CFDataRef chunk.
 * @return C_ABSTRACT_HTTP_SUCCESS or callback error code.
 */
NO_DISCARD static c_abstract_http_error_t
cah_urlsession_handle_data(struct AppleURLSessionState *st, id data_task,
                           CFDataRef data) {
  CFIndex len;
  const UInt8 *bytes;
  if (!st) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  len = CFDataGetLength(data);
  bytes = CFDataGetBytePtr(data);
  if (st->req->on_chunk) {
    c_abstract_http_error_t cb_rc =
        st->req->on_chunk(st->req->on_chunk_user_data, bytes, (size_t)len);
    if (cb_rc != C_ABSTRACT_HTTP_SUCCESS) {
      st->error = cb_rc;
      ((void (*)(id, SEL))objc_msgSend)(data_task, sel_registerName("cancel"));
      return cb_rc;
    }
  } else {
    CFDataAppendBytes(st->body_data, bytes, len);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Objective-C IMP for URLSession:dataTask:didReceiveData:.
 * @param self Delegate instance.
 * @param _cmd Selector.
 * @param session NSURLSession instance.
 * @param data_task NSURLSessionDataTask instance.
 * @param data NSData chunk.
 */
void cah_urlsession_did_receive_data(id self, SEL _cmd, id session,
                                     id data_task, id data) {
  struct AppleURLSessionState *st =
      (struct AppleURLSessionState *)(void *)objc_getAssociatedObject(
          data_task, &g_cah_urlsession_state_key);
  (void)self;
  (void)_cmd;
  (void)session;
  APPLE_VOID_CB_DISPATCH(
      cah_urlsession_handle_data(st, data_task, (CFDataRef)data));
}

/**
 * @brief Destroy synchronization primitives, free `batch`, and return
 * `orig_rc`.
 * @param batch Batch to destroy.
 * @param orig_rc Status enum to return.
 * @return `orig_rc`.
 */
NO_DISCARD static c_abstract_http_error_t
apple_destroy_batch_and_return(struct AppleURLSessionBatch *batch,
                               c_abstract_http_error_t orig_rc) {
  pthread_mutex_destroy(&batch->mtx);
  pthread_cond_destroy(&batch->cv);
  free(batch->tasks);
  free(batch);
  return orig_rc;
}

/**
 * @brief Publish all slot results onto `batch->tasks[k].async_future` and free
 * `batch`.
 * @param batch Completed batch structure to publish and destroy.
 * @param orig_rc Status enum to return.
 * @return `orig_rc`.
 */
NO_DISCARD static c_abstract_http_error_t
apple_publish_and_free_batch(struct AppleURLSessionBatch *batch,
                             c_abstract_http_error_t orig_rc) {
  size_t k;
  for (k = 0; k < batch->count; ++k) {
    if (batch->tasks[k].async_future) {
      batch->tasks[k].async_future->response = batch->tasks[k].res;
      batch->tasks[k].async_future->error_code = (int)batch->tasks[k].error;
      batch->tasks[k].async_future->is_ready = 1;
    }
  }
  return apple_destroy_batch_and_return(batch, orig_rc);
}

/**
 * @brief Notify `ModalityEventLoop` or complete batch when the final
 * `NSURLSessionDataTask` finishes.
 * @param batch Batch whose `remaining` counter reached `0`.
 * @param session Shared `NSURLSession` to invalidate.
 * @param sync_wait Non-zero when caller awaits `batch->cv`.
 * @param slot_rc Status of the final completed slot.
 * @return Wakeup error if non-zero, otherwise `slot_rc`.
 */
NO_DISCARD static c_abstract_http_error_t
apple_publish_and_finish_batch(struct AppleURLSessionBatch *batch, id session,
                               int sync_wait, c_abstract_http_error_t slot_rc) {
  size_t k;
  ((void (*)(id, SEL))objc_msgSend)(
      session, sel_registerName("finishTasksAndInvalidate"));

  if (batch->has_pipe) {
    int wfd = batch->notify_pipe[1];
    char b = 'd';
    ssize_t nw = write(wfd, &b, 1);
    return (nw < 0 && slot_rc == C_ABSTRACT_HTTP_SUCCESS)
               ? C_ABSTRACT_HTTP_ERR_IO
               : slot_rc;
  }

  for (k = 0; k < batch->count; ++k) {
    if (batch->tasks[k].async_future) {
      batch->tasks[k].async_future->response = batch->tasks[k].res;
      batch->tasks[k].async_future->error_code = (int)batch->tasks[k].error;
      batch->tasks[k].async_future->is_ready = 1;
    }
  }
  if (batch->loop) {
    c_abstract_http_error_t w_rc = http_loop_wakeup(batch->loop);
    if (w_rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (sync_wait) {
        pthread_mutex_lock(&batch->mtx);
        batch->wake_rc = w_rc;
        batch->batch_done = 1;
        pthread_cond_broadcast(&batch->cv);
        pthread_mutex_unlock(&batch->mtx);
        return w_rc;
      }
      return apple_destroy_batch_and_return(batch, w_rc);
    }
  }
  if (sync_wait) {
    pthread_mutex_lock(&batch->mtx);
    batch->wake_rc = C_ABSTRACT_HTTP_SUCCESS;
    batch->batch_done = 1;
    pthread_cond_broadcast(&batch->cv);
    pthread_mutex_unlock(&batch->mtx);
    return slot_rc;
  }
  return apple_destroy_batch_and_return(batch, slot_rc);
}

/**
 * @brief Finalize a task's response body, flattened request, and error state.
 * @param st Task state to finalize.
 * @return Final status enum for this task slot.
 */
NO_DISCARD static c_abstract_http_error_t
cah_finalize_slot_payload(struct AppleURLSessionState *st) {
  c_abstract_http_error_t rc = st->error;
  c_abstract_http_error_t eff_rc;
  int flat = st->flattened;

  if (rc == C_ABSTRACT_HTTP_SUCCESS && !st->req->on_chunk) {
    CFIndex blen = CFDataGetLength(st->body_data);
    st->res->body = malloc((size_t)blen + 1U);
    if (!st->res->body) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    } else {
      if (blen > 0) {
        CFDataGetBytes(st->body_data, CFRangeMake(0, blen),
                       (UInt8 *)st->res->body);
      }
      ((char *)st->res->body)[blen] = '\0';
      st->res->body_len = (size_t)blen;
    }
  }
  CFRelease(st->body_data);
  st->body_data = NULL;
  st->flattened = 0;

  eff_rc = cah_apple_cleanup_effective_request(&st->flat_req, flat);
  if (eff_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return cah_apple_cleanup_failed_res(&st->res, eff_rc);
  }
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return cah_apple_cleanup_failed_res(&st->res, rc);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Record `slot_rc`, atomically decrement `batch->remaining`, and
 * finalize the batch if this was the final task.
 * @param st Completed task state belonging to `st->batch`.
 * @param session Shared `NSURLSession` to invalidate when `remaining == 0`.
 * @param slot_rc Slot completion status enum.
 * @return C_ABSTRACT_HTTP_SUCCESS or cleanup/wakeup error enum.
 */
NO_DISCARD static c_abstract_http_error_t
apple_decrement_batch_remaining(struct AppleURLSessionState *st, id session,
                                c_abstract_http_error_t slot_rc) {
  struct AppleURLSessionBatch *batch = st->batch;
  int is_last = 0;
  int sync_wait = 0;

  st->error = slot_rc;
  pthread_mutex_lock(&batch->mtx);
  batch->remaining--;
  if (batch->remaining == 0) {
    is_last = 1;
    sync_wait = batch->sync_wait;
  }
  pthread_mutex_unlock(&batch->mtx);
  if (is_last) {
    return apple_publish_and_finish_batch(batch, session, sync_wait, slot_rc);
  }
  return slot_rc;
}

/**
 * @brief Finalize an async multi-batch task slot and wake `ModalityEventLoop`
 * once all concurrent `NSURLSessionDataTask`s finish.
 * @param st Completed task state belonging to `st->batch`.
 * @param session Shared `NSURLSession` to invalidate when `remaining == 0`.
 * @return C_ABSTRACT_HTTP_SUCCESS or cleanup/wakeup error enum.
 */
NO_DISCARD static c_abstract_http_error_t
cah_urlsession_finish_batch_slot(struct AppleURLSessionState *st, id session) {
  c_abstract_http_error_t slot_rc = cah_finalize_slot_payload(st);
  if (slot_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return apple_decrement_batch_remaining(st, session, slot_rc);
  }
  return apple_decrement_batch_remaining(st, session, C_ABSTRACT_HTTP_SUCCESS);
}

/*
 * @brief Process NSURLSession task completion, status/headers, and wakeup.
 * @param st Active task state.
 * @param session NSURLSession instance to invalidate.
 * @param task Completed NSURLSessionTask instance.
 * @param error Optional NSError / CFErrorRef on failure, or NULL on success.
 * @return C_ABSTRACT_HTTP_SUCCESS or mapped error code.
 */
NO_DISCARD c_abstract_http_error_t cah_urlsession_handle_complete(
    struct AppleURLSessionState *st, id session, id task, CFErrorRef error) {
  c_abstract_http_error_t rc;
  if (!st) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  rc = st->error;
  if (rc == C_ABSTRACT_HTTP_SUCCESS) {
    if (error) {
      CFIndex code = CFErrorGetCode(error);
      if (code == -1001) {
        rc = C_ABSTRACT_HTTP_ERR_TIMEOUT;
      } else if ((code <= -1200 && code >= -1206) ||
                 (code == -999 && st->ctx && st->ctx->tls_challenge_failed)) {
        rc = C_ABSTRACT_HTTP_ERR_ACCES;
      } else {
        rc = C_ABSTRACT_HTTP_ERR_IO;
      }
      goto finalize_complete;
    } else {
      id resp =
          ((id(*)(id, SEL))objc_msgSend)(task, sel_registerName("response"));
      long status = ((long (*)(id, SEL))objc_msgSend)(
          resp, sel_registerName("statusCode"));
      CFDictionaryRef hdrs = (CFDictionaryRef)((id(*)(id, SEL))objc_msgSend)(
          resp, sel_registerName("allHeaderFields"));
      st->res->status_code = (int)status;
      rc = cah_copy_nshttp_headers(hdrs, &st->res->headers);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto finalize_complete;
      }
    }
  finalize_complete:
    st->error = rc;
  }
  if (st->batch) {
    return cah_urlsession_finish_batch_slot(st, session);
  }
  ((void (*)(id, SEL))objc_msgSend)(
      session, sel_registerName("finishTasksAndInvalidate"));
  pthread_mutex_lock(&st->mtx);
  st->done = 1;
  pthread_cond_signal(&st->cv);
  pthread_mutex_unlock(&st->mtx);
  return rc;
}

/*
 * @brief Objective-C IMP for URLSession:task:didCompleteWithError:.
 * @param self Delegate instance.
 * @param _cmd Selector.
 * @param session NSURLSession instance.
 * @param task NSURLSessionTask instance.
 * @param error NSError instance or nil.
 */
void cah_urlsession_did_complete(id self, SEL _cmd, id session, id task,
                                 id error) {
  struct AppleURLSessionState *st =
      (struct AppleURLSessionState *)(void *)objc_getAssociatedObject(
          task, &g_cah_urlsession_state_key);
  if (self || _cmd) {
  }
  APPLE_VOID_CB_DISPATCH(
      cah_urlsession_handle_complete(st, session, task, (CFErrorRef)error));
}

/*
 * @brief Extract X.509 SubjectPublicKeyInfo DER from @p der and verify against
 * @p pin_str.
 * @param der Raw X.509 certificate DER buffer.
 * @param der_len Byte length of @p der.
 * @param pin_str Expected SHA-256 SPKI pin (`sha256/<b64>` or 64-char hex).
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_apple_verify_cert_der_pin(
    const unsigned char *der, size_t der_len, const char *pin_str) {
  const unsigned char *spki_der = NULL;
  size_t spki_len = 0;
  c_abstract_http_error_t rc =
      c_abstract_http_x509_extract_spki_der(der, der_len, &spki_der, &spki_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  return c_abstract_http_verify_spki_pin_sha256(spki_der, spki_len, pin_str);
}

/**
 * @brief Release up to two optional CoreFoundation handles safely and return
 * `ret_rc`.
 * @param a First optional `CFTypeRef` handle.
 * @param b Second optional `CFTypeRef` handle.
 * @param ret_rc Status enum to return after releasing handles.
 * @return @p ret_rc unchanged.
 */
NO_DISCARD static c_abstract_http_error_t
apple_release_cf_pair(CFTypeRef a, CFTypeRef b,
                      c_abstract_http_error_t ret_rc) {
  if (a) {
    CFRelease(a);
  }
  if (b) {
    CFRelease(b);
  }
  return ret_rc;
}

/**
 * @brief Fallback SPKI SHA-256 verification against `SecTrustCopyKey` external
 * key bytes.
 * @param trust Evaluated peer `SecTrustRef`.
 * @param pin_str Expected SHA-256 pin string.
 * @param fallback_rc Error status to return if key extraction is unavailable.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
apple_verify_key_ext_spki_pin(CahSecTrustRef trust, const char *pin_str,
                              c_abstract_http_error_t fallback_rc) {
  CahSecKeyRef pub_key = trust ? SecTrustCopyKey(trust) : (CahSecKeyRef)0;
  CFDataRef key_ext =
      pub_key ? SecKeyCopyExternalRepresentation(pub_key, NULL) : (CFDataRef)0;
  if (key_ext) {
    c_abstract_http_error_t rc = c_abstract_http_verify_spki_pin_sha256(
        CFDataGetBytePtr(key_ext), (size_t)CFDataGetLength(key_ext), pin_str);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return apple_release_cf_pair(key_ext, pub_key, rc);
    }
    return apple_release_cf_pair(key_ext, pub_key, C_ABSTRACT_HTTP_SUCCESS);
  }
  return apple_release_cf_pair(key_ext, pub_key, fallback_rc);
}

/*
 * @brief Verify peer `SecTrustRef` leaf certificate against SHA-256 SPKI pin.
 * @param trust Evaluated peer `SecTrustRef`.
 * @param pin_str Expected SHA-256 SPKI pin (`sha256/<b64>` or 64-char hex).
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_ACCES.
 */
NO_DISCARD c_abstract_http_error_t
cah_apple_verify_trust_spki_pin(CahSecTrustRef trust, const char *pin_str) {
  CFArrayRef chain = trust ? SecTrustCopyCertificateChain(trust) : NULL;
  CFDataRef cert_data =
      (chain && CFArrayGetCount(chain) > 0)
          ? SecCertificateCopyData(
                (CahSecCertificateRef)CFArrayGetValueAtIndex(chain, 0))
          : NULL;
  if (cert_data) {
    c_abstract_http_error_t rc = cah_apple_verify_cert_der_pin(
        CFDataGetBytePtr(cert_data), (size_t)CFDataGetLength(cert_data),
        pin_str);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return apple_verify_key_ext_spki_pin(
          trust, pin_str, apple_release_cf_pair(cert_data, chain, rc));
    }
    return apple_release_cf_pair(cert_data, chain, C_ABSTRACT_HTTP_SUCCESS);
  }
  return apple_verify_key_ext_spki_pin(
      trust, pin_str,
      apple_release_cf_pair(cert_data, chain, C_ABSTRACT_HTTP_ERR_ACCES));
}

/**
 * @brief Process `NSURLAuthenticationChallenge` for custom CA, mTLS, and SPKI
 * pinning.
 * @param ctx Associated Apple transport context.
 * @param challenge `NSURLAuthenticationChallenge` Objective-C object.
 * @param completion_handler Objective-C completion block `(long, id) -> void`.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_ACCES.
 */
NO_DISCARD static c_abstract_http_error_t
cah_urlsession_handle_challenge(struct HttpTransportContext *ctx, id challenge,
                                id completion_handler) {
  struct CahObjcAuthBlock *blk =
      (struct CahObjcAuthBlock *)(void *)completion_handler;
  id space = ((id(*)(id, SEL))objc_msgSend)(
      challenge, sel_registerName("protectionSpace"));
  CFStringRef method = (CFStringRef)((id(*)(id, SEL))objc_msgSend)(
      space, sel_registerName("authenticationMethod"));

  if (method && CFStringCompare(
                    method, CFSTR("NSURLAuthenticationMethodClientCertificate"),
                    0) == kCFCompareEqualTo) {
    if (ctx && ctx->client_identity) {
      id id_obj = (id)0;
      id cred;
      memcpy(&id_obj, &ctx->client_identity, sizeof(id_obj));
      cred = ((id(*)(Class, SEL, id, id, long))objc_msgSend)(
          objc_getClass("NSURLCredential"),
          sel_registerName("credentialWithIdentity:certificates:persistence:"),
          id_obj, (id)0, 1L);
      blk->invoke(blk, 0L, cred);
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    blk->invoke(blk, 1L, (id)0);
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  if (method &&
      CFStringCompare(method, CFSTR("NSURLAuthenticationMethodServerTrust"),
                      0) == kCFCompareEqualTo) {
    CahSecTrustRef trust = (CahSecTrustRef)(void *)((
        id(*)(id, SEL))objc_msgSend)(space, sel_registerName("serverTrust"));
    if (!trust) {
      if (ctx) {
        ctx->tls_challenge_failed = 1;
      }
      blk->invoke(blk, 2L, (id)0);
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    if (!ctx || ctx->config.verify_peer) {
      CFErrorRef trust_err = NULL;
      Boolean ok;
      if (ctx && ctx->ca_anchors) {
        SecTrustSetAnchorCertificates(trust, ctx->ca_anchors);
        SecTrustSetAnchorCertificatesOnly(trust, (Boolean)1);
      }
      ok = SecTrustEvaluateWithError(trust, &trust_err);
      if (trust_err) {
        CFRelease(trust_err);
      }
      if (!ok) {
        if (ctx) {
          ctx->tls_challenge_failed = 1;
        }
        blk->invoke(blk, 2L, (id)0);
        return C_ABSTRACT_HTTP_ERR_ACCES;
      }
    }
    if (ctx && ctx->config.cert_pin_sha256) {
      c_abstract_http_error_t prc =
          cah_apple_verify_trust_spki_pin(trust, ctx->config.cert_pin_sha256);
      if (prc != C_ABSTRACT_HTTP_SUCCESS) {
        ctx->tls_challenge_failed = 1;
        blk->invoke(blk, 2L, (id)0);
        return prc;
      }
    }
    {
      id cred = ((id(*)(Class, SEL, id))objc_msgSend)(
          objc_getClass("NSURLCredential"),
          sel_registerName("credentialForTrust:"), (id)(void *)trust);
      blk->invoke(blk, 0L, cred);
    }
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  blk->invoke(blk, 1L, (id)0);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Objective-C IMP for
 * `URLSession:didReceiveChallenge:completionHandler:`.
 * @param self Delegate instance.
 * @param _cmd Selector.
 * @param session NSURLSession instance.
 * @param challenge NSURLAuthenticationChallenge instance.
 * @param completion_handler Completion block.
 */
static void cah_urlsession_did_receive_challenge(id self, SEL _cmd, id session,
                                                 id challenge,
                                                 id completion_handler) {
  struct HttpTransportContext *ctx =
      (struct HttpTransportContext *)(void *)objc_getAssociatedObject(
          self, &g_cah_urlsession_ctx_key);
  if (_cmd || session) {
  }
  APPLE_VOID_CB_DISPATCH(
      cah_urlsession_handle_challenge(ctx, challenge, completion_handler));
}

/**
 * @brief Register the CAHURLSessionDelegate Objective-C class implementation.
 * @return C_ABSTRACT_HTTP_SUCCESS on success.
 */
NO_DISCARD static c_abstract_http_error_t
cah_register_urlsession_delegate_impl(void) {
  Class sup = objc_getClass("NSObject");
  Class cls = objc_allocateClassPair(sup, "CAHURLSessionDelegate", 0);
  class_addMethod(cls, sel_registerName("URLSession:dataTask:didReceiveData:"),
                  (IMP)cah_urlsession_did_receive_data, "v@:@@@");
  class_addMethod(cls,
                  sel_registerName("URLSession:task:didCompleteWithError:"),
                  (IMP)cah_urlsession_did_complete, "v@:@@@");
  class_addMethod(
      cls,
      sel_registerName("URLSession:didReceiveChallenge:completionHandler:"),
      (IMP)cah_urlsession_did_receive_challenge, "v@:@@@?");
  objc_registerClassPair(cls);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Register the CAHURLSessionDelegate Objective-C class once
 * (pthread_once ABI).
 */
void cah_register_urlsession_delegate(void) {
  APPLE_VOID_CB_DISPATCH(cah_register_urlsession_delegate_impl());
}

/**
 * @brief Construct an `NSURLSessionDataTask` and populate `st` for single or
 * batch execution.
 * @param cfg Active `HttpConfig`.
 * @param session Owning `NSURLSession` Objective-C object.
 * @param eff_req Effective `HttpRequest` (already multipart-flattened).
 * @param st Task state slot to populate.
 * @param out_task Output `NSURLSessionDataTask` Objective-C object.
 * @return C_ABSTRACT_HTTP_SUCCESS or validation/allocation error enum.
 */
NO_DISCARD static c_abstract_http_error_t
apple_create_nsurlsession_task(const struct HttpConfig *cfg, id session,
                               const struct HttpRequest *eff_req,
                               struct AppleURLSessionState *st, id *out_task) {
  CFStringRef method_cf = NULL;
  CFStringRef url_str = NULL;
  CFURLRef url = NULL;
  CFDataRef upload_data = NULL;
  id nsreq = (id)0;
  id task = (id)0;
  size_t i = 0;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  rc = cah_apple_method_cfstr(eff_req->method, &method_cf);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  if (!eff_req->url || eff_req->url[0] == '\0') {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  url_str = CFStringCreateWithCString(kCFAllocatorDefault, eff_req->url,
                                      kCFStringEncodingUTF8);
  if (!url_str) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  url = CFURLCreateWithString(kCFAllocatorDefault, url_str, NULL);
  CFRelease(url_str);
  url_str = NULL;
  if (!url) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  st->res = (struct HttpResponse *)malloc(sizeof(struct HttpResponse));
  if (!st->res) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }
  rc = http_response_init(st->res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(st->res);
    st->res = NULL;
    goto cleanup;
  }

  if (eff_req->read_chunk) {
    CFMutableDataRef mut = CFDataCreateMutable(
        kCFAllocatorDefault, (CFIndex)eff_req->expected_body_len);
    for (;;) {
      UInt8 chunk_buf[8192];
      size_t out_read = 0;
      rc = eff_req->read_chunk(eff_req->read_chunk_user_data, chunk_buf,
                               sizeof(chunk_buf), &out_read);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        CFRelease(mut);
        goto cleanup;
      }
      if (out_read == 0) {
        break;
      }
      CFDataAppendBytes(mut, chunk_buf, (CFIndex)out_read);
    }
    upload_data = mut;
  } else if (eff_req->body && eff_req->body_len > 0) {
    upload_data =
        CFDataCreate(kCFAllocatorDefault, (const UInt8 *)eff_req->body,
                     (CFIndex)eff_req->body_len);
  }

  st->req = eff_req;
  st->body_data = CFDataCreateMutable(kCFAllocatorDefault, 0);
  st->error = C_ABSTRACT_HTTP_SUCCESS;

  nsreq = ((id(*)(id, SEL, CFTypeRef))objc_msgSend)(
      ((id(*)(Class, SEL))objc_msgSend)(objc_getClass("NSMutableURLRequest"),
                                        sel_registerName("alloc")),
      sel_registerName("initWithURL:"), url);
  CFRelease(url);
  url = NULL;
  ((void (*)(id, SEL, CFTypeRef))objc_msgSend)(
      nsreq, sel_registerName("setHTTPMethod:"), method_cf);

  rc = apple_apply_nsurl_options(cfg, nsreq);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  for (i = 0; i < eff_req->headers.count; ++i) {
    CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault,
                                              eff_req->headers.headers[i].key,
                                              kCFStringEncodingUTF8);
    CFStringRef v = CFStringCreateWithCString(kCFAllocatorDefault,
                                              eff_req->headers.headers[i].value,
                                              kCFStringEncodingUTF8);
    if (!k || !v) {
      if (k) {
        CFRelease(k);
      }
      if (v) {
        CFRelease(v);
      }
      rc = C_ABSTRACT_HTTP_ERR_INVAL;
      goto cleanup;
    }
    ((void (*)(id, SEL, CFTypeRef, CFTypeRef))objc_msgSend)(
        nsreq, sel_registerName("setValue:forHTTPHeaderField:"), v, k);
    CFRelease(k);
    CFRelease(v);
  }

  if (upload_data) {
    ((void (*)(id, SEL, CFTypeRef))objc_msgSend)(
        nsreq, sel_registerName("setHTTPBody:"), upload_data);
    CFRelease(upload_data);
    upload_data = NULL;
  }

  task = ((id(*)(id, SEL, id))objc_msgSend)(
      session, sel_registerName("dataTaskWithRequest:"), nsreq);
  objc_setAssociatedObject(task, &g_cah_urlsession_state_key, (id)(void *)st,
                           OBJC_ASSOCIATION_ASSIGN);
  ((void (*)(id, SEL))objc_msgSend)(nsreq, sel_registerName("release"));
  nsreq = (id)0;
  *out_task = task;
  return C_ABSTRACT_HTTP_SUCCESS;

cleanup:
  if (url) {
    CFRelease(url);
  }
  if (upload_data) {
    CFRelease(upload_data);
  }
  if (nsreq) {
    ((void (*)(id, SEL))objc_msgSend)(nsreq, sel_registerName("release"));
  }
  if (st->body_data) {
    CFRelease(st->body_data);
    st->body_data = NULL;
  }
  return cah_apple_cleanup_failed_res(&st->res, rc);
}

/*
 * @brief Dispatch a single HTTP request synchronously via NSURLSession.
 * @param ctx Transport context.
 * @param req Request to send.
 * @param res Output response pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t cah_http_apple_nsurlsession_send(
    struct HttpTransportContext *ctx, const struct HttpRequest *req,
    struct HttpResponse **res) {
  struct AppleURLSessionState st;
  pthread_mutex_t init_mtx = PTHREAD_MUTEX_INITIALIZER;
  pthread_cond_t init_cv = PTHREAD_COND_INITIALIZER;
  id pool;
  id del;
  id scfg;
  id session;
  id task = (id)0;
  c_abstract_http_error_t rc;

  memset(&st, 0, sizeof(st));
  st.ctx = ctx;
  st.mtx = init_mtx;
  st.cv = init_cv;
  ctx->tls_challenge_failed = 0;

  pthread_once(&g_cah_urlsession_once, cah_register_urlsession_delegate);

  pool = ((id(*)(id, SEL))objc_msgSend)(
      ((id(*)(Class, SEL))objc_msgSend)(objc_getClass("NSAutoreleasePool"),
                                        sel_registerName("alloc")),
      sel_registerName("init"));
  del = ((id(*)(id, SEL))objc_msgSend)(
      ((id(*)(Class, SEL))objc_msgSend)(objc_getClass("CAHURLSessionDelegate"),
                                        sel_registerName("alloc")),
      sel_registerName("init"));
  objc_setAssociatedObject(del, &g_cah_urlsession_ctx_key, (id)(void *)ctx,
                           OBJC_ASSOCIATION_ASSIGN);
  scfg = ((id(*)(Class, SEL))objc_msgSend)(
      objc_getClass("NSURLSessionConfiguration"),
      sel_registerName("ephemeralSessionConfiguration"));
  rc = apple_configure_session_only(&ctx->config, scfg);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    ((void (*)(id, SEL))objc_msgSend)(del, sel_registerName("release"));
    ((void (*)(id, SEL))objc_msgSend)(pool, sel_registerName("drain"));
    pthread_mutex_destroy(&st.mtx);
    pthread_cond_destroy(&st.cv);
    return rc;
  }
  session = ((id(*)(Class, SEL, id, id, id))objc_msgSend)(
      objc_getClass("NSURLSession"),
      sel_registerName("sessionWithConfiguration:delegate:delegateQueue:"),
      scfg, del, NULL);
  ((void (*)(id, SEL))objc_msgSend)(del, sel_registerName("release"));

  rc = apple_create_nsurlsession_task(&ctx->config, session, req, &st, &task);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    ((void (*)(id, SEL))objc_msgSend)(session,
                                      sel_registerName("invalidateAndCancel"));
    ((void (*)(id, SEL))objc_msgSend)(pool, sel_registerName("drain"));
    pthread_mutex_destroy(&st.mtx);
    pthread_cond_destroy(&st.cv);
    return rc;
  }

  ((void (*)(id, SEL))objc_msgSend)(task, sel_registerName("resume"));
  ((void (*)(id, SEL))objc_msgSend)(pool, sel_registerName("drain"));

  pthread_mutex_lock(&st.mtx);
  while (!st.done) {
    pthread_cond_wait(&st.cv, &st.mtx);
  }
  pthread_mutex_unlock(&st.mtx);
  pthread_mutex_destroy(&st.mtx);
  pthread_cond_destroy(&st.cv);

  *res = st.res;
  rc = cah_finalize_slot_payload(&st);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    *res = NULL;
    return rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief `ModalityEventLoop` kqueue notification pipe callback that detaches
 * `notify_pipe[0]`, publishes all completed `NSURLSessionDataTask` futures, and
 * frees `batch` on the event-loop thread.
 * @param loop Active event loop.
 * @param fd Pipe read descriptor.
 * @param revents Triggered event mask.
 * @param user_data Pointer to `struct AppleURLSessionBatch`.
 * @return C_ABSTRACT_HTTP_SUCCESS or `http_loop_remove_fd` error enum.
 */
NO_DISCARD static c_abstract_http_error_t
apple_multi_pipe_cb(struct ModalityEventLoop *loop, int fd, int revents,
                    void *user_data) {
  struct AppleURLSessionBatch *batch = (struct AppleURLSessionBatch *)user_data;
  int wfd = batch->notify_pipe[1];
  char drain[16];
  c_abstract_http_error_t rm_rc;
  (void)revents;
  while (read(fd, drain, sizeof(drain)) > 0) {
  }
  batch->has_pipe = 0;
  rm_rc = http_loop_remove_fd(loop, fd);
  if (rm_rc != C_ABSTRACT_HTTP_SUCCESS) {
    close(fd);
    close(wfd);
    return apple_publish_and_free_batch(batch, rm_rc);
  }
  close(fd);
  close(wfd);
  return apple_publish_and_free_batch(batch, C_ABSTRACT_HTTP_SUCCESS);
}

/**
 * @brief Attach optional kqueue notification pipe onto `loop` for a batch.
 * @param batch Batch state receiving `notify_pipe`.
 * @param loop Optional `ModalityEventLoop`.
 * @return C_ABSTRACT_HTTP_SUCCESS or `add_fd` error enum.
 */
NO_DISCARD static c_abstract_http_error_t
apple_try_attach_batch_pipe(struct AppleURLSessionBatch *batch,
                            struct ModalityEventLoop *loop) {
  if (loop && !batch->sync_wait && pipe(batch->notify_pipe) == 0) {
    c_abstract_http_error_t add_rc;
    fcntl(batch->notify_pipe[0], F_SETFL, O_NONBLOCK);
    fcntl(batch->notify_pipe[1], F_SETFL, O_NONBLOCK);
    add_rc = http_loop_add_fd(loop, batch->notify_pipe[0], HTTP_LOOP_READ,
                              apple_multi_pipe_cb, batch);
    if (add_rc != C_ABSTRACT_HTTP_SUCCESS) {
      close(batch->notify_pipe[0]);
      close(batch->notify_pipe[1]);
      return (add_rc == C_ABSTRACT_HTTP_ERR_NOTSUP) ? C_ABSTRACT_HTTP_SUCCESS
                                                    : add_rc;
    }
    batch->has_pipe = 1;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Prepare one batch slot into `out_task`, recording validation/setup
 * failures directly into `future`.
 * @param cfg Active `HttpConfig`.
 * @param session Shared `NSURLSession`.
 * @param orig_req Input request pointer (may be NULL).
 * @param st Slot state.
 * @param future Output future slot.
 * @param out_task Output `NSURLSessionDataTask` (`0` if slot failed early).
 * @param fail_fast Non-zero to return per-slot error immediately.
 * @return C_ABSTRACT_HTTP_SUCCESS or cleanup/slot error enum.
 */
NO_DISCARD static c_abstract_http_error_t apple_prepare_batch_slot(
    const struct HttpConfig *cfg, id session,
    const struct HttpRequest *orig_req, struct AppleURLSessionState *st,
    struct HttpFuture *future, id *out_task, int fail_fast) {
  const struct HttpRequest *eff_req = NULL;
  c_abstract_http_error_t rc;

  *out_task = (id)0;
  if (!orig_req) {
    future->response = NULL;
    future->error_code = (int)C_ABSTRACT_HTTP_ERR_INVAL;
    future->is_ready = 1;
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  rc = cah_apple_prepare_effective_request(orig_req, &st->flat_req,
                                           &st->flattened, &eff_req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    future->response = NULL;
    future->error_code = (int)rc;
    future->is_ready = 1;
    return fail_fast ? rc : C_ABSTRACT_HTTP_SUCCESS;
  }

  rc = apple_create_nsurlsession_task(cfg, session, eff_req, st, out_task);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    c_abstract_http_error_t cl_rc;
    int flat = st->flattened;
    st->flattened = 0;
    cl_rc = cah_apple_cleanup_effective_request(&st->flat_req, flat);
    if (cl_rc != C_ABSTRACT_HTTP_SUCCESS) {
      future->response = NULL;
      future->error_code = (int)cl_rc;
      future->is_ready = 1;
      return cl_rc;
    }
    future->response = NULL;
    future->error_code = (int)rc;
    future->is_ready = 1;
    return fail_fast ? rc : C_ABSTRACT_HTTP_SUCCESS;
  }

  st->async_future = future;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Tear down an unlaunched `AppleURLSessionBatch`, releasing per-slot
 * buffers, detaching pipe, and waking `loop`.
 * @param batch Batch to free.
 * @param session Shared `NSURLSession` to cancel (may be nil).
 * @param pool `NSAutoreleasePool` to drain.
 * @param tasks_to_resume Temporary task array to detach and free.
 * @param launched Number of constructed tasks stored in `tasks_to_resume`.
 * @param orig_rc Primary status enum to return if cleanup succeeds.
 * @return Cleanup error if slot/pipe/wakeup cleanup fails, otherwise `orig_rc`.
 */
NO_DISCARD static c_abstract_http_error_t
apple_abort_empty_batch(struct AppleURLSessionBatch *batch, id session, id pool,
                        id *tasks_to_resume, size_t launched,
                        c_abstract_http_error_t orig_rc) {
  struct ModalityEventLoop *loop = batch->loop;
  c_abstract_http_error_t final_rc = orig_rc;
  size_t k;

  for (k = 0; k < launched; ++k) {
    objc_setAssociatedObject(tasks_to_resume[k], &g_cah_urlsession_state_key,
                             (id)0, OBJC_ASSOCIATION_ASSIGN);
  }
  if (session) {
    ((void (*)(id, SEL))objc_msgSend)(session,
                                      sel_registerName("invalidateAndCancel"));
  }
  ((void (*)(id, SEL))objc_msgSend)(pool, sel_registerName("drain"));
  free(tasks_to_resume);
  for (k = 0; k < batch->count; ++k) {
    struct AppleURLSessionState *st = &batch->tasks[k];
    int flat = st->flattened;
    c_abstract_http_error_t saved_rc = final_rc;
    if (st->body_data) {
      CFRelease(st->body_data);
      st->body_data = NULL;
    }
    st->flattened = 0;
    final_rc = cah_apple_cleanup_effective_request(&st->flat_req, flat);
    if (final_rc != C_ABSTRACT_HTTP_SUCCESS) {
      saved_rc = final_rc;
      goto abort_slot_res;
    }
  abort_slot_res:;
    final_rc = cah_apple_cleanup_failed_res(&st->res, saved_rc);
    if (final_rc != C_ABSTRACT_HTTP_SUCCESS) {
      saved_rc = final_rc;
      goto next_abort_slot;
    }
  next_abort_slot:;
    final_rc = saved_rc;
  }
  if (batch->has_pipe) {
    int rfd = batch->notify_pipe[0];
    int wfd = batch->notify_pipe[1];
    c_abstract_http_error_t rm_rc;
    batch->has_pipe = 0;
    rm_rc = http_loop_remove_fd(loop, rfd);
    if (rm_rc != C_ABSTRACT_HTTP_SUCCESS) {
      close(rfd);
      close(wfd);
      return apple_destroy_batch_and_return(batch, rm_rc);
    }
    close(rfd);
    close(wfd);
  }
  if (loop && final_rc == C_ABSTRACT_HTTP_SUCCESS) {
    c_abstract_http_error_t wk_rc = http_loop_wakeup(loop);
    if (wk_rc != C_ABSTRACT_HTTP_SUCCESS) {
      return apple_destroy_batch_and_return(batch, wk_rc);
    }
  }
  return apple_destroy_batch_and_return(batch, final_rc);
}

/*
 * @brief Multiplex a batch of requests concurrently and non-blockingly over a
 * single shared `NSURLSession` bridged to `ModalityEventLoop` (`kqueue`).
 * @param ctx Transport context.
 * @param loop Optional `ModalityEventLoop` to register/wake.
 * @param multi Multi-request batch.
 * @param futures Array of `HttpFuture` pointers.
 * @return C_ABSTRACT_HTTP_SUCCESS or allocation/I/O error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_apple_nsurlsession_send_multi_async(
    struct HttpTransportContext *ctx, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *multi, struct HttpFuture **futures) {
  struct AppleURLSessionBatch *batch;
  pthread_mutex_t init_mtx = PTHREAD_MUTEX_INITIALIZER;
  pthread_cond_t init_cv = PTHREAD_COND_INITIALIZER;
  id pool;
  id del;
  id scfg;
  id session;
  id *tasks_to_resume = NULL;
  size_t launched = 0;
  size_t i;
  int sync_wait = 0;
  c_abstract_http_error_t rc;

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_pthread_fail) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  sync_wait = g_mock_pthread_create_sync ? 1 : 0;
#endif

  if (multi->count == 0) {
    if (loop) {
      return http_loop_wakeup(loop);
    }
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  batch = (struct AppleURLSessionBatch *)calloc(1, sizeof(*batch));
  if (!batch) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  batch->tasks = (struct AppleURLSessionState *)calloc(
      multi->count, sizeof(struct AppleURLSessionState));
  if (!batch->tasks) {
    free(batch);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  tasks_to_resume = (id *)calloc(multi->count, sizeof(id));
  if (!tasks_to_resume) {
    free(batch->tasks);
    free(batch);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  batch->loop = loop;
  batch->count = multi->count;
  batch->mtx = init_mtx;
  batch->cv = init_cv;
  batch->sync_wait = sync_wait;

  rc = apple_try_attach_batch_pipe(batch, loop);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(tasks_to_resume);
    return apple_destroy_batch_and_return(batch, rc);
  }

  ctx->tls_challenge_failed = 0;
  pthread_once(&g_cah_urlsession_once, cah_register_urlsession_delegate);

  pool = ((id(*)(id, SEL))objc_msgSend)(
      ((id(*)(Class, SEL))objc_msgSend)(objc_getClass("NSAutoreleasePool"),
                                        sel_registerName("alloc")),
      sel_registerName("init"));
  del = ((id(*)(id, SEL))objc_msgSend)(
      ((id(*)(Class, SEL))objc_msgSend)(objc_getClass("CAHURLSessionDelegate"),
                                        sel_registerName("alloc")),
      sel_registerName("init"));
  objc_setAssociatedObject(del, &g_cah_urlsession_ctx_key, (id)(void *)ctx,
                           OBJC_ASSOCIATION_ASSIGN);
  scfg = ((id(*)(Class, SEL))objc_msgSend)(
      objc_getClass("NSURLSessionConfiguration"),
      sel_registerName("ephemeralSessionConfiguration"));
  rc = apple_configure_session_only(&ctx->config, scfg);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    ((void (*)(id, SEL))objc_msgSend)(del, sel_registerName("release"));
    return apple_abort_empty_batch(batch, (id)0, pool, tasks_to_resume, 0U, rc);
  }
  session = ((id(*)(Class, SEL, id, id, id))objc_msgSend)(
      objc_getClass("NSURLSession"),
      sel_registerName("sessionWithConfiguration:delegate:delegateQueue:"),
      scfg, del, NULL);
  ((void (*)(id, SEL))objc_msgSend)(del, sel_registerName("release"));

  for (i = 0; i < multi->count; ++i) {
    id task = (id)0;
    batch->tasks[i].ctx = ctx;
    batch->tasks[i].batch = batch;
    rc = apple_prepare_batch_slot(&ctx->config, session, multi->requests[i],
                                  &batch->tasks[i], futures[i], &task, 0);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return apple_abort_empty_batch(batch, session, pool, tasks_to_resume,
                                     launched, rc);
    }
    if (task != (id)0) {
      tasks_to_resume[launched++] = task;
    }
  }

  if (launched == 0) {
    return apple_abort_empty_batch(batch, session, pool, tasks_to_resume, 0U,
                                   C_ABSTRACT_HTTP_SUCCESS);
  }

  batch->remaining = launched;
  for (i = 0; i < launched; ++i) {
    ((void (*)(id, SEL))objc_msgSend)(tasks_to_resume[i],
                                      sel_registerName("resume"));
  }
  ((void (*)(id, SEL))objc_msgSend)(pool, sel_registerName("drain"));
  free(tasks_to_resume);

  if (sync_wait) {
    c_abstract_http_error_t final_wake_rc;
    pthread_mutex_lock(&batch->mtx);
    while (!batch->batch_done) {
      pthread_cond_wait(&batch->cv, &batch->mtx);
    }
    final_wake_rc = batch->wake_rc;
    pthread_mutex_unlock(&batch->mtx);
    pthread_mutex_destroy(&batch->mtx);
    pthread_cond_destroy(&batch->cv);
    free(batch->tasks);
    free(batch);
    return final_wake_rc;
  }

  return C_ABSTRACT_HTTP_SUCCESS;
}

#endif /* defined(__APPLE__) */
