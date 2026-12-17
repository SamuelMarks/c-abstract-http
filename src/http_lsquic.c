/**
 * @file http_lsquic.c
 * @brief LiteSpeed QUIC (lsquic) HTTP/3 engine lifecycle, stream callbacks,
 * single-request send, and ModalityEventLoop stream-multiplexed batch driver.
 * @author Samuel Marks
 */

/* clang-format off */
#include <c_abstract_http/event_loop.h>
#include "http_lsquic_h3.h"
#include "http_lsquic_internal.h"
/* clang-format on */

/** @brief Reference count for lsquic global initialization */
static int g_lsquic_init_count = 0;

/**
 * @brief Bind newly opened lsquic stream to next queued batch slot and arm
 * write.
 * @param ctx Owning transport context.
 * @param s Newly opened lsquic stream handle.
 * @param out_st Output pointer to bound per-stream context.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_on_new_stream_impl(struct HttpTransportContext *ctx, lsquic_stream_t *s,
                       lsquic_stream_ctx_t **out_st) {
  lsquic_stream_ctx_t *st;
  if (!ctx || ctx->active_batch.next_idx >= ctx->active_batch.count) {
    *out_st = NULL;
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  st = &ctx->active_batch.streams[ctx->active_batch.next_idx++];
  if (lsquic_stream_wantwrite(s, 1) < 0) {
    LOG_DEBUG("lsq_on_new_stream_impl: lsquic_stream_wantwrite failed");
  }
  *out_st = st;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Handle lsquic stream write readiness logic.
 * @param s QUIC stream handle.
 * @param st Stream context pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_on_write_impl(lsquic_stream_t *s, lsquic_stream_ctx_t *st) {
  for (;;) {
    while (st->tx_off < st->tx.len) {
      long nw = lsquic_stream_write(s, st->tx.data + st->tx_off,
                                    st->tx.len - st->tx_off);
      if (nw <= 0) {
        st->err = C_ABSTRACT_HTTP_ERR_IO;
        st->done = 1;
        if (lsquic_stream_close(s) != 0) {
          LOG_DEBUG("lsq_on_write_impl: lsquic_stream_close failed");
        }
        return C_ABSTRACT_HTTP_ERR_IO;
      }
      st->tx_off += (size_t)nw;
    }
    if (st->req && st->req->read_chunk && !st->chunk_eof) {
      uint8_t frame[3 + 4096];
      size_t hdr_len;
      size_t nread = 0;
      c_abstract_http_error_t rc = st->req->read_chunk(
          st->req->read_chunk_user_data, frame + 3, 4096U, &nread);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        st->err = rc;
        st->done = 1;
        if (lsquic_stream_close(s) != 0) {
          LOG_DEBUG("lsq_on_write_impl: lsquic_stream_close failed");
        }
        return rc;
      }
      if (nread == 0) {
        st->chunk_eof = 1;
        break;
      }
      if (nread < 64U) {
        frame[1] = 0x00U;
        frame[2] = (uint8_t)nread;
        hdr_len = 2U;
      } else {
        frame[0] = 0x00U;
        frame[1] = (uint8_t)(0x40U | ((nread >> 8) & 0x3FU));
        frame[2] = (uint8_t)(nread & 0xFFU);
        hdr_len = 3U;
      }
      st->tx.len = 0;
      st->tx_off = 0;
      rc = cah_lsq_buf_append(&st->tx, frame + (3U - hdr_len), hdr_len + nread);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        st->err = rc;
        st->done = 1;
        if (lsquic_stream_close(s) != 0) {
          LOG_DEBUG("lsq_on_write_impl: lsquic_stream_close failed");
        }
        return rc;
      }
      continue;
    }
    break;
  }
  if (lsquic_stream_wantwrite(s, 0) < 0) {
    LOG_DEBUG("lsq_on_write_impl: lsquic_stream_wantwrite(0) failed");
  }
  if (lsquic_stream_shutdown(s, 1) != 0) {
    st->err = C_ABSTRACT_HTTP_ERR_IO;
    st->done = 1;
    if (lsquic_stream_close(s) != 0) {
      LOG_DEBUG("lsq_on_write_impl: lsquic_stream_close failed");
    }
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  if (lsquic_stream_wantread(s, 1) < 0) {
    LOG_DEBUG("lsq_on_write_impl: lsquic_stream_wantread(1) failed");
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Handle lsquic stream read readiness logic.
 * @param s QUIC stream handle.
 * @param st Stream context pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_on_read_impl(lsquic_stream_t *s, lsquic_stream_ctx_t *st) {
  c_abstract_http_error_t rc;
  for (;;) {
    uint8_t buf[2048];
    long nr = lsquic_stream_read(s, buf, sizeof(buf));
    if (nr < 0) {
      st->err = C_ABSTRACT_HTTP_ERR_IO;
      st->done = 1;
      if (lsquic_stream_close(s) != 0) {
        LOG_DEBUG("lsq_on_read_impl: lsquic_stream_close failed");
      }
      return C_ABSTRACT_HTTP_ERR_IO;
    }
    if (nr == 0) {
      if (lsquic_stream_wantread(s, 0) < 0) {
        LOG_DEBUG("lsq_on_read_impl: lsquic_stream_wantread(0) failed");
      }
      st->done = 1;
      if (lsquic_stream_close(s) != 0) {
        LOG_DEBUG("lsq_on_read_impl: lsquic_stream_close failed");
      }
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    rc = cah_lsq_buf_append(&st->rx, buf, (size_t)nr);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      st->err = rc;
      st->done = 1;
      if (lsquic_stream_close(s) != 0) {
        LOG_DEBUG("lsq_on_read_impl: lsquic_stream_close failed");
      }
      return rc;
    }
  }
}

/**
 * @brief LiteSpeed QUIC C-API new-connection callback trampoline.
 * @param stream_if_ctx Engine stream interface user pointer.
 * @param c Connection handle.
 * @return Opaque connection context pointer.
 */
static lsquic_conn_ctx_t *lsq_cb_on_new_conn(void *stream_if_ctx,
                                             lsquic_conn_t *c) {
  (void)c;
  return (lsquic_conn_ctx_t *)stream_if_ctx;
}

/**
 * @brief LiteSpeed QUIC C-API connection-closed callback trampoline.
 * @param c Connection handle.
 */
