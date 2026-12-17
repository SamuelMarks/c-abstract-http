/**
 * @file http_nghttp3_multi.c
 * @brief nghttp3 redirect loop (`http_nghttp3_send`) and ModalityEventLoop
 * stream-multiplexed batch execution (`http_nghttp3_send_multi`).
 */

/* clang-format off */
#include "http_nghttp3_multi.h"
#include "http_nghttp3_udp.h"
/* clang-format on */

/**
 * @brief Clean up flattened request scratch state and finalize
 * `http_nghttp3_send`.
 * @param flat_req Scratch request structure.
 * @param flattened Non-zero when @p flat_req owns allocated buffers.
 * @param res In/out response pointer.
 * @param orig_rc Primary send result.
 * @return Final status enum.
 */
NO_DISCARD static c_abstract_http_error_t
ngh3_finish_send(struct HttpRequest *flat_req, int flattened,
                 struct HttpResponse **res, c_abstract_http_error_t orig_rc) {
  c_abstract_http_error_t cl_rc;
  cl_rc = cah_ngh3_cleanup_effective_request(flat_req, flattened);
  if (cl_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return cah_ngh3_cleanup_failed_res(res, cl_rc);
  }
  return orig_rc;
}

/**
 * @brief Execute one hop over QUIC with optional HTTP/1.1 TCP fallback.
 * @param ctx Transport context.
 * @param eff_req Effective request for current hop.
 * @param res Output response pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
ngh3_send_hop_once(struct HttpTransportContext *ctx,
                   const struct HttpRequest *eff_req,
                   struct HttpResponse **res) {
  c_abstract_http_error_t rc = cah_ngh3_send_quic_once(ctx, eff_req, res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    if (ctx->config.http3_fallback && (rc == C_ABSTRACT_HTTP_ERR_CONNREFUSED ||
                                       rc == C_ABSTRACT_HTTP_ERR_IO)) {
      return cah_ngh3_fallback_tcp(&ctx->config, eff_req, res);
    }
    return rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
http_nghttp3_send(struct HttpTransportContext *ctx,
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
  if (!ctx->is_configured) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  rc = cah_ngh3_prepare_effective_request(req, &flat_req, &flattened, &eff_req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  hop_req = *eff_req;
  for (hop = 0;; ++hop) {
    const char *loc = NULL;
    rc = ngh3_send_hop_once(ctx, &hop_req, res);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(redir_url);
      return ngh3_finish_send(&flat_req, flattened, res, rc);
    }
    if (!math_c_abstract_http_should_redirect(ctx->config.follow_redirects,
                                              *res, &loc)) {
      break;
    }
    rc = c_abstract_http_h3_advance_redirect(&hop_req, &redir_url, res, loc,
                                             hop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(redir_url);
      return ngh3_finish_send(&flat_req, flattened, res,
                              cah_ngh3_cleanup_failed_res(res, rc));
    }
  }

  free(redir_url);
  return ngh3_finish_send(&flat_req, flattened, res, C_ABSTRACT_HTTP_SUCCESS);
}

/** @brief Per-slot state for multi-stream `http_nghttp3_send_multi` */
struct ngh3_multi_slot {
  /** @brief Parsed scheme */
  char *scheme;
  /** @brief Parsed host */
  char *host;
  /** @brief Parsed path */
  char *path;
  /** @brief Parsed port */
  unsigned short port;
  /** @brief Allocated response */
  struct HttpResponse *res;
  /** @brief Per-stream nghttp3 callback state */
  struct ngh3_stream_state st;
  /** @brief Non-zero when submitted onto shared QUIC session */
  int muxed;
};

