/**
 * @file http_raw_send.c
 * @brief Raw HTTP/1.1 keep-alive connection pool, synchronous dial/TLS
 * handshake, single-hop send, and redirect execution (`http_raw_send`).
 */

/* clang-format off */
#include <c_abstract_http/event_loop.h>
#include "http_raw_send.h"
#include "http_raw_wire.h"
/* clang-format on */

/** @brief Non-empty translation unit anchor typedef */
typedef int cah_http_raw_send_tu_guard_t;

#if !defined(CAH_DOS_NO_WATT32)
/**
 * @brief Close optional TLS session and underlying socket, preserving primary
 * error.
 * @param sock Socket handle (may be RAW_INVALID_SOCKET).
 * @param tls_hooks Optional TLS hook table.
 * @param tls_sess Optional TLS session pointer.
 * @param primary_rc Primary operation status to return if TLS close succeeds.
 * @return Cleanup error if TLS close failed, otherwise @p primary_rc.
 */
NO_DISCARD static c_abstract_http_error_t
raw_close_conn(raw_socket_t sock, const struct HttpRawTlsHooks *tls_hooks,
               void *tls_sess, c_abstract_http_error_t primary_rc) {
  c_abstract_http_error_t crc = C_ABSTRACT_HTTP_SUCCESS;
  if (tls_hooks && tls_sess) {
    crc = tls_hooks->close(tls_sess);
    if (crc != C_ABSTRACT_HTTP_SUCCESS) {
      if (sock != RAW_INVALID_SOCKET) {
        RAW_CLOSESOCKET(sock);
      }
      return (primary_rc != C_ABSTRACT_HTTP_SUCCESS) ? primary_rc : crc;
    }
  }
  if (sock != RAW_INVALID_SOCKET) {
    RAW_CLOSESOCKET(sock);
  }
  return primary_rc;
}

/**
 * @brief Tear down a stale dead pooled socket before reconnecting.
 * @param sock Stale socket handle.
 * @param tls_hooks Optional TLS hook table.
 * @param tls_sess Optional TLS session pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or best-effort TLS close status.
 */
NO_DISCARD static c_abstract_http_error_t
raw_stale_conn_free(raw_socket_t sock, const struct HttpRawTlsHooks *tls_hooks,
                    void *tls_sess) {
  return raw_close_conn(sock, tls_hooks, tls_sess, C_ABSTRACT_HTTP_SUCCESS);
}

/**
 * @brief Close and release heap fields of a single pooled keep-alive entry.
 * @param e Idle connection entry.
 * @return C_ABSTRACT_HTTP_SUCCESS or TLS close error enum.
 */
NO_DISCARD static c_abstract_http_error_t
raw_pool_close_entry(struct RawIdleConn *e) {
  raw_socket_t sock = e->sock;
  const struct HttpRawTlsHooks *hooks = e->tls_hooks;
  void *sess = e->tls_sess;
  free(e->host);
  free(e->proxy_url);
  memset(e, 0, sizeof(*e));
  e->sock = RAW_INVALID_SOCKET;
  return raw_close_conn(sock, hooks, sess, C_ABSTRACT_HTTP_SUCCESS);
}