static void lsq_cb_on_conn_closed(lsquic_conn_t *c) {
#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_LSQUIC)
  struct HttpTransportContext *ctx =
      (struct HttpTransportContext *)lsquic_conn_get_ctx(c);
  if (ctx) {
    ctx->active_conn_closed = 1;
  }
#else
  (void)c;
#endif
}

/**
 * @brief Dispatch an enum-returning lsquic helper inside a pointer C-ABI
 * callback.
 * @param expr Expression returning `c_abstract_http_error_t`.
 * @param ok_ptr Pointer returned on `C_ABSTRACT_HTTP_SUCCESS`.
 */
#define LSQ_PTR_CB_DISPATCH(expr, ok_ptr)                                      \
  do {                                                                         \
    c_abstract_http_error_t _cb_rc = (expr);                                   \
    if (_cb_rc != C_ABSTRACT_HTTP_SUCCESS) {                                   \
      return NULL;                                                             \
    }                                                                          \
    return (ok_ptr);                                                           \
  } while (0)

/**
 * @brief Dispatch an enum-returning lsquic helper inside a void C-ABI callback.
 * @param expr Expression returning `c_abstract_http_error_t`.
 */
#define LSQ_VOID_CB_DISPATCH(expr)                                             \
  do {                                                                         \
    c_abstract_http_error_t _cb_rc = (expr);                                   \
    if (_cb_rc != C_ABSTRACT_HTTP_SUCCESS) {                                   \
      LOG_DEBUG("lsquic_cb: helper returned %d", (int)_cb_rc);                 \
    }                                                                          \
  } while (0)

/**
 * @brief LiteSpeed QUIC C-API new-stream callback trampoline.
 * @param stream_if_ctx Engine stream interface user pointer.
 * @param s Stream handle.
 * @return Stream context pointer.
 */
static lsquic_stream_ctx_t *lsq_cb_on_new_stream(void *stream_if_ctx,
                                                 lsquic_stream_t *s) {
  struct HttpTransportContext *ctx =
      (struct HttpTransportContext *)stream_if_ctx;
  lsquic_stream_ctx_t *st = NULL;
  LSQ_PTR_CB_DISPATCH(lsq_on_new_stream_impl(ctx, s, &st), st);
}

/**
 * @brief LiteSpeed QUIC C-API stream-write callback trampoline.
 * @param s Stream handle.
 * @param h Stream context pointer.
 */
static void lsq_cb_on_write(lsquic_stream_t *s, lsquic_stream_ctx_t *h) {
  if (!h) {
    return;
  }
  LSQ_VOID_CB_DISPATCH(lsq_on_write_impl(s, h));
}

/**
 * @brief LiteSpeed QUIC C-API stream-read callback trampoline.
 * @param s Stream handle.
 * @param h Stream context pointer.
 */
static void lsq_cb_on_read(lsquic_stream_t *s, lsquic_stream_ctx_t *h) {
  if (!h) {
    return;
  }
  LSQ_VOID_CB_DISPATCH(lsq_on_read_impl(s, h));
}

/**
 * @brief LiteSpeed QUIC C-API stream-close callback trampoline.
 * @param s Stream handle.
 * @param h Stream context pointer.
 */
static void lsq_cb_on_close(lsquic_stream_t *s, lsquic_stream_ctx_t *h) {
  (void)s;
  if (h) {
    h->done = 1;
  }
}

/** @brief Static LiteSpeed QUIC stream callback dispatch table */
static const struct lsquic_stream_if g_lsq_stream_if = {
    lsq_cb_on_new_conn, lsq_cb_on_conn_closed, lsq_cb_on_new_stream,
    lsq_cb_on_read,     lsq_cb_on_write,       lsq_cb_on_close};