/** @brief Batch coordinator driven by `ModalityEventLoop` */
struct ngh3_multi_batch {
  /** @brief Transport context */
  struct HttpTransportContext *ctx;
  /** @brief Multi-request descriptor */
  const struct HttpMultiRequest *multi;
  /** @brief Output futures array */
  struct HttpFuture **futures;
  /** @brief Per-slot state array */
  struct ngh3_multi_slot *slots;
  /** @brief Non-zero when caller provided external loop */
  int caller_loop;
  /** @brief Non-zero once `ngh3_multi_pump_cb` has begun executing */
  int pump_fired;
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
ngh3_stop_batch_on_err(struct ModalityEventLoop *loop,
                       struct ngh3_multi_batch *b,
                       c_abstract_http_error_t err) {
  b->first_err = err;
  if (b->caller_loop && !b->loop_stopped) {
    c_abstract_http_error_t src;
    b->loop_stopped = 1;
    src = http_loop_stop(loop);
    if (src != C_ABSTRACT_HTTP_SUCCESS) {
      return src;
    }
  }
  return err;
}

/**
 * @brief Settle one slot via single-request `http_nghttp3_send` fallback/path.
 * @param loop Active event loop.
 * @param b Batch coordinator.
 * @param idx Slot index.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
ngh3_settle_single_slot(struct ModalityEventLoop *loop,
                        struct ngh3_multi_batch *b, size_t idx) {
  struct HttpResponse *single_res = NULL;
  c_abstract_http_error_t rc =
      http_nghttp3_send(b->ctx, b->multi->requests[idx], &single_res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    b->futures[idx]->response = single_res;
    b->futures[idx]->error_code = rc;
    b->futures[idx]->is_ready = 1;
    return ngh3_stop_batch_on_err(loop, b, rc);
  }
  b->futures[idx]->response = single_res;
  b->futures[idx]->error_code = C_ABSTRACT_HTTP_SUCCESS;
  b->futures[idx]->is_ready = 1;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Release partially prepared multi-stream slots, close session handles,
 * mark future @p fail_idx failed, and stop caller loop if set.
 * @param loop Active event loop.
 * @param b Batch coordinator.
 * @param qconn Open ngtcp2 connection or NULL.
 * @param h3conn Open nghttp3 connection or NULL.
 * @param start_idx First slot index in current group.
 * @param end_idx Inclusive end slot index to clean.
 * @param fail_idx Failing slot index.
 * @param err Primary error code.
 * @return Loop-stop or cleanup error if non-zero, otherwise @p err.
 */
NO_DISCARD static c_abstract_http_error_t
ngh3_abort_mux_slot(struct ModalityEventLoop *loop, struct ngh3_multi_batch *b,
                    ngtcp2_conn *qconn, nghttp3_conn *h3conn, size_t start_idx,
                    size_t end_idx, size_t fail_idx,
                    c_abstract_http_error_t err) {
  size_t k;
  c_abstract_http_error_t out_rc = err;

#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_NGHTTP3)
  if (h3conn || qconn || b->ctx->active_real_sess) {
    c_abstract_http_error_t frc =
        cah_ngh3_real_free_sess(b->ctx, qconn, h3conn);
    if (frc != C_ABSTRACT_HTTP_SUCCESS) {
      out_rc = frc;
    }
  }
#else
  if (h3conn) {
    nghttp3_conn_del(h3conn);
  }
  if (qconn) {
    ngtcp2_conn_del(qconn);
  }
#endif
  for (k = start_idx; k <= end_idx; ++k) {
    struct ngh3_multi_slot *sk = &b->slots[k];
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
        goto ngh3_abort_next_slot;
      }
      out_rc = saved_rc;
      free(tmp_r);
    }
  ngh3_abort_next_slot:;
  }
  b->futures[fail_idx]->response = NULL;
  b->futures[fail_idx]->error_code = out_rc;
  b->futures[fail_idx]->is_ready = 1;
  return ngh3_stop_batch_on_err(loop, b, out_rc);
}

#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_NGHTTP3)
/** @brief Context driving a multiplexed real-UDP QUIC group on
 * `ModalityEventLoop` */
