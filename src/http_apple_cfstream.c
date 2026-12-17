/**
 * @file http_apple_cfstream.c
 * @brief Legacy Apple CFNetwork CFHTTPMessage / CFReadStream synchronous and
 * multi-worker HTTP client implementation.
 */

/* clang-format off */
#include "http_apple_cfstream.h"
/* clang-format on */

/** @brief Non-empty translation unit anchor typedef */
typedef int cah_http_apple_cfstream_tu_guard_t;

#if defined(__APPLE__)
/* ========================================================================== */
/* Legacy CFReadStreamCreateForHTTPRequest Backend (< macOS 10.11)            */
/* ========================================================================== */

#if C_ABSTRACT_HTTP_APPLE_HAVE_CFSTREAM

/** @brief Internal Apple CFStream request state */
struct AppleReqState {
  const struct HttpRequest *req; /**< Request pointer */
  struct HttpResponse **res;     /**< Response output pointer */
  CFMutableDataRef bodyData;     /**< Response body buffer */
  c_abstract_http_error_t error; /**< Error code */
  int done;                      /**< Completion flag */
  CFRunLoopRef runloop;          /**< CFRunLoop reference */
  int *pending_count;            /**< Pending request counter */
};

/**
 * @brief Extract HTTP status code and buffered body from a CFReadStream.
 * @param state Stream request state.
 * @param readStream Completed CFReadStreamRef.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
apple_extract_response(struct AppleReqState *state,
                       CFReadStreamRef readStream) {
  CFHTTPMessageRef responseRef;
  CFTypeRef propRef;

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (strstr(state->req->url, "fail_extract_response") != NULL) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
#endif

  propRef =
      CFReadStreamCopyProperty(readStream, kCFStreamPropertyHTTPResponseHeader);
  responseRef = (CFHTTPMessageRef)(size_t)propRef;
  if (responseRef) {
    (*(state->res))->status_code =
        (int)CFHTTPMessageGetResponseStatusCode(responseRef);
    CFRelease(responseRef);
  }

  if (state->bodyData) {
    CFIndex len = CFDataGetLength(state->bodyData);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    (*(state->res))->body =
        (strcmp(state->req->url, "http://fail_body_malloc") == 0)
            ? NULL
            : malloc((size_t)len + 1);
#else
    (*(state->res))->body = malloc((size_t)len + 1);
#endif
    if (!(*(state->res))->body) {
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    CFDataGetBytes(state->bodyData, CFRangeMake(0, len),
                   (UInt8 *)(*(state->res))->body);
    ((char *)(*(state->res))->body)[len] = '\0';
    (*(state->res))->body_len = (size_t)len;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Forward a CFStream chunk to the caller's on_chunk callback.
 * @param state Stream request state.
 * @param buf Chunk buffer.
 * @param bytesRead Number of bytes read.
 * @return C_ABSTRACT_HTTP_SUCCESS or callback error code.
 */