/**
 * @brief Close and free all pooled idle keep-alive connections preserving
 * @p primary_rc.
 * @param c Raw transport context.
 * @param primary_rc Primary status to preserve if non-zero.
 * @return First observed error or C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t
raw_pool_clear_with_err(struct RawCtx *c, c_abstract_http_error_t primary_rc) {
  while (c->idle_count > 0U) {
    c_abstract_http_error_t rc;
    c->idle_count--;
    rc = raw_pool_close_entry(&c->idle_pool[c->idle_count]);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return raw_pool_clear_with_err(
          c, primary_rc != C_ABSTRACT_HTTP_SUCCESS ? primary_rc : rc);
    }
  }
  free(c->idle_pool);
  c->idle_pool = NULL;
  c->idle_cap = 0;
  return primary_rc;
}

/*
 * @brief Close and free all pooled idle keep-alive connections on @p c.
 * @param c Raw transport context.
 * @return C_ABSTRACT_HTTP_SUCCESS or first TLS close error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_pool_clear(struct RawCtx *c) {
  return raw_pool_clear_with_err(c, C_ABSTRACT_HTTP_SUCCESS);
}

/**
 * @brief Evict idle keep-alive connections from index @p start_idx preserving
 * @p primary_rc.
 * @param c Raw transport context.
 * @param now_ms Current timestamp in milliseconds.
 * @param start_idx Starting index in `c->idle_pool`.
 * @param primary_rc Primary status to preserve if non-zero.
 * @return First observed error or C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t
raw_pool_evict_from(struct RawCtx *c, abstract_http_int64_t now_ms,
                    size_t start_idx, c_abstract_http_error_t primary_rc) {
  long idle_ms =
      c->config.keep_alive_idle_ms > 0 ? c->config.keep_alive_idle_ms : 30000L;
  size_t i = start_idx;

  while (i < c->idle_count) {
    if ((now_ms - c->idle_pool[i].stored_ms) >=
        (abstract_http_int64_t)idle_ms) {
      struct RawIdleConn evicted = c->idle_pool[i];
      c_abstract_http_error_t rc;
      if (i + 1 < c->idle_count) {
        memmove(&c->idle_pool[i], &c->idle_pool[i + 1],
                (c->idle_count - i - 1) * sizeof(struct RawIdleConn));
      }
      c->idle_count--;
      rc = raw_pool_close_entry(&evicted);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        return raw_pool_evict_from(
            c, now_ms, i,
            primary_rc != C_ABSTRACT_HTTP_SUCCESS ? primary_rc : rc);
      }
    } else {
      ++i;
    }
  }
  return primary_rc;
}

/**
 * @brief Evict idle keep-alive connections exceeding `keep_alive_idle_ms`.
 * @param c Raw transport context.
 * @param out_now_ms Optional pointer receiving queried timestamp in ms.
 * @return C_ABSTRACT_HTTP_SUCCESS or first clock / TLS close error enum.
 */
NO_DISCARD static c_abstract_http_error_t
raw_pool_evict_expired(struct RawCtx *c, abstract_http_int64_t *out_now_ms) {
  abstract_http_int64_t now_ms = 0;
  c_abstract_http_error_t rc = c_abstract_http_get_time_ms(&now_ms);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  if (out_now_ms) {
    *out_now_ms = now_ms;
  }
  return raw_pool_evict_from(c, now_ms, 0U, C_ABSTRACT_HTTP_SUCCESS);
}

/**
 * @brief Check out a matching idle connection keyed by `(scheme, host, port,
 * proxy)`.
 * @param c Raw transport context (may be NULL).
 * @param is_https 1 for https://, 0 for http://.
 * @param host Target origin hostname.
 * @param port Target origin TCP port.
 * @param out_sock Output socket handle when reused.
 * @param io_tls_hooks In/out TLS hooks pointer.
 * @param out_tls_sess Output TLS session pointer when reused.
 * @param out_reused Set to 1 if a pooled connection was checked out, else 0.
 * @return C_ABSTRACT_HTTP_SUCCESS or eviction cleanup error.
 */
