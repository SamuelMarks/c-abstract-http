/**
 * @file http_libevent.c
 * @brief libevent2 evhttp transport lifecycle, TLS bufferevent connection
 * setup, completion callbacks, and single-request submission.
 */

/* clang-format off */
#include "http_libevent_internal.h"
/* clang-format on */

/** @brief Reference count of global libevent initializations */
static int libevent_global_init_count = 0;

/**
 * @brief Initialize the global libevent environment safely.
 *
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code on failure.
 */
NO_DISCARD c_abstract_http_error_t http_libevent_global_init(void) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libevent_global_init_fail) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
#ifdef _WIN32
  if (libevent_global_init_count == 0) {
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
      return C_ABSTRACT_HTTP_ERR_IO;
    }
  }
#endif
  libevent_global_init_count++;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Clean up the global libevent environment.
 *
 * @return C_ABSTRACT_HTTP_SUCCESS on success.
 */
NO_DISCARD c_abstract_http_error_t http_libevent_global_cleanup(void) {
  if (libevent_global_init_count > 0) {
    libevent_global_init_count--;
#ifdef _WIN32
    if (libevent_global_init_count == 0) {
      WSACleanup();
    }
#endif
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/* Create a new libevent-backed transport context. */
NO_DISCARD c_abstract_http_error_t
http_libevent_context_init(struct HttpTransportContext **ctx) {
  c_abstract_http_error_t rc;
  LOG_DEBUG("http_libevent_context_init: Entering");
  if (!ctx) {
    LOG_DEBUG("http_libevent_context_init: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libevent_context_init_fail) {
    *ctx = NULL;
  } else
#endif
  {
    *ctx = (struct HttpTransportContext *)malloc(
        sizeof(struct HttpTransportContext));
  }
  if (!*ctx) {
    LOG_DEBUG("http_libevent_context_init: Error ENOMEM");
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memset(*ctx, 0, sizeof(struct HttpTransportContext));

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libevent_config_init_fail) {
    free(*ctx);
    *ctx = NULL;
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
#endif
  rc = http_config_init(&(*ctx)->config);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG(
        "http_libevent_context_init: Error http_config_init failed with %d",
        (int)rc);
    free(*ctx);
    *ctx = NULL;
    return rc;
  }

  LOG_DEBUG("http_libevent_context_init: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

/* Free the transport context. */
NO_DISCARD c_abstract_http_error_t
http_libevent_context_free(struct HttpTransportContext *ctx) {
  LOG_DEBUG("http_libevent_context_free: Entering");
  if (ctx) {
    c_abstract_http_error_t rch = http_config_free(&ctx->config);
    if (rch != C_ABSTRACT_HTTP_SUCCESS) {
      free(ctx);
      return rch;
    }
    free(ctx);
  }
  LOG_DEBUG("http_libevent_context_free: Exiting");
  return C_ABSTRACT_HTTP_SUCCESS;
}

/* Apply configuration settings to the transport context. */
NO_DISCARD c_abstract_http_error_t http_libevent_config_apply(
    struct HttpTransportContext *ctx, const struct HttpConfig *config) {
  c_abstract_http_error_t rc;
  if (!ctx || !config) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if ((config->client_cert_path && !config->client_key_path) ||
      (!config->client_cert_path && config->client_key_path) ||
      (config->ca_buffer_len > 0 && !config->ca_buffer)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  ctx->config.timeout_ms = config->timeout_ms;
  ctx->config.connect_timeout_ms = config->connect_timeout_ms;
  ctx->config.read_timeout_ms = config->read_timeout_ms;
  ctx->config.write_timeout_ms = config->write_timeout_ms;
  ctx->config.verify_peer = config->verify_peer;
  ctx->config.verify_host = config->verify_host;
  ctx->config.follow_redirects = config->follow_redirects;
  ctx->config.cookie_jar = config->cookie_jar;
  ctx->config.version_mask = config->version_mask;
  ctx->config.tls_version_mask = config->tls_version_mask;

  if (config->user_agent) {
    if (ctx->config.user_agent) {
      free(ctx->config.user_agent);
      ctx->config.user_agent = NULL;
    }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libevent_config_init_fail) {
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
#endif
    rc = c_abstract_http_strdup(config->user_agent, &ctx->config.user_agent);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  } else if (ctx->config.user_agent) {
    free(ctx->config.user_agent);
    ctx->config.user_agent = NULL;
  }

  if (config->proxy_url) {
    if (ctx->config.proxy_url) {
      free(ctx->config.proxy_url);
      ctx->config.proxy_url = NULL;
    }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libevent_config_init_fail) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    } else
#endif
    {
      rc = c_abstract_http_strdup(config->proxy_url, &ctx->config.proxy_url);
    }
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  } else if (ctx->config.proxy_url) {
    free(ctx->config.proxy_url);
    ctx->config.proxy_url = NULL;
  }

  if (config->proxy_username) {
    if (ctx->config.proxy_username) {
      free(ctx->config.proxy_username);
      ctx->config.proxy_username = NULL;
    }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libevent_config_init_fail) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    } else
#endif
    {
      rc = c_abstract_http_strdup(config->proxy_username,
                                  &ctx->config.proxy_username);
    }
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  } else if (ctx->config.proxy_username) {
    free(ctx->config.proxy_username);
    ctx->config.proxy_username = NULL;
  }

  if (config->proxy_password) {
    if (ctx->config.proxy_password) {
      free(ctx->config.proxy_password);
      ctx->config.proxy_password = NULL;
    }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libevent_config_init_fail) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    } else
#endif
    {
      rc = c_abstract_http_strdup(config->proxy_password,
                                  &ctx->config.proxy_password);
    }
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  } else if (ctx->config.proxy_password) {
    free(ctx->config.proxy_password);
    ctx->config.proxy_password = NULL;
  }

  free(ctx->config.ca_path);
  ctx->config.ca_path = NULL;
  if (config->ca_path) {
    rc = c_abstract_http_strdup(config->ca_path, &ctx->config.ca_path);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

  free(ctx->config.ca_buffer);
  ctx->config.ca_buffer = NULL;
  ctx->config.ca_buffer_len = 0;
  if (config->ca_buffer && config->ca_buffer_len > 0) {
    ctx->config.ca_buffer = (unsigned char *)malloc(config->ca_buffer_len);
    if (!ctx->config.ca_buffer) {
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    memcpy(ctx->config.ca_buffer, config->ca_buffer, config->ca_buffer_len);
    ctx->config.ca_buffer_len = config->ca_buffer_len;
  }

  free(ctx->config.client_cert_path);
  ctx->config.client_cert_path = NULL;
  if (config->client_cert_path) {
    rc = c_abstract_http_strdup(config->client_cert_path,
                                &ctx->config.client_cert_path);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

  free(ctx->config.client_key_path);
  ctx->config.client_key_path = NULL;
  if (config->client_key_path) {
    rc = c_abstract_http_strdup(config->client_key_path,
                                &ctx->config.client_key_path);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

  free(ctx->config.cert_pin_sha256);
  ctx->config.cert_pin_sha256 = NULL;
  if (config->cert_pin_sha256) {
    rc = c_abstract_http_strdup(config->cert_pin_sha256,
                                &ctx->config.cert_pin_sha256);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Convert HttpMethod enum to libevent request command.
 *
 * @param[in] method HTTP method enum.
 * @param[out] out_cmd Pointer to receive libevent method command.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code on failure.
 */
NO_DISCARD static c_abstract_http_error_t get_method_cmd(enum HttpMethod method,
                                                         int *out_cmd) {
  if (!out_cmd || (int)method < 0) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  switch (method) {
  case HTTP_GET:
    *out_cmd = EVHTTP_REQ_GET;
    break;
  case HTTP_POST:
    *out_cmd = EVHTTP_REQ_POST;
    break;
  case HTTP_PUT:
    *out_cmd = EVHTTP_REQ_PUT;
    break;
  case HTTP_DELETE:
    *out_cmd = EVHTTP_REQ_DELETE;
    break;
  case HTTP_PATCH:
    *out_cmd = EVHTTP_REQ_PATCH;
    break;
  case HTTP_HEAD:
    *out_cmd = EVHTTP_REQ_HEAD;
    break;
  case HTTP_OPTIONS:
    *out_cmd = EVHTTP_REQ_OPTIONS;
    break;
  case HTTP_TRACE:
    *out_cmd = EVHTTP_REQ_TRACE;
    break;
  case HTTP_CONNECT:
    *out_cmd = EVHTTP_REQ_CONNECT;
    break;
  default:
    *out_cmd = EVHTTP_REQ_GET;
    break;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Test helper for libevent method command mapping */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_libevent_method_cmd(enum HttpMethod method, int *out_cmd);
/** @brief Test helper for libevent evbuffer operations */
NO_DISCARD c_abstract_http_error_t c_abstract_http_test_libevent_evbuffer(void);
/** @brief Test helper for libevent header edge cases */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_libevent_add_header_edge(void);

/**
 * @brief Expose get_method_cmd for testing.
 *
 * @param[in] method HTTP method.
 * @param[out] out_cmd Output command.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code on failure.
 */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_libevent_method_cmd(enum HttpMethod method, int *out_cmd) {
  return get_method_cmd(method, out_cmd);
}

/**
 * @brief Test evbuffer edge cases.
 *
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_libevent_evbuffer(void) {
  struct evbuffer buf;
  struct evbuffer buf2;
  char out[16];
  memset(&buf, 0, sizeof(buf));
  memset(&buf2, 0, sizeof(buf2));
  evbuffer_add(NULL, "a", 1);
  evbuffer_add(&buf, NULL, 1);
  evbuffer_add(&buf, "a", 0);
  evbuffer_remove(NULL, out, 1);
  evbuffer_remove(&buf, NULL, 1);
  evbuffer_remove(&buf, out, 0);
  evbuffer_remove(&buf, out, 1);
  evbuffer_get_length(NULL);

  evbuffer_add(&buf, "hello", 5);
  evbuffer_add(&buf,
               "12345678901234567890123456789012345678901234567890123456789012"
               "34567890123456789012345678901234567890123456789012345678901234"
               "567890",
               130);
  evbuffer_remove(&buf, out, 2);
  evbuffer_remove(&buf, out, 10);
  evbuffer_free_internal(&buf);

  evbuffer_add(&buf2,
               "12345678901234567890123456789012345678901234567890123456789012"
               "34567890123456789012345678901234567890123456789012345678901234"
               "567890",
               130);
  evbuffer_free_internal(&buf2);

  evhttp_make_request(NULL, NULL, 0, NULL);
  event_base_dispatch(NULL);

  event_base_free(NULL);
  event_base_loopbreak(NULL);

  {
    struct event_base base_dummy;
    struct evhttp_connection *c;
    memset(&base_dummy, 0, sizeof(base_dummy));
    c = evhttp_connection_base_new(&base_dummy, NULL, NULL, 80);
    evhttp_connection_free(c);
  }

  evhttp_connection_set_timeout(NULL, 10);
  evhttp_connection_free(NULL);

  {
    struct evhttp_request *r = (struct evhttp_request *)calloc(1, sizeof(*r));
    if (r) {
      r->output_headers.count = 1;
      r->output_headers.entries[0].key = NULL;
      r->output_headers.entries[0].val = NULL;
      evhttp_request_free(r);
    }
  }
  evhttp_request_free(NULL);
  evhttp_request_set_chunked_cb(NULL, NULL);
  evhttp_request_get_response_code(NULL);

  {
    struct event_base base_test;
    struct evhttp_connection conn_test;
    struct evhttp_request req_test;

    memset(&base_test, 0, sizeof(base_test));
    memset(&conn_test, 0, sizeof(conn_test));
    memset(&req_test, 0, sizeof(req_test));

    conn_test.base = &base_test;
    evhttp_make_request(&conn_test, &req_test, 0, NULL);
    evhttp_make_request(&conn_test, NULL, 0, NULL);
    conn_test.base = NULL;
    evhttp_make_request(&conn_test, &req_test, 0, NULL);
    conn_test.base = &base_test;

    base_test.req = NULL;
    event_base_dispatch(&base_test);

    base_test.req = &req_test;
    base_test.conn = NULL;
    base_test.loop_break = 1;
    req_test.chunk_cb = NULL;
    event_base_dispatch(&base_test);

    base_test.conn = &conn_test;
    conn_test.port = 80;
    base_test.loop_break = 0;
    req_test.chunk_cb = NULL;
    event_base_dispatch(&base_test);

    conn_test.port = 59999;
    event_base_dispatch(&base_test);
    {
      size_t hi;
      for (hi = 0; hi < req_test.input_headers.count; ++hi) {
        free(req_test.input_headers.entries[hi].key);
        free(req_test.input_headers.entries[hi].val);
      }
    }
    evbuffer_free_internal(&req_test.input_buffer);
  }

  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Test evhttp_add_header edge cases.
 *
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_libevent_add_header_edge(void) {
  struct evkeyvalq q;
  size_t i;
  memset(&q, 0, sizeof(q));
  evhttp_add_header(NULL, "k", "v");
  evhttp_add_header(&q, NULL, "v");
  evhttp_add_header(&q, "k", NULL);
  g_mock_libevent_res_init_fail = 1;
  evhttp_add_header(&q, "k", "v");
  g_mock_libevent_res_init_fail = 2;
  evhttp_add_header(&q, "k", "v");
  g_mock_libevent_res_init_fail = 0;
  for (i = 0; i < 32; i++) {
    evhttp_add_header(&q, "k", "v");
  }
  evhttp_add_header(&q, "k", "v");
  for (i = 0; i < q.count; i++) {
    free(q.entries[i].key);
    free(q.entries[i].val);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

#if defined(CAH_LIBEVENT_HAVE_MBEDTLS)
/*
 * @brief Free mbedTLS per-connection contexts attached to a libevent state.
 * @param st Active libevent request state.
 */
void cah_ev_free_mbedtls_state(struct libevent_state *st) {
  if (!st) {
    return;
  }
  if (st->mca) {
    mbedtls_x509_crt_free(st->mca);
    free(st->mca);
    st->mca = NULL;
  }
  if (st->mdrbg) {
    mbedtls_ctr_drbg_free(st->mdrbg);
    free(st->mdrbg);
    st->mdrbg = NULL;
  }
  if (st->ment) {
    mbedtls_entropy_free(st->ment);
    free(st->ment);
    st->ment = NULL;
  }
  if (st->mconf) {
    mbedtls_ssl_config_free(st->mconf);
    free(st->mconf);
    st->mconf = NULL;
  }
}
#endif

/**
 * @brief Initialize allocated HttpResponse inside libevent completion handler.
 * @param state Active libevent request state.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t
http_request_done_init_res(struct libevent_state *state) {
  c_abstract_http_error_t rc;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libevent_res_init_fail) {
    free(*state->res);
    *state->res = NULL;
    state->error_code = (int)C_ABSTRACT_HTTP_ERR_NOMEM;
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
#endif
  rc = http_response_init(*state->res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("http_request_done: Error http_response_init failed with %d",
              (int)rc);
    free(*state->res);
    *state->res = NULL;
    state->error_code = (int)rc;
    return rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Execute an enum-returning helper inside a void libevent callback.
 * @param expr Expression returning c_abstract_http_error_t.
 */
#define LIBEVENT_VOID_CB_DISPATCH(expr)                                        \
  do {                                                                         \
    c_abstract_http_error_t _ev_rc = (expr);                                   \
    if (_ev_rc != C_ABSTRACT_HTTP_SUCCESS) {                                   \
      LOG_DEBUG("libevent callback returned %d", (int)_ev_rc);                 \
    }                                                                          \
  } while (0)

/**
 * @brief Populate response status, headers, and body on request completion.
 * @param req_ev Completed evhttp_request pointer (or NULL on failure).
 * @param state Active libevent request state.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t
http_request_done_impl(struct evhttp_request *req_ev,
                       struct libevent_state *state) {
  c_abstract_http_error_t rc;
  state->done = 1;

  if (state->error_code != 0) {
    LOG_DEBUG("http_request_done: Aborted with error %d", state->error_code);
    return (c_abstract_http_error_t)state->error_code;
  }

  if (!req_ev) {
    LOG_DEBUG("http_request_done: Request failed (req_ev NULL)");
    state->error_code = ECONNREFUSED;
    return (c_abstract_http_error_t)ECONNREFUSED;
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libevent_res_alloc_fail) {
    *state->res = NULL;
  } else
#endif
  {
    *state->res = (struct HttpResponse *)calloc(1, sizeof(struct HttpResponse));
  }
  if (!*state->res) {
    LOG_DEBUG("http_request_done: Error ENOMEM allocating response");
    state->error_code = (int)C_ABSTRACT_HTTP_ERR_NOMEM;
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  rc = http_request_done_init_res(state);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  (*state->res)->status_code = evhttp_request_get_response_code(req_ev);

  {
    struct evkeyvalq *in_hdrs = evhttp_request_get_input_headers(req_ev);
#if defined(C_ABSTRACT_HTTP_TEST_OOM) &&                                       \
    !defined(C_ABSTRACT_HTTP_HAVE_REAL_LIBEVENT)
    if (in_hdrs) {
      size_t hi;
      for (hi = 0; hi < in_hdrs->count; ++hi) {
        c_abstract_http_error_t hrc =
            http_headers_add(&(*state->res)->headers, in_hdrs->entries[hi].key,
                             in_hdrs->entries[hi].val);
        if (hrc != C_ABSTRACT_HTTP_SUCCESS) {
          state->error_code = (int)hrc;
          return hrc;
        }
        if (state->ctx && state->ctx->config.cookie_jar &&
            math_cah_ev_strcasecmp(in_hdrs->entries[hi].key, "Set-Cookie") ==
                0) {
          hrc = http_cookie_jar_parse_set_cookie(state->ctx->config.cookie_jar,
                                                 in_hdrs->entries[hi].val);
          if (hrc != C_ABSTRACT_HTTP_SUCCESS) {
            state->error_code = (int)hrc;
            return hrc;
          }
        }
      }
    }
#else
    if (in_hdrs) {
      struct evkeyval *kv;
      for (kv = in_hdrs->tqh_first; kv; kv = kv->next.tqe_next) {
        c_abstract_http_error_t hrc =
            http_headers_add(&(*state->res)->headers, kv->key, kv->value);
        if (hrc != C_ABSTRACT_HTTP_SUCCESS) {
          state->error_code = (int)hrc;
          return hrc;
        }
        if (state->ctx && state->ctx->config.cookie_jar &&
            math_cah_ev_strcasecmp(kv->key, "Set-Cookie") == 0) {
          hrc = http_cookie_jar_parse_set_cookie(state->ctx->config.cookie_jar,
                                                 kv->value);
          if (hrc != C_ABSTRACT_HTTP_SUCCESS) {
            state->error_code = (int)hrc;
            return hrc;
          }
        }
      }
    }
#endif
  }

  {
    struct evbuffer *evb = evhttp_request_get_input_buffer(req_ev);
    size_t len = evbuffer_get_length(evb);
    if (len > 0) {
      char *body_char;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
      if (g_mock_libevent_body_alloc_fail) {
        body_char = NULL;
      } else
#endif
      {
        body_char = (char *)malloc(len + 1);
      }
      if (body_char) {
        evbuffer_remove(evb, body_char, len);
        body_char[len] = '\0';
        (*state->res)->body = body_char;
        (*state->res)->body_len = len;
      } else {
        LOG_DEBUG("http_request_done: Error ENOMEM allocating body");
        state->error_code = (int)C_ABSTRACT_HTTP_ERR_NOMEM;
        return C_ABSTRACT_HTTP_ERR_NOMEM;
      }
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief libevent completion callback invoked when an HTTP request finishes.
 * @param req_ev Completed evhttp_request pointer (or NULL on failure).
 * @param arg Pointer to struct libevent_state.
 */
static void http_request_done(struct evhttp_request *req_ev, void *arg) {
  struct libevent_state *state = (struct libevent_state *)arg;
  LIBEVENT_VOID_CB_DISPATCH(http_request_done_impl(req_ev, state));
}

/**
 * @brief Drain chunked evbuffer bytes and forward them to req->on_chunk.
 * @param req_ev Active evhttp_request pointer.
 * @param state Active libevent request state.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t
http_chunked_cb_impl(struct evhttp_request *req_ev,
                     struct libevent_state *state) {
  struct evbuffer *evb = evhttp_request_get_input_buffer(req_ev);
  size_t len = evbuffer_get_length(evb);

  if (len > 0 && state->req->on_chunk) {
    char *buf;
    c_abstract_http_error_t cb_rc;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libevent_body_alloc_fail) {
      buf = NULL;
    } else
#endif
    {
      buf = (char *)malloc(len);
    }
    if (!buf) {
      state->error_code = (int)C_ABSTRACT_HTTP_ERR_NOMEM;
      event_base_loopbreak(state->base);
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    evbuffer_remove(evb, buf, len);
    cb_rc = state->req->on_chunk(state->req->on_chunk_user_data, buf, len);
    if (cb_rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(buf);
      state->error_code = (int)cb_rc;
      event_base_loopbreak(state->base);
      return cb_rc;
    }
    free(buf);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief libevent chunked transfer callback trampoline.
 * @param req_ev Active evhttp_request pointer.
 * @param arg Pointer to struct libevent_state.
 */
static void http_chunked_cb(struct evhttp_request *req_ev, void *arg) {
  struct libevent_state *state = (struct libevent_state *)arg;
  LIBEVENT_VOID_CB_DISPATCH(http_chunked_cb_impl(req_ev, state));
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/**
 * @brief Expose http_chunked_cb testing helper.
 *
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_libevent_chunked_cb(void);

NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_libevent_chunked_cb(void) {
  struct libevent_state dummy_st;
  struct HttpRequest dummy_req;
  struct evhttp_request dummy_req_ev;

  memset(&dummy_st, 0, sizeof(dummy_st));
  memset(&dummy_req, 0, sizeof(dummy_req));
  memset(&dummy_req_ev, 0, sizeof(dummy_req_ev));

  dummy_st.req = &dummy_req;
  http_chunked_cb(&dummy_req_ev, &dummy_st);

  evbuffer_add(&dummy_req_ev.input_buffer, "x", 1);
  http_chunked_cb(&dummy_req_ev, &dummy_st);
  evbuffer_free_internal(&dummy_req_ev.input_buffer);

  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

/* @brief Maximum automatic redirect hops in libevent backend */
/* Maximum automatic HTTP 3xx redirect hops (see LIBEVENT_MAX_REDIRECTS). */

/* Case-insensitive ASCII string comparison for header keys. */
int math_cah_ev_strcasecmp(const char *a, const char *b) {
  unsigned char ca;
  unsigned char cb;
  while (*a && *b) {
    ca = (unsigned char)*a++;
    cb = (unsigned char)*b++;
    if (ca >= 'A' && ca <= 'Z') {
      ca = (unsigned char)(ca + ('a' - 'A'));
    }
    if (cb >= 'A' && cb <= 'Z') {
      cb = (unsigned char)(cb + ('a' - 'A'));
    }
    if (ca != cb) {
      return (int)ca - (int)cb;
    }
  }
  return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

/*
 * @brief Parse URL string into host buffer, port, path pointer, and HTTPS flag.
 * @param url Input URL string.
 * @param host Output host buffer (`host_cap` bytes).
 * @param host_cap Capacity of @p host.
 * @param out_port Output port number.
 * @param out_path Output path string pointer inside @p url or `"/"`.
 * @param out_https Set to 1 if `https://`, 0 otherwise.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD c_abstract_http_error_t
cah_ev_parse_url_parts(const char *url, char *host, size_t host_cap,
                       int *out_port, const char **out_path, int *out_https) {
  const char *p;
  const char *colon;
  const char *slash;

  if (!url || url[0] == '\0') {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  memset(host, 0, host_cap);
  *out_port = 80;
  *out_path = "/";
  *out_https = 0;

  if (strncmp(url, "https://", 8) == 0) {
    p = url + 8;
    *out_port = 443;
    *out_https = 1;
  } else if (strncmp(url, "http://", 7) == 0) {
    p = url + 7;
  } else {
    p = url;
  }

  colon = strchr(p, ':');
  slash = strchr(p, '/');
  if (colon && (!slash || colon < slash)) {
    size_t len = (size_t)(colon - p);
    if (len < host_cap) {
      memcpy(host, p, len);
      host[len] = '\0';
    }
    *out_port = atoi(colon + 1);
    if (slash) {
      *out_path = slash;
    }
  } else if (slash) {
    size_t len = (size_t)(slash - p);
    if (len < host_cap) {
      memcpy(host, p, len);
      host[len] = '\0';
    }
    *out_path = slash;
  } else {
    size_t len = strlen(p);
    if (len < host_cap) {
      memcpy(host, p, len);
      host[len] = '\0';
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Build Basic Proxy-Authorization header value ("Basic <base64>").
 * @param user Proxy username.
 * @param pass Optional proxy password.
 * @param out_val Newly allocated header string.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
ev_build_proxy_auth(const char *user, const char *pass, char **out_val) {
  const char *pw = pass ? pass : "";
  size_t ulen = strlen(user);
  size_t plen = strlen(pw);
  char *raw;
  char *b64 = NULL;
  size_t b64_len = 0;
  char *hdr;
  c_abstract_http_error_t rc;

  raw = (char *)malloc(ulen + 1 + plen + 1);
  if (!raw) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memcpy(raw, user, ulen);
  raw[ulen] = ':';
  memcpy(raw + ulen + 1, pw, plen);
  raw[ulen + 1 + plen] = '\0';
  rc = base64_encode((const unsigned char *)raw, ulen + 1 + plen, &b64,
                     &b64_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(raw);
    return rc;
  }
  free(raw);
  hdr = (char *)malloc(6 + b64_len + 1);
  if (!hdr) {
    free(b64);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memcpy(hdr, "Basic ", 6);
  memcpy(hdr + 6, b64, b64_len + 1);
  free(b64);
  *out_val = hdr;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Create an `evhttp_connection` (plaintext or TLS bufferevent).
 * @param ctx Transport context.
 * @param base Active `event_base`.
 * @param dial_host Target host or proxy host.
 * @param dial_port Target port or proxy port.
 * @param is_https Non-zero when TLS `bufferevent_openssl_socket_new` is needed.
 * @param sni_host Origin SNI hostname.
 * @param state Active libevent request state receiving TLS allocations.
 * @param out_conn Output connection handle.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD static c_abstract_http_error_t ev_open_connection(
    const struct HttpTransportContext *ctx, struct event_base *base,
    const char *dial_host, int dial_port, int is_https, const char *sni_host,
    struct libevent_state *state, struct evhttp_connection **out_conn) {
  struct evhttp_connection *conn = NULL;
  (void)sni_host;
#if !defined(CAH_LIBEVENT_HAVE_MBEDTLS)
  (void)state;
#endif

  if (is_https) {
    if (ctx->config.tls_version_mask != 0 &&
        (ctx->config.tls_version_mask & (unsigned int)HTTP_TLS_VERSION_ANY) ==
            0) {
      return C_ABSTRACT_HTTP_ERR_NOTSUP;
    }
#if defined(C_ABSTRACT_HTTP_TEST_OOM) &&                                       \
    !defined(C_ABSTRACT_HTTP_HAVE_REAL_LIBEVENT)
    {
      struct bufferevent *bev = bufferevent_openssl_socket_new(
          base, -1, NULL, BUFFEREVENT_SSL_CONNECTING, BEV_OPT_CLOSE_ON_FREE);
      if (!bev) {
        return C_ABSTRACT_HTTP_ERR_NOMEM;
      }
      conn = evhttp_connection_base_bufferevent_new(base, NULL, bev, dial_host,
                                                    (unsigned short)dial_port);
      if (!conn) {
        bufferevent_free(bev);
        return C_ABSTRACT_HTTP_ERR_NOMEM;
      }
    }
#elif defined(CAH_LIBEVENT_HAVE_OPENSSL)
    {
      SSL_CTX *ssl_ctx = SSL_CTX_new(TLS_client_method());
      SSL *ssl;
      struct bufferevent *bev;
      if (!ssl_ctx) {
        return C_ABSTRACT_HTTP_ERR_IO;
      }
      SSL_CTX_set_verify(
          ssl_ctx, ctx->config.verify_peer ? SSL_VERIFY_PEER : SSL_VERIFY_NONE,
          NULL);
      if (ctx->config.ca_path) {
        if (SSL_CTX_load_verify_locations(ssl_ctx, ctx->config.ca_path, NULL) !=
            1) {
          SSL_CTX_free(ssl_ctx);
          return C_ABSTRACT_HTTP_ERR_ACCES;
        }
      } else if (ctx->config.verify_peer) {
        SSL_CTX_set_default_verify_paths(ssl_ctx);
      }
      if (ctx->config.client_cert_path && ctx->config.client_key_path) {
        if (SSL_CTX_use_certificate_chain_file(
                ssl_ctx, ctx->config.client_cert_path) != 1 ||
            SSL_CTX_use_PrivateKey_file(ssl_ctx, ctx->config.client_key_path,
                                        SSL_FILETYPE_PEM) != 1) {
          SSL_CTX_free(ssl_ctx);
          return C_ABSTRACT_HTTP_ERR_ACCES;
        }
      }
      ssl = SSL_new(ssl_ctx);
      SSL_CTX_free(ssl_ctx);
      if (!ssl) {
        return C_ABSTRACT_HTTP_ERR_IO;
      }
      if (sni_host && sni_host[0] != '\0') {
        if (SSL_set_tlsext_host_name(ssl, sni_host) != 1) {
          LOG_DEBUG("ev_open_connection: SSL_set_tlsext_host_name failed");
        }
      }
      bev = bufferevent_openssl_socket_new(
          base, -1, ssl, BUFFEREVENT_SSL_CONNECTING, BEV_OPT_CLOSE_ON_FREE);
      if (!bev) {
        SSL_free(ssl);
        return C_ABSTRACT_HTTP_ERR_NOMEM;
      }
      conn = evhttp_connection_base_bufferevent_new(base, NULL, bev, dial_host,
                                                    (unsigned short)dial_port);
      if (!conn) {
        bufferevent_free(bev);
        return C_ABSTRACT_HTTP_ERR_NOMEM;
      }
    }
#elif defined(CAH_LIBEVENT_HAVE_MBEDTLS)
    {
      mbedtls_ssl_config *mconf =
          (mbedtls_ssl_config *)calloc(1, sizeof(*mconf));
      mbedtls_entropy_context *ment =
          (mbedtls_entropy_context *)calloc(1, sizeof(*ment));
      mbedtls_ctr_drbg_context *mdrbg =
          (mbedtls_ctr_drbg_context *)calloc(1, sizeof(*mdrbg));
      mbedtls_x509_crt *mca = NULL;
      mbedtls_dyncontext *mdyn = NULL;
      struct bufferevent *bev = NULL;
      int inited = 0;
      int ca_inited = 0;
      c_abstract_http_error_t mrc = C_ABSTRACT_HTTP_SUCCESS;

      if (!mconf || !ment || !mdrbg) {
        mrc = C_ABSTRACT_HTTP_ERR_NOMEM;
        goto cleanup;
      }
      mbedtls_ssl_config_init(mconf);
      mbedtls_entropy_init(ment);
      mbedtls_ctr_drbg_init(mdrbg);
      inited = 1;
      if (mbedtls_ctr_drbg_seed(mdrbg, mbedtls_entropy_func, ment, NULL, 0) !=
              0 ||
          mbedtls_ssl_config_defaults(mconf, MBEDTLS_SSL_IS_CLIENT,
                                      MBEDTLS_SSL_TRANSPORT_STREAM,
                                      MBEDTLS_SSL_PRESET_DEFAULT) != 0) {
        mrc = C_ABSTRACT_HTTP_ERR_IO;
        goto cleanup;
      }
      mbedtls_ssl_conf_authmode(mconf, ctx->config.verify_peer
                                           ? MBEDTLS_SSL_VERIFY_REQUIRED
                                           : MBEDTLS_SSL_VERIFY_NONE);
      mbedtls_ssl_conf_rng(mconf, mbedtls_ctr_drbg_random, mdrbg);
      if (ctx->config.ca_path) {
        mca = (mbedtls_x509_crt *)calloc(1, sizeof(*mca));
        if (!mca) {
          mrc = C_ABSTRACT_HTTP_ERR_NOMEM;
          goto cleanup;
        }
        mbedtls_x509_crt_init(mca);
        ca_inited = 1;
        if (mbedtls_x509_crt_parse_file(mca, ctx->config.ca_path) < 0) {
          mrc = C_ABSTRACT_HTTP_ERR_ACCES;
          goto cleanup;
        }
        mbedtls_ssl_conf_ca_chain(mconf, mca, NULL);
      }
      mdyn = bufferevent_mbedtls_dyncontext_new(mconf);
      if (!mdyn) {
        mrc = C_ABSTRACT_HTTP_ERR_NOMEM;
        goto cleanup;
      }
      if (sni_host && sni_host[0] != '\0') {
        mbedtls_ssl_set_hostname(mdyn, sni_host);
      }
      bev = bufferevent_mbedtls_socket_new(
          base, -1, mdyn, BUFFEREVENT_SSL_CONNECTING, BEV_OPT_CLOSE_ON_FREE);
      if (!bev) {
        bufferevent_mbedtls_dyncontext_free(mdyn);
        mrc = C_ABSTRACT_HTTP_ERR_NOMEM;
        goto cleanup;
      }
      conn = evhttp_connection_base_bufferevent_new(base, NULL, bev, dial_host,
                                                    (unsigned short)dial_port);
      if (!conn) {
        bufferevent_free(bev);
        mrc = C_ABSTRACT_HTTP_ERR_NOMEM;
        goto cleanup;
      }
      state->mconf = mconf;
      state->ment = ment;
      state->mdrbg = mdrbg;
      state->mca = mca;
      mconf = NULL;
      ment = NULL;
      mdrbg = NULL;
      mca = NULL;

    cleanup:
      if (mca) {
        if (ca_inited) {
          mbedtls_x509_crt_free(mca);
        }
        free(mca);
      }
      if (inited) {
        if (mdrbg) {
          mbedtls_ctr_drbg_free(mdrbg);
        }
        if (ment) {
          mbedtls_entropy_free(ment);
        }
        if (mconf) {
          mbedtls_ssl_config_free(mconf);
        }
      }
      free(mdrbg);
      free(ment);
      free(mconf);
      if (mrc != C_ABSTRACT_HTTP_SUCCESS) {
        return mrc;
      }
    }
#else
    return C_ABSTRACT_HTTP_ERR_NOTSUP;
#endif
  } else {
    conn = evhttp_connection_base_new(base, NULL, dial_host,
                                      (unsigned short)dial_port);
    if (!conn) {
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
  }

  {
    long eff_ms = ctx->config.timeout_ms;
    if (eff_ms <= 0 && ctx->config.connect_timeout_ms > eff_ms) {
      eff_ms = ctx->config.connect_timeout_ms;
    }
    if (eff_ms <= 0 && ctx->config.read_timeout_ms > eff_ms) {
      eff_ms = ctx->config.read_timeout_ms;
    }
    if (eff_ms <= 0 && ctx->config.write_timeout_ms > eff_ms) {
      eff_ms = ctx->config.write_timeout_ms;
    }
    if (eff_ms > 0) {
      int tsec = (int)((eff_ms + 999L) / 1000L);
      evhttp_connection_set_timeout(conn, tsec);
    }
  }
  *out_conn = conn;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Submit an `HttpRequest` onto an `event_base` (`state->conn` +
 * `req_ev`).
 * @param ctx Transport context.
 * @param base Active `event_base`.
 * @param req Effective HTTP request.
 * @param state Initialized `libevent_state` (`state->req` and `state->res`
 * set).
 * @param out_req_ev Output `evhttp_request` pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t cah_ev_submit_request_on_base(
    const struct HttpTransportContext *ctx, struct event_base *base,
    const struct HttpRequest *req, struct libevent_state *state,
    struct evhttp_request **out_req_ev) {
  char host[256];
  char proxy_host[256];
  int port = 80;
  int proxy_port = 80;
  const char *path = "/";
  const char *proxy_path = "/";
  int is_https = 0;
  int proxy_https = 0;
  const char *dial_host = NULL;
  int dial_port = 0;
  const char *req_uri = NULL;
  struct evhttp_request *req_ev = NULL;
  struct evkeyvalq *output_headers = NULL;
  int method_cmd = 0;
  int has_ua = 0;
  int has_cookie = 0;
  int has_clen = 0;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  state->ctx = ctx;
  rc = cah_ev_parse_url_parts(req->url, host, sizeof(host), &port, &path,
                              &is_https);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (ctx->config.proxy_url && !is_https) {
    rc = cah_ev_parse_url_parts(ctx->config.proxy_url, proxy_host,
                                sizeof(proxy_host), &proxy_port, &proxy_path,
                                &proxy_https);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    if (proxy_https && proxy_path) {
      LOG_DEBUG("cah_ev_submit_request_on_base: proxy %s", proxy_host);
    }
    dial_host = proxy_host;
    dial_port = proxy_port;
    req_uri = req->url;
  } else {
    dial_host = host;
    dial_port = port;
    req_uri = path;
  }

  state->base = base;
  rc = ev_open_connection(ctx, base, dial_host, dial_port, is_https, host,
                          state, &state->conn);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  req_ev = evhttp_request_new(http_request_done, state);
  if (!req_ev) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  if (req->on_chunk) {
    evhttp_request_set_chunked_cb(req_ev, http_chunked_cb);
  }

  output_headers = evhttp_request_get_output_headers(req_ev);
  if (evhttp_add_header(output_headers, "Host", host) != 0) {
    LOG_DEBUG("cah_ev_submit_request_on_base: Host header add failed");
  }
  if (evhttp_add_header(output_headers, "Connection", "close") != 0) {
    LOG_DEBUG("cah_ev_submit_request_on_base: Connection header add failed");
  }

  if (req->headers.count > 0) {
    size_t i;
    for (i = 0; i < req->headers.count; i++) {
      if (math_cah_ev_strcasecmp(req->headers.headers[i].key, "User-Agent") ==
          0) {
        has_ua = 1;
      } else if (math_cah_ev_strcasecmp(req->headers.headers[i].key,
                                        "Cookie") == 0) {
        has_cookie = 1;
      } else if (math_cah_ev_strcasecmp(req->headers.headers[i].key,
                                        "Content-Length") == 0) {
        has_clen = 1;
      }
      if (evhttp_add_header(output_headers, req->headers.headers[i].key,
                            req->headers.headers[i].value) != 0) {
        LOG_DEBUG("cah_ev_submit_request_on_base: custom header add failed");
      }
    }
  }
  if (!has_ua && ctx->config.user_agent) {
    if (evhttp_add_header(output_headers, "User-Agent",
                          ctx->config.user_agent) != 0) {
      LOG_DEBUG("cah_ev_submit_request_on_base: User-Agent add failed");
    }
  }
  if (!has_cookie && ctx->config.cookie_jar) {
    char *cookie_hdr = NULL;
    rc = http_cookie_jar_build_header(ctx->config.cookie_jar, req->url,
                                      &cookie_hdr);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    if (cookie_hdr) {
      if (evhttp_add_header(output_headers, "Cookie", cookie_hdr) != 0) {
        LOG_DEBUG("cah_ev_submit_request_on_base: Cookie add failed");
      }
      free(cookie_hdr);
    }
  }
  if (!has_clen && req->read_chunk && req->expected_body_len > 0) {
    char clen_buf[32];
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
    sprintf_s(clen_buf, sizeof(clen_buf), "%lu",
              (unsigned long)req->expected_body_len);
#else
    c89stringutils_snprintf(clen_buf, sizeof(clen_buf), "%lu",
                            (unsigned long)req->expected_body_len);
#endif
    if (evhttp_add_header(output_headers, "Content-Length", clen_buf) != 0) {
      LOG_DEBUG("cah_ev_submit_request_on_base: Content-Length add failed");
    }
  }
  if (ctx->config.proxy_url && ctx->config.proxy_username) {
    char *auth_val = NULL;
    rc = ev_build_proxy_auth(ctx->config.proxy_username,
                             ctx->config.proxy_password, &auth_val);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    if (evhttp_add_header(output_headers, "Proxy-Authorization", auth_val) !=
        0) {
      LOG_DEBUG(
          "cah_ev_submit_request_on_base: Proxy-Authorization add failed");
    }
    free(auth_val);
  }

  if (req->body && req->body_len > 0) {
    struct evbuffer *evb = evhttp_request_get_output_buffer(req_ev);
    if (evbuffer_add(evb, req->body, req->body_len) != 0) {
      LOG_DEBUG("cah_ev_submit_request_on_base: evbuffer_add failed");
    }
  } else if (req->read_chunk) {
    struct evbuffer *evb = evhttp_request_get_output_buffer(req_ev);
    char buf[4096];
    size_t read_bytes = 0;
    for (;;) {
      rc = req->read_chunk(req->read_chunk_user_data, buf, sizeof(buf),
                           &read_bytes);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      if (read_bytes == 0) {
        break;
      }
      if (evbuffer_add(evb, buf, read_bytes) != 0) {
        LOG_DEBUG("cah_ev_submit_request_on_base: chunk evbuffer_add failed");
      }
    }
  }

  rc = get_method_cmd(req->method, &method_cmd);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (evhttp_make_request(state->conn, req_ev,
#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_LIBEVENT)
                          (enum evhttp_cmd_type)method_cmd,
#else
                          method_cmd,
#endif
                          req_uri) != 0) {
#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_LIBEVENT)
    req_ev = NULL;
#endif
    rc = (c_abstract_http_error_t)ECONNREFUSED;
    goto cleanup;
  }

  *out_req_ev = req_ev;
  return C_ABSTRACT_HTTP_SUCCESS;

cleanup:
  if (req_ev) {
    evhttp_request_free(req_ev);
  }
  if (state->conn) {
    evhttp_connection_free(state->conn);
    state->conn = NULL;
  }
#if defined(CAH_LIBEVENT_HAVE_MBEDTLS)
  cah_ev_free_mbedtls_state(state);
#endif
  return rc;
}