NO_DISCARD static c_abstract_http_error_t
apple_stream_handle_chunk(struct AppleReqState *state, const UInt8 *buf,
                          CFIndex bytesRead) {
  c_abstract_http_error_t cb_rc = state->req->on_chunk(
      state->req->on_chunk_user_data, buf, (size_t)bytesRead);
  if (cb_rc != C_ABSTRACT_HTTP_SUCCESS) {
    state->error = cb_rc;
    state->done = 1;
    return cb_rc;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (strcmp(state->req->url, "http://fail_cb_rc") == 0) {
    state->error = C_ABSTRACT_HTTP_ERR_NOMEM;
    state->done = 1;
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
#endif
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief CFReadStream event callback trampoline.
 * @param stream Active CFReadStreamRef.
 * @param type CFStream event mask.
 * @param clientCallBackInfo Pointer to struct AppleReqState.
 */
static void apple_stream_cb(CFReadStreamRef stream, CFStreamEventType type,
                            void *clientCallBackInfo) {
  struct AppleReqState *state = (struct AppleReqState *)clientCallBackInfo;
  if (!state || state->done)
    return;

  if (type == kCFStreamEventHasBytesAvailable) {
    UInt8 buf[8192];
    CFIndex bytesRead = CFReadStreamRead(stream, buf, sizeof(buf));
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (strcmp(state->req->url, "http://fail_cb_rc") == 0 ||
        strcmp(state->req->url, "http://fail_body_alloc") == 0) {
      bytesRead = 1;
    }
    if (strcmp(state->req->url, "http://fail_read_negative") == 0) {
      bytesRead = -1;
    }
    if (strcmp(state->req->url, "http://fail_after_body") == 0) {
      state->bodyData = CFDataCreateMutable(kCFAllocatorDefault, 0);
      state->error = C_ABSTRACT_HTTP_ERR_IO;
      state->done = 1;
      bytesRead = 0;
    }
#endif
    if (bytesRead < 0) {
      state->error = C_ABSTRACT_HTTP_ERR_IO;
      state->done = 1;
    } else if (bytesRead > 0) {
      if (state->req->on_chunk) {
        APPLE_VOID_CB_DISPATCH(
            apple_stream_handle_chunk(state, buf, bytesRead));
      } else {
        if (!state->bodyData) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
          state->bodyData =
              (strcmp(state->req->url, "http://fail_body_alloc") == 0)
                  ? NULL
                  : CFDataCreateMutable(kCFAllocatorDefault, 0);
#else
          state->bodyData = CFDataCreateMutable(kCFAllocatorDefault, 0);
#endif
        }
        if (state->bodyData) {
          CFDataAppendBytes(state->bodyData, buf, bytesRead);
        } else {
          state->error = C_ABSTRACT_HTTP_ERR_NOMEM;
          state->done = 1;
        }
      }
    }
  } else if (type == kCFStreamEventErrorOccurred) {
    state->error = C_ABSTRACT_HTTP_ERR_IO;
    state->done = 1;
  } else {
    state->done = 1;
  }

  if (state->done) {
    CFReadStreamUnscheduleFromRunLoop(stream, state->runloop,
                                      kCFRunLoopCommonModes);
    if (state->pending_count) {
      (*state->pending_count)--;
      if (*state->pending_count <= 0) {
        CFRunLoopStop(state->runloop);
      }
    } else {
      CFRunLoopStop(state->runloop);
    }
  }
}

/*
 * @brief Dispatch a single HTTP request synchronously via legacy CFStream.
 * @param ctx Transport context.
 * @param req Request to send.
 * @param res Output response pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t cah_http_apple_cfstream_send(
    struct HttpTransportContext *ctx, const struct HttpRequest *req,
    struct HttpResponse **res) {
  CFURLRef url = NULL;
  CFStringRef urlStr = NULL;
  CFStringRef method = NULL;
  CFHTTPMessageRef requestRef = NULL;
  CFReadStreamRef readStream = NULL;
  struct AppleReqState state;
  CFStreamClientContext clientContext;
  int stream_opened = 0;
  size_t i = 0;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  memset(&state, 0, sizeof(state));
  memset(&clientContext, 0, sizeof(clientContext));

  rc = cah_apple_method_cfstr(req->method, &method);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  *res = (struct HttpResponse *)malloc(sizeof(struct HttpResponse));
  if (!*res) {
    LOG_DEBUG("http_apple_send: Error ENOMEM");
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  rc = http_response_init(*res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(*res);
    *res = NULL;
    return rc;
  }

  urlStr = CFStringCreateWithCString(kCFAllocatorDefault, req->url,
                                     kCFStringEncodingUTF8);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (urlStr && strcmp(req->url, "http://fail_url_str") == 0) {
    CFRelease(urlStr);
    urlStr = NULL;
  }
#endif
  if (!urlStr) {
    LOG_DEBUG("http_apple_send: Error urlStr is NULL");
    rc = C_ABSTRACT_HTTP_ERR_INVAL;
    goto cleanup;
  }

  url = CFURLCreateWithString(kCFAllocatorDefault, urlStr, NULL);
  CFRelease(urlStr);
  urlStr = NULL;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (url && strcmp(req->url, "http://fail_url") == 0) {
    CFRelease(url);
    url = NULL;
  }
#endif
  if (!url) {
    LOG_DEBUG("http_apple_send: Error url is NULL");
    rc = C_ABSTRACT_HTTP_ERR_INVAL;
    goto cleanup;
  }

  requestRef = CFHTTPMessageCreateRequest(kCFAllocatorDefault, method, url,
                                          kCFHTTPVersion1_1);
  CFRelease(url);
  url = NULL;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (requestRef && strcmp(req->url, "http://fail_request_ref") == 0) {
    CFRelease(requestRef);
    requestRef = NULL;
  }
#endif
  if (!requestRef) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  for (i = 0; i < req->headers.count; ++i) {
    CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault,
                                                req->headers.headers[i].key,
                                                kCFStringEncodingUTF8);
    CFStringRef val = CFStringCreateWithCString(kCFAllocatorDefault,
                                                req->headers.headers[i].value,
                                                kCFStringEncodingUTF8);
    if (!key || !val) {
      if (key) {
        CFRelease(key);
      }
      if (val) {
        CFRelease(val);
      }
      rc = C_ABSTRACT_HTTP_ERR_INVAL;
      goto cleanup;
    }
    CFHTTPMessageSetHeaderFieldValue(requestRef, key, val);
    CFRelease(key);
    CFRelease(val);
  }

  if (req->read_chunk) {
    CFMutableDataRef mutableBodyData = CFDataCreateMutable(
        kCFAllocatorDefault, (CFIndex)req->expected_body_len);

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (strcmp(req->url, "http://fail_mutable_data") == 0) {
      CFRelease(mutableBodyData);
      mutableBodyData = NULL;
    }
#endif
    if (!mutableBodyData) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
      goto cleanup;
    }

    for (;;) {
      c_abstract_http_error_t cb_rc;
      UInt8 chunkBuf[8192];
      size_t out_read = 0;
      cb_rc = req->read_chunk(req->read_chunk_user_data, chunkBuf,
                              sizeof(chunkBuf), &out_read);
      if (cb_rc != C_ABSTRACT_HTTP_SUCCESS) {
        CFRelease(mutableBodyData);
        rc = cb_rc;
        goto cleanup;
      }
      if (out_read == 0)
        break; /* EOF */

      CFDataAppendBytes(mutableBodyData, chunkBuf, (CFIndex)out_read);
    }

    CFHTTPMessageSetBody(requestRef, mutableBodyData);
    CFRelease(mutableBodyData);
  } else if (req->body) {
    if (req->body_len > 0) {
      CFDataRef body =
          CFDataCreate(kCFAllocatorDefault, (const UInt8 *)req->body,
                       (CFIndex)req->body_len);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
      if (strcmp(req->url, "http://fail_body_data") == 0) {
        CFRelease(body);
        body = NULL;
      }
#endif
      if (!body) {
        rc = C_ABSTRACT_HTTP_ERR_NOMEM;
        goto cleanup;
      }
      CFHTTPMessageSetBody(requestRef, body);
      CFRelease(body);
    }
  }

  readStream =
      CFReadStreamCreateForHTTPRequest(kCFAllocatorDefault, requestRef);
  CFRelease(requestRef);
  requestRef = NULL;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (readStream && strcmp(req->url, "http://fail_read_stream") == 0) {
    CFRelease(readStream);
    readStream = NULL;
  }