NO_DISCARD static c_abstract_http_error_t
raw_pool_checkout(struct RawCtx *c, int is_https, const char *host, int port,
                  raw_socket_t *out_sock,
                  const struct HttpRawTlsHooks **io_tls_hooks,
                  void **out_tls_sess, int *out_reused) {
  size_t idx;
  c_abstract_http_error_t rc;

  *out_reused = 0;
  if (!c || !c->config.keep_alive_enabled) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  rc = raw_pool_evict_expired(c, NULL);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  for (idx = c->idle_count; idx > 0; --idx) {
    size_t i = idx - 1U;
    struct RawIdleConn *e = &c->idle_pool[i];
    if (e->is_https == is_https && e->port == port &&
        math_cah_raw_strcasecmp(e->host, host) == 0 &&
        math_cah_raw_opt_streq(e->proxy_url, c->config.proxy_url)) {
      *out_sock = e->sock;
      *io_tls_hooks = e->tls_hooks;
      *out_tls_sess = e->tls_sess;
      free(e->host);
      free(e->proxy_url);
      if (i + 1 < c->idle_count) {
        memmove(&c->idle_pool[i], &c->idle_pool[i + 1],
                (c->idle_count - i - 1) * sizeof(struct RawIdleConn));
      }
      c->idle_count--;
      *out_reused = 1;
      return C_ABSTRACT_HTTP_SUCCESS;
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Determine whether an HTTP/1.1 connection is eligible to return to the
 * keep-alive pool.
 * @param rctx Raw transport context (may be NULL).
 * @param req Originating HTTP request.
 * @param res Parsed HTTP response.
 * @param framing_complete Non-zero if message framing completed without EOF.
 * @return 1 if connection can be parked for reuse, 0 otherwise.
 */
static int math_raw_can_keep_alive(const struct RawCtx *rctx,
                                   const struct HttpRequest *req,
                                   const struct HttpResponse *res,
                                   int framing_complete) {
  size_t i;
  if (!rctx || !rctx->config.keep_alive_enabled || !framing_complete) {
    return 0;
  }
  if ((rctx->config.version_mask & (unsigned int)HTTP_VERSION_1_0) &&
      !(rctx->config.version_mask & (unsigned int)HTTP_VERSION_1_1)) {
    return 0;
  }
  for (i = 0; i < req->headers.count; ++i) {
    if (math_cah_raw_strcasecmp(req->headers.headers[i].key, "Connection") ==
            0 &&
        math_cah_raw_strcasestr_has(req->headers.headers[i].value, "close")) {
      return 0;
    }
  }
  for (i = 0; i < res->headers.count; ++i) {
    if (math_cah_raw_strcasecmp(res->headers.headers[i].key, "Connection") ==
            0 &&
        math_cah_raw_strcasestr_has(res->headers.headers[i].value, "close")) {
      return 0;
    }
  }
  return 1;
}

/**
 * @brief Return a live HTTP/1.1 connection to `c->idle_pool`, enforcing LRU
 * capacity.
 * @param c Raw transport context.
 * @param is_https 1 for https://, 0 for http://.
 * @param host Origin hostname.
 * @param port Origin TCP port.
 * @param sock Connected socket descriptor.
 * @param tls_hooks Active TLS hooks or NULL.
 * @param tls_sess Active TLS session or NULL.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum (closing @p sock on failure).
 */
NO_DISCARD static c_abstract_http_error_t
raw_pool_checkin(struct RawCtx *c, int is_https, const char *host, int port,
                 raw_socket_t sock, const struct HttpRawTlsHooks *tls_hooks,
                 void *tls_sess) {
  size_t max_idle =
      c->config.max_idle_conns > 0 ? c->config.max_idle_conns : 8U;
  char *hdup = NULL;
  char *pdup = NULL;
  struct RawIdleConn *slot;
  abstract_http_int64_t now_ms = 0;
  c_abstract_http_error_t rc;

  rc = raw_pool_evict_expired(c, &now_ms);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return raw_close_conn(sock, tls_hooks, tls_sess, rc);
  }
  while (c->idle_count >= max_idle) {
    struct RawIdleConn evicted = c->idle_pool[0];
    if (c->idle_count > 1U) {
      memmove(&c->idle_pool[0], &c->idle_pool[1],
              (c->idle_count - 1U) * sizeof(struct RawIdleConn));
    }
    c->idle_count--;
    rc = raw_pool_close_entry(&evicted);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return raw_close_conn(sock, tls_hooks, tls_sess, rc);
    }
  }
  if (c->idle_count == c->idle_cap) {
    size_t new_cap = c->idle_cap == 0U ? 4U : c->idle_cap * 2U;
    struct RawIdleConn *np = (struct RawIdleConn *)realloc(
        c->idle_pool, new_cap * sizeof(struct RawIdleConn));
    if (!np) {
      return raw_close_conn(sock, tls_hooks, tls_sess,
                            C_ABSTRACT_HTTP_ERR_NOMEM);
    }
    c->idle_pool = np;
    c->idle_cap = new_cap;
  }
  rc = c_abstract_http_strdup(host, &hdup);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return raw_close_conn(sock, tls_hooks, tls_sess, rc);
  }
  if (c->config.proxy_url) {
    rc = c_abstract_http_strdup(c->config.proxy_url, &pdup);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(hdup);
      return raw_close_conn(sock, tls_hooks, tls_sess, rc);
    }
  }
  slot = &c->idle_pool[c->idle_count++];
  slot->is_https = is_https;
  slot->host = hdup;
  slot->port = port;
  slot->proxy_url = pdup;
  slot->sock = sock;
  slot->tls_hooks = tls_hooks;
  slot->tls_sess = tls_sess;
  slot->stored_ms = now_ms;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Dial TCP/proxy socket and complete optional TLS handshake to origin.
 * @param rctx Raw transport context (may be NULL).
 * @param host Origin hostname.
 * @param port Origin TCP port.
 * @param is_https 1 for https://, 0 for http://.
 * @param dial_host Immediate TCP dial hostname (origin or proxy).
 * @param dial_port Immediate TCP dial port.
 * @param has_proxy Non-zero when dialing through an explicit proxy.
 * @param socks_mode 0 for none/HTTP, 1 for socks5://, 2 for socks5h://.
 * @param conn_to Connect/handshake timeout in milliseconds.
 * @param tls_hooks Active TLS hooks (when @p is_https != 0).
 * @param out_sock Output connected socket descriptor.
 * @param out_tls_sess Output TLS session handle (or NULL).
 * @return C_ABSTRACT_HTTP_SUCCESS or mapped error code.
 */
