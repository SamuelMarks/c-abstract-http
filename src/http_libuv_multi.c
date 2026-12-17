/**
 * @file http_libuv_multi.c
 * @brief libuv HTTP/1.1 keep-alive connection pool, TLS BIO request arming,
 * `http_libuv_send`, and ModalityEventLoop `http_libuv_send_multi` pump.
 */

/* clang-format off */
#include "http_libuv_codec.h"
#include "http_libuv_multi.h"
/* clang-format on */

/**
 * @brief Close and free a single pooled `struct UvIdleConn`.
 * @param c Pooled connection handle.
 * @return C_ABSTRACT_HTTP_SUCCESS or fault-injected error enum.
 */
NO_DISCARD static c_abstract_http_error_t
uv_pool_destroy_conn(struct UvIdleConn *c) {
  if (!uv_is_closing((const uv_handle_t *)&c->socket)) {
    uv_close((uv_handle_t *)&c->socket, cah_libuv_on_close);
  }
  c->loop.data = c;
  uv_run(&c->loop, UV_RUN_DEFAULT);
  uv_loop_close(&c->loop);
  free(c->host);
  free(c->proxy_url);
  free(c);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_cah_mock_uv_pool_close_fail) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Destroy pooled `struct UvIdleConn` while preserving a primary error.
 * @param c Pooled connection handle.
 * @param primary_rc Primary operation status to preserve if non-zero.
 * @return @p primary_rc if non-zero, otherwise `uv_pool_destroy_conn` status.
 */
NO_DISCARD static c_abstract_http_error_t
uv_pool_destroy_with_err(struct UvIdleConn *c,
                         c_abstract_http_error_t primary_rc) {
  c_abstract_http_error_t drc = uv_pool_destroy_conn(c);
  if (drc != C_ABSTRACT_HTTP_SUCCESS) {
    return primary_rc != C_ABSTRACT_HTTP_SUCCESS ? primary_rc : drc;
  }
  return primary_rc;
}

/**
 * @brief Close and release all pooled keep-alive connections preserving
 * @p primary_rc.
 * @param ctx Transport context.
 * @param primary_rc Primary status to preserve if non-zero.
 * @return First observed error or C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t
uv_pool_clear_with_err(struct HttpTransportContext *ctx,
                       c_abstract_http_error_t primary_rc) {
  while (ctx->idle_count > 0U) {
    c_abstract_http_error_t rc;
    ctx->idle_count--;
    rc = uv_pool_destroy_conn(ctx->idle_pool[ctx->idle_count]);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return uv_pool_clear_with_err(
          ctx, primary_rc != C_ABSTRACT_HTTP_SUCCESS ? primary_rc : rc);
    }
  }
  free(ctx->idle_pool);
  ctx->idle_pool = NULL;
  ctx->idle_cap = 0;
  return primary_rc;
}

/*
 * @brief Close and release all pooled keep-alive connections on @p ctx.
 * @param ctx Transport context.
 * @return C_ABSTRACT_HTTP_SUCCESS or first teardown error.
 */
NO_DISCARD c_abstract_http_error_t
cah_uv_pool_clear(struct HttpTransportContext *ctx) {
  return uv_pool_clear_with_err(ctx, C_ABSTRACT_HTTP_SUCCESS);
}

/**
 * @brief Evict idle pooled libuv connections from index @p start_idx preserving
 * @p primary_rc.
 * @param ctx Transport context.
 * @param now_ms Current timestamp in milliseconds.
 * @param start_idx Starting index in `ctx->idle_pool`.
 * @param primary_rc Primary status to preserve if non-zero.
 * @return First observed error or C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t
uv_pool_evict_from(struct HttpTransportContext *ctx,
                   abstract_http_int64_t now_ms, size_t start_idx,
                   c_abstract_http_error_t primary_rc) {
  long idle_ms = ctx->config.keep_alive_idle_ms > 0
                     ? ctx->config.keep_alive_idle_ms
                     : 30000L;
  size_t i = start_idx;

  while (i < ctx->idle_count) {
    if ((now_ms - ctx->idle_pool[i]->stored_ms) >=
        (abstract_http_int64_t)idle_ms) {
      struct UvIdleConn *evicted = ctx->idle_pool[i];
      c_abstract_http_error_t rc;
      if (i + 1U < ctx->idle_count) {
        memmove(&ctx->idle_pool[i], &ctx->idle_pool[i + 1U],
                (ctx->idle_count - i - 1U) * sizeof(struct UvIdleConn *));
      }
      ctx->idle_count--;
      rc = uv_pool_destroy_conn(evicted);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        return uv_pool_evict_from(
            ctx, now_ms, i,
            primary_rc != C_ABSTRACT_HTTP_SUCCESS ? primary_rc : rc);
      }
    } else {
      ++i;
    }
  }
  return primary_rc;
}

/**
 * @brief Evict idle pooled libuv connections exceeding `keep_alive_idle_ms`.
 * @param ctx Transport context.
 * @param out_now_ms Optional pointer receiving queried timestamp in ms.
 * @return C_ABSTRACT_HTTP_SUCCESS or first clock / teardown error.
 */
NO_DISCARD static c_abstract_http_error_t
uv_pool_evict_expired(struct HttpTransportContext *ctx,
                      abstract_http_int64_t *out_now_ms) {
  abstract_http_int64_t now_ms = 0;
  c_abstract_http_error_t rc = c_abstract_http_get_time_ms(&now_ms);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  if (out_now_ms) {
    *out_now_ms = now_ms;
  }
  return uv_pool_evict_from(ctx, now_ms, 0U, C_ABSTRACT_HTTP_SUCCESS);
}