struct ngh3_real_mux_drive {
  /** @brief Active real UDP QUIC session */
  struct ngh3_real_udp_sess *sess;
  /** @brief Parent multi-request batch */
  struct ngh3_multi_batch *batch;
  /** @brief Starting slot index */
  size_t start_idx;
  /** @brief Number of multiplexed streams */
  size_t mux_cnt;
  /** @brief Absolute deadline in nanoseconds */
  ngtcp2_tstamp deadline_ns;
  /** @brief Active retransmit timer ID (-1 if none) */
  int timer_id;
  /** @brief Recorded I/O failure flag */
  int failed;
};

NO_DISCARD static c_abstract_http_error_t
ngh3_real_mux_timer_cb(struct ModalityEventLoop *loop, int timer_id,
                       void *user_data);

/**
 * @brief Free an internal `ModalityEventLoop` while preserving @p primary_rc.
 * @param loop Event loop handle to free.
 * @param primary_rc Primary status to preserve if non-zero.
 * @return @p primary_rc if non-zero, otherwise `http_loop_free` status.
 */
NO_DISCARD static c_abstract_http_error_t
ngh3_loop_free_with_err(struct ModalityEventLoop *loop,
                        c_abstract_http_error_t primary_rc) {
  c_abstract_http_error_t frc = http_loop_free(loop);
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return primary_rc != C_ABSTRACT_HTTP_SUCCESS ? primary_rc : frc;
  }
  return primary_rc;
}

/**
 * @brief Step a multiplexed real-UDP QUIC group and re-arm its retransmit
 * timer on @p loop.
 * @param loop Dedicated `ModalityEventLoop`.
 * @param drv Multiplexed group driver state.
 * @return C_ABSTRACT_HTTP_SUCCESS or loop error enum.
 */
NO_DISCARD static c_abstract_http_error_t
ngh3_real_mux_step(struct ModalityEventLoop *loop,
                   struct ngh3_real_mux_drive *drv) {
  size_t m;
  int all_done = 1;
  c_abstract_http_error_t io_rc =
      cah_ngh3_real_io_nonblock(drv->sess, 1, drv->deadline_ns);
  if (io_rc != C_ABSTRACT_HTTP_SUCCESS) {
    drv->failed = 1;
    return http_loop_stop(loop);
  }
  for (m = drv->start_idx; m < drv->start_idx + drv->mux_cnt; ++m) {
    if (!drv->batch->slots[m].st.done &&
        drv->batch->slots[m].st.err == C_ABSTRACT_HTTP_SUCCESS) {
      all_done = 0;
      break;
    }
  }
  if (all_done) {
    return http_loop_stop(loop);
  }
  {
    ngtcp2_tstamp exp_ns = ngtcp2_conn_get_expiry(drv->sess->qconn);
    ngtcp2_tstamp now_ns = 0U;
    uint64_t wait_ms = 25U;
    c_abstract_http_error_t nrc = cah_ngh3_real_now_ns(&now_ns);
    if (nrc != C_ABSTRACT_HTTP_SUCCESS) {
      return nrc;
    }
    if (exp_ns != UINT64_MAX) {
      ngtcp2_tstamp rem_ns = exp_ns > now_ns ? (exp_ns - now_ns) : 0U;
      wait_ms = (uint64_t)(rem_ns / (ngtcp2_tstamp)1000000UL);
      if (wait_ms == 0U) {
        wait_ms = 1U;
      } else if (wait_ms > 50U) {
        wait_ms = 50U;
      }
    }
    return http_loop_add_timer(loop, wait_ms, ngh3_real_mux_timer_cb, drv,
                               &drv->timer_id);
  }
}

/**
 * @brief `ModalityEventLoop` UDP socket readability callback for multiplexed
 * HTTP/3 streams.
 * @param loop Active event loop.
 * @param fd Ready UDP socket descriptor.
 * @param events Fired I/O event mask.
 * @param user_data Pointer to `struct ngh3_real_mux_drive`.
 * @return C_ABSTRACT_HTTP_SUCCESS or loop error enum.
 */