NO_DISCARD static c_abstract_http_error_t
raw_dial_and_handshake(struct RawCtx *rctx, const char *host, int port,
                       int is_https, const char *dial_host, int dial_port,
                       int has_proxy, int socks_mode, long conn_to,
                       const struct HttpRawTlsHooks *tls_hooks,
                       raw_socket_t *out_sock, void **out_tls_sess) {
  raw_socket_t sock = RAW_INVALID_SOCKET;
  void *tls_sess = NULL;
  struct sockaddr_in addr;
  int conn_res = 0;
  c_abstract_http_error_t rc;

  *out_sock = RAW_INVALID_SOCKET;
  *out_tls_sess = NULL;

  rc = cah_raw_resolve_addr(dial_host, dial_port, &addr);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  sock = socket(AF_INET, SOCK_STREAM, 0);
  if (sock == RAW_INVALID_SOCKET) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }

  rc = cah_raw_make_socket_nonblocking(sock);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    RAW_CLOSESOCKET(sock);
    return rc;
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_connect_fail == 1) {
    RAW_CLOSESOCKET(sock);
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif

  conn_res = connect(sock, (struct sockaddr *)&addr, sizeof(addr));
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_connect_fail == 2) {
    conn_res = -1;
#if defined(_WIN32)
    WSASetLastError(WSAECONNREFUSED);
#else
    errno = ECONNREFUSED;
#endif
  } else if (g_mock_raw_connect_fail == 3) {
    conn_res = 0;
  }
#endif
  if (conn_res < 0) {
#if defined(_WIN32)
    if (WSAGetLastError() != WSAEWOULDBLOCK)
#else
    if (errno != EINPROGRESS)
#endif
    {
      RAW_CLOSESOCKET(sock);
      return C_ABSTRACT_HTTP_ERR_IO;
    }
  }

  rc = cah_raw_wait_socket(sock, 2, conn_to);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    RAW_CLOSESOCKET(sock);
    return rc;
  }

  rc = cah_raw_make_socket_blocking(sock);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    RAW_CLOSESOCKET(sock);
    return rc;
  }

  if (socks_mode != 0) {
    rc = cah_raw_socks5_handshake(rctx, sock, host, port,
                                  socks_mode == 2 ? 1 : 0);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      RAW_CLOSESOCKET(sock);
      return rc;
    }
  } else if (is_https && has_proxy) {
    rc = cah_raw_proxy_connect_tunnel(rctx, sock, host, port);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      RAW_CLOSESOCKET(sock);
      return rc;
    }
  }

  if (is_https) {
    rc = tls_hooks->open(tls_hooks->provider_data, (int)sock, host,
                         rctx ? &rctx->config : NULL, &tls_sess);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      RAW_CLOSESOCKET(sock);
      return rc;
    }
    for (;;) {
      int want = 0;
      rc = tls_hooks->handshake(tls_sess, &want);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        return raw_close_conn(sock, tls_hooks, tls_sess, rc);
      }
      if (want == 0) {
        break;
      }
      rc = cah_raw_wait_socket(sock, want, conn_to);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        return raw_close_conn(sock, tls_hooks, tls_sess, rc);
      }
    }
  }

  *out_sock = sock;
  *out_tls_sess = tls_sess;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Execute one single-hop HTTP/1.x transaction (without following
 * redirects).
 * @param rctx Raw transport context (may be NULL).
 * @param req Effective HTTP request.
 * @param res Output response pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t