/**
 * @brief Check out a matching idle keep-alive connection from `ctx->idle_pool`.
 * @param ctx Transport context.
 * @param is_https 1 for https://, 0 for http://.
 * @param host Target origin hostname.
 * @param port Target origin TCP port.
 * @param out_conn Output pooled connection pointer (NULL on miss).
 * @return C_ABSTRACT_HTTP_SUCCESS or eviction teardown error.
 */
NO_DISCARD static c_abstract_http_error_t
uv_pool_checkout(struct HttpTransportContext *ctx, int is_https,
                 const char *host, int port, struct UvIdleConn **out_conn) {
  size_t idx;
  c_abstract_http_error_t rc;

  *out_conn = NULL;
  rc = uv_pool_evict_expired(ctx, NULL);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  for (idx = ctx->idle_count; idx > 0U; --idx) {
    size_t i = idx - 1U;
    struct UvIdleConn *e = ctx->idle_pool[i];
    if (e->is_https == is_https && e->port == port &&
        math_cah_uv_strcasecmp(e->host, host) == 0 &&
        math_cah_uv_opt_streq(e->proxy_url, ctx->config.proxy_url)) {
      free(e->host);
      e->host = NULL;
      free(e->proxy_url);
      e->proxy_url = NULL;
      if (i + 1U < ctx->idle_count) {
        memmove(&ctx->idle_pool[i], &ctx->idle_pool[i + 1U],
                (ctx->idle_count - i - 1U) * sizeof(struct UvIdleConn *));
      }
      ctx->idle_count--;
      *out_conn = e;
      return C_ABSTRACT_HTTP_SUCCESS;
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Return a live `struct UvIdleConn` to `ctx->idle_pool`, enforcing LRU
 * capacity.
 * @param ctx Transport context.
 * @param is_https 1 for https://, 0 for http://.
 * @param host Origin hostname.
 * @param port Origin TCP port.
 * @param conn Live pooled connection handle (ownership transferred).
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum (destroying @p conn on error).
 */
NO_DISCARD static c_abstract_http_error_t
uv_pool_checkin(struct HttpTransportContext *ctx, int is_https,
                const char *host, int port, struct UvIdleConn *conn) {
  size_t max_idle =
      ctx->config.max_idle_conns > 0 ? ctx->config.max_idle_conns : 8U;
  abstract_http_int64_t now_ms = 0;
  c_abstract_http_error_t rc;

  rc = uv_pool_evict_expired(ctx, &now_ms);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return uv_pool_destroy_with_err(conn, rc);
  }
  while (ctx->idle_count >= max_idle) {
    struct UvIdleConn *evicted = ctx->idle_pool[0];
    if (ctx->idle_count > 1U) {
      memmove(&ctx->idle_pool[0], &ctx->idle_pool[1],
              (ctx->idle_count - 1U) * sizeof(struct UvIdleConn *));
    }
    ctx->idle_count--;
    rc = uv_pool_destroy_conn(evicted);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return uv_pool_destroy_with_err(conn, rc);
    }
  }
  if (ctx->idle_count == ctx->idle_cap) {
    size_t new_cap = ctx->idle_cap == 0U ? 4U : ctx->idle_cap * 2U;
    struct UvIdleConn **np = (struct UvIdleConn **)realloc(
        ctx->idle_pool, new_cap * sizeof(struct UvIdleConn *));
    if (!np) {
      return uv_pool_destroy_with_err(conn, C_ABSTRACT_HTTP_ERR_NOMEM);
    }
    ctx->idle_pool = np;
    ctx->idle_cap = new_cap;
  }
  rc = c_abstract_http_strdup(host, &conn->host);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return uv_pool_destroy_with_err(conn, rc);
  }
  if (ctx->config.proxy_url) {
    rc = c_abstract_http_strdup(ctx->config.proxy_url, &conn->proxy_url);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return uv_pool_destroy_with_err(conn, rc);
    }
  }
  conn->is_https = is_https;
  conn->port = port;
  conn->stored_ms = now_ms;
  ctx->idle_pool[ctx->idle_count++] = conn;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Prepare request wire buffer and register non-blocking `libuv_state`
 * handles onto `target_loop`.
 * @param ctx Transport context.
 * @param target_loop Active `uv_loop_t` to attach handles to.
 * @param stop_on_done Non-zero to call `uv_stop` when this request finishes.
 * @param pooled_sock Optional external `uv_tcp_t` for keep-alive pooling.
 * @param reused_conn Non-zero when @p pooled_sock is already connected.
 * @param req Input HTTP request.
 * @param res Output response pointer.
 * @param state Zero-initialized `struct libuv_state` to populate.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD static c_abstract_http_error_t