NO_DISCARD static c_abstract_http_error_t
ngh3_real_mux_io_cb(struct ModalityEventLoop *loop, int fd, int events,
                    void *user_data) {
  struct ngh3_real_mux_drive *drv = (struct ngh3_real_mux_drive *)user_data;
  if (fd || events) {
  }
  if (drv->timer_id >= 0) {
    int tid = drv->timer_id;
    c_abstract_http_error_t crc;
    drv->timer_id = -1;
    crc = http_loop_cancel_timer(loop, tid);
    if (crc != C_ABSTRACT_HTTP_SUCCESS) {
      return crc;
    }
  }
  return ngh3_real_mux_step(loop, drv);
}

/**
 * @brief `ModalityEventLoop` retransmit timer callback for multiplexed HTTP/3
 * streams.
 * @param loop Active event loop.
 * @param timer_id Fired timer identifier.
 * @param user_data Pointer to `struct ngh3_real_mux_drive`.
 * @return C_ABSTRACT_HTTP_SUCCESS or loop error enum.
 */
NO_DISCARD static c_abstract_http_error_t
ngh3_real_mux_timer_cb(struct ModalityEventLoop *loop, int timer_id,
                       void *user_data) {
  struct ngh3_real_mux_drive *drv = (struct ngh3_real_mux_drive *)user_data;
  if (timer_id) {
  }
  drv->timer_id = -1;
  return ngh3_real_mux_step(loop, drv);
}

/**
 * @brief Drive a multiplexed group of HTTP/3 streams on `s->udp_fd` using
 * `ModalityEventLoop` (`http_loop_add_fd` + retransmit timer).
 * @param b Parent multi-request batch.
 * @param start_idx First multiplexed slot index.
 * @param mux_cnt Number of multiplexed streams.
 * @param out_drv_rc Receives 0 on clean completion, -1 on transport failure.
 * @return C_ABSTRACT_HTTP_SUCCESS or event-loop allocation error.
 */