cah_raw_send_single_hop(struct RawCtx *rctx, const struct HttpRequest *req,
                        struct HttpResponse **res) {
  raw_socket_t sock = RAW_INVALID_SOCKET;
  char *host = NULL;
  int port = 80;
  char *path = NULL;
  int is_https = 0;
  char *proxy_host = NULL;
  int proxy_port = 80;
  int socks_mode = 0;
  int has_proxy = 0;
  const char *dial_host = NULL;
  int dial_port = 80;
  int use_proxy_abs_uri = 0;
  int reused = 0;
  int conn_owned = 0;
  int framing_complete = 0;
  const struct HttpRawTlsHooks *tls_hooks = NULL;
  void *tls_sess = NULL;
  char *request_buf = NULL;
  size_t req_len = 0;
  char recv_buf[8192];
  struct HttpResponse *new_res = NULL;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  int recv_failed = 0;
  size_t body_len = 0;
  char *body = NULL;
  size_t body_cap = 0;
  long conn_to =
      math_cah_raw_timeout_ms(rctx, rctx ? rctx->config.connect_timeout_ms : 0);
  long write_to =
      math_cah_raw_timeout_ms(rctx, rctx ? rctx->config.write_timeout_ms : 0);
  long read_to =
      math_cah_raw_timeout_ms(rctx, rctx ? rctx->config.read_timeout_ms : 0);

  *res = NULL;

  rc = cah_raw_parse_url(req->url, &host, &port, &path, &is_https);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (is_https) {
    if (rctx && rctx->config.tls_version_mask != 0 &&
        (rctx->config.tls_version_mask & (unsigned int)HTTP_TLS_VERSION_ANY) ==
            0) {
      rc = C_ABSTRACT_HTTP_ERR_NOTSUP;
      goto cleanup;
    }
    rc = cah_raw_resolve_tls_hooks(rctx, &tls_hooks);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    if (!tls_hooks) {
      rc = C_ABSTRACT_HTTP_ERR_NOTSUP;
      goto cleanup;
    }
  }

  if (rctx && rctx->config.proxy_url) {
    rc = cah_raw_parse_proxy_url(rctx->config.proxy_url, &proxy_host,
                                 &proxy_port, &socks_mode);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    has_proxy = 1;
    dial_host = proxy_host;
    dial_port = proxy_port;
    use_proxy_abs_uri = (socks_mode == 0 && !is_https) ? 1 : 0;
  } else {
    dial_host = host;
    dial_port = port;
  }

  rc = raw_pool_checkout(rctx, is_https, host, port, &sock, &tls_hooks,
                         &tls_sess, &reused);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (reused) {
    conn_owned = 1;
  } else {
    rc = raw_dial_and_handshake(rctx, host, port, is_https, dial_host,
                                dial_port, has_proxy, socks_mode, conn_to,
                                tls_hooks, &sock, &tls_sess);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    conn_owned = 1;
  }

  rc = cah_raw_build_wire_request(rctx, req, host, path, use_proxy_abs_uri,
                                  &request_buf, &req_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  free(path);
  path = NULL;

  rc = cah_raw_io_write_all(sock, tls_hooks, tls_sess, request_buf, req_len,
                            write_to);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    if (!reused) {
      goto cleanup;
    }
    goto retry_stale_write;
  }
  goto after_initial_write;

retry_stale_write:;
  {
    conn_owned = 0;
    rc = raw_stale_conn_free(sock, tls_hooks, tls_sess);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      LOG_DEBUG("cah_raw_send_single_hop: stale close returned %d", (int)rc);
      goto dial_after_stale_write;
    }
  dial_after_stale_write:;
    sock = RAW_INVALID_SOCKET;
    tls_sess = NULL;
    reused = 0;
    rc = raw_dial_and_handshake(rctx, host, port, is_https, dial_host,
                                dial_port, has_proxy, socks_mode, conn_to,
                                tls_hooks, &sock, &tls_sess);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    conn_owned = 1;
    rc = cah_raw_io_write_all(sock, tls_hooks, tls_sess, request_buf, req_len,
                              write_to);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

after_initial_write:;
  if (!reused) {
    free(request_buf);
    request_buf = NULL;
  }

  new_res = (struct HttpResponse *)calloc(1, sizeof(struct HttpResponse));
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_res_alloc_fail) {
    free(new_res);
    new_res = NULL;
  }