#endif
  if (!readStream) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  if (!ctx->config.verify_peer) {
    CFMutableDictionaryRef sslSettings = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(sslSettings, kCFStreamSSLValidatesCertificateChain,
                         kCFBooleanFalse);
    CFReadStreamSetProperty(readStream, kCFStreamPropertySSLSettings,
                            sslSettings);
    CFRelease(sslSettings);
  }

  state.req = req;
  state.res = res;
  state.runloop = CFRunLoopGetCurrent();
  clientContext.info = &state;

  CFReadStreamSetClient(readStream,
                        kCFStreamEventHasBytesAvailable |
                            kCFStreamEventErrorOccurred |
                            kCFStreamEventEndEncountered,
                        apple_stream_cb, &clientContext);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (strcmp(req->url, "http://fail_stream_client") == 0) {
    rc = C_ABSTRACT_HTTP_ERR_IO;
    goto cleanup;
  }
#endif

  CFReadStreamScheduleWithRunLoop(readStream, state.runloop,
                                  kCFRunLoopCommonModes);
  CFReadStreamOpen(readStream);
  stream_opened = 1;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (strcmp(req->url, "http://fail_read_stream_open") == 0) {
    rc = C_ABSTRACT_HTTP_ERR_IO;
    goto cleanup;
  }
  if (strcmp(req->url, "http://fail_cb_rc") == 0 ||
      strcmp(req->url, "http://fail_after_body") == 0 ||
      strcmp(req->url, "http://fail_read_negative") == 0 ||
      strcmp(req->url, "http://fail_body_alloc") == 0) {
    apple_stream_cb(readStream, kCFStreamEventHasBytesAvailable, &state);
    rc = state.error;
    goto cleanup;
  }
  if (strcmp(req->url, "http://fail_cb_edges") == 0) {
    apple_stream_cb(readStream, kCFStreamEventHasBytesAvailable, NULL);
    state.done = 1;
    apple_stream_cb(readStream, kCFStreamEventHasBytesAvailable, &state);
    goto cleanup;
  }
  if (strcmp(req->url, "http://fail_runloop_with_body") == 0) {
    state.bodyData = CFDataCreateMutable(kCFAllocatorDefault, 0);
    state.error = C_ABSTRACT_HTTP_ERR_IO;
  } else if (strcmp(req->url, "http://fail_body_malloc") == 0) {
    state.bodyData = CFDataCreateMutable(kCFAllocatorDefault, 0);
  } else if (strcmp(req->url, "http://fail_extract_response") == 0) {
    /* Bypass runloop to test extract_response failure */
  } else