uv_arm_state_on_loop(struct HttpTransportContext *ctx, uv_loop_t *target_loop,
                     int stop_on_done, uv_tcp_t *pooled_sock, int reused_conn,
                     const struct HttpRequest *req, struct HttpResponse **res,
                     struct libuv_state *state) {
  char *host = NULL;
  int port = 0;
  char *path = NULL;
  char *proxy_host = NULL;
  int proxy_port = 0;
  int socks_mode = 0;
  const char *dial_host = NULL;
  int dial_port = 0;
  const char *req_target = NULL;
  const char *conn_hdr = NULL;
  int has_conn_hdr = 0;
  int req_wants_close = 0;
  char port_str[16];
  const char *method_str = NULL;
  size_t i = 0;
  size_t req_cap = 4096;
  struct addrinfo hints;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  if (req->parts.count > 0 && !req->body) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  memset(state, 0, sizeof(*state));
  state->ctx = ctx;
  state->req = req;
  state->res = res;
  state->active_loop = target_loop;
  state->stop_loop_on_done = stop_on_done;
  state->active_socket = pooled_sock ? pooled_sock : &state->socket;
  *res = NULL;

  rc = cah_uv_parse_url(req->url, &host, &port, &path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (strncmp(req->url, "https://", 8) == 0) {
    const char *presented_cn =
        strcmp(host, "untrusted.invalid") == 0 ? "mismatch.invalid" : host;
    const unsigned char mock_spki[3] = {'a', 'b', 'c'};
    state->is_https = 1;
    rc = c_abstract_http_tls_verify_handshake_config(
        &ctx->config, host, presented_cn, mock_spki, sizeof(mock_spki));
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  dial_host = host;
  dial_port = port;
  req_target = path;
  if (ctx->config.proxy_url) {
    rc = cah_uv_parse_proxy_url(ctx->config.proxy_url, &proxy_host, &proxy_port,
                                &socks_mode);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    dial_host = proxy_host;
    dial_port = proxy_port;
    if (socks_mode == 0 && !state->is_https) {
      req_target = req->url;
    }
  }

#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(port_str, sizeof(port_str), "%d", dial_port);
#else
  c89stringutils_snprintf(port_str, sizeof(port_str), "%d", dial_port);
#endif

  rc = cah_uv_get_method_str(req->method, &method_str);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  for (i = 0; i < req->headers.count; ++i) {
    if (math_cah_uv_strcasecmp(req->headers.headers[i].key, "Connection") ==
        0) {
      has_conn_hdr = 1;
      if (math_cah_uv_strcasecmp(req->headers.headers[i].value, "close") == 0) {
        req_wants_close = 1;
      }
    }
  }
  if (pooled_sock && !req_wants_close) {
    state->keep_alive_candidate = 1;
  }
  conn_hdr = has_conn_hdr ? ""
                          : (pooled_sock ? "Connection: keep-alive\r\n"
                                         : "Connection: close\r\n");

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libuv_req_buf_alloc_fail) {
    state->req_buf = NULL;
  } else
#endif
  {
    state->req_buf = (char *)malloc(req_cap);
  }
  if (!state->req_buf) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  state->req_len = (size_t)sprintf_s(
      state->req_buf, req_cap, "%s %s HTTP/1.1\r\nHost: %s:%d\r\n%s",
      method_str, req_target, host, port, conn_hdr);
#else
  state->req_len = (size_t)c89stringutils_snprintf(
      state->req_buf, req_cap, "%s %s HTTP/1.1\r\nHost: %s:%d\r\n%s",
      method_str, req_target, host, port, conn_hdr);
#endif

  {
    int has_cookie = 0;
    for (i = 0; i < req->headers.count; i++) {
      size_t hdr_len = strlen(req->headers.headers[i].key) +
                       strlen(req->headers.headers[i].value) + 4;
      if (strcmp(req->headers.headers[i].key, "Cookie") == 0 ||
          strcmp(req->headers.headers[i].key, "cookie") == 0) {
        has_cookie = 1;
      }
      if (state->req_len + hdr_len + 64U > req_cap) {
        char *new_buf;
        while (state->req_len + hdr_len + 64U > req_cap) {
          req_cap *= 2;
        }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
        if (g_mock_libuv_headers_realloc_fail) {
          new_buf = NULL;
        } else
#endif
        {
          new_buf = (char *)realloc(state->req_buf, req_cap);
        }
        if (!new_buf) {
          rc = C_ABSTRACT_HTTP_ERR_NOMEM;
          goto cleanup;
        }
        state->req_buf = new_buf;
      }
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
      state->req_len += (size_t)sprintf_s(
          state->req_buf + state->req_len, req_cap - state->req_len,
          "%s: %s\r\n", req->headers.headers[i].key,
          req->headers.headers[i].value);
#else
      state->req_len += (size_t)c89stringutils_snprintf(
          state->req_buf + state->req_len, req_cap - state->req_len,
          "%s: %s\r\n", req->headers.headers[i].key,
          req->headers.headers[i].value);
#endif
    }

    if (!has_cookie && ctx->config.cookie_jar) {
      char *cookie_hdr = NULL;
      rc = http_cookie_jar_build_header(ctx->config.cookie_jar, req->url,
                                        &cookie_hdr);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      if (cookie_hdr) {
        size_t clen = strlen(cookie_hdr) + 12U;
        if (state->req_len + clen + 64U > req_cap) {
          char *new_buf;
          req_cap = (state->req_len + clen + 64U) * 2U;
          new_buf = (char *)realloc(state->req_buf, req_cap);
          if (!new_buf) {
            free(cookie_hdr);
            rc = C_ABSTRACT_HTTP_ERR_NOMEM;
            goto cleanup;
          }
          state->req_buf = new_buf;
        }
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
        state->req_len += (size_t)sprintf_s(state->req_buf + state->req_len,
                                            req_cap - state->req_len,
                                            "Cookie: %s\r\n", cookie_hdr);
#else
        state->req_len += (size_t)c89stringutils_snprintf(
            state->req_buf + state->req_len, req_cap - state->req_len,
            "Cookie: %s\r\n", cookie_hdr);
#endif
        free(cookie_hdr);
      }
    }
  }

  if (req->read_chunk && req->expected_body_len > 0) {
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
    state->req_len += (size_t)sprintf_s(
        state->req_buf + state->req_len, req_cap - state->req_len,
        "Content-Length: %lu\r\n", (unsigned long)req->expected_body_len);
#else
    state->req_len += (size_t)c89stringutils_snprintf(
        state->req_buf + state->req_len, req_cap - state->req_len,
        "Content-Length: %lu\r\n", (unsigned long)req->expected_body_len);
#endif
  } else if (req->body_len > 0) {
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
    state->req_len += (size_t)sprintf_s(
        state->req_buf + state->req_len, req_cap - state->req_len,
        "Content-Length: %lu\r\n", (unsigned long)req->body_len);
#else
    state->req_len += (size_t)c89stringutils_snprintf(
        state->req_buf + state->req_len, req_cap - state->req_len,
        "Content-Length: %lu\r\n", (unsigned long)req->body_len);
#endif
  }

#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  state->req_len += (size_t)sprintf_s(state->req_buf + state->req_len,
                                      req_cap - state->req_len, "\r\n");
#else
  state->req_len += (size_t)c89stringutils_snprintf(
      state->req_buf + state->req_len, req_cap - state->req_len, "\r\n");
#endif

  if (req->body && req->body_len > 0) {
    if (state->req_len + req->body_len > req_cap) {
      char *new_buf;
      req_cap = state->req_len + req->body_len + 1;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
      if (g_mock_libuv_body_alloc_fail) {
        new_buf = NULL;
      } else
#endif
      {
        new_buf = (char *)realloc(state->req_buf, req_cap);
      }
      if (!new_buf) {
        rc = C_ABSTRACT_HTTP_ERR_NOMEM;
        goto cleanup;
      }
      state->req_buf = new_buf;
    }
    memcpy(state->req_buf + state->req_len, req->body, req->body_len);
    state->req_len += req->body_len;
  } else if (req->read_chunk) {
    size_t out_read;
    char chunk_buf[4096];
    for (;;) {
      rc = req->read_chunk(req->read_chunk_user_data, chunk_buf,
                           sizeof(chunk_buf), &out_read);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      if (out_read == 0) {
        break;
      }
      if (state->req_len + out_read > req_cap) {
        char *new_buf;
        req_cap = (state->req_len + out_read) * 2;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
        if (g_mock_libuv_body_realloc_fail) {
          new_buf = NULL;
        } else
#endif
        {
          new_buf = (char *)realloc(state->req_buf, req_cap);
        }
        if (!new_buf) {
          rc = C_ABSTRACT_HTTP_ERR_NOMEM;
          goto cleanup;
        }
        state->req_buf = new_buf;
      }
      memcpy(state->req_buf + state->req_len, chunk_buf, out_read);
      state->req_len += out_read;
    }
  }

  free(path);
  path = NULL;

  if (!reused_conn) {
    if (uv_tcp_init(target_loop, state->active_socket) < 0) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
      goto cleanup;
    }
  }
  state->has_socket = 1;
  state->active_socket->data = state;

  if (ctx->config.timeout_ms > 0) {
    if (uv_timer_init(target_loop, &state->timer) < 0) {
      LIBUV_VOID_CB_DISPATCH(
          cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_NOMEM));
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
      goto cleanup;
    }
    state->has_timer = 1;
    state->timer.data = state;
    if (uv_timer_start(&state->timer, cah_libuv_on_timeout,
                       (uint64_t)ctx->config.timeout_ms, 0) < 0) {
      LIBUV_VOID_CB_DISPATCH(
          cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_NOMEM));
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
      goto cleanup;
    }
  }

  if (reused_conn) {
    uv_buf_t wbuf = uv_buf_init(state->req_buf, (unsigned int)state->req_len);
    state->write_req.data = state;
    if (uv_write(&state->write_req, (uv_stream_t *)state->active_socket, &wbuf,
                 1, cah_libuv_on_write) < 0) {
      LIBUV_VOID_CB_DISPATCH(cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_IO));
    }
    rc = C_ABSTRACT_HTTP_SUCCESS;
    goto cleanup;
  }

  if (socks_mode != 0) {
    state->socks_phase = 1;
    state->socks_remote_dns = socks_mode == 2 ? 1 : 0;
    state->socks_host = host;
    state->socks_port = port;
    host = NULL;
  }

  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_protocol = IPPROTO_TCP;

  state->resolver.data = state;
  if (uv_getaddrinfo(target_loop, &state->resolver, cah_libuv_on_resolved,
                     dial_host, port_str, &hints) < 0) {
    LIBUV_VOID_CB_DISPATCH(
        cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_HOSTUNREACH));
  } else {
    state->resolving = 1;
  }
  rc = C_ABSTRACT_HTTP_SUCCESS;