NO_DISCARD c_abstract_http_error_t http_lsquic_global_init(void) {
  if (g_lsquic_init_count == 0) {
    if (lsquic_global_init(LSQUIC_GLOBAL_CLIENT) != 0) {
      return C_ABSTRACT_HTTP_ERR_IO;
    }
  }
  g_lsquic_init_count++;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t http_lsquic_global_cleanup(void) {
  if (g_lsquic_init_count > 0 && --g_lsquic_init_count == 0) {
    lsquic_global_cleanup();
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_LSQUIC)
/**
 * @brief Transmit outbound QUIC packets generated by lsquic over UDP.
 * @param packets_out_ctx Engine packet-out user pointer (`ctx`).
 * @param specs Array of outbound packet specifications.
 * @param n_specs Count of entries in @p specs.
 * @return Number of packets sent or -1 on error.
 */
static int lsq_packets_out_cb(void *packets_out_ctx,
                              const struct lsquic_out_spec *specs,
                              unsigned n_specs) {
  struct HttpTransportContext *ctx =
      (struct HttpTransportContext *)packets_out_ctx;
  unsigned n;
  if (!ctx || ctx->udp_fd == LSQ_INVALID_SOCK) {
    return -1;
  }
  for (n = 0; n < n_specs; ++n) {
    uint8_t dg[1500];
    size_t dg_len = 0;
    size_t v;
    for (v = 0; v < specs[n].iovlen; ++v) {
      if (dg_len + specs[n].iov[v].iov_len > sizeof(dg)) {
        break;
      }
      memcpy(dg + dg_len, specs[n].iov[v].iov_base, specs[n].iov[v].iov_len);
      dg_len += specs[n].iov[v].iov_len;
    }
    if (sendto(ctx->udp_fd, (const char *)dg, (int)dg_len, 0, specs[n].dest_sa,
               specs[n].dest_sa->sa_family == AF_INET6
                   ? (int)sizeof(struct sockaddr_in6)
                   : (int)sizeof(struct sockaddr_in)) < 0) {
      return (int)n;
    }
  }
  return (int)n_specs;
}
#endif

NO_DISCARD c_abstract_http_error_t
http_lsquic_context_init(struct HttpTransportContext **ctx) {
  struct HttpTransportContext *c;
  struct lsquic_engine_api eapi;
  c_abstract_http_error_t rc;

  if (!ctx) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_lsquic_context_init_fail) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
#endif

  c = (struct HttpTransportContext *)calloc(1, sizeof(*c));
  if (!c) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_lsquic_config_init_fail) {
    free(c);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
#endif
  rc = http_config_init(&c->config);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(c);
    return rc;
  }

  lsquic_engine_init_settings(&c->settings, LSENG_HTTP);
  memset(&eapi, 0, sizeof(eapi));
  eapi.ea_settings = &c->settings;
  eapi.ea_stream_if = &g_lsq_stream_if;
  eapi.ea_stream_if_ctx = c;
#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_LSQUIC)
  c->udp_fd = LSQ_INVALID_SOCK;
  eapi.ea_packets_out = lsq_packets_out_cb;
  eapi.ea_packets_out_ctx = c;
#endif
  eapi.ea_alpn = "h3";

  c->engine = lsquic_engine_new(LSENG_HTTP, &eapi);
  if (!c->engine) {
    c_abstract_http_error_t free_rc = http_config_free(&c->config);
    if (free_rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(c);
      return free_rc;
    }
    free(c);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  *ctx = c;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
http_lsquic_context_free(struct HttpTransportContext *ctx) {
  c_abstract_http_error_t rch;
  if (!ctx) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (ctx->engine) {
    lsquic_engine_destroy(ctx->engine);
    ctx->engine = NULL;
  }
  free(ctx->proxy_host);
  ctx->proxy_host = NULL;
  rch = http_config_free(&ctx->config);
  if (rch != C_ABSTRACT_HTTP_SUCCESS) {
    free(ctx);
    return rch;
  }
  free(ctx);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Replace a heap-allocated string field with an optional duplicate.
 * @param dst Target string pointer to replace.
 * @param src Optional source string to duplicate.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t lsq_replace_str(char **dst,
                                                          const char *src) {
  free(*dst);
  *dst = NULL;
  if (!src) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  return c_abstract_http_strdup(src, dst);
}

NO_DISCARD c_abstract_http_error_t http_lsquic_config_apply(
    struct HttpTransportContext *ctx, const struct HttpConfig *config) {
  c_abstract_http_error_t rc;
  if (!ctx || !config) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  free(ctx->proxy_host);
  ctx->proxy_host = NULL;
  ctx->proxy_port = 0;

  if (config->proxy_url) {
    const char *sep = strstr(config->proxy_url, "://");
    char *pscheme = NULL;
    char *ppath = NULL;
    if (!sep) {
      return C_ABSTRACT_HTTP_ERR_INVAL;
    }
    if (!((sep - config->proxy_url == 4 &&
           strncmp(config->proxy_url, "http", 4) == 0) ||
          (sep - config->proxy_url == 5 &&
           strncmp(config->proxy_url, "https", 5) == 0) ||
          (sep - config->proxy_url == 6 &&
           strncmp(config->proxy_url, "masque", 6) == 0))) {
      return C_ABSTRACT_HTTP_ERR_NOTSUP;
    }
    rc = cah_lsq_parse_url(config->proxy_url, &pscheme, &ctx->proxy_host,
                           &ctx->proxy_port, &ppath);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(pscheme);
      free(ppath);
      return rc;
    }
    free(pscheme);
    free(ppath);
  }

  rc = lsq_replace_str(&ctx->config.user_agent, config->user_agent);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = lsq_replace_str(&ctx->config.proxy_url, config->proxy_url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = lsq_replace_str(&ctx->config.proxy_username, config->proxy_username);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = lsq_replace_str(&ctx->config.proxy_password, config->proxy_password);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = c_abstract_http_h3_apply_tls_config(&ctx->config, config);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  ctx->verify_peer = config->verify_peer;
  ctx->timeout_ms = (unsigned int)config->timeout_ms;
  if (config->timeout_ms > 0) {
    ctx->settings.es_idle_conn_to = (unsigned)(config->timeout_ms * 1000);
  }
  if (config->connect_timeout_ms > 0) {
    ctx->settings.es_handshake_to =
        (unsigned)(config->connect_timeout_ms * 1000);
  }
  ctx->is_configured = 1;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Flatten multipart parts into a temporary request copy when needed.
 * @param req Input caller request.
 * @param flat_req Scratch request structure to populate if parts are present.
 * @param out_flattened Set to 1 if @p flat_req owns flattened resources.
 * @param out_eff Output pointer to the effective request to transmit.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_prepare_effective_request(const struct HttpRequest *req,
                              struct HttpRequest *flat_req, int *out_flattened,
                              const struct HttpRequest **out_eff) {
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
      c_abstract_http_error_t frc;
      frc = http_headers_free(&flat_req->headers);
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

/**
 * @brief Release flattened temporary request resources if active.
 * @param flat_req Scratch request structure.
 * @param flattened Non-zero when @p flat_req owns allocated headers/body.
 * @return C_ABSTRACT_HTTP_SUCCESS or cleanup error code.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_cleanup_effective_request(struct HttpRequest *flat_req, int flattened) {
  if (!flattened) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  free(flat_req->body);
  flat_req->body = NULL;
  return http_headers_free(&flat_req->headers);
}

/**
 * @brief Free a partially initialized response pointer and return error code.
 * @param res In/out response pointer to release and clear.
 * @param orig_rc Fallback error code if response cleanup succeeds.
 * @return Cleanup error code if cleanup failed, otherwise @p orig_rc.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_cleanup_failed_res(struct HttpResponse **res,
                       c_abstract_http_error_t orig_rc) {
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

/**
 * @brief Release temporary raw TCP fallback context and return final status.
 * @param raw_ctx Raw transport context to free.
 * @param res In/out response pointer.
 * @param orig_rc Primary status from fallback send.
 * @return Cleanup error if context cleanup fails, otherwise @p orig_rc.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_raw_ctx_cleanup(struct HttpTransportContext *raw_ctx,
                    struct HttpResponse **res,
                    c_abstract_http_error_t orig_rc) {
  c_abstract_http_error_t frc;
  frc = http_raw_context_free(raw_ctx);
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return lsq_cleanup_failed_res(res, frc);
  }
  return orig_rc;
}

/**
 * @brief Downgrade failed HTTP/3 QUIC request to TCP HTTP/1.1 raw transport.
 * @param cfg Active transport configuration.
 * @param eff_req Effective HTTP request.
 * @param res Output response pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or fallback error code.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_fallback_tcp(const struct HttpConfig *cfg,
                 const struct HttpRequest *eff_req, struct HttpResponse **res) {
  struct HttpTransportContext *raw_ctx = NULL;
  c_abstract_http_error_t rc;

  rc = http_raw_context_init(&raw_ctx);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = http_raw_config_apply(raw_ctx, cfg);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return lsq_raw_ctx_cleanup(raw_ctx, res, rc);
  }
  rc = http_raw_send(raw_ctx, eff_req, res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return lsq_raw_ctx_cleanup(raw_ctx, res, rc);
  }
  return lsq_raw_ctx_cleanup(raw_ctx, res, C_ABSTRACT_HTTP_SUCCESS);
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM) &&                                       \
    !defined(C_ABSTRACT_HTTP_HAVE_REAL_LSQUIC)
/**
 * @brief Convert a 16-bit port from host byte order to network byte order.
 * @param hostshort Port in host byte order.
 * @return Port in network byte order.
 */
static unsigned short math_lsq_htons(unsigned short hostshort) {
  unsigned short out;
  unsigned char *p = (unsigned char *)&out;
  p[0] = (unsigned char)((hostshort >> 8) & 0xFFU);
  p[1] = (unsigned char)(hostshort & 0xFFU);
  return out;
}
#endif

/**
 * @brief Execute a single HTTP/3 transaction over lsquic UDP QUIC.
 * @param ctx Transport context.
 * @param req Effective HTTP request.
 * @param res Output response pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_send_quic_once(struct HttpTransportContext *ctx,
                   const struct HttpRequest *req, struct HttpResponse **res) {
  char *scheme = NULL;
  char *host = NULL;
  char *path = NULL;
  unsigned short port = 443;
  unsigned short conn_port;
  const char *conn_host;
  struct lsquic_stream_ctx st;
#if defined(C_ABSTRACT_HTTP_TEST_OOM) &&                                       \
    !defined(C_ABSTRACT_HTTP_HAVE_REAL_LSQUIC)
  struct sockaddr_in peer_sa;
#else
  struct addrinfo hints;
  struct addrinfo *ai = NULL;
  struct sockaddr_storage local_ss;
  socklen_t local_len = (socklen_t)sizeof(local_ss);
  char port_str[16];
  lsq_udp_sock_t sfd = LSQ_INVALID_SOCK;
  unsigned int elapsed = 0;
  unsigned int budget;
#endif
  lsquic_conn_t *conn = NULL;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  memset(&st, 0, sizeof(st));

  rc = cah_lsq_parse_url(req->url, &scheme, &host, &port, &path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = c_abstract_http_h3_verify_peer_tls(&ctx->config, scheme, host);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  st.req = req;
  rc = cah_lsq_serialize_request(ctx, req, scheme, host, path, &st.tx);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_lsquic_res_alloc_fail) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }
#endif
  *res = (struct HttpResponse *)calloc(1, sizeof(**res));
  if (!*res) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_lsquic_res_init_fail) {
    free(*res);
    *res = NULL;
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }
#endif
  rc = http_response_init(*res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(*res);
    *res = NULL;
    goto cleanup;
  }

  conn_host = ctx->proxy_host ? ctx->proxy_host : host;
  conn_port = ctx->proxy_host ? ctx->proxy_port : port;

#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_LSQUIC)
  budget = ctx->timeout_ms > 0 ? ctx->timeout_ms : 15000U;
  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_DGRAM;
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(port_str, sizeof(port_str), "%u", (unsigned int)conn_port);
#else
  c89stringutils_snprintf(port_str, sizeof(port_str), "%u",
                          (unsigned int)conn_port);
#endif
  if (getaddrinfo(conn_host, port_str, &hints, &ai) != 0 || !ai) {
    rc = C_ABSTRACT_HTTP_ERR_HOSTUNREACH;
    goto cleanup;
  }
  sfd = socket(ai->ai_family, SOCK_DGRAM, 0);
  if (sfd == LSQ_INVALID_SOCK) {
    rc = C_ABSTRACT_HTTP_ERR_IO;
    goto cleanup;
  }
  memset(&local_ss, 0, sizeof(local_ss));
  local_ss.ss_family = ai->ai_family;
  if (bind(sfd, (struct sockaddr *)&local_ss, (socklen_t)ai->ai_addrlen) != 0 ||
      getsockname(sfd, (struct sockaddr *)&local_ss, &local_len) != 0) {
    rc = C_ABSTRACT_HTTP_ERR_IO;
    goto cleanup;
  }
  ctx->udp_fd = sfd;
  ctx->active_conn_closed = 0;
  ctx->active_batch.streams = &st;
  ctx->active_batch.count = 1;
  ctx->active_batch.next_idx = 0;

  conn = lsquic_engine_connect(ctx->engine, N_LSQVER,
                               (struct sockaddr *)&local_ss, ai->ai_addr, ctx,
                               NULL, conn_host, 0, NULL, 0, NULL, 0);
  if (!conn) {
    rc = C_ABSTRACT_HTTP_ERR_CONNREFUSED;
    goto cleanup;
  }

  lsquic_conn_make_stream(conn);
  lsquic_engine_process_conns(ctx->engine);
  if (lsquic_engine_has_unsent_packets(ctx->engine)) {
    lsquic_engine_send_unsent_packets(ctx->engine);
  }

  while (!st.done && st.err == C_ABSTRACT_HTTP_SUCCESS && elapsed < budget) {
    fd_set rfds;
    struct timeval tv;
    int diff_us = 50000;
    int has_tick;
    int sel;
    has_tick = lsquic_engine_earliest_adv_tick(ctx->engine, &diff_us);
    if (!has_tick) {
      diff_us = 25000;
    } else if (diff_us < 1000) {
      diff_us = 1000;
    } else if (diff_us > 50000) {
      diff_us = 50000;
    }
    FD_ZERO(&rfds);
    FD_SET(sfd, &rfds);
    tv.tv_sec = diff_us / 1000000;
    tv.tv_usec = diff_us % 1000000;
    sel = select((int)sfd + 1, &rfds, NULL, NULL, &tv);
    if (sel > 0 && FD_ISSET(sfd, &rfds)) {
      uint8_t rbuf[1500];
      struct sockaddr_storage peer_from;
      socklen_t from_len = (socklen_t)sizeof(peer_from);
      long nr = (long)recvfrom(sfd, (char *)rbuf, sizeof(rbuf), 0,
                               (struct sockaddr *)&peer_from, &from_len);
      if (nr > 0) {
        int pkt_rc = lsquic_engine_packet_in(
            ctx->engine, rbuf, (size_t)nr, (struct sockaddr *)&local_ss,
            (struct sockaddr *)&peer_from, ctx, 0);
        if (pkt_rc < 0) {
          LOG_DEBUG("http_lsquic_send: packet_in returned %d", pkt_rc);
        }
      }
    } else {
      elapsed += (unsigned int)((diff_us + 999) / 1000);
    }
    lsquic_engine_process_conns(ctx->engine);
    if (lsquic_engine_has_unsent_packets(ctx->engine)) {
      lsquic_engine_send_unsent_packets(ctx->engine);
    }
  }

  if (conn && !ctx->active_conn_closed) {
    int drain_i;
    lsquic_conn_close(conn);
    for (drain_i = 0; drain_i < 16 && !ctx->active_conn_closed; ++drain_i) {
      lsquic_engine_process_conns(ctx->engine);
      if (lsquic_engine_has_unsent_packets(ctx->engine)) {
        lsquic_engine_send_unsent_packets(ctx->engine);
      }
    }
  }
  conn = NULL;
  if (!st.done && st.err == C_ABSTRACT_HTTP_SUCCESS) {
    st.err = C_ABSTRACT_HTTP_ERR_TIMEOUT;
  }
#else
  memset(&peer_sa, 0, sizeof(peer_sa));
  peer_sa.sin_family = AF_INET;
  peer_sa.sin_port = math_lsq_htons(conn_port);

  ctx->active_batch.streams = &st;
  ctx->active_batch.count = 1;
  ctx->active_batch.next_idx = 0;

  conn =
      lsquic_engine_connect(ctx->engine, 0, NULL, (struct sockaddr *)&peer_sa,
                            ctx, NULL, conn_host, 0, NULL, 0, NULL, 0);
  if (!conn) {
    rc = C_ABSTRACT_HTTP_ERR_CONNREFUSED;
    goto cleanup;
  }

  lsquic_conn_make_stream(conn);
  lsquic_engine_process_conns(ctx->engine);
  lsquic_conn_close(conn);
  conn = NULL;
#endif

  if (st.err != C_ABSTRACT_HTTP_SUCCESS) {
    rc = st.err;
    goto cleanup;
  }

  rc = cah_lsq_decode_response(ctx, req, st.rx.data, st.rx.len, *res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

cleanup:;
#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_LSQUIC)
  if (conn && !ctx->active_conn_closed) {
    int drain_i;
    lsquic_conn_close(conn);
    for (drain_i = 0; drain_i < 16 && !ctx->active_conn_closed; ++drain_i) {
      lsquic_engine_process_conns(ctx->engine);
      if (lsquic_engine_has_unsent_packets(ctx->engine)) {
        lsquic_engine_send_unsent_packets(ctx->engine);
      }
    }
  }
  ctx->udp_fd = LSQ_INVALID_SOCK;
  if (sfd != LSQ_INVALID_SOCK) {
    LSQ_CLOSE_SOCK(sfd);
  }
  if (ai) {
    freeaddrinfo(ai);
  }
#endif
  ctx->active_batch.streams = NULL;
  ctx->active_batch.count = 0;
  ctx->active_batch.next_idx = 0;
  free(scheme);
  free(host);
  free(path);
  free(st.tx.data);
  free(st.rx.data);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return lsq_cleanup_failed_res(res, rc);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Clean up flattened request scratch state and finalize
 * `http_lsquic_send`.
 * @param flat_req Scratch request structure.
 * @param flattened Non-zero when @p flat_req owns allocated buffers.
 * @param res In/out response pointer.
 * @param orig_rc Primary send result.
 * @return Final status enum.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_finish_send(struct HttpRequest *flat_req, int flattened,
                struct HttpResponse **res, c_abstract_http_error_t orig_rc) {
  c_abstract_http_error_t cl_rc;
  cl_rc = lsq_cleanup_effective_request(flat_req, flattened);
  if (cl_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return lsq_cleanup_failed_res(res, cl_rc);
  }
  return orig_rc;
}

/**
 * @brief Execute one hop over lsquic QUIC with optional TCP fallback.
 * @param ctx Transport context.
 * @param eff_req Effective request for current hop.
 * @param res Output response pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_send_hop_once(struct HttpTransportContext *ctx,
                  const struct HttpRequest *eff_req,
                  struct HttpResponse **res) {
  c_abstract_http_error_t rc = lsq_send_quic_once(ctx, eff_req, res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    if (ctx->config.http3_fallback && (rc == C_ABSTRACT_HTTP_ERR_CONNREFUSED ||
                                       rc == C_ABSTRACT_HTTP_ERR_IO)) {
      return lsq_fallback_tcp(&ctx->config, eff_req, res);
    }
    return rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
http_lsquic_send(struct HttpTransportContext *ctx,
                 const struct HttpRequest *req, struct HttpResponse **res) {
  struct HttpRequest flat_req;
  struct HttpRequest hop_req;
  const struct HttpRequest *eff_req = NULL;
  char *redir_url = NULL;
  int flattened = 0;
  int hop;
  c_abstract_http_error_t rc;

  cah_cppcheck_mut_ptr((void *)ctx);
  if (!ctx || !req || !res) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *res = NULL;
  if (!ctx->is_configured || !ctx->engine) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  rc = lsq_prepare_effective_request(req, &flat_req, &flattened, &eff_req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  hop_req = *eff_req;
  for (hop = 0;; ++hop) {
    const char *loc = NULL;
    rc = lsq_send_hop_once(ctx, &hop_req, res);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(redir_url);
      return lsq_finish_send(&flat_req, flattened, res, rc);
    }
    if (!math_c_abstract_http_should_redirect(ctx->config.follow_redirects,
                                              *res, &loc)) {
      break;
    }
    rc = c_abstract_http_h3_advance_redirect(&hop_req, &redir_url, res, loc,
                                             hop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(redir_url);
      return lsq_finish_send(&flat_req, flattened, res,
                             lsq_cleanup_failed_res(res, rc));
    }
  }

  free(redir_url);
  return lsq_finish_send(&flat_req, flattened, res, C_ABSTRACT_HTTP_SUCCESS);
}

/** @brief Per-slot parsed URL & response state for `http_lsquic_send_multi` */
struct lsq_multi_slot {
  /** @brief Parsed scheme */
  char *scheme;
  /** @brief Parsed host */
  char *host;
  /** @brief Parsed path */
  char *path;
  /** @brief Parsed UDP port */
  unsigned short port;
  /** @brief Allocated response */
  struct HttpResponse *res;
};

/** @brief Batch coordinator driven by `ModalityEventLoop` */
struct lsq_multi_batch {
  /** @brief Transport context */
  struct HttpTransportContext *ctx;
  /** @brief Multi-request descriptor */
  const struct HttpMultiRequest *multi;
  /** @brief Output futures array */
  struct HttpFuture **futures;
  /** @brief Per-slot metadata array */
  struct lsq_multi_slot *slots;
  /** @brief Concurrent `lsquic_stream_ctx` array */
  struct lsquic_stream_ctx *streams;
  /** @brief Non-zero when caller supplied loop */
  int caller_loop;
  /** @brief Non-zero once `lsq_multi_tick_cb` has begun executing */
  int tick_fired;
  /** @brief Non-zero once `http_loop_stop` has been issued for `caller_loop` */
  int loop_stopped;
  /** @brief First observed error */
  c_abstract_http_error_t first_err;
};

/**
 * @brief Record first batch error and stop caller `ModalityEventLoop` if set.
 * @param loop Active event loop.
 * @param b Batch coordinator.
 * @param err Failure status to record.
 * @return Loop-stop error if non-zero, otherwise @p err.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_stop_batch_on_err(struct ModalityEventLoop *loop, struct lsq_multi_batch *b,
                      c_abstract_http_error_t err) {
  b->first_err = err;
  if (b->caller_loop && !b->loop_stopped) {
    c_abstract_http_error_t src;
    b->loop_stopped = 1;
    src = http_loop_stop(loop);
    if (src != C_ABSTRACT_HTTP_SUCCESS) {
      b->first_err = src;
      return src;
    }
  }
  return err;
}

/**
 * @brief Settle one slot via single-request `http_lsquic_send` fallback/path.
 * @param loop Active event loop.
 * @param b Batch coordinator.
 * @param idx Slot index.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_settle_single_slot(struct ModalityEventLoop *loop,
                       struct lsq_multi_batch *b, size_t idx) {
  struct HttpResponse *single_res = NULL;
  c_abstract_http_error_t rc =
      http_lsquic_send(b->ctx, b->multi->requests[idx], &single_res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    b->futures[idx]->response = single_res;
    b->futures[idx]->error_code = rc;
    b->futures[idx]->is_ready = 1;
    return lsq_stop_batch_on_err(loop, b, rc);
  }
  b->futures[idx]->response = single_res;
  b->futures[idx]->error_code = C_ABSTRACT_HTTP_SUCCESS;
  b->futures[idx]->is_ready = 1;
  return C_ABSTRACT_HTTP_SUCCESS;
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM) &&                                       \
    !defined(C_ABSTRACT_HTTP_HAVE_REAL_LSQUIC)
/**
 * @brief Free stream buffers across `[start_slot .. end_slot]`, settle
 * `futures[fail_idx]`, and stop caller loop if set.
 * @param loop Active event loop.
 * @param b Batch coordinator.
 * @param start_slot Group start index.
 * @param end_slot Inclusive end slot index to clean.
 * @param fail_idx Failing slot index.
 * @param primary_rc Primary error enum.
 * @return Cleanup or loop-stop error if non-zero, otherwise @p primary_rc.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_abort_mux_slot(struct ModalityEventLoop *loop, struct lsq_multi_batch *b,
                   size_t start_slot, size_t end_slot, size_t fail_idx,
                   c_abstract_http_error_t primary_rc) {
  size_t k;
  c_abstract_http_error_t out_rc = primary_rc;
  for (k = start_slot; k <= end_slot; ++k) {
    struct lsq_multi_slot *sk = &b->slots[k];
    struct lsquic_stream_ctx *stk = &b->streams[k - start_slot];
    free(stk->tx.data);
    stk->tx.data = NULL;
    free(stk->rx.data);
    stk->rx.data = NULL;
    free(sk->scheme);
    free(sk->host);
    free(sk->path);
    sk->scheme = sk->host = sk->path = NULL;
    if (sk->res) {
      struct HttpResponse *tmp_r = sk->res;
      c_abstract_http_error_t saved_rc = out_rc;
      sk->res = NULL;
      out_rc = http_response_free(tmp_r);
      if (out_rc != C_ABSTRACT_HTTP_SUCCESS) {
        free(tmp_r);
        goto lsq_abort_next_slot;
      }
      out_rc = saved_rc;
      free(tmp_r);
    }
  lsq_abort_next_slot:;
  }
  b->futures[fail_idx]->response = NULL;
  b->futures[fail_idx]->error_code = out_rc;
  b->futures[fail_idx]->is_ready = 1;
  return lsq_stop_batch_on_err(loop, b, out_rc);
}
#endif

/**
 * @brief Event-loop tick callback multiplexing `N` concurrent streams via
 * `lsquic_conn_make_stream` and `lsquic_engine_earliest_adv_tick`.
 * @param loop Active event loop.
 * @param timer_id Fired timer ID.
 * @param user_data Pointer to `struct lsq_multi_batch`.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_multi_tick_cb(struct ModalityEventLoop *loop, int timer_id,
                  void *user_data) {
  struct lsq_multi_batch *b = (struct lsq_multi_batch *)user_data;
  size_t i = 0;
  c_abstract_http_error_t rc;
  (void)timer_id;

  b->tick_fired = 1;

  while (i < b->multi->count) {
    const struct HttpRequest *req_i = b->multi->requests[i];
    struct lsq_multi_slot *s_i = &b->slots[i];

#if defined(C_ABSTRACT_HTTP_TEST_OOM) &&                                       \
    !defined(C_ABSTRACT_HTTP_HAVE_REAL_LSQUIC)
    if (!req_i || req_i->parts.count > 0) {
      rc = lsq_settle_single_slot(loop, b, i);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        return rc;
      }
      i++;
      continue;
    }

    rc = cah_lsq_parse_url(req_i->url, &s_i->scheme, &s_i->host, &s_i->port,
                           &s_i->path);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return lsq_abort_mux_slot(loop, b, i, i, i, rc);
    }
    rc = c_abstract_http_h3_verify_peer_tls(&b->ctx->config, s_i->scheme,
                                            s_i->host);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return lsq_abort_mux_slot(loop, b, i, i, i, rc);
    }

    {
      const char *conn_host =
          b->ctx->proxy_host ? b->ctx->proxy_host : s_i->host;
      unsigned short conn_port =
          b->ctx->proxy_host ? b->ctx->proxy_port : s_i->port;
      struct sockaddr_in peer_sa;
      lsquic_conn_t *conn;
      size_t j;
      size_t mux_cnt = 0;

      for (j = i; j < b->multi->count; ++j) {
        const struct HttpRequest *req_j = b->multi->requests[j];
        struct lsq_multi_slot *s_j = &b->slots[j];
        struct lsquic_stream_ctx *st_j = &b->streams[mux_cnt];
        const char *ch_j;
        unsigned short cp_j;

        if (j > i) {
          if (!req_j || req_j->parts.count > 0) {
            break;
          }
          rc = cah_lsq_parse_url(req_j->url, &s_j->scheme, &s_j->host,
                                 &s_j->port, &s_j->path);
          if (rc != C_ABSTRACT_HTTP_SUCCESS) {
            return lsq_abort_mux_slot(loop, b, i, j, j, rc);
          }
          rc = c_abstract_http_h3_verify_peer_tls(&b->ctx->config, s_j->scheme,
                                                  s_j->host);
          if (rc != C_ABSTRACT_HTTP_SUCCESS) {
            return lsq_abort_mux_slot(loop, b, i, j, j, rc);
          }
        }
        ch_j = b->ctx->proxy_host ? b->ctx->proxy_host : s_j->host;
        cp_j = b->ctx->proxy_host ? b->ctx->proxy_port : s_j->port;
        if (strcmp(ch_j, conn_host) != 0 || cp_j != conn_port) {
          free(s_j->scheme);
          free(s_j->host);
          free(s_j->path);
          s_j->scheme = s_j->host = s_j->path = NULL;
          break;
        }
        memset(st_j, 0, sizeof(*st_j));
        st_j->req = req_j;
        rc = cah_lsq_serialize_request(b->ctx, req_j, s_j->scheme, s_j->host,
                                       s_j->path, &st_j->tx);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          return lsq_abort_mux_slot(loop, b, i, j, j, rc);
        }
        s_j->res = (struct HttpResponse *)calloc(1, sizeof(*s_j->res));
        if (!s_j->res) {
          return lsq_abort_mux_slot(loop, b, i, j, j,
                                    C_ABSTRACT_HTTP_ERR_NOMEM);
        }
        rc = http_response_init(s_j->res);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          return lsq_abort_mux_slot(loop, b, i, j, j, rc);
        }
        mux_cnt++;
      }

      memset(&peer_sa, 0, sizeof(peer_sa));
      peer_sa.sin_family = AF_INET;
      peer_sa.sin_port = math_lsq_htons(conn_port);
      b->ctx->active_batch.streams = b->streams;
      b->ctx->active_batch.count = mux_cnt;
      b->ctx->active_batch.next_idx = 0;

      conn = lsquic_engine_connect(b->ctx->engine, 0, NULL,
                                   (struct sockaddr *)&peer_sa, b->ctx, NULL,
                                   conn_host, 0, NULL, 0, NULL, 0);
      if (conn) {
        int adv_diff = 0;
        size_t k;
        for (k = 0; k < mux_cnt; ++k) {
          lsquic_conn_make_stream(conn);
        }
        if (lsquic_engine_earliest_adv_tick(b->ctx->engine, &adv_diff) > 0) {
          lsquic_engine_process_conns(b->ctx->engine);
        }
        lsquic_conn_close(conn);
      }
      b->ctx->active_batch.streams = NULL;

      for (j = 0; j < mux_cnt; ++j) {
        struct lsq_multi_slot *s_j = &b->slots[i + j];
        struct lsquic_stream_ctx *st_j = &b->streams[j];
        const char *loc = NULL;
        int decoded_ok = 0;

        free(st_j->tx.data);
        st_j->tx.data = NULL;
        free(s_j->scheme);
        free(s_j->host);
        free(s_j->path);
        s_j->scheme = s_j->host = s_j->path = NULL;

        if (conn && st_j->err == C_ABSTRACT_HTTP_SUCCESS) {
          c_abstract_http_error_t dec_rc =
              cah_lsq_decode_response(b->ctx, b->multi->requests[i + j],
                                      st_j->rx.data, st_j->rx.len, s_j->res);
          if (dec_rc != C_ABSTRACT_HTTP_SUCCESS) {
            return lsq_abort_mux_slot(loop, b, i, i + mux_cnt - 1, i + j,
                                      dec_rc);
          }
          decoded_ok = 1;
        }
        free(st_j->rx.data);
        st_j->rx.data = NULL;

        if (decoded_ok &&
            !math_c_abstract_http_should_redirect(
                b->ctx->config.follow_redirects, s_j->res, &loc)) {
          b->futures[i + j]->response = s_j->res;
          s_j->res = NULL;
          b->futures[i + j]->error_code = C_ABSTRACT_HTTP_SUCCESS;
          b->futures[i + j]->is_ready = 1;
        } else {
          c_abstract_http_error_t cl_rc =
              lsq_cleanup_failed_res(&s_j->res, C_ABSTRACT_HTTP_SUCCESS);
          if (cl_rc != C_ABSTRACT_HTTP_SUCCESS) {
            return lsq_abort_mux_slot(loop, b, i, i + mux_cnt - 1, i + j,
                                      cl_rc);
          }
          rc = lsq_settle_single_slot(loop, b, i + j);
          if (rc != C_ABSTRACT_HTTP_SUCCESS) {
            return lsq_abort_mux_slot(loop, b, i, i + mux_cnt - 1, i + j, rc);
          }
        }
      }
      i += mux_cnt;
    }
#else
    (void)req_i;
    (void)s_i;
    rc = lsq_settle_single_slot(loop, b, i);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    i++;
#endif
  }

  if (b->caller_loop && !b->loop_stopped) {
    b->loop_stopped = 1;
    return http_loop_stop(loop);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Tear down owned or caller loop and batch arrays after lsquic pump.
 * @param owned_loop Owned loop or NULL.
 * @param caller_loop Caller loop or NULL.
 * @param slots Slot metadata array.
 * @param streams Stream context array.
 * @param primary_rc Primary return code.
 * @return Cleanup error if non-zero, otherwise @p primary_rc.
 */
NO_DISCARD static c_abstract_http_error_t lsq_multi_finish_loop(
    struct ModalityEventLoop *owned_loop, struct ModalityEventLoop *caller_loop,
    struct lsq_multi_slot *slots, struct lsquic_stream_ctx *streams,
    c_abstract_http_error_t primary_rc) {
  free(streams);
  free(slots);
  if (owned_loop) {
    c_abstract_http_error_t frc = http_loop_free(owned_loop);
    if (frc != C_ABSTRACT_HTTP_SUCCESS) {
      return frc;
    }
  } else if (caller_loop) {
    c_abstract_http_error_t urc =
        abstract_http_event_loop_test_unstop(caller_loop);
    if (urc != C_ABSTRACT_HTTP_SUCCESS) {
      return urc;
    }
  }
  return primary_rc;
}

/**
 * @brief Initialize an internal `ModalityEventLoop` and schedule
 * `lsq_multi_tick_cb` when an external caller loop lacks timer or `run`
 * support.
 * @param batch Active multi-request batch coordinator.
 * @param out_owned_loop Output pointer receiving the newly created loop.
 * @param out_timer_id Output pointer receiving the scheduled timer ID.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_fallback_owned_loop(struct lsq_multi_batch *batch,
                        struct ModalityEventLoop **out_owned_loop,
                        int *out_timer_id) {
  c_abstract_http_error_t rc = http_loop_init(out_owned_loop);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  batch->caller_loop = 0;
  return http_loop_add_timer(*out_owned_loop, 0, lsq_multi_tick_cb, batch,
                             out_timer_id);
}

/**
 * @brief Schedule and drive `lsq_multi_tick_cb` on `active_loop` (falling back
 * to an internal `owned_loop` when caller supplied an external loop without
 * timer or `run` support).
 * @param loop Caller loop or NULL.
 * @param batch Initialized batch coordinator.
 * @param slots Slot metadata array (freed before returning).
 * @param streams Stream context array (freed before returning).
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
lsq_run_multi_loop(struct ModalityEventLoop *loop,
                   struct lsq_multi_batch *batch, struct lsq_multi_slot *slots,
                   struct lsquic_stream_ctx *streams) {
  struct ModalityEventLoop *owned_loop = NULL;
  struct ModalityEventLoop *active_loop = loop;
  int timer_id = 0;
  c_abstract_http_error_t rc;
  c_abstract_http_error_t run_rc;

  if (!active_loop) {
    rc = http_loop_init(&owned_loop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(streams);
      free(slots);
      return rc;
    }
    active_loop = owned_loop;
  }

  rc = http_loop_add_timer(active_loop, 0, lsq_multi_tick_cb, batch, &timer_id);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    if (C_ABSTRACT_HTTP_ERR_NOTSUP != rc || loop == NULL) {
      return lsq_multi_finish_loop(owned_loop, loop, slots, streams, rc);
    }
    goto lsq_init_fallback_loop;
  }
  goto lsq_run_active_loop;

lsq_init_fallback_loop:;
  rc = lsq_fallback_owned_loop(batch, &owned_loop, &timer_id);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return lsq_multi_finish_loop(owned_loop, NULL, slots, streams, rc);
  }
  active_loop = owned_loop;

lsq_run_active_loop:;
  for (;;) {
    run_rc = http_loop_run(active_loop);
    if (run_rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (batch->tick_fired) {
        goto lsq_after_run_loop;
      }
      {
        c_abstract_http_error_t cancel_rc =
            http_loop_cancel_timer(active_loop, timer_id);
        if (cancel_rc != C_ABSTRACT_HTTP_SUCCESS) {
          return lsq_multi_finish_loop(owned_loop,
                                       batch->caller_loop ? loop : NULL, slots,
                                       streams, cancel_rc);
        }
      }
      if (C_ABSTRACT_HTTP_ERR_NOTSUP == run_rc && loop != NULL && !owned_loop) {
        rc = lsq_fallback_owned_loop(batch, &owned_loop, &timer_id);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          return lsq_multi_finish_loop(owned_loop, NULL, slots, streams, rc);
        }
        active_loop = owned_loop;
        continue;
      }
      goto lsq_after_run_loop;
    }
    break;
  }
lsq_after_run_loop:;
  if (run_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return lsq_multi_finish_loop(
        owned_loop, batch->caller_loop ? loop : NULL, slots, streams,
        batch->first_err != C_ABSTRACT_HTTP_SUCCESS ? batch->first_err
                                                    : run_rc);
  }
  return lsq_multi_finish_loop(owned_loop, batch->caller_loop ? loop : NULL,
                               slots, streams, batch->first_err);
}

NO_DISCARD c_abstract_http_error_t http_lsquic_send_multi(
    struct HttpTransportContext *ctx, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *multi, struct HttpFuture **futures) {
  struct lsq_multi_slot *slots;
  struct lsquic_stream_ctx *streams;
  struct lsq_multi_batch batch;
  size_t i;
  c_abstract_http_error_t rc;
  cah_cppcheck_mut_ptr((void *)ctx);

  if (!ctx || !multi || !futures || !ctx->is_configured || !ctx->engine) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (multi->count == 0) {
    if (loop) {
      return http_loop_wakeup(loop);
    }
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (!multi->requests) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  for (i = 0; i < multi->count; ++i) {
    if (!futures[i]) {
      return C_ABSTRACT_HTTP_ERR_INVAL;
    }
  }

  slots = (struct lsq_multi_slot *)calloc(multi->count, sizeof(*slots));
  if (!slots) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  streams = (struct lsquic_stream_ctx *)calloc(multi->count, sizeof(*streams));
  if (!streams) {
    free(slots);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  memset(&batch, 0, sizeof(batch));
  batch.ctx = ctx;
  batch.multi = multi;
  batch.futures = futures;
  batch.slots = slots;
  batch.streams = streams;
  batch.caller_loop = (loop != NULL) ? 1 : 0;
  batch.first_err = C_ABSTRACT_HTTP_SUCCESS;

  rc = lsq_run_multi_loop(loop, &batch, slots, streams);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  if (loop) {
    rc = http_loop_wakeup(loop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
