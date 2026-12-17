/**
 * @file http_libuv.c
 * @brief libuv TCP transport lifecycle, configuration, and stream/resolver
 * event callbacks.
 */

/* clang-format off */
#include "http_libuv_codec.h"
#include "http_libuv_internal.h"
/* clang-format on */

/** @brief Reference count of global libuv initializations */
static int libuv_global_init_count = 0;

/**
 * @brief Initialize global libuv environment.
 *
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code on failure.
 */
NO_DISCARD c_abstract_http_error_t http_libuv_global_init(void) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libuv_global_init_fail) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  libuv_global_init_count++;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Clean up global libuv environment.
 *
 * @return C_ABSTRACT_HTTP_SUCCESS on success.
 */
NO_DISCARD c_abstract_http_error_t http_libuv_global_cleanup(void) {
  if (libuv_global_init_count > 0) {
    libuv_global_init_count--;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/* Create a new libuv-backed transport context. */
NO_DISCARD c_abstract_http_error_t
http_libuv_context_init(struct HttpTransportContext **ctx) {
  c_abstract_http_error_t rc;
  LOG_DEBUG("http_libuv_context_init: Entering");
  if (!ctx) {
    LOG_DEBUG("http_libuv_context_init: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libuv_context_init_fail) {
    *ctx = NULL;
  } else
#endif
  {
    *ctx = (struct HttpTransportContext *)malloc(
        sizeof(struct HttpTransportContext));
  }
  if (!*ctx) {
    LOG_DEBUG("http_libuv_context_init: Error ENOMEM");
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memset(*ctx, 0, sizeof(struct HttpTransportContext));

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libuv_config_init_fail) {
    free(*ctx);
    *ctx = NULL;
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
#endif
  rc = http_config_init(&(*ctx)->config);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("http_libuv_context_init: Error http_config_init failed with %d",
              (int)rc);
    free(*ctx);
    *ctx = NULL;
    return rc;
  }

  LOG_DEBUG("http_libuv_context_init: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

/* Free the transport context. */
NO_DISCARD c_abstract_http_error_t
http_libuv_context_free(struct HttpTransportContext *ctx) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  LOG_DEBUG("http_libuv_context_free: Entering");
  if (ctx) {
    c_abstract_http_error_t prc = C_ABSTRACT_HTTP_SUCCESS;
    rc = http_config_free(&ctx->config);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto uv_free_pool;
    }
  uv_free_pool:;
    prc = cah_uv_pool_clear(ctx);
    if (prc != C_ABSTRACT_HTTP_SUCCESS) {
      free(ctx);
      return (rc != C_ABSTRACT_HTTP_SUCCESS) ? rc : prc;
    }
    free(ctx);
  }
  LOG_DEBUG("http_libuv_context_free: Exiting");
  return rc;
}

/* Apply configuration to the transport context. */
NO_DISCARD c_abstract_http_error_t http_libuv_config_apply(
    struct HttpTransportContext *ctx, const struct HttpConfig *config) {
  c_abstract_http_error_t rc;
  LOG_DEBUG("http_libuv_config_apply: Entering");
  if (!ctx || !config) {
    LOG_DEBUG("http_libuv_config_apply: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (config->tls_version_mask != 0 &&
      (config->tls_version_mask & (unsigned int)HTTP_TLS_VERSION_ANY) == 0) {
    return C_ABSTRACT_HTTP_ERR_NOTSUP;
  }
  if (config->proxy_url && strstr(config->proxy_url, "://") != NULL &&
      strncmp(config->proxy_url, "http://", 7) != 0 &&
      strncmp(config->proxy_url, "socks5://", 9) != 0 &&
      strncmp(config->proxy_url, "socks5h://", 10) != 0) {
    return C_ABSTRACT_HTTP_ERR_NOTSUP;
  }
  if ((config->client_cert_path && !config->client_key_path) ||
      (!config->client_cert_path && config->client_key_path) ||
      (config->ca_buffer_len > 0 && !config->ca_buffer)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  if (!config->keep_alive_enabled ||
      ctx->config.verify_peer != config->verify_peer ||
      ctx->config.verify_host != config->verify_host ||
      ctx->config.tls_version_mask != config->tls_version_mask ||
      ctx->config.ca_buffer_len != config->ca_buffer_len ||
      !math_cah_uv_opt_streq(ctx->config.ca_path, config->ca_path) ||
      !math_cah_uv_opt_streq(ctx->config.client_cert_path,
                             config->client_cert_path) ||
      !math_cah_uv_opt_streq(ctx->config.cert_pin_sha256,
                             config->cert_pin_sha256)) {
    rc = cah_uv_pool_clear(ctx);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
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

  free(ctx->config.ca_path);
  ctx->config.ca_path = NULL;
  if (config->ca_path) {
    rc = c_abstract_http_strdup(config->ca_path, &ctx->config.ca_path);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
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

  free(ctx->config.user_agent);
  ctx->config.user_agent = NULL;
  if (config->user_agent) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libuv_config_init_fail) {
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
#endif
    rc = c_abstract_http_strdup(config->user_agent, &ctx->config.user_agent);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

  free(ctx->config.proxy_url);
  ctx->config.proxy_url = NULL;
  if (config->proxy_url) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libuv_config_init_fail) {
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
#endif
    rc = c_abstract_http_strdup(config->proxy_url, &ctx->config.proxy_url);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

  free(ctx->config.proxy_username);
  ctx->config.proxy_username = NULL;
  if (config->proxy_username) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libuv_config_init_fail) {
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
#endif
    rc = c_abstract_http_strdup(config->proxy_username,
                                &ctx->config.proxy_username);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

  free(ctx->config.proxy_password);
  ctx->config.proxy_password = NULL;
  if (config->proxy_password) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libuv_config_init_fail) {
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
#endif
    rc = c_abstract_http_strdup(config->proxy_password,
                                &ctx->config.proxy_password);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

  ctx->config.keep_alive_enabled = config->keep_alive_enabled;
  ctx->config.keep_alive_idle_ms = config->keep_alive_idle_ms;
  ctx->config.max_idle_conns = config->max_idle_conns;

  LOG_DEBUG("http_libuv_config_apply: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Convert HttpMethod enum to string.
 *
 * @param[in] method HTTP method enum.
 * @param[out] out_str Pointer to receive string constant.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code on failure.
 */
NO_DISCARD c_abstract_http_error_t cah_uv_get_method_str(enum HttpMethod method,
                                                         const char **out_str) {
  if (!out_str) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  switch ((int)method) {
  case HTTP_GET:
    *out_str = "GET";
    break;
  case HTTP_POST:
    *out_str = "POST";
    break;
  case HTTP_PUT:
    *out_str = "PUT";
    break;
  case HTTP_DELETE:
    *out_str = "DELETE";
    break;
  case HTTP_PATCH:
    *out_str = "PATCH";
    break;
  case HTTP_HEAD:
    *out_str = "HEAD";
    break;
  case HTTP_OPTIONS:
    *out_str = "OPTIONS";
    break;
  case HTTP_TRACE:
    *out_str = "TRACE";
    break;
  case HTTP_QUERY:
    *out_str = "QUERY";
    break;
  case HTTP_CONNECT:
    *out_str = "CONNECT";
    break;
  default:
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Fault-injection flag for pooled libuv connection teardown */
int g_cah_mock_uv_pool_close_fail = 0;

/** @brief Expose cah_uv_get_method_str for testing */
NO_DISCARD c_abstract_http_error_t c_abstract_http_test_libuv_method_str(
    enum HttpMethod method, const char **out_str);
/** @brief Expose libuv helpers for testing */
NO_DISCARD c_abstract_http_error_t c_abstract_http_test_libuv_helpers(void);
/** @brief Configure scripted SOCKS5 mock reply bytes for libuv tests */
NO_DISCARD c_abstract_http_error_t c_abstract_http_test_set_libuv_socks_reply(
    const unsigned char *data, size_t len, int send_eof);
/** @brief Configure pooled connection teardown fault injection for libuv */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_set_libuv_pool_close_fail(int fail);

/**
 * @brief Expose cah_uv_get_method_str for testing.
 *
 * @param[in] method Method enum.
 * @param[out] out_str Output string.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code on failure.
 */
NO_DISCARD c_abstract_http_error_t c_abstract_http_test_libuv_method_str(
    enum HttpMethod method, const char **out_str) {
  return cah_uv_get_method_str(method, out_str);
}

/**
 * @brief Configure scripted SOCKS5 reply bytes for libuv mock tests.
 * @param data Canned SOCKS5 wire reply bytes (or NULL for default).
 * @param len Byte length of @p data.
 * @param send_eof Non-zero to emit UV_EOF if handshake stalls.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD c_abstract_http_error_t c_abstract_http_test_set_libuv_socks_reply(
    const unsigned char *data, size_t len, int send_eof) {
#if !defined(C_ABSTRACT_HTTP_HAVE_REAL_LIBUV)
  s_mock_uv_socks_reply = data;
  s_mock_uv_socks_reply_len = len;
  s_mock_uv_socks_eof = send_eof;
#else
  if (data || len || send_eof) {
  }
#endif
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Configure pooled connection teardown fault injection for libuv tests.
 * @param fail Non-zero to fail pooled connection close.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_set_libuv_pool_close_fail(int fail) {
  g_cah_mock_uv_pool_close_fail = fail;
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

/*
 * @brief Handle closing callback.
 *
 * @param[in] handle Handle.
 */
void cah_libuv_on_close(uv_handle_t *handle) {
  if (handle) {
  }
}

/*
 * @brief Finish libuv operation and clean up handles.
 *
 * @param[in,out] state State pointer.
 * @param[in] error Error code.
 * @return Error enum matching error.
 */
NO_DISCARD c_abstract_http_error_t
cah_libuv_finish(struct libuv_state *state, c_abstract_http_error_t error) {
  uv_loop_t *target_loop =
      state->active_loop ? state->active_loop : &state->loop;
  uv_tcp_t *sock_ptr =
      state->active_socket ? state->active_socket : &state->socket;
  if (state->done) {
    return error;
  }
  state->done = 1;
  state->error_code = (int)error;

  LOG_DEBUG("cah_libuv_finish: Finished with error=%d", (int)error);

  if (state->resolving) {
    uv_cancel((uv_req_t *)&state->resolver);
    state->resolving = 0;
  }

  free(state->socks_host);
  state->socks_host = NULL;

  if (state->has_timer) {
    uv_timer_stop(&state->timer);
    uv_close((uv_handle_t *)&state->timer, cah_libuv_on_close);
    state->has_timer = 0;
  }

  if (state->keep_socket_open) {
    uv_read_stop((uv_stream_t *)sock_ptr);
    if (state->stop_loop_on_done || !state->active_loop) {
      uv_stop(target_loop);
    }
  } else if (state->has_socket) {
    uv_close((uv_handle_t *)sock_ptr, cah_libuv_on_close);
    state->has_socket = 0;
  }
  return error;
}

/*
 * @brief Timeout handler for libuv request.
 *
 * @param[in] handle Timer handle.
 */
void cah_libuv_on_timeout(uv_timer_t *handle) {
  struct libuv_state *state = (struct libuv_state *)handle->data;
  LIBUV_VOID_CB_DISPATCH(cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_TIMEOUT));
}

/*
 * @brief Memory allocation callback for incoming libuv data.
 *
 * @param[in] handle Handle.
 * @param[in] suggested_size Suggested allocation size.
 * @param[out] buf Buffer structure to populate.
 */
void cah_libuv_alloc_cb(uv_handle_t *handle, size_t suggested_size,
                        uv_buf_t *buf) {
  struct libuv_state *state = (struct libuv_state *)handle->data;
  size_t needed = suggested_size > 4096U ? suggested_size : 4096U;
  size_t avail;

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libuv_alloc_fail == 1 ||
      (g_mock_libuv_alloc_fail == 2 && state->res_len > 0)) {
    buf->base = NULL;
    buf->len = 0;
    return;
  }
#endif

  if (!state->res_buf || state->res_len + 1U + needed > state->res_cap) {
    size_t new_cap = state->res_cap == 0U ? 8192U : state->res_cap * 2U;
    char *new_buf;
    while (new_cap < state->res_len + 1U + needed) {
      new_cap *= 2U;
    }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libuv_alloc_fail == 3) {
      new_buf = NULL;
    } else
#endif
    {
      new_buf = (char *)realloc(state->res_buf, new_cap);
    }
    if (!new_buf) {
      LOG_DEBUG("cah_libuv_alloc_cb: Error ENOMEM reallocating buffer");
      buf->base = NULL;
      buf->len = 0;
      return;
    }
    state->res_buf = new_buf;
    state->res_cap = new_cap;
  }

  avail = state->res_cap - state->res_len - 1U;
  buf->base = state->res_buf + state->res_len;
#ifdef _WIN32
  buf->len = (ULONG)avail;
#else
  buf->len = avail;
#endif
}

/**
 * @brief Check whether a keep-alive HTTP/1.1 response has reached end-of-body.
 * @param state Active libuv state.
 * @return 1 if complete without waiting for EOF, 0 otherwise.
 */
static int math_uv_ka_body_complete(const struct libuv_state *state) {
  const struct HttpResponse *r;
  if (!state->headers_parsed || !state->res || !*state->res) {
    return 0;
  }
  r = *state->res;
  if (state->req->method == HTTP_HEAD || r->status_code == 204 ||
      r->status_code == 304) {
    return 1;
  }
  if (state->has_content_length) {
    size_t got = state->req->on_chunk ? state->streamed_body_len : r->body_len;
    return got >= state->content_length ? 1 : 0;
  }
  if (state->is_chunked && state->res_len >= state->hdr_len + 5U) {
    const char *endp = state->res_buf + state->res_len - 5U;
    if (memcmp(endp, "0\r\n\r\n", 5U) == 0) {
      return 1;
    }
  }
  return 0;
}

/**
 * @brief Finalize a keep-alive response once framing is complete.
 * @param state Active libuv state.
 * @return C_ABSTRACT_HTTP_SUCCESS or chunked decode error.
 */
NO_DISCARD static c_abstract_http_error_t
uv_complete_keep_alive_read(struct libuv_state *state) {
  if (state->is_chunked && *state->res && state->res_len >= state->hdr_len) {
    c_abstract_http_error_t d_rc = cah_uv_decode_chunked_body(
        state->res_buf + state->hdr_len, state->res_len - state->hdr_len,
        state->req, *state->res);
    if (d_rc != C_ABSTRACT_HTTP_SUCCESS) {
      return cah_libuv_finish(state, d_rc);
    }
  }
  if (!state->peer_conn_close) {
    state->keep_socket_open = 1;
  }
  return cah_libuv_finish(state, C_ABSTRACT_HTTP_SUCCESS);
}

/**
 * @brief Internal read handler returning c_abstract_http_error_t.
 * @param state Active libuv request state.
 * @param nread Bytes read or negative UV status code.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t
libuv_on_read_impl(struct libuv_state *state, ssize_t nread) {
  if (state->done) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (nread < 0) {
    if (nread == UV_ENOBUFS) {
      return cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_NOMEM);
    } else if (nread != UV_EOF) {
      LOG_DEBUG("cah_libuv_on_read: Connection error, nread=%ld", (long)nread);
      return cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_CONNREFUSED);
    } else if (state->socks_phase != 0) {
      return cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_IO);
    } else {
      if (!state->headers_parsed) {
        c_abstract_http_error_t p_rc = cah_uv_parse_headers(state);
        if (p_rc != C_ABSTRACT_HTTP_SUCCESS) {
          LOG_DEBUG("cah_libuv_on_read: cah_uv_parse_headers failed %d",
                    (int)p_rc);
          LIBUV_VOID_CB_DISPATCH(
              cah_libuv_finish(state, C_ABSTRACT_HTTP_SUCCESS));
          return p_rc;
        }
        if (!state->headers_parsed && state->keep_alive_candidate) {
          return cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_IO);
        }
      }
      if (state->is_chunked && *state->res &&
          state->res_len >= state->hdr_len) {
        c_abstract_http_error_t d_rc = cah_uv_decode_chunked_body(
            state->res_buf + state->hdr_len, state->res_len - state->hdr_len,
            state->req, *state->res);
        if (d_rc != C_ABSTRACT_HTTP_SUCCESS) {
          return cah_libuv_finish(state, d_rc);
        }
      }
      return cah_libuv_finish(state, C_ABSTRACT_HTTP_SUCCESS);
    }
  }

  if (!state->res_buf) {
    return cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_NOMEM);
  }

  state->res_len += (size_t)nread;
  state->res_buf[state->res_len] = '\0';

  if (state->socks_phase != 0) {
    return cah_uv_socks5_step(state);
  }

  if (!state->headers_parsed) {
    c_abstract_http_error_t p_rc = cah_uv_parse_headers(state);
    if (p_rc != C_ABSTRACT_HTTP_SUCCESS) {
      LOG_DEBUG("cah_libuv_on_read: cah_uv_parse_headers failed %d", (int)p_rc);
      return p_rc;
    }
  } else if (state->is_chunked) {
    if (state->keep_alive_candidate && math_uv_ka_body_complete(state)) {
      return uv_complete_keep_alive_read(state);
    }
    return C_ABSTRACT_HTTP_SUCCESS;
  } else if (state->req->on_chunk) {
    c_abstract_http_error_t chunk_rc;
    chunk_rc = state->req->on_chunk(
        state->req->on_chunk_user_data,
        state->res_buf + state->res_len - (size_t)nread, (size_t)nread);
    if (chunk_rc != C_ABSTRACT_HTTP_SUCCESS) {
      LOG_DEBUG("cah_libuv_on_read: Error on_chunk failed %d", (int)chunk_rc);
      LIBUV_VOID_CB_DISPATCH(
          cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_CANCELED));
      return chunk_rc;
    }
    state->streamed_body_len += (size_t)nread;
    state->res_len -= (size_t)nread;
  } else {
    struct HttpResponse *r = *state->res;
    char *new_body;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libuv_body_alloc_fail || g_mock_libuv_body_realloc_fail) {
      new_body = NULL;
    } else
#endif
    {
      new_body = (char *)realloc(r->body, r->body_len + (size_t)nread + 1);
    }
    if (!new_body) {
      LOG_DEBUG("cah_libuv_on_read: Error ENOMEM reallocating body");
      return cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_NOMEM);
    }
    memcpy(new_body + r->body_len,
           state->res_buf + state->res_len - (size_t)nread, (size_t)nread);
    r->body = new_body;
    r->body_len += (size_t)nread;
    ((char *)r->body)[r->body_len] = '\0';
  }
  if (state->keep_alive_candidate && !state->done &&
      math_uv_ka_body_complete(state)) {
    return uv_complete_keep_alive_read(state);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief libuv stream read completion callback.
 * @param stream Active uv_stream_t handle.
 * @param nread Number of bytes read or negative UV error code.
 * @param buf Buffer descriptor.
 */
void cah_libuv_on_read(uv_stream_t *stream, ssize_t nread,
                       const uv_buf_t *buf) {
  struct libuv_state *state = (struct libuv_state *)stream->data;
  if (buf) {
  }
  LIBUV_VOID_CB_DISPATCH(libuv_on_read_impl(state, nread));
}

/*
 * @brief Write completion callback.
 *
 * @param[in] req Write request.
 * @param[in] status Write status.
 */
void cah_libuv_on_write(uv_write_t *req, int status) {
  struct libuv_state *state = (struct libuv_state *)req->data;
  uv_tcp_t *sock_ptr =
      state->active_socket ? state->active_socket : &state->socket;
  int r;
  if (status < 0) {
    LOG_DEBUG("cah_libuv_on_write: Error status=%d", status);
    LIBUV_VOID_CB_DISPATCH(cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_IO));
    return;
  }

  r = uv_read_start((uv_stream_t *)sock_ptr, cah_libuv_alloc_cb,
                    cah_libuv_on_read);
#if defined(UV_EALREADY)
  if (r < 0 && r != UV_EALREADY)
#else
  if (r < 0)
#endif
  {
    LOG_DEBUG("cah_libuv_on_write: Error uv_read_start failed");
    LIBUV_VOID_CB_DISPATCH(cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_IO));
  }
}

/**
 * @brief Connection completion callback.
 *
 * @param[in] req Connect request.
 * @param[in] status Status.
 */
static void libuv_on_connect(uv_connect_t *req, int status) {
  struct libuv_state *state = (struct libuv_state *)req->data;
  uv_tcp_t *sock_ptr =
      state->active_socket ? state->active_socket : &state->socket;
  uv_buf_t buf;

  if (status < 0) {
    LOG_DEBUG("libuv_on_connect: Error status=%d", status);
    LIBUV_VOID_CB_DISPATCH(
        cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_CONNREFUSED));
    return;
  }

  if (state->socks_phase == 1) {
    size_t glen;
    if (state->ctx && state->ctx->config.proxy_username) {
      state->socks_tx[0] = 0x05U;
      state->socks_tx[1] = 0x02U;
      state->socks_tx[2] = 0x00U;
      state->socks_tx[3] = 0x02U;
      glen = 4U;
    } else {
      state->socks_tx[0] = 0x05U;
      state->socks_tx[1] = 0x01U;
      state->socks_tx[2] = 0x00U;
      glen = 3U;
    }
    LIBUV_VOID_CB_DISPATCH(
        cah_uv_write_bytes(state, (char *)state->socks_tx, glen));
    return;
  }

  state->write_req.data = state;
  buf = uv_buf_init(state->req_buf, (unsigned int)state->req_len);

  if (uv_write(&state->write_req, (uv_stream_t *)sock_ptr, &buf, 1,
               cah_libuv_on_write) < 0) {
    LOG_DEBUG("libuv_on_connect: Error uv_write failed");
    LIBUV_VOID_CB_DISPATCH(cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_IO));
  }
}

/*
 * @brief Address resolution completion callback.
 *
 * @param[in] resolver Resolver request.
 * @param[in] status Status.
 * @param[in] res Addrinfo list.
 */
void cah_libuv_on_resolved(uv_getaddrinfo_t *resolver, int status,
                           struct addrinfo *res) {
  struct libuv_state *state = (struct libuv_state *)resolver->data;
  uv_tcp_t *sock_ptr =
      state->active_socket ? state->active_socket : &state->socket;

  state->resolving = 0;
  if (status < 0) {
    LOG_DEBUG("cah_libuv_on_resolved: Error status=%d", status);
    LIBUV_VOID_CB_DISPATCH(
        cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_HOSTUNREACH));
    uv_freeaddrinfo(res);
    return;
  }

  state->connect_req.data = state;

  if (uv_tcp_connect(&state->connect_req, sock_ptr, res->ai_addr,
                     libuv_on_connect) < 0) {
    LOG_DEBUG("cah_libuv_on_resolved: Error uv_tcp_connect failed");
    LIBUV_VOID_CB_DISPATCH(
        cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_CONNREFUSED));
  }

  uv_freeaddrinfo(res);
}