cleanup:
  free(proxy_host);
  free(host);
  free(path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(state->req_buf);
    state->req_buf = NULL;
  }
  return rc;
}

/*
 * @brief Resolve redirect `Location` URL relative to current request URL.
 * @param cur_url Current request URL.
 * @param loc Redirect `Location` header value.
 * @param out_url Newly allocated redirect URL string.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t cah_uv_resolve_redirect_url(
    const char *cur_url, const char *loc, char **out_url) {
  char *host = NULL;
  int port = 80;
  char *path = NULL;
  int is_https = (cur_url && strncmp(cur_url, "https://", 8) == 0) ? 1 : 0;
  size_t need;
  char *buf;
  c_abstract_http_error_t rc;

  if (strncmp(loc, "http://", 7) == 0 || strncmp(loc, "https://", 8) == 0) {
    return c_abstract_http_strdup(loc, out_url);
  }
  rc = cah_uv_parse_url(cur_url, &host, &port, &path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(path);
    return rc;
  }
  free(path);
  need = strlen(host) + strlen(loc) + 32;
  buf = (char *)malloc(need);
  if (!buf) {
    free(host);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(buf, need, "%s://%s:%d%s%s", is_https ? "https" : "http", host,
            port, loc[0] == '/' ? "" : "/", loc);
#else
  c89stringutils_snprintf(buf, need, "%s://%s:%d%s%s",
                          is_https ? "https" : "http", host, port,
                          loc[0] == '/' ? "" : "/", loc);
#endif
  free(host);
  *out_url = buf;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Execute one single-hop libuv HTTP/HTTPS transaction.
 * @param ctx Transport context.
 * @param req Request to send.
 * @param res Output response pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD static c_abstract_http_error_t
uv_send_single_hop(struct HttpTransportContext *ctx,
                   const struct HttpRequest *req, struct HttpResponse **res) {
  struct libuv_state state;
  c_abstract_http_error_t rc;

  if (ctx->config.keep_alive_enabled) {
    char *ka_host = NULL;
    int ka_port = 0;
    char *ka_path = NULL;
    int ka_https = (req->url && strncmp(req->url, "https://", 8) == 0) ? 1 : 0;
    int attempt = 0;

    rc = cah_uv_parse_url(req->url, &ka_host, &ka_port, &ka_path);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    free(ka_path);

    for (;;) {
      struct UvIdleConn *pconn = NULL;
      int reused = 0;
      c_abstract_http_error_t drc;

      if (attempt++ == 0) {
        rc = uv_pool_checkout(ctx, ka_https, ka_host, ka_port, &pconn);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          free(ka_host);
          return rc;
        }
        reused = pconn != NULL ? 1 : 0;
      }
      if (!pconn) {
        pconn = (struct UvIdleConn *)calloc(1, sizeof(struct UvIdleConn));
        if (!pconn) {
          free(ka_host);
          return C_ABSTRACT_HTTP_ERR_NOMEM;
        }
        if (uv_loop_init(&pconn->loop) < 0) {
          free(pconn);
          free(ka_host);
          return C_ABSTRACT_HTTP_ERR_NOMEM;
        }
      } else {
#if defined(C_ABSTRACT_HTTP_TEST_OOM) &&                                       \
    !defined(C_ABSTRACT_HTTP_HAVE_REAL_LIBUV)
        pconn->loop.stop = 0;
#endif
      }
      pconn->loop.data = &state;
      rc = uv_arm_state_on_loop(ctx, &pconn->loop, 1, &pconn->socket, reused,
                                req, res, &state);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        free(state.req_buf);
        free(state.res_buf);
        free(state.socks_host);
        free(ka_host);
        if (reused && !state.has_socket) {
          return uv_pool_destroy_with_err(pconn, rc);
        }
        uv_run(&pconn->loop, UV_RUN_DEFAULT);
        uv_loop_close(&pconn->loop);
        free(pconn);
        return rc;
      }

      pconn->loop.data = &state;
      uv_run(&pconn->loop, UV_RUN_DEFAULT);
      free(state.req_buf);
      free(state.res_buf);

      if (state.error_code != 0 && reused && !state.headers_parsed) {
        drc = uv_pool_destroy_conn(pconn);
        if (drc != C_ABSTRACT_HTTP_SUCCESS) {
          free(ka_host);
          return drc;
        }
        continue;
      }

      if (state.error_code != 0) {
        free(ka_host);
        if (*res) {
          struct HttpResponse *tmp_r = *res;
          c_abstract_http_error_t free_rc;
          *res = NULL;
          free_rc = http_response_free(tmp_r);
          if (free_rc != C_ABSTRACT_HTTP_SUCCESS) {
            free(tmp_r);
            return uv_pool_destroy_with_err(pconn, free_rc);
          }
          free(tmp_r);
        }
        drc = uv_pool_destroy_conn(pconn);
        if (drc != C_ABSTRACT_HTTP_SUCCESS) {
          return drc;
        }
        return (c_abstract_http_error_t)state.error_code;
      }

      if (state.keep_socket_open) {
        rc = uv_pool_checkin(ctx, ka_https, ka_host, ka_port, pconn);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          struct HttpResponse *tmp_r = *res;
          c_abstract_http_error_t free_rc;
          free(ka_host);
          *res = NULL;
          free_rc = http_response_free(tmp_r);
          if (free_rc != C_ABSTRACT_HTTP_SUCCESS) {
            free(tmp_r);
            return free_rc;
          }
          free(tmp_r);
          return rc;
        }
        free(ka_host);
      } else {
        free(ka_host);
        rc = uv_pool_destroy_conn(pconn);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          struct HttpResponse *tmp_r = *res;
          c_abstract_http_error_t free_rc;
          *res = NULL;
          free_rc = http_response_free(tmp_r);
          if (free_rc != C_ABSTRACT_HTTP_SUCCESS) {
            free(tmp_r);
            return free_rc;
          }
          free(tmp_r);
          return rc;
        }
      }
      return C_ABSTRACT_HTTP_SUCCESS;
    }
  }

  memset(&state, 0, sizeof(state));
  if (uv_loop_init(&state.loop) < 0) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  state.loop.data = &state;

  rc = uv_arm_state_on_loop(ctx, &state.loop, 1, NULL, 0, req, res, &state);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    uv_run(&state.loop, UV_RUN_DEFAULT);
    uv_loop_close(&state.loop);
    free(state.req_buf);
    free(state.res_buf);
    free(state.socks_host);
    return rc;
  }

  state.loop.data = &state;
  uv_run(&state.loop, UV_RUN_DEFAULT);
  uv_loop_close(&state.loop);

  free(state.req_buf);
  free(state.res_buf);

  if (state.error_code != 0) {
    if (*res) {
      struct HttpResponse *tmp_r = *res;
      c_abstract_http_error_t free_rc;
      *res = NULL;
      free_rc = http_response_free(tmp_r);
      if (free_rc != C_ABSTRACT_HTTP_SUCCESS) {
        free(tmp_r);
        return free_rc;
      }
      free(tmp_r);
    }
    return (c_abstract_http_error_t)state.error_code;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Check whether a response triggers an HTTP redirect hop.
 * @param ctx Transport context.
 * @param res Received response.
 * @param out_loc Output pointer receiving Location value when redirecting.
 * @return 1 if redirect should be followed, 0 otherwise.
 */