#endif
  if (!new_res) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  rc = cah_raw_response_init_checked(new_res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(new_res);
    new_res = NULL;
    goto cleanup;
  }

  body_cap = 8192;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_realloc_fail == 4)
    body = NULL;
  else
#endif
    body = (char *)malloc(body_cap);
  if (!body) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  for (;;) {
    size_t nr_bytes = 0;
    int stale_eof = 0;

    if (tls_hooks && tls_sess) {
      int want = 0;
      rc = tls_hooks->read(tls_sess, recv_buf, sizeof(recv_buf), &nr_bytes,
                           &want);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      if (want != 0) {
        rc = cah_raw_wait_socket(sock, want, read_to);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          goto cleanup;
        }
        continue;
      }
      if (nr_bytes == 0) {
        if (reused && body_len == 0) {
          stale_eof = 1;
        } else {
          break;
        }
      }
    } else {
      int r_rc;
      rc = cah_raw_wait_socket(sock, 1, read_to);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      r_rc = (int)recv(sock, recv_buf, sizeof(recv_buf), 0);
      if (r_rc <= 0 && reused && body_len == 0) {
        stale_eof = 1;
      } else if (r_rc < 0) {
#if defined(_WIN32)
        int werr = WSAGetLastError();
        if ((werr == WSAECONNRESET || werr == WSAECONNABORTED) &&
            body_len > 0 && body && strstr(body, "\r\n\r\n") != NULL) {
          break;
        }
#endif
        recv_failed = 1;
        break;
      } else if (r_rc == 0) {
        break;
      } else {
        nr_bytes = (size_t)r_rc;
      }
    }

    if (stale_eof) {
      conn_owned = 0;
      rc = raw_stale_conn_free(sock, tls_hooks, tls_sess);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        LOG_DEBUG("cah_raw_send_single_hop: stale eof close returned %d",
                  (int)rc);
        goto dial_after_stale_eof;
      }
    dial_after_stale_eof:;
      sock = RAW_INVALID_SOCKET;
      tls_sess = NULL;
      reused = 0;
      rc = raw_dial_and_handshake(rctx, host, port, is_https, dial_host,
                                  dial_port, has_proxy, socks_mode, conn_to,
                                  tls_hooks, &sock, &tls_sess);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      conn_owned = 1;
      rc = cah_raw_io_write_all(sock, tls_hooks, tls_sess, request_buf, req_len,
                                write_to);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      free(request_buf);
      request_buf = NULL;
      continue;
    }

    if (request_buf) {
      free(request_buf);
      request_buf = NULL;
    }

    if (body_len + nr_bytes + 1 > body_cap
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
        || g_mock_raw_realloc_fail == 3
#endif
    ) {
      char *new_body;
      body_cap = (body_len + nr_bytes + 1) * 2;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
      if (g_mock_raw_realloc_fail == 3)
        new_body = NULL;
      else
#endif
        new_body = (char *)realloc(body, body_cap);
      if (!new_body) {
        recv_failed = 2;
        break;
      }
      body = new_body;
    }
    memcpy(body + body_len, recv_buf, nr_bytes);
    body_len += nr_bytes;
    body[body_len] = '\0';

    if (math_cah_raw_response_complete(body, body_len, req->method)) {
      framing_complete = 1;
      break;
    }
  }

  if (!rctx || !rctx->config.keep_alive_enabled || recv_failed) {
    conn_owned = 0;
    rc = raw_close_conn(
        sock, tls_hooks, tls_sess,
        recv_failed == 2
            ? C_ABSTRACT_HTTP_ERR_NOMEM
            : (recv_failed ? C_ABSTRACT_HTTP_ERR_IO : C_ABSTRACT_HTTP_SUCCESS));
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    rc = cah_raw_parse_wire_response(body, body_len, req, new_res);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  } else {
    rc = cah_raw_parse_wire_response(body, body_len, req, new_res);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    free(body);
    body = NULL;
    if (math_raw_can_keep_alive(rctx, req, new_res, framing_complete)) {
      conn_owned = 0;
      rc = raw_pool_checkin(rctx, is_https, host, port, sock, tls_hooks,
                            tls_sess);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
    } else {
      conn_owned = 0;
      rc = raw_close_conn(sock, tls_hooks, tls_sess, C_ABSTRACT_HTTP_SUCCESS);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
    }
  }

  *res = new_res;
  new_res = NULL;
  rc = C_ABSTRACT_HTTP_SUCCESS;