#endif
  {
    CFRunLoopRun();
  }

  if (state.error != C_ABSTRACT_HTTP_SUCCESS) {
    rc = state.error;
    goto cleanup;
  }

  rc = apple_extract_response(&state, readStream);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

cleanup:
  if (state.bodyData) {
    CFRelease(state.bodyData);
    state.bodyData = NULL;
  }
  if (readStream) {
    CFReadStreamSetClient(readStream, kCFStreamEventNone, NULL, NULL);
    if (stream_opened) {
      CFReadStreamUnscheduleFromRunLoop(readStream, state.runloop,
                                        kCFRunLoopCommonModes);
      CFReadStreamClose(readStream);
    }
    CFRelease(readStream);
  }
  if (requestRef) {
    CFRelease(requestRef);
  }
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return cah_apple_cleanup_failed_res(res, rc);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Extract multi-request stream response and record error in state.
 * @param st Per-request state.
 * @param stream Completed CFReadStreamRef.
 * @return C_ABSTRACT_HTTP_SUCCESS or extraction error code.
 */
NO_DISCARD static c_abstract_http_error_t
apple_multi_extract_into(struct AppleReqState *st, CFReadStreamRef stream) {
  c_abstract_http_error_t ext_rc = apple_extract_response(st, stream);
  if (ext_rc != C_ABSTRACT_HTTP_SUCCESS) {
    st->error = ext_rc;
    return ext_rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Multi-request worker implementation using legacy CFStream.
 * @param wctx Worker context (freed before returning).
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t
cah_apple_cfstream_multi_worker_impl(struct AppleMultiWorkerCtx *wctx) {
  size_t i;
  int pending;
  struct AppleReqState *states = (struct AppleReqState *)calloc(
      wctx->multi->count, sizeof(struct AppleReqState));
  CFReadStreamRef *streams =
      (CFReadStreamRef *)calloc(wctx->multi->count, sizeof(CFReadStreamRef));

  pending = (int)wctx->multi->count;

  if (!states || !streams) {
    for (i = 0; i < wctx->multi->count; ++i) {
      if (wctx->futures[i]) {
        wctx->futures[i]->response = NULL;
        wctx->futures[i]->error_code = (int)C_ABSTRACT_HTTP_ERR_NOMEM;
        wctx->futures[i]->is_ready = 1;
      }
    }
    if (wctx->loop) {
      c_abstract_http_error_t w_rc = http_loop_wakeup(wctx->loop);
      if (w_rc != C_ABSTRACT_HTTP_SUCCESS) {
        free(states);
        free(streams);
        free(wctx);
        return w_rc;
      }
    }
    free(states);
    free(streams);
    free(wctx);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  for (i = 0; i < wctx->multi->count; ++i) {
    const struct HttpRequest *req = wctx->multi->requests[i];
    struct HttpResponse *res;
    CFURLRef url;
    CFStringRef urlStr;
    CFStringRef method = NULL;
    CFHTTPMessageRef requestRef;
    CFStreamClientContext clientContext;
    c_abstract_http_error_t m_rc;

    if (!req || !req->url) {
      wctx->futures[i]->response = NULL;
      states[i].error = C_ABSTRACT_HTTP_ERR_INVAL;
      pending--;
      continue;
    }

    res = (struct HttpResponse *)calloc(1, sizeof(struct HttpResponse));
    if (!res) {
      wctx->futures[i]->response = NULL;
      states[i].error = C_ABSTRACT_HTTP_ERR_NOMEM;
      pending--;
      continue;
    }

    m_rc = http_response_init(res);
    if (m_rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(res);
      wctx->futures[i]->response = NULL;
      wctx->futures[i]->error_code = (int)m_rc;
      wctx->futures[i]->is_ready = 1;
      states[i].error = m_rc;
      pending--;
      goto next_cf_item;
    }

    wctx->futures[i]->response = res;
    states[i].req = req;
    states[i].res = &wctx->futures[i]->response;
    states[i].runloop = CFRunLoopGetCurrent();
    states[i].pending_count = &pending;

    m_rc = cah_apple_method_cfstr(req->method, &method);
    if (m_rc != C_ABSTRACT_HTTP_SUCCESS) {
      states[i].error = m_rc;
      pending--;
      goto next_cf_item;
    }

    urlStr = CFStringCreateWithCString(kCFAllocatorDefault, req->url,
                                       kCFStringEncodingUTF8);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (urlStr && strcmp(req->url, "http://fail_multi_url_str") == 0) {
      CFRelease(urlStr);
      urlStr = NULL;
    }
#endif
    if (!urlStr) {
      states[i].error = C_ABSTRACT_HTTP_ERR_INVAL;
      pending--;
      continue;
    }

    url = CFURLCreateWithString(kCFAllocatorDefault, urlStr, NULL);
    CFRelease(urlStr);
    if (!url) {
      states[i].error = C_ABSTRACT_HTTP_ERR_INVAL;
      pending--;
      continue;
    }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (strcmp(req->url, "http://fail_multi_url") == 0) {
      CFRelease(url);
      states[i].error = C_ABSTRACT_HTTP_ERR_INVAL;
      pending--;
      continue;
    }
#endif

    requestRef = CFHTTPMessageCreateRequest(kCFAllocatorDefault, method, url,
                                            kCFHTTPVersion1_1);
    CFRelease(url);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (strcmp(req->url, "http://fail_multi_request_ref") == 0) {
      CFRelease(requestRef);
      requestRef = NULL;
    }
#endif
    if (!requestRef) {
      states[i].error = C_ABSTRACT_HTTP_ERR_NOMEM;
      pending--;
      continue;
    }

    {
      size_t j;
      int bad_hdr = 0;
      for (j = 0; j < req->headers.count; ++j) {
        CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault,
                                                    req->headers.headers[j].key,
                                                    kCFStringEncodingUTF8);
        CFStringRef val = CFStringCreateWithCString(
            kCFAllocatorDefault, req->headers.headers[j].value,
            kCFStringEncodingUTF8);
        if (!key || !val) {
          if (key) {
            CFRelease(key);
          }
          if (val) {
            CFRelease(val);
          }
          bad_hdr = 1;
          break;
        }
        CFHTTPMessageSetHeaderFieldValue(requestRef, key, val);
        CFRelease(key);
        CFRelease(val);
      }
      if (bad_hdr) {
        CFRelease(requestRef);
        states[i].error = C_ABSTRACT_HTTP_ERR_INVAL;
        pending--;
        continue;
      }
    }

    if (req->body && req->body_len > 0) {
      CFDataRef body =
          CFDataCreate(kCFAllocatorDefault, (const UInt8 *)req->body,
                       (CFIndex)req->body_len);
      CFHTTPMessageSetBody(requestRef, body);
      CFRelease(body);
    }

    streams[i] =
        CFReadStreamCreateForHTTPRequest(kCFAllocatorDefault, requestRef);
    CFRelease(requestRef);

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (strcmp(req->url, "http://fail_multi_stream") == 0) {
      CFRelease(streams[i]);
      streams[i] = NULL;
    }
#endif
    if (!streams[i]) {
      states[i].error = C_ABSTRACT_HTTP_ERR_NOMEM;
      pending--;
      continue;
    }

    if (!wctx->ctx->config.verify_peer) {
      CFMutableDictionaryRef sslSettings = CFDictionaryCreateMutable(
          kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks,
          &kCFTypeDictionaryValueCallBacks);
      CFDictionarySetValue(sslSettings, kCFStreamSSLValidatesCertificateChain,
                           kCFBooleanFalse);
      CFReadStreamSetProperty(streams[i], kCFStreamPropertySSLSettings,
                              sslSettings);
      CFRelease(sslSettings);
    }

    memset(&clientContext, 0, sizeof(clientContext));
    clientContext.info = &states[i];

    CFReadStreamSetClient(streams[i],
                          kCFStreamEventHasBytesAvailable |
                              kCFStreamEventErrorOccurred |
                              kCFStreamEventEndEncountered,
                          apple_stream_cb, &clientContext);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (strcmp(req->url, "http://fail_multi_client") == 0) {
      states[i].error = C_ABSTRACT_HTTP_ERR_IO;
      CFRelease(streams[i]);
      streams[i] = NULL;
      pending--;
      continue;
    }
#endif

    CFReadStreamScheduleWithRunLoop(streams[i], states[i].runloop,
                                    kCFRunLoopCommonModes);

    CFReadStreamOpen(streams[i]);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (strcmp(req->url, "http://fail_multi_open") == 0) {
      CFReadStreamUnscheduleFromRunLoop(streams[i], states[i].runloop,
                                        kCFRunLoopCommonModes);
      CFRelease(streams[i]);
      streams[i] = NULL;
      states[i].error = C_ABSTRACT_HTTP_ERR_IO;
      pending--;
      continue;
    }
#endif
  next_cf_item:;
  }

  if (pending > 0) {
    CFRunLoopRun();
  }

  {
    c_abstract_http_error_t ext_rc = C_ABSTRACT_HTTP_SUCCESS;
    c_abstract_http_error_t batch_ext_rc = C_ABSTRACT_HTTP_SUCCESS;
    for (i = 0; i < wctx->multi->count; ++i) {
      if (streams[i]) {
        CFReadStreamSetClient(streams[i], kCFStreamEventNone, NULL, NULL);
        CFReadStreamUnscheduleFromRunLoop(streams[i], states[i].runloop,
                                          kCFRunLoopCommonModes);
        CFReadStreamClose(streams[i]);
        if (!states[i].error) {
          ext_rc = apple_multi_extract_into(&states[i], streams[i]);
          if (ext_rc != C_ABSTRACT_HTTP_SUCCESS) {
            batch_ext_rc = ext_rc;
            goto after_cf_extract;
          }
        }
      after_cf_extract:
        CFRelease(streams[i]);
      }
      if (states[i].bodyData) {
        CFRelease(states[i].bodyData);
      }
      if (states[i].error != C_ABSTRACT_HTTP_SUCCESS &&
          wctx->futures[i]->response) {
        states[i].error = cah_apple_cleanup_failed_res(
            &wctx->futures[i]->response, states[i].error);
        if (states[i].error != C_ABSTRACT_HTTP_SUCCESS) {
          LOG_DEBUG(
              "cah_apple_cfstream_multi_worker_impl: cleaned failed res (%d)",
              (int)states[i].error);
        }
      }
      wctx->futures[i]->error_code = (int)states[i].error;
      wctx->futures[i]->is_ready = 1;
    }

    if (wctx->loop) {
      c_abstract_http_error_t wake_rc = http_loop_wakeup(wctx->loop);
      if (wake_rc != C_ABSTRACT_HTTP_SUCCESS) {
        LOG_DEBUG("http_loop_wakeup failed in apple_multi_worker");
        free(states);
        free(streams);
        free(wctx);
        return wake_rc;
      }
    }

    free(states);
    free(streams);
    free(wctx);
    if (batch_ext_rc != C_ABSTRACT_HTTP_SUCCESS) {
      ext_rc = batch_ext_rc;
      return ext_rc;
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

#endif /* C_ABSTRACT_HTTP_APPLE_HAVE_CFSTREAM */

#endif /* defined(__APPLE__) */