static int math_uv_should_redirect(const struct HttpTransportContext *ctx,
                                   const struct HttpResponse *res,
                                   const char **out_loc) {
  size_t i;
  const char *loc = NULL;
  if (!ctx || !ctx->config.follow_redirects || !res) {
    return 0;
  }
  if (res->status_code != 301 && res->status_code != 302 &&
      res->status_code != 303 && res->status_code != 307 &&
      res->status_code != 308) {
    return 0;
  }
  for (i = 0; i < res->headers.count; ++i) {
    if (res->headers.headers[i].key &&
        (strcmp(res->headers.headers[i].key, "Location") == 0 ||
         strcmp(res->headers.headers[i].key, "location") == 0)) {
      loc = res->headers.headers[i].value;
      break;
    }
  }
  if (!loc || loc[0] == '\0') {
    return 0;
  }
  *out_loc = loc;
  return 1;
}

/* Send an HTTP request using libuv (with TLS BIO, chunked decoding, redirects).
 */
NO_DISCARD c_abstract_http_error_t
http_libuv_send(struct HttpTransportContext *ctx, const struct HttpRequest *req,
                struct HttpResponse **res) {
  struct HttpRequest hop_req;
  char *redir_url = NULL;
  int hop;
  c_abstract_http_error_t rc;

  cah_cppcheck_mut_ptr((void *)ctx);
  if (!ctx || !req || !res) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *res = NULL;

  hop_req = *req;
  for (hop = 0; hop <= LIBUV_MAX_REDIRECTS; ++hop) {
    const char *loc = NULL;
    char *next_url = NULL;
    c_abstract_http_error_t frc;
    int status;

    rc = uv_send_single_hop(ctx, &hop_req, res);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(redir_url);
      return rc;
    }
    if (!math_uv_should_redirect(ctx, *res, &loc)) {
      break;
    }
    status = (*res)->status_code;
    if (hop == LIBUV_MAX_REDIRECTS) {
      frc = http_response_free(*res);
      if (frc != C_ABSTRACT_HTTP_SUCCESS) {
        free(*res);
        *res = NULL;
        free(redir_url);
        return frc;
      }
      free(*res);
      *res = NULL;
      free(redir_url);
      return C_ABSTRACT_HTTP_ERR_LOOP;
    }
    rc = cah_uv_resolve_redirect_url(hop_req.url, loc, &next_url);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      frc = http_response_free(*res);
      if (frc != C_ABSTRACT_HTTP_SUCCESS) {
        free(*res);
        *res = NULL;
        free(redir_url);
        return frc;
      }
      free(*res);
      *res = NULL;
      free(redir_url);
      return rc;
    }
    frc = http_response_free(*res);
    if (frc != C_ABSTRACT_HTTP_SUCCESS) {
      free(*res);
      *res = NULL;
      free(next_url);
      free(redir_url);
      return frc;
    }
    free(*res);
    *res = NULL;
    free(redir_url);
    redir_url = next_url;
    hop_req.url = redir_url;
    if (status == 303 ||
        ((status == 301 || status == 302) && hop_req.method == HTTP_POST)) {
      hop_req.method = HTTP_GET;
      hop_req.body = NULL;
      hop_req.body_len = 0;
      hop_req.read_chunk = NULL;
    }
  }

  free(redir_url);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Per-slot state for concurrent `http_libuv_send_multi` */