cleanup:;
  free(body);
  free(request_buf);
  free(proxy_host);
  free(path);
  free(host);
  if (new_res) {
    c_abstract_http_error_t saved_rc = rc;
    rc = http_response_free(new_res);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      saved_rc = rc;
      goto free_new_res_ptr;
    }
  free_new_res_ptr:;
    rc = saved_rc;
    free(new_res);
  }
  if (conn_owned) {
    return raw_close_conn(sock, tls_hooks, tls_sess, rc);
  }
  return rc;
}

/*
 * @brief Flatten multipart request parts into a temporary request copy when
 * needed.
 * @param req Input request.
 * @param flat_req Scratch request structure.
 * @param out_flattened Set to 1 when @p flat_req owns allocated resources.
 * @param out_eff Effective request pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_prepare_effective_req(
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

  rc = http_headers_init(&flat_req->headers);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  for (i = 0; i < req->headers.count; ++i) {
    rc = http_headers_add(&flat_req->headers, req->headers.headers[i].key,
                          req->headers.headers[i].value);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      c_abstract_http_error_t frc = http_headers_free(&flat_req->headers);
      if (frc != C_ABSTRACT_HTTP_SUCCESS) {
        return frc;
      }
      return rc;
    }
  }
  rc = http_request_flatten_parts(flat_req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    c_abstract_http_error_t frc;
    free(flat_req->body);
    flat_req->body = NULL;
    frc = http_headers_free(&flat_req->headers);
    if (frc != C_ABSTRACT_HTTP_SUCCESS) {
      return frc;
    }
    return rc;
  }
  *out_flattened = 1;
  *out_eff = flat_req;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Clean up flattened temporary request resources if active.
 * @param flat_req Scratch request structure.
 * @param flattened Non-zero when @p flat_req owns allocated memory.
 * @return C_ABSTRACT_HTTP_SUCCESS or cleanup error code.
 */
NO_DISCARD c_abstract_http_error_t
cah_raw_cleanup_effective_req(struct HttpRequest *flat_req, int flattened) {
  if (!flattened) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  free(flat_req->body);
  flat_req->body = NULL;
  return http_headers_free(&flat_req->headers);
}

/*
 * @brief Resolve an HTTP Location header against the current request URL.
 * @param cur_url Current request URL.
 * @param location Redirect Location header value.
 * @param out_url Newly allocated resolved URL string.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_resolve_redirect_url(
    const char *cur_url, const char *location, char **out_url) {
  char *host = NULL;
  int port = 80;
  char *path = NULL;
  int is_https = 0;
  size_t need;
  char *buf;
  c_abstract_http_error_t rc;

  if (strncmp(location, "http://", 7) == 0 ||
      strncmp(location, "https://", 8) == 0) {
    return c_abstract_http_strdup(location, out_url);
  }
  rc = cah_raw_parse_url(cur_url, &host, &port, &path, &is_https);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  free(path);

  need = strlen(host) + strlen(location) + 32;
  buf = (char *)malloc(need);
  if (!buf) {
    free(host);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(buf, need, "%s://%s:%d%s%s", is_https ? "https" : "http", host,
            port, location[0] == '/' ? "" : "/", location);
#else
  c89stringutils_snprintf(buf, need, "%s://%s:%d%s%s",
                          is_https ? "https" : "http", host, port,
                          location[0] == '/' ? "" : "/", location);
#endif
  free(host);
  *out_url = buf;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Check whether a response triggers an HTTP redirect hop.
 * @param rctx Raw context.
 * @param res Received response.
 * @param out_loc Output Location header value pointer when redirecting.
 * @return 1 if redirect should be followed, 0 otherwise.
 */