NO_DISCARD static c_abstract_http_error_t
ngh3_real_drive_mux_group(struct ngh3_multi_batch *b, size_t start_idx,
                          size_t mux_cnt, int *out_drv_rc) {
  struct ModalityEventLoop *sub_loop = NULL;
  struct ngh3_real_mux_drive drv;
  c_abstract_http_error_t rc;

  *out_drv_rc = 0;
  memset(&drv, 0, sizeof(drv));
  drv.sess = (struct ngh3_real_udp_sess *)b->ctx->active_real_sess;
  drv.batch = b;
  drv.start_idx = start_idx;
  drv.mux_cnt = mux_cnt;
  drv.timer_id = -1;
  rc = cah_ngh3_real_deadline_ns(b->ctx, &drv.deadline_ns);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    *out_drv_rc = -1;
    return rc;
  }

  rc = http_loop_init(&sub_loop);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    *out_drv_rc = -1;
    return rc;
  }
  rc = http_loop_add_fd(sub_loop, (int)drv.sess->udp_fd, HTTP_LOOP_READ,
                        ngh3_real_mux_io_cb, &drv);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    *out_drv_rc = -1;
    return ngh3_loop_free_with_err(sub_loop, rc);
  }
  rc = http_loop_add_timer(sub_loop, 0U, ngh3_real_mux_timer_cb, &drv,
                           &drv.timer_id);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    *out_drv_rc = -1;
    return ngh3_loop_free_with_err(sub_loop, rc);
  }
  rc = http_loop_run(sub_loop);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    *out_drv_rc = -1;
    return ngh3_loop_free_with_err(sub_loop, rc);
  }
  rc = http_loop_free(sub_loop);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    *out_drv_rc = -1;
    return rc;
  }
  if (drv.failed) {
    *out_drv_rc = -1;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

/**
 * @brief Event-loop retransmit/pump callback multiplexing concurrent
 * bidirectional HTTP/3 streams (`ngtcp2_conn_open_bidi_stream`) per authority.
 * @param loop Active event loop.
 * @param timer_id Fired timer ID.
 * @param user_data Pointer to `struct ngh3_multi_batch`.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
ngh3_multi_pump_cb(struct ModalityEventLoop *loop, int timer_id,
                   void *user_data) {
  struct ngh3_multi_batch *b = (struct ngh3_multi_batch *)user_data;
  size_t i = 0;
  c_abstract_http_error_t rc;
  (void)timer_id;

  b->pump_fired = 1;

  while (i < b->multi->count) {
    const struct HttpRequest *req_i = b->multi->requests[i];
    struct ngh3_multi_slot *s_i = &b->slots[i];

    if (!req_i || req_i->parts.count > 0) {
      rc = ngh3_settle_single_slot(loop, b, i);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        return rc;
      }
      i++;
      continue;
    }

    rc = cah_ngh3_parse_url(req_i->url, &s_i->scheme, &s_i->host, &s_i->port,
                            &s_i->path);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return ngh3_abort_mux_slot(loop, b, NULL, NULL, i, i, i, rc);
    }
    rc = c_abstract_http_h3_verify_peer_tls(&b->ctx->config, s_i->scheme,
                                            s_i->host);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return ngh3_abort_mux_slot(loop, b, NULL, NULL, i, i, i, rc);
    }

    {
      const char *conn_host =
          b->ctx->proxy_host ? b->ctx->proxy_host : s_i->host;
      unsigned short conn_port =
          b->ctx->proxy_host ? b->ctx->proxy_port : s_i->port;
      ngtcp2_conn *qconn = NULL;
      nghttp3_conn *h3conn = NULL;
      size_t j;
      size_t mux_cnt = 0;
      int drv_rc = 0;
      c_abstract_http_error_t open_rc = cah_ngh3_open_h3_session(
          b->ctx, conn_host, conn_port, &qconn, &h3conn);
      if (open_rc != C_ABSTRACT_HTTP_SUCCESS) {
        return ngh3_abort_mux_slot(loop, b, NULL, NULL, i, i, i, open_rc);
      }

      for (j = i; j < b->multi->count && mux_cnt < 32; ++j) {
        const struct HttpRequest *req_j = b->multi->requests[j];
        struct ngh3_multi_slot *s_j = &b->slots[j];
        const char *ch_j;
        unsigned short cp_j;

        if (j > i) {
          if (!req_j || req_j->parts.count > 0) {
            break;
          }
          rc = cah_ngh3_parse_url(req_j->url, &s_j->scheme, &s_j->host,
                                  &s_j->port, &s_j->path);
          if (rc != C_ABSTRACT_HTTP_SUCCESS) {
            return ngh3_abort_mux_slot(loop, b, qconn, h3conn, i, j, j, rc);
          }
          rc = c_abstract_http_h3_verify_peer_tls(&b->ctx->config, s_j->scheme,
                                                  s_j->host);
          if (rc != C_ABSTRACT_HTTP_SUCCESS) {
            return ngh3_abort_mux_slot(loop, b, qconn, h3conn, i, j, j, rc);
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

        s_j->res = (struct HttpResponse *)calloc(1, sizeof(*s_j->res));
        if (!s_j->res) {
          return ngh3_abort_mux_slot(loop, b, qconn, h3conn, i, j, j,
                                     C_ABSTRACT_HTTP_ERR_NOMEM);
        }
        rc = http_response_init(s_j->res);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          return ngh3_abort_mux_slot(loop, b, qconn, h3conn, i, j, j, rc);
        }
        memset(&s_j->st, 0, sizeof(s_j->st));
        s_j->st.ctx = b->ctx;
        s_j->st.req = req_j;
        s_j->st.res = s_j->res;
        rc = cah_ngh3_submit_stream(b->ctx, qconn, h3conn, &s_j->st,
                                    s_j->scheme, s_j->host, s_j->path);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          return ngh3_abort_mux_slot(loop, b, qconn, h3conn, i, j, j, rc);
        }
        s_j->muxed = 1;
        mux_cnt++;
      }

#if defined(C_ABSTRACT_HTTP_TEST_OOM) &&                                       \
    !defined(C_ABSTRACT_HTTP_HAVE_REAL_NGHTTP3)
      drv_rc = mock_nghttp3_drive_loopback(h3conn, qconn);
      nghttp3_conn_del(h3conn);
      ngtcp2_conn_del(qconn);
#else
      {
        c_abstract_http_error_t mrc =
            ngh3_real_drive_mux_group(b, i, mux_cnt, &drv_rc);
        if (mrc != C_ABSTRACT_HTTP_SUCCESS) {
          return ngh3_abort_mux_slot(loop, b, qconn, h3conn, i,
                                     i + mux_cnt - 1U, i, mrc);
        }
        mrc = cah_ngh3_real_free_sess(b->ctx, qconn, h3conn);
        if (mrc != C_ABSTRACT_HTTP_SUCCESS) {
          return ngh3_abort_mux_slot(loop, b, NULL, NULL, i, i + mux_cnt - 1U,
                                     i, mrc);
        }
      }
#endif

      for (j = i; j < i + mux_cnt; ++j) {
        struct ngh3_multi_slot *s_j = &b->slots[j];
        const char *loc = NULL;
        free(s_j->scheme);
        free(s_j->host);
        free(s_j->path);
        s_j->scheme = s_j->host = s_j->path = NULL;
        if (drv_rc == 0 && s_j->st.err == C_ABSTRACT_HTTP_SUCCESS &&
            !math_c_abstract_http_should_redirect(
                b->ctx->config.follow_redirects, s_j->res, &loc)) {
          b->futures[j]->response = s_j->res;
          s_j->res = NULL;
          b->futures[j]->error_code = C_ABSTRACT_HTTP_SUCCESS;
          b->futures[j]->is_ready = 1;
        } else {
          rc = cah_ngh3_cleanup_failed_res(&s_j->res, C_ABSTRACT_HTTP_SUCCESS);
          if (rc != C_ABSTRACT_HTTP_SUCCESS) {
            return ngh3_abort_mux_slot(loop, b, NULL, NULL, j + 1,
                                       i + mux_cnt - 1, j, rc);
          }
          rc = ngh3_settle_single_slot(loop, b, j);
          if (rc != C_ABSTRACT_HTTP_SUCCESS) {
            return ngh3_abort_mux_slot(loop, b, NULL, NULL, j + 1,
                                       i + mux_cnt - 1, j, rc);
          }
        }
      }
      i += mux_cnt;
    }
  }

  if (b->caller_loop && !b->loop_stopped) {
    b->loop_stopped = 1;
    return http_loop_stop(loop);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Finalize owned or caller `ModalityEventLoop` after multi-stream pump.
 * @param owned_loop Owned loop or NULL.
 * @param caller_loop Caller loop or NULL.
 * @param slots Slot array to free.
 * @param primary_rc Primary return code.
 * @return Cleanup error if non-zero, else @p primary_rc.
 */
NO_DISCARD static c_abstract_http_error_t ngh3_multi_finish_loop(
    struct ModalityEventLoop *owned_loop, struct ModalityEventLoop *caller_loop,
    struct ngh3_multi_slot *slots, c_abstract_http_error_t primary_rc) {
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
 * `ngh3_multi_pump_cb` when an external caller loop lacks timer or `run`
 * support.
 * @param batch Active multi-request batch coordinator.
 * @param out_owned_loop Output pointer receiving the newly created loop.
 * @param out_timer_id Output pointer receiving the scheduled timer ID.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
ngh3_fallback_owned_loop(struct ngh3_multi_batch *batch,
                         struct ModalityEventLoop **out_owned_loop,
                         int *out_timer_id) {
  c_abstract_http_error_t rc = http_loop_init(out_owned_loop);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  batch->caller_loop = 0;
  return http_loop_add_timer(*out_owned_loop, 0, ngh3_multi_pump_cb, batch,
                             out_timer_id);
}

/**
 * @brief Schedule and run `ngh3_multi_pump_cb` on `active_loop` (falling back
 * to an internal `owned_loop` when caller supplied an external loop without
 * timer or `run` support).
 * @param loop Caller loop or NULL.
 * @param batch Initialized batch coordinator.
 * @param slots Allocated slot array (freed before returning).
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
ngh3_run_multi_loop(struct ModalityEventLoop *loop,
                    struct ngh3_multi_batch *batch,
                    struct ngh3_multi_slot *slots) {
  struct ModalityEventLoop *owned_loop = NULL;
  struct ModalityEventLoop *active_loop = loop;
  int timer_id = 0;
  c_abstract_http_error_t rc;
  c_abstract_http_error_t run_rc;

  if (!active_loop) {
    rc = http_loop_init(&owned_loop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(slots);
      return rc;
    }
    active_loop = owned_loop;
  }

  rc =
      http_loop_add_timer(active_loop, 0, ngh3_multi_pump_cb, batch, &timer_id);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    if (C_ABSTRACT_HTTP_ERR_NOTSUP != rc || loop == NULL) {
      return ngh3_multi_finish_loop(owned_loop, loop, slots, rc);
    }
    goto ngh3_init_fallback_loop;
  }
  goto ngh3_run_active_loop;

ngh3_init_fallback_loop:;
  rc = ngh3_fallback_owned_loop(batch, &owned_loop, &timer_id);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return ngh3_multi_finish_loop(owned_loop, NULL, slots, rc);
  }
  active_loop = owned_loop;

ngh3_run_active_loop:;
  for (;;) {
    run_rc = http_loop_run(active_loop);
    if (run_rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (batch->pump_fired) {
        goto ngh3_after_run_loop;
      }
      {
        c_abstract_http_error_t cancel_rc =
            http_loop_cancel_timer(active_loop, timer_id);
        if (cancel_rc != C_ABSTRACT_HTTP_SUCCESS) {
          return ngh3_multi_finish_loop(
              owned_loop, batch->caller_loop ? loop : NULL, slots, cancel_rc);
        }
      }
      if (C_ABSTRACT_HTTP_ERR_NOTSUP == run_rc && loop != NULL && !owned_loop) {
        rc = ngh3_fallback_owned_loop(batch, &owned_loop, &timer_id);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          return ngh3_multi_finish_loop(owned_loop, NULL, slots, rc);
        }
        active_loop = owned_loop;
        continue;
      }
      goto ngh3_after_run_loop;
    }
    break;
  }
ngh3_after_run_loop:;
  if (run_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return ngh3_multi_finish_loop(
        owned_loop, batch->caller_loop ? loop : NULL, slots,
        batch->first_err != C_ABSTRACT_HTTP_SUCCESS ? batch->first_err
                                                    : run_rc);
  }
  return ngh3_multi_finish_loop(owned_loop, batch->caller_loop ? loop : NULL,
                                slots, batch->first_err);
}

NO_DISCARD c_abstract_http_error_t http_nghttp3_send_multi(
    struct HttpTransportContext *ctx, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *multi, struct HttpFuture **futures) {
  struct ngh3_multi_slot *slots = NULL;
  struct ngh3_multi_batch batch;
  size_t i;
  c_abstract_http_error_t rc;
  cah_cppcheck_mut_ptr((void *)ctx);

  if (!ctx || !multi || !futures || !ctx->is_configured) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  if (multi->count > 0) {
    if (!multi->requests) {
      return C_ABSTRACT_HTTP_ERR_INVAL;
    }
    for (i = 0; i < multi->count; ++i) {
      if (!futures[i]) {
        return C_ABSTRACT_HTTP_ERR_INVAL;
      }
    }
    slots = (struct ngh3_multi_slot *)calloc(multi->count, sizeof(*slots));
    if (!slots) {
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    memset(&batch, 0, sizeof(batch));
    batch.ctx = ctx;
    batch.multi = multi;
    batch.futures = futures;
    batch.slots = slots;
    batch.caller_loop = (loop != NULL) ? 1 : 0;
    batch.first_err = C_ABSTRACT_HTTP_SUCCESS;

    rc = ngh3_run_multi_loop(loop, &batch, slots);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

  if (loop) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_nghttp3_loop_wakeup_fail) {
      return C_ABSTRACT_HTTP_ERR_IO;
    }
#endif
    rc = http_loop_wakeup(loop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