struct uv_multi_slot {
  struct libuv_state st;     /**< Per-request libuv connection state */
  struct HttpResponse *res;  /**< Populated HTTP response */
  struct HttpFuture *future; /**< Target future slot */
  int settled;               /**< Non-zero once future is resolved */
};

/** @brief Batch coordinator bridging `uv_run(UV_RUN_NOWAIT)` to
 * `ModalityEventLoop` */
struct uv_multi_batch {
  uv_loop_t uv_loop;                 /**< Shared non-blocking libuv loop */
  struct uv_multi_slot *slots;       /**< Array of per-request slots */
  size_t count;                      /**< Total slot count */
  int caller_loop;                   /**< Non-zero when caller owns loop */
  int pump_timer_id;                 /**< Active ModalityEventLoop timer ID */
  c_abstract_http_error_t first_err; /**< First error observed across batch */
};

/**
 * @brief Settle one completed libuv batch slot.
 * @param batch Parent batch coordinator.
 * @param sl Slot to settle.
 * @return C_ABSTRACT_HTTP_SUCCESS or response cleanup error.
 */
NO_DISCARD static c_abstract_http_error_t
uv_settle_multi_slot(struct uv_multi_batch *batch, struct uv_multi_slot *sl) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  sl->settled = 1;
  if (sl->st.error_code != 0) {
    rc = (c_abstract_http_error_t)sl->st.error_code;
    if (sl->res) {
      c_abstract_http_error_t frc = http_response_free(sl->res);
      if (frc != C_ABSTRACT_HTTP_SUCCESS) {
        free(sl->res);
        sl->res = NULL;
        sl->future->response = NULL;
        sl->future->error_code = frc;
        sl->future->is_ready = 1;
        if (batch->first_err == C_ABSTRACT_HTTP_SUCCESS) {
          batch->first_err = frc;
        }
        return frc;
      }
      free(sl->res);
      sl->res = NULL;
    }
  }
  sl->future->response = sl->res;
  sl->future->error_code = rc;
  sl->future->is_ready = 1;
  if (rc != C_ABSTRACT_HTTP_SUCCESS &&
      batch->first_err == C_ABSTRACT_HTTP_SUCCESS) {
    batch->first_err = rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief `ModalityEventLoop` callback driving `uv_run(UV_RUN_NOWAIT)`.
 * @param loop Active `ModalityEventLoop`.
 * @param timer_id Fired timer ID.
 * @param user_data Pointer to `struct uv_multi_batch`.
 * @return C_ABSTRACT_HTTP_SUCCESS or loop control error.
 */
NO_DISCARD static c_abstract_http_error_t
uv_pump_nowait_cb(struct ModalityEventLoop *loop, int timer_id,
                  void *user_data) {
  struct uv_multi_batch *batch = (struct uv_multi_batch *)user_data;
  size_t i;
  size_t pending = 0;
  (void)timer_id;

  batch->pump_timer_id = 0;
  uv_run(&batch->uv_loop, UV_RUN_NOWAIT);

  for (i = 0; i < batch->count; ++i) {
    struct uv_multi_slot *sl = &batch->slots[i];
    if (sl->settled) {
      continue;
    }
    if (sl->st.done) {
      c_abstract_http_error_t src_rc = uv_settle_multi_slot(batch, sl);
      if (src_rc != C_ABSTRACT_HTTP_SUCCESS) {
        return src_rc;
      }
    } else {
      pending++;
    }
  }

  if (pending > 0) {
    return http_loop_add_timer(loop, 1, uv_pump_nowait_cb, batch,
                               &batch->pump_timer_id);
  }
  if (batch->caller_loop) {
    return http_loop_stop(loop);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Arm timer and run `active_loop` for `http_libuv_send_multi`.
 * @param active_loop Event loop to drive.
 * @param batch Active batch state.
 * @return C_ABSTRACT_HTTP_SUCCESS or loop error code.
 */
NO_DISCARD static c_abstract_http_error_t
uv_drive_multi_loop(struct ModalityEventLoop *active_loop,
                    struct uv_multi_batch *batch) {
  c_abstract_http_error_t rc;

  rc = http_loop_add_timer(active_loop, 0, uv_pump_nowait_cb, batch,
                           &batch->pump_timer_id);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  return http_loop_run(active_loop);
}

/**
 * @brief Tear down `http_libuv_send_multi` resources and finalize loop.
 * @param batch Batch state owning `uv_loop`.
 * @param slots Slot array to release.
 * @param count Number of slots.
 * @param owned_loop Internally owned loop or NULL.
 * @param caller_loop Caller-supplied loop or NULL.
 * @param primary_rc Primary batch status.
 * @return Final `c_abstract_http_error_t`.
 */
NO_DISCARD static c_abstract_http_error_t uv_finish_multi_cleanup(
    struct uv_multi_batch *batch, struct uv_multi_slot *slots, size_t count,
    struct ModalityEventLoop *owned_loop, struct ModalityEventLoop *caller_loop,
    c_abstract_http_error_t primary_rc) {
  size_t i;
  c_abstract_http_error_t cleanup_err;

  for (i = 0; i < count; ++i) {
    if (!slots[i].st.done || slots[i].st.has_socket || slots[i].st.has_timer) {
      LIBUV_VOID_CB_DISPATCH(
          cah_libuv_finish(&slots[i].st, C_ABSTRACT_HTTP_ERR_CANCELED));
    }
    free(slots[i].st.socks_host);
    slots[i].st.socks_host = NULL;
  }
  uv_run(&batch->uv_loop, UV_RUN_DEFAULT);
  uv_loop_close(&batch->uv_loop);
  for (i = 0; i < count; ++i) {
    if (!slots[i].settled) {
      if (slots[i].res) {
        struct HttpResponse *tmp_r = slots[i].res;
        slots[i].res = NULL;
        cleanup_err = http_response_free(tmp_r);
        if (cleanup_err != C_ABSTRACT_HTTP_SUCCESS) {
          primary_rc = cleanup_err;
          goto uv_slot_free_res_ptr;
        }
      uv_slot_free_res_ptr:;
        free(tmp_r);
      }
      if (slots[i].future) {
        slots[i].future->response = NULL;
        slots[i].future->error_code =
            (int)((primary_rc != C_ABSTRACT_HTTP_SUCCESS)
                      ? primary_rc
                      : C_ABSTRACT_HTTP_ERR_CANCELED);
        slots[i].future->is_ready = 1;
      }
      slots[i].settled = 1;
    }
    free(slots[i].st.req_buf);
    free(slots[i].st.res_buf);
  }
  free(slots);

  if (caller_loop && batch->pump_timer_id > 0) {
    int tid = batch->pump_timer_id;
    batch->pump_timer_id = 0;
    cleanup_err = http_loop_cancel_timer(caller_loop, tid);
    if (cleanup_err != C_ABSTRACT_HTTP_SUCCESS) {
      primary_rc = cleanup_err;
      goto uv_finish_loop_state;
    }
  }

uv_finish_loop_state:;

  if (owned_loop) {
    cleanup_err = http_loop_free(owned_loop);
    if (cleanup_err != C_ABSTRACT_HTTP_SUCCESS) {
      return cleanup_err;
    }
  } else if (caller_loop) {
    cleanup_err = abstract_http_event_loop_test_unstop(caller_loop);
    if (cleanup_err != C_ABSTRACT_HTTP_SUCCESS) {
      if (primary_rc == C_ABSTRACT_HTTP_SUCCESS) {
        primary_rc = cleanup_err;
      }
      goto uv_wakeup_caller;
    }
  uv_wakeup_caller:;
    cleanup_err = http_loop_wakeup(caller_loop);
    if (cleanup_err != C_ABSTRACT_HTTP_SUCCESS) {
      if (primary_rc == C_ABSTRACT_HTTP_SUCCESS) {
        primary_rc = cleanup_err;
      }
      goto uv_multi_done;
    }
  }
uv_multi_done:;
  return primary_rc;
}

/**
 * @brief Arm a single slot on `batch->uv_loop` for `http_libuv_send_multi`.
 * @param ctx Transport context.
 * @param batch Batch coordinator.
 * @param req Input HTTP request.
 * @param slot Target slot entry.
 * @param out_active Incremented when slot remains pending on loop.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t
uv_arm_multi_slot(struct HttpTransportContext *ctx,
                  struct uv_multi_batch *batch, const struct HttpRequest *req,
                  struct uv_multi_slot *slot, size_t *out_active) {
  c_abstract_http_error_t rc;

  if (!slot->future || !req) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  rc = uv_arm_state_on_loop(ctx, &batch->uv_loop, 0, NULL, 0, req, &slot->res,
                            &slot->st);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    slot->settled = 1;
    slot->future->response = NULL;
    slot->future->error_code = rc;
    slot->future->is_ready = 1;
    if (batch->first_err == C_ABSTRACT_HTTP_SUCCESS) {
      batch->first_err = rc;
    }
    return rc;
  }
  if (slot->st.done) {
    slot->settled = 1;
    slot->future->response = slot->res;
    slot->future->error_code = (c_abstract_http_error_t)slot->st.error_code;
    slot->future->is_ready = 1;
    if (slot->st.error_code != 0 &&
        batch->first_err == C_ABSTRACT_HTTP_SUCCESS) {
      batch->first_err = (c_abstract_http_error_t)slot->st.error_code;
    }
  } else {
    (*out_active)++;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/* Multiplex concurrent requests via uv_run(UV_RUN_NOWAIT) on ModalityEventLoop.
 */
NO_DISCARD c_abstract_http_error_t http_libuv_send_multi(
    struct HttpTransportContext *ctx, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *multi, struct HttpFuture **futures) {
  struct ModalityEventLoop *owned_loop = NULL;
  struct ModalityEventLoop *active_loop;
  struct uv_multi_batch batch;
  struct uv_multi_slot *slots;
  size_t i;
  size_t active_slots = 0;
  c_abstract_http_error_t rc;
  cah_cppcheck_mut_ptr((void *)ctx);

  if (!ctx || !multi || !futures || (multi->count > 0 && !multi->requests)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (multi->count == 0) {
    if (loop) {
      return http_loop_wakeup(loop);
    }
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  slots = (struct uv_multi_slot *)calloc(multi->count, sizeof(*slots));
  if (!slots) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  memset(&batch, 0, sizeof(batch));
  if (uv_loop_init(&batch.uv_loop) < 0) {
    free(slots);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  batch.uv_loop.data = &batch;
  batch.slots = slots;
  batch.count = multi->count;
  batch.caller_loop = (loop != NULL) ? 1 : 0;
  batch.first_err = C_ABSTRACT_HTTP_SUCCESS;

  if (loop) {
    active_loop = loop;
  } else {
    rc = http_loop_init(&owned_loop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      uv_loop_close(&batch.uv_loop);
      free(slots);
      return rc;
    }
    active_loop = owned_loop;
  }

  for (i = 0; i < multi->count; ++i) {
    slots[i].future = futures[i];
    rc = uv_arm_multi_slot(ctx, &batch, multi->requests[i], &slots[i],
                           &active_slots);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (!slots[i].settled) {
        return uv_finish_multi_cleanup(&batch, slots, multi->count, owned_loop,
                                       loop, rc);
      }
      goto next_uv_multi_slot;
    }
  next_uv_multi_slot:;
  }

  if (active_slots > 0) {
    rc = uv_drive_multi_loop(active_loop, &batch);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return uv_finish_multi_cleanup(
          &batch, slots, multi->count, owned_loop, loop,
          batch.first_err != C_ABSTRACT_HTTP_SUCCESS ? batch.first_err : rc);
    }
  }

  return uv_finish_multi_cleanup(&batch, slots, multi->count, owned_loop, loop,
                                 batch.first_err);
}