int math_cah_raw_should_redirect(const struct RawCtx *rctx,
                                 const struct HttpResponse *res,
                                 const char **out_loc) {
  size_t i;
  const char *loc = NULL;
  if (!rctx || !rctx->config.follow_redirects || !res) {
    return 0;
  }
  if (res->status_code != 301 && res->status_code != 302 &&
      res->status_code != 303 && res->status_code != 307 &&
      res->status_code != 308) {
    return 0;
  }
  for (i = 0; i < res->headers.count; ++i) {
    if (res->headers.headers[i].key &&
        math_cah_raw_strcasecmp(res->headers.headers[i].key, "Location") == 0) {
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

/*
 * @brief Release redirect and flattened request buffers at end of
 * `http_raw_send`.
 * @param redir_url Heap redirect URL or NULL.
 * @param flat_req Flattened scratch request.
 * @param flattened Non-zero when `flat_req` owns heap resources.
 * @param res In/out response pointer (freed if cleanup fails).
 * @param primary_rc Primary status to return when cleanup succeeds.
 * @return Final `c_abstract_http_error_t`.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_finish_send(
    char *redir_url, struct HttpRequest *flat_req, int flattened,
    struct HttpResponse **res, c_abstract_http_error_t primary_rc) {
  c_abstract_http_error_t cl_rc;
  free(redir_url);
  cl_rc = cah_raw_cleanup_effective_req(flat_req, flattened);
  if (cl_rc != C_ABSTRACT_HTTP_SUCCESS) {
    if (*res) {
      c_abstract_http_error_t frc = http_response_free(*res);
      if (frc != C_ABSTRACT_HTTP_SUCCESS) {
        free(*res);
        *res = NULL;
        return frc;
      }
      free(*res);
      *res = NULL;
    }
    return primary_rc != C_ABSTRACT_HTTP_SUCCESS ? primary_rc : cl_rc;
  }
  return primary_rc;
}

/** @brief Send an HTTP request over raw sockets */
NO_DISCARD c_abstract_http_error_t
http_raw_send(struct HttpTransportContext *ctx, const struct HttpRequest *req,
              struct HttpResponse **res) {
  struct RawCtx *rctx = (struct RawCtx *)ctx;
  struct HttpRequest flat_req;
  const struct HttpRequest *eff_req = NULL;
  struct HttpRequest hop_req;
  char *redir_url = NULL;
  int flattened = 0;
  int hop;
  c_abstract_http_error_t rc;

  LOG_DEBUG("http_raw_send: Entering");
  if (!req || !res) {
    LOG_DEBUG("http_raw_send: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *res = NULL;

  rc = cah_raw_prepare_effective_req(req, &flat_req, &flattened, &eff_req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  hop_req = *eff_req;
  for (hop = 0; hop <= RAW_MAX_REDIRECTS; ++hop) {
    const char *loc = NULL;
    char *next_url = NULL;
    c_abstract_http_error_t frc;
    int status;

    rc = cah_raw_send_single_hop(rctx, &hop_req, res);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return cah_raw_finish_send(redir_url, &flat_req, flattened, res, rc);
    }
    if (!math_cah_raw_should_redirect(rctx, *res, &loc)) {
      break;
    }
    if (hop == RAW_MAX_REDIRECTS) {
      frc = http_response_free(*res);
      if (frc != C_ABSTRACT_HTTP_SUCCESS) {
        free(*res);
        *res = NULL;
        return cah_raw_finish_send(redir_url, &flat_req, flattened, res, frc);
      }
      free(*res);
      *res = NULL;
      return cah_raw_finish_send(redir_url, &flat_req, flattened, res,
                                 C_ABSTRACT_HTTP_ERR_LOOP);
    }

    status = (*res)->status_code;
    rc = cah_raw_resolve_redirect_url(hop_req.url, loc, &next_url);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      frc = http_response_free(*res);
      if (frc != C_ABSTRACT_HTTP_SUCCESS) {
        free(*res);
        *res = NULL;
        return cah_raw_finish_send(redir_url, &flat_req, flattened, res, frc);
      }
      free(*res);
      *res = NULL;
      return cah_raw_finish_send(redir_url, &flat_req, flattened, res, rc);
    }
    frc = http_response_free(*res);
    if (frc != C_ABSTRACT_HTTP_SUCCESS) {
      free(*res);
      *res = NULL;
      free(next_url);
      return cah_raw_finish_send(redir_url, &flat_req, flattened, res, frc);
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

  return cah_raw_finish_send(redir_url, &flat_req, flattened, res,
                             C_ABSTRACT_HTTP_SUCCESS);
}

#endif /* !defined(CAH_DOS_NO_WATT32) */
