/**
 * @file http_raw_multi.c
 * @brief Non-blocking ModalityEventLoop HTTP/1.1 state machine and
 * `http_raw_send_multi` batch dispatcher.
 */

/* clang-format off */
#include <c_abstract_http/event_loop.h>
#include "http_raw_multi.h"
#include "http_raw_send.h"
#include "http_raw_wire.h"
/* clang-format on */

/** @brief Non-empty translation unit anchor typedef */
typedef int cah_http_raw_multi_tu_guard_t;

#if !defined(CAH_DOS_NO_WATT32)
/** @brief Non-blocking state-machine phases for `http_raw_send_multi` */
enum RawSmPhase {
  RAW_SM_CONNECTING = 0,
  RAW_SM_TLS_HANDSHAKE = 1,
  RAW_SM_WRITE_REQ = 2,
  RAW_SM_READ_RESP = 3,
  RAW_SM_DONE = 4
};

struct RawMultiBatch;

/** @brief Per-request state-machine slot registered on `ModalityEventLoop` */
struct RawMultiSlot {
  /** @brief Owning batch coordinator */
  struct RawMultiBatch *batch;
  /** @brief Originating request */
  const struct HttpRequest *orig_req;
  /** @brief Flattened scratch request if multipart */
  struct HttpRequest flat_req;
  /** @brief Effective request for current hop */
  struct HttpRequest hop_req;
  /** @brief Non-zero when flat_req owns memory */
  int flattened;
  /** @brief Redirect URL heap string if redirected */
  char *redir_url;
  /** @brief Redirect hop counter */
  int hop_count;
  /** @brief Target future slot */
  struct HttpFuture *future;
  /** @brief Non-blocking socket descriptor */
  raw_socket_t sock;
  /** @brief Non-zero when registered in `loop` */
  int fd_registered;
  /** @brief Registered timeout timer ID (0 if none) */
  int timer_id;
  /** @brief Current state-machine phase */
  enum RawSmPhase phase;
  /** @brief Non-zero if HTTPS */
  int is_https;
  /** @brief Active TLS hooks */
  const struct HttpRawTlsHooks *tls_hooks;
  /** @brief Active TLS session */
  void *tls_sess;
  /** @brief Outbound wire buffer (headers + body/chunks) */
  char *tx_buf;
  /** @brief Total outbound byte length */
  size_t tx_len;
  /** @brief Sent byte offset */
  size_t tx_off;
  /** @brief Inbound raw response buffer */
  char *rx_buf;
  /** @brief Received byte length */
  size_t rx_len;
  /** @brief Inbound capacity */
  size_t rx_cap;
};

/** @brief Coordinator for concurrent `http_raw_send_multi` state machines */
struct RawMultiBatch {
  /** @brief Transport context */
  struct RawCtx *rctx;
  /** @brief Event loop driving non-blocking sockets */
  struct ModalityEventLoop *loop;
  /** @brief Non-zero when caller supplied an external loop */
  int caller_loop;
  /** @brief Number of still-in-flight slots */
  size_t remaining;
  /** @brief First encountered error across slots */
  c_abstract_http_error_t first_err;
};

NO_DISCARD static c_abstract_http_error_t
raw_sm_start_hop(struct RawMultiSlot *slot);

/**
 * @brief Free socket, TLS session, and I/O buffers on a state-machine slot.
 * @param slot Target state-machine slot.
 * @param prev_err Error code to return if TLS close succeeds.
 * @return First error encountered or `prev_err`.
 */
NO_DISCARD static c_abstract_http_error_t
raw_sm_release_slot_buffers(struct RawMultiSlot *slot,
                            c_abstract_http_error_t prev_err) {
  c_abstract_http_error_t crc = C_ABSTRACT_HTTP_SUCCESS;
  if (slot->tls_hooks && slot->tls_sess) {
    crc = slot->tls_hooks->close(slot->tls_sess);
    if (crc != C_ABSTRACT_HTTP_SUCCESS) {
      slot->tls_sess = NULL;
      if (slot->sock != RAW_INVALID_SOCKET) {
        RAW_CLOSESOCKET(slot->sock);
        slot->sock = RAW_INVALID_SOCKET;
      }
      free(slot->tx_buf);
      slot->tx_buf = NULL;
      slot->tx_len = 0;
      slot->tx_off = 0;
      free(slot->rx_buf);
      slot->rx_buf = NULL;
      slot->rx_len = 0;
      slot->rx_cap = 0;
      return prev_err != C_ABSTRACT_HTTP_SUCCESS ? prev_err : crc;
    }
    slot->tls_sess = NULL;
  }
  if (slot->sock != RAW_INVALID_SOCKET) {
    RAW_CLOSESOCKET(slot->sock);
    slot->sock = RAW_INVALID_SOCKET;
  }
  free(slot->tx_buf);
  slot->tx_buf = NULL;
  slot->tx_len = 0;
  slot->tx_off = 0;
  free(slot->rx_buf);
  slot->rx_buf = NULL;
  slot->rx_len = 0;
  slot->rx_cap = 0;
  return prev_err;
}

/**
 * @brief Tear down socket, TLS session, and loop registrations for a slot.
 * @param slot Target state-machine slot.
 * @return C_ABSTRACT_HTTP_SUCCESS or cleanup error.
 */
NO_DISCARD static c_abstract_http_error_t
raw_sm_teardown_io(struct RawMultiSlot *slot) {
  if (slot->timer_id > 0) {
    int tid = slot->timer_id;
    c_abstract_http_error_t trc;
    slot->timer_id = 0;
    trc = http_loop_cancel_timer(slot->batch->loop, tid);
    if (trc != C_ABSTRACT_HTTP_SUCCESS) {
      if (slot->fd_registered && slot->sock != RAW_INVALID_SOCKET) {
        c_abstract_http_error_t frc;
        slot->fd_registered = 0;
        frc = http_loop_remove_fd(slot->batch->loop, (int)slot->sock);
        if (frc != C_ABSTRACT_HTTP_SUCCESS) {
          return raw_sm_release_slot_buffers(slot, frc);
        }
      }
      return raw_sm_release_slot_buffers(slot, trc);
    }
  }
  if (slot->fd_registered && slot->sock != RAW_INVALID_SOCKET) {
    c_abstract_http_error_t frc;
    slot->fd_registered = 0;
    frc = http_loop_remove_fd(slot->batch->loop, (int)slot->sock);
    if (frc != C_ABSTRACT_HTTP_SUCCESS) {
      return raw_sm_release_slot_buffers(slot, frc);
    }
  }
  return raw_sm_release_slot_buffers(slot, C_ABSTRACT_HTTP_SUCCESS);
}

/**
 * @brief Settle future fields, decrement batch counter, and return status.
 * @param slot Target slot.
 * @param res Completed response (NULL on failure).
 * @param status Final error code for this slot.
 * @return C_ABSTRACT_HTTP_SUCCESS or loop stop error.
 */
NO_DISCARD static c_abstract_http_error_t
raw_sm_settle_slot_state(struct RawMultiSlot *slot, struct HttpResponse *res,
                         c_abstract_http_error_t status) {
  slot->phase = RAW_SM_DONE;
  slot->future->response = res;
  slot->future->error_code = status;
  slot->future->is_ready = 1;
  if (status != C_ABSTRACT_HTTP_SUCCESS &&
      slot->batch->first_err == C_ABSTRACT_HTTP_SUCCESS) {
    slot->batch->first_err = status;
  }
  if (slot->batch->remaining > 0) {
    slot->batch->remaining--;
    if (slot->batch->remaining == 0 && slot->batch->caller_loop) {
      return http_loop_stop(slot->batch->loop);
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Complete a state-machine slot with a final response or error.
 * @param slot Target slot.
 * @param res Completed response (NULL on failure).
 * @param status Final error code for this slot.
 * @return C_ABSTRACT_HTTP_SUCCESS or loop stop error.
 */
NO_DISCARD static c_abstract_http_error_t
raw_sm_finish_slot(struct RawMultiSlot *slot, struct HttpResponse *res,
                   c_abstract_http_error_t status) {
  c_abstract_http_error_t td_rc = raw_sm_teardown_io(slot);
  if (td_rc != C_ABSTRACT_HTTP_SUCCESS) {
    c_abstract_http_error_t eff_err =
        (status != C_ABSTRACT_HTTP_SUCCESS) ? status : td_rc;
    c_abstract_http_error_t st_rc;
    if (res) {
      st_rc = http_response_free(res);
      if (st_rc != C_ABSTRACT_HTTP_SUCCESS) {
        eff_err = st_rc;
        goto settle_teardown_err_slot;
      }
    }
  settle_teardown_err_slot:;
    free(res);
    st_rc = raw_sm_settle_slot_state(slot, NULL, eff_err);
    if (st_rc != C_ABSTRACT_HTTP_SUCCESS) {
      return st_rc;
    }
    return td_rc;
  }
  return raw_sm_settle_slot_state(slot, res, status);
}

/**
 * @brief Timeout callback for an in-flight non-blocking raw socket slot.
 * @param loop Active event loop.
 * @param timer_id Fired timer ID.
 * @param user_data Slot pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or loop stop error.
 */
NO_DISCARD static c_abstract_http_error_t
raw_sm_timer_cb(struct ModalityEventLoop *loop, int timer_id, void *user_data) {
  struct RawMultiSlot *slot = (struct RawMultiSlot *)user_data;
  (void)loop;
  (void)timer_id;
  slot->timer_id = 0;
  return raw_sm_finish_slot(slot, NULL, C_ABSTRACT_HTTP_ERR_TIMEOUT);
}

/**
 * @brief Finalize received raw bytes in `slot->rx_buf` into response or
 * redirect.
 * @param slot Completed read slot.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD static c_abstract_http_error_t
raw_sm_complete_response(struct RawMultiSlot *slot) {
  struct HttpResponse *res;
  const char *loc = NULL;
  c_abstract_http_error_t rc;

  res = (struct HttpResponse *)calloc(1, sizeof(*res));
  if (!res) {
    return raw_sm_finish_slot(slot, NULL, C_ABSTRACT_HTTP_ERR_NOMEM);
  }
  rc = cah_raw_response_init_checked(res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(res);
    return raw_sm_finish_slot(slot, NULL, rc);
  }

  rc = cah_raw_parse_wire_response(slot->rx_buf, slot->rx_len, &slot->hop_req,
                                   res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    c_abstract_http_error_t frc = http_response_free(res);
    if (frc != C_ABSTRACT_HTTP_SUCCESS) {
      free(res);
      return raw_sm_finish_slot(slot, NULL, frc);
    }
    free(res);
    return raw_sm_finish_slot(slot, NULL, rc);
  }

  if (math_cah_raw_should_redirect(slot->batch->rctx, res, &loc)) {
    char *next_url = NULL;
    c_abstract_http_error_t frc;
    int status = res->status_code;
    if (slot->hop_count >= RAW_MAX_REDIRECTS) {
      frc = http_response_free(res);
      if (frc != C_ABSTRACT_HTTP_SUCCESS) {
        free(res);
        return raw_sm_finish_slot(slot, NULL, frc);
      }
      free(res);
      return raw_sm_finish_slot(slot, NULL, C_ABSTRACT_HTTP_ERR_LOOP);
    }
    rc = cah_raw_resolve_redirect_url(slot->hop_req.url, loc, &next_url);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      frc = http_response_free(res);
      if (frc != C_ABSTRACT_HTTP_SUCCESS) {
        free(res);
        return raw_sm_finish_slot(slot, NULL, frc);
      }
      free(res);
      return raw_sm_finish_slot(slot, NULL, rc);
    }
    frc = http_response_free(res);
    if (frc != C_ABSTRACT_HTTP_SUCCESS) {
      free(res);
      free(next_url);
      return raw_sm_finish_slot(slot, NULL, frc);
    }
    free(res);
    rc = raw_sm_teardown_io(slot);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(next_url);
      return raw_sm_finish_slot(slot, NULL, rc);
    }
    free(slot->redir_url);
    slot->redir_url = next_url;
    slot->hop_req.url = slot->redir_url;
    slot->hop_count++;
    if (status == 303 || ((status == 301 || status == 302) &&
                          slot->hop_req.method == HTTP_POST)) {
      slot->hop_req.method = HTTP_GET;
      slot->hop_req.body = NULL;
      slot->hop_req.body_len = 0;
      slot->hop_req.read_chunk = NULL;
    }
    return raw_sm_start_hop(slot);
  }

  return raw_sm_finish_slot(slot, res, C_ABSTRACT_HTTP_SUCCESS);
}

/**
 * @brief Socket readiness callback driving the non-blocking HTTP/1.x state
 * machine.
 * @param loop Active event loop.
 * @param fd Ready socket descriptor.
 * @param events Ready event mask.
 * @param user_data Slot pointer (`struct RawMultiSlot *`).
 * @return C_ABSTRACT_HTTP_SUCCESS or loop error.
 */
NO_DISCARD static c_abstract_http_error_t
raw_sm_io_cb(struct ModalityEventLoop *loop, int fd, int events,
             void *user_data) {
  struct RawMultiSlot *slot = (struct RawMultiSlot *)user_data;
  c_abstract_http_error_t rc;
  (void)fd;

  if ((events & HTTP_LOOP_ERROR) &&
      !(slot->phase == RAW_SM_READ_RESP && (events & HTTP_LOOP_READ))) {
    return raw_sm_finish_slot(slot, NULL, C_ABSTRACT_HTTP_ERR_IO);
  }

  if (slot->phase == RAW_SM_CONNECTING) {
    int so_err = 0;
#if defined(_WIN32)
    int optlen = (int)sizeof(so_err);
    if (getsockopt(slot->sock, SOL_SOCKET, SO_ERROR, (char *)&so_err,
                   &optlen) != 0) {
      return raw_sm_finish_slot(slot, NULL, C_ABSTRACT_HTTP_ERR_IO);
    }
    if (so_err == WSAEWOULDBLOCK || so_err == WSAEINPROGRESS ||
        so_err == WSAEALREADY) {
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    if (so_err != 0) {
      return raw_sm_finish_slot(slot, NULL, C_ABSTRACT_HTTP_ERR_IO);
    }
#else
    socklen_t optlen = (socklen_t)sizeof(so_err);
    if (getsockopt(slot->sock, SOL_SOCKET, SO_ERROR, &so_err, &optlen) != 0 ||
        so_err != 0) {
      return raw_sm_finish_slot(slot, NULL, C_ABSTRACT_HTTP_ERR_IO);
    }
#endif
    if (slot->is_https) {
      slot->phase = RAW_SM_TLS_HANDSHAKE;
    } else {
      slot->phase = RAW_SM_WRITE_REQ;
    }
  }

  if (slot->phase == RAW_SM_TLS_HANDSHAKE) {
    int want = 0;
    rc = slot->tls_hooks->handshake(slot->tls_sess, &want);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return raw_sm_finish_slot(slot, NULL, rc);
    }
    if (want != 0) {
      rc = http_loop_mod_fd(loop, (int)slot->sock,
                            want == 1 ? HTTP_LOOP_READ : HTTP_LOOP_WRITE);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        return raw_sm_finish_slot(slot, NULL, rc);
      }
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    slot->phase = RAW_SM_WRITE_REQ;
    rc = http_loop_mod_fd(loop, (int)slot->sock, HTTP_LOOP_WRITE);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return raw_sm_finish_slot(slot, NULL, rc);
    }
  }

  if (slot->phase == RAW_SM_WRITE_REQ) {
    while (slot->tx_off < slot->tx_len) {
      if (slot->tls_hooks && slot->tls_sess) {
        size_t nw = 0;
        int want = 0;
        rc = slot->tls_hooks->write(slot->tls_sess, slot->tx_buf + slot->tx_off,
                                    slot->tx_len - slot->tx_off, &nw, &want);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          return raw_sm_finish_slot(slot, NULL, rc);
        }
        if (want != 0) {
          rc = http_loop_mod_fd(loop, (int)slot->sock,
                                want == 1 ? HTTP_LOOP_READ : HTTP_LOOP_WRITE);
          if (rc != C_ABSTRACT_HTTP_SUCCESS) {
            return raw_sm_finish_slot(slot, NULL, rc);
          }
          return C_ABSTRACT_HTTP_SUCCESS;
        }
        if (nw == 0) {
          return raw_sm_finish_slot(slot, NULL, C_ABSTRACT_HTTP_ERR_IO);
        }
        slot->tx_off += nw;
      } else {
        long s_rc;
        size_t rem = slot->tx_len - slot->tx_off;
#if defined(_WIN32)
        s_rc = (long)send(slot->sock, slot->tx_buf + slot->tx_off, (int)rem, 0);
        if (s_rc < 0) {
          int werr = WSAGetLastError();
          if (werr == WSAEWOULDBLOCK || werr == WSAEINPROGRESS ||
              werr == WSAENOTCONN) {
            return C_ABSTRACT_HTTP_SUCCESS;
          }
        }
#else
#if defined(MSG_NOSIGNAL)
        s_rc = (long)send(slot->sock, slot->tx_buf + slot->tx_off, rem,
                          MSG_NOSIGNAL);
#else
        s_rc = (long)send(slot->sock, slot->tx_buf + slot->tx_off, rem, 0);
#endif
        if (s_rc < 0 && (errno == EAGAIN
#if defined(EWOULDBLOCK) && (!defined(EAGAIN) || (EWOULDBLOCK != EAGAIN))
                         || errno == EWOULDBLOCK
#endif
                         )) {
          return C_ABSTRACT_HTTP_SUCCESS;
        }
#endif
        if (s_rc <= 0) {
          return raw_sm_finish_slot(slot, NULL, C_ABSTRACT_HTTP_ERR_IO);
        }
        slot->tx_off += (size_t)s_rc;
      }
    }
    slot->phase = RAW_SM_READ_RESP;
    rc = http_loop_mod_fd(loop, (int)slot->sock, HTTP_LOOP_READ);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return raw_sm_finish_slot(slot, NULL, rc);
    }
  }

  for (;;) {
    char rbuf[4096];
    size_t nr = 0;
    if (slot->tls_hooks && slot->tls_sess) {
      int want = 0;
      rc =
          slot->tls_hooks->read(slot->tls_sess, rbuf, sizeof(rbuf), &nr, &want);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        return raw_sm_finish_slot(slot, NULL, rc);
      }
      if (want != 0) {
        rc = http_loop_mod_fd(loop, (int)slot->sock,
                              want == 1 ? HTTP_LOOP_READ : HTTP_LOOP_WRITE);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          return raw_sm_finish_slot(slot, NULL, rc);
        }
        return C_ABSTRACT_HTTP_SUCCESS;
      }
      if (nr == 0) {
        return raw_sm_complete_response(slot);
      }
    } else {
      int r_rc = (int)recv(slot->sock, rbuf, sizeof(rbuf), 0);
      if (r_rc < 0) {
#if defined(_WIN32)
        int werr = WSAGetLastError();
        if (werr == WSAEWOULDBLOCK || werr == WSAEINPROGRESS ||
            werr == WSAENOTCONN) {
          return C_ABSTRACT_HTTP_SUCCESS;
        }
        if ((werr == WSAECONNRESET || werr == WSAECONNABORTED) &&
            slot->rx_len > 0 && strstr(slot->rx_buf, "\r\n\r\n") != NULL) {
          return raw_sm_complete_response(slot);
        }
#else
        if (errno == EAGAIN
#if defined(EWOULDBLOCK) && (!defined(EAGAIN) || (EWOULDBLOCK != EAGAIN))
            || errno == EWOULDBLOCK
#endif
        ) {
          return C_ABSTRACT_HTTP_SUCCESS;
        }
#endif
        return raw_sm_finish_slot(slot, NULL, C_ABSTRACT_HTTP_ERR_IO);
      }
      if (r_rc == 0) {
        return raw_sm_complete_response(slot);
      }
      nr = (size_t)r_rc;
    }

    if (slot->rx_len + nr + 1 > slot->rx_cap) {
      char *nb;
      size_t ncap = slot->rx_cap == 0 ? 8192 : (slot->rx_len + nr + 1) * 2;
      nb = (char *)realloc(slot->rx_buf, ncap);
      if (!nb) {
        return raw_sm_finish_slot(slot, NULL, C_ABSTRACT_HTTP_ERR_NOMEM);
      }
      slot->rx_buf = nb;
      slot->rx_cap = ncap;
    }
    memcpy(slot->rx_buf + slot->rx_len, rbuf, nr);
    slot->rx_len += nr;
    slot->rx_buf[slot->rx_len] = '\0';

    if (math_cah_raw_response_complete(slot->rx_buf, slot->rx_len,
                                       slot->hop_req.method)) {
      return raw_sm_complete_response(slot);
    }
  }
}

/**
 * @brief Start or restart a non-blocking HTTP hop for a slot on `batch->loop`.
 * @param slot Target state-machine slot.
 * @return C_ABSTRACT_HTTP_SUCCESS or loop error.
 */
NO_DISCARD static c_abstract_http_error_t
raw_sm_start_hop(struct RawMultiSlot *slot) {
  struct RawCtx *rctx = slot->batch->rctx;
  char *host = NULL;
  int port = 80;
  char *path = NULL;
  char *proxy_host = NULL;
  int proxy_port = 80;
  char *proxy_path = NULL;
  int proxy_https = 0;
  const char *dial_host;
  int dial_port;
  int use_proxy_abs_uri = 0;
  struct sockaddr_in addr;
  int conn_res;
  long to_ms =
      math_cah_raw_timeout_ms(rctx, rctx ? rctx->config.timeout_ms : 0);
  c_abstract_http_error_t rc;

  rc = cah_raw_parse_url(slot->hop_req.url, &host, &port, &path,
                         &slot->is_https);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return raw_sm_finish_slot(slot, NULL, rc);
  }

  if (slot->is_https) {
    rc = cah_raw_resolve_tls_hooks(rctx, &slot->tls_hooks);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(host);
      free(path);
      return raw_sm_finish_slot(slot, NULL, rc);
    }
    if (!slot->tls_hooks) {
      free(host);
      free(path);
      return raw_sm_finish_slot(slot, NULL, C_ABSTRACT_HTTP_ERR_NOTSUP);
    }
  } else {
    slot->tls_hooks = NULL;
  }

  if (rctx && rctx->config.proxy_url && !slot->is_https) {
    rc = cah_raw_parse_url(rctx->config.proxy_url, &proxy_host, &proxy_port,
                           &proxy_path, &proxy_https);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(proxy_path);
      free(host);
      free(path);
      return raw_sm_finish_slot(slot, NULL, rc);
    }
    free(proxy_path);
    dial_host = proxy_host;
    dial_port = proxy_port;
    use_proxy_abs_uri = 1;
  } else {
    dial_host = host;
    dial_port = port;
  }

  rc = cah_raw_resolve_addr(dial_host, dial_port, &addr);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(proxy_host);
    free(host);
    free(path);
    return raw_sm_finish_slot(slot, NULL, rc);
  }
  free(proxy_host);

  rc = cah_raw_build_wire_request(rctx, &slot->hop_req, host, path,
                                  use_proxy_abs_uri, &slot->tx_buf,
                                  &slot->tx_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(path);
    free(host);
    return raw_sm_finish_slot(slot, NULL, rc);
  }
  free(path);

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_connect_fail == 2) {
    slot->sock = RAW_INVALID_SOCKET;
  } else
#endif
  {
    slot->sock = socket(AF_INET, SOCK_STREAM, 0);
  }
  if (slot->sock == RAW_INVALID_SOCKET) {
    free(host);
    return raw_sm_finish_slot(slot, NULL, C_ABSTRACT_HTTP_ERR_IO);
  }
  rc = cah_raw_make_socket_nonblocking(slot->sock);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(host);
    return raw_sm_finish_slot(slot, NULL, rc);
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_connect_fail == 1) {
#if !defined(_WIN32)
    errno = ECONNREFUSED;
#endif
    conn_res = -1;
  } else
#endif
  {
    conn_res = connect(slot->sock, (struct sockaddr *)&addr, sizeof(addr));
  }
  if (conn_res < 0) {
#if defined(_WIN32)
    int werr = WSAGetLastError();
    if (werr != WSAEWOULDBLOCK && werr != WSAEINPROGRESS && werr != WSAEALREADY)
#else
    if (errno != EINPROGRESS)
#endif
    {
      free(host);
      return raw_sm_finish_slot(slot, NULL, C_ABSTRACT_HTTP_ERR_IO);
    }
  }

  if (slot->is_https) {
    rc = slot->tls_hooks->open(slot->tls_hooks->provider_data, (int)slot->sock,
                               host, rctx ? &rctx->config : NULL,
                               &slot->tls_sess);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(host);
      return raw_sm_finish_slot(slot, NULL, rc);
    }
  }
  free(host);

  slot->phase = RAW_SM_CONNECTING;
  rc = http_loop_add_fd(slot->batch->loop, (int)slot->sock, HTTP_LOOP_WRITE,
                        raw_sm_io_cb, slot);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return raw_sm_finish_slot(slot, NULL, rc);
  }
  slot->fd_registered = 1;

  rc = http_loop_add_timer(slot->batch->loop, to_ms, raw_sm_timer_cb, slot,
                           &slot->timer_id);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return raw_sm_finish_slot(slot, NULL, rc);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Arm one slot in `http_raw_send_multi`.
 * @param slot Initialized slot entry.
 * @return C_ABSTRACT_HTTP_SUCCESS or slot error code.
 */
NO_DISCARD static c_abstract_http_error_t
raw_arm_multi_slot(struct RawMultiSlot *slot) {
  const struct HttpRequest *eff = NULL;
  c_abstract_http_error_t rc;

  if (!slot->orig_req || !slot->future) {
    if (slot->future) {
      return raw_sm_finish_slot(slot, NULL, C_ABSTRACT_HTTP_ERR_INVAL);
    }
    slot->batch->remaining--;
    slot->batch->first_err = C_ABSTRACT_HTTP_ERR_INVAL;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (slot->batch->rctx && slot->batch->rctx->config.proxy_url &&
      strncmp(slot->batch->rctx->config.proxy_url, "socks5", 6) == 0) {
    struct HttpResponse *sres = NULL;
    rc = http_raw_send((struct HttpTransportContext *)slot->batch->rctx,
                       slot->orig_req, &sres);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return raw_sm_finish_slot(slot, NULL, rc);
    }
    return raw_sm_finish_slot(slot, sres, C_ABSTRACT_HTTP_SUCCESS);
  }
  rc = cah_raw_prepare_effective_req(slot->orig_req, &slot->flat_req,
                                     &slot->flattened, &eff);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return raw_sm_finish_slot(slot, NULL, rc);
  }
  slot->hop_req = *eff;
  return raw_sm_start_hop(slot);
}

/**
 * @brief Tear down all slots and event loop at end of `http_raw_send_multi`.
 * @param slots Slot array to release.
 * @param count Number of slots.
 * @param owned_loop Internally owned loop or NULL.
 * @param caller_loop Caller-provided loop or NULL.
 * @param primary_rc Primary batch status.
 * @return Final `c_abstract_http_error_t`.
 */
NO_DISCARD static c_abstract_http_error_t
raw_finish_multi_cleanup(struct RawMultiSlot *slots, size_t count,
                         struct ModalityEventLoop *owned_loop,
                         struct ModalityEventLoop *caller_loop,
                         c_abstract_http_error_t primary_rc) {
  size_t i;
  c_abstract_http_error_t first_cleanup_err = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t cleanup_rc = C_ABSTRACT_HTTP_SUCCESS;

  for (i = 0; i < count; ++i) {
    cleanup_rc = raw_sm_teardown_io(&slots[i]);
    if (cleanup_rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (first_cleanup_err == C_ABSTRACT_HTTP_SUCCESS) {
        first_cleanup_err = cleanup_rc;
      }
      goto raw_multi_clean_req;
    }
  raw_multi_clean_req:;
    cleanup_rc =
        cah_raw_cleanup_effective_req(&slots[i].flat_req, slots[i].flattened);
    if (cleanup_rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (first_cleanup_err == C_ABSTRACT_HTTP_SUCCESS) {
        first_cleanup_err = cleanup_rc;
      }
      goto raw_multi_free_redir;
    }
  raw_multi_free_redir:;
    free(slots[i].redir_url);
    slots[i].redir_url = NULL;
  }
  free(slots);

  if (owned_loop) {
    cleanup_rc = http_loop_free(owned_loop);
    if (cleanup_rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (first_cleanup_err == C_ABSTRACT_HTTP_SUCCESS) {
        first_cleanup_err = cleanup_rc;
      }
      goto raw_multi_done;
    }
  } else if (caller_loop) {
    cleanup_rc = abstract_http_event_loop_test_unstop(caller_loop);
    if (cleanup_rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (first_cleanup_err == C_ABSTRACT_HTTP_SUCCESS) {
        first_cleanup_err = cleanup_rc;
      }
      goto raw_multi_wakeup;
    }
  raw_multi_wakeup:;
    cleanup_rc = http_loop_wakeup(caller_loop);
    if (cleanup_rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (first_cleanup_err == C_ABSTRACT_HTTP_SUCCESS) {
        first_cleanup_err = cleanup_rc;
      }
      goto raw_multi_done;
    }
  }
raw_multi_done:;
  return (first_cleanup_err != C_ABSTRACT_HTTP_SUCCESS)
             ? first_cleanup_err
             : ((primary_rc != C_ABSTRACT_HTTP_SUCCESS) ? primary_rc
                                                        : cleanup_rc);
}

/** @brief Multiplex multiple HTTP requests non-blockingly on ModalityEventLoop
 */
NO_DISCARD c_abstract_http_error_t http_raw_send_multi(
    struct HttpTransportContext *ctx, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *reqs, struct HttpFuture **future) {
  struct RawCtx *rctx = (struct RawCtx *)ctx;
  struct ModalityEventLoop *owned_loop = NULL;
  struct ModalityEventLoop *active_loop;
  struct RawMultiBatch batch;
  struct RawMultiSlot *slots;
  size_t i;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  LOG_DEBUG("http_raw_send_multi: Entering");
  if (!ctx || !reqs || !future || (reqs->count > 0 && !reqs->requests)) {
    LOG_DEBUG("http_raw_send_multi: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (reqs->count == 0) {
    if (loop) {
      return http_loop_wakeup(loop);
    }
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  if (loop) {
    active_loop = loop;
  } else {
    rc = http_loop_init(&owned_loop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    active_loop = owned_loop;
  }

  slots = (struct RawMultiSlot *)calloc(reqs->count, sizeof(*slots));
  if (!slots) {
    if (owned_loop) {
      c_abstract_http_error_t lrc = http_loop_free(owned_loop);
      if (lrc != C_ABSTRACT_HTTP_SUCCESS) {
        return lrc;
      }
    }
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  memset(&batch, 0, sizeof(batch));
  batch.rctx = rctx;
  batch.loop = active_loop;
  batch.caller_loop = (loop != NULL) ? 1 : 0;
  batch.remaining = reqs->count;
  batch.first_err = C_ABSTRACT_HTTP_SUCCESS;

  for (i = 0; i < reqs->count; ++i) {
    slots[i].batch = &batch;
    slots[i].orig_req = reqs->requests[i];
    slots[i].future = future[i];
    slots[i].sock = RAW_INVALID_SOCKET;
  }

  for (i = 0; i < reqs->count; ++i) {
    rc = raw_arm_multi_slot(&slots[i]);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return raw_finish_multi_cleanup(
          slots, reqs->count, owned_loop, loop,
          batch.first_err != C_ABSTRACT_HTTP_SUCCESS ? batch.first_err : rc);
    }
  }

  if (batch.remaining > 0) {
    rc = http_loop_run(active_loop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return raw_finish_multi_cleanup(
          slots, reqs->count, owned_loop, loop,
          batch.first_err != C_ABSTRACT_HTTP_SUCCESS ? batch.first_err : rc);
    }
  }

  LOG_DEBUG("http_raw_send_multi: Exiting");
  return raw_finish_multi_cleanup(slots, reqs->count, owned_loop, loop,
                                  batch.first_err);
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief State for mock TLS hooks inside `c_abstract_http_test_raw_edges` */
struct RawEdgeTlsState {
  int mode;       /**< Selected TLS simulation mode */
  int call_count; /**< Invocation counter */
};

/**
 * @brief Mock TLS open hook for raw state-machine edge tests.
 * @param pdata Provider state pointer.
 * @param fd Socket descriptor.
 * @param host Target hostname.
 * @param cfg HTTP configuration.
 * @param out_sess Output session pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or simulated error.
 */
NO_DISCARD static c_abstract_http_error_t
raw_edge_tls_open(void *pdata, int fd, const char *host,
                  const struct HttpConfig *cfg, void **out_sess) {
  struct RawEdgeTlsState *st = (struct RawEdgeTlsState *)pdata;
  (void)fd;
  (void)host;
  (void)cfg;
  if (st->mode == 1) {
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }
  *out_sess = st;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Mock TLS handshake hook for raw state-machine edge tests.
 * @param sess Session pointer.
 * @param out_want Output readiness direction (`0`, `1`, or `2`).
 * @return C_ABSTRACT_HTTP_SUCCESS or simulated error.
 */
NO_DISCARD static c_abstract_http_error_t
raw_edge_tls_handshake(void *sess, int *out_want) {
  struct RawEdgeTlsState *st = (struct RawEdgeTlsState *)sess;
  st->call_count++;
  *out_want = 0;
  if (st->mode == 2) {
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }
  if (st->mode == 3) {
    *out_want = 1;
  } else if (st->mode == 4) {
    *out_want = 2;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Mock TLS write hook for raw state-machine edge tests.
 * @param sess Session pointer.
 * @param buf Buffer to write.
 * @param len Byte count.
 * @param out_written Output bytes written.
 * @param out_want Output readiness direction.
 * @return C_ABSTRACT_HTTP_SUCCESS or simulated error.
 */
NO_DISCARD static c_abstract_http_error_t
raw_edge_tls_write(void *sess, const void *buf, size_t len, size_t *out_written,
                   int *out_want) {
  struct RawEdgeTlsState *st = (struct RawEdgeTlsState *)sess;
  (void)buf;
  *out_written = 0;
  *out_want = 0;
  if (st->mode == 5) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  if (st->mode == 6) {
    *out_want = 1;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (st->mode == 7) {
    *out_want = 2;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (st->mode == 8) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  *out_written = len;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Mock TLS read hook for raw state-machine edge tests.
 * @param sess Session pointer.
 * @param buf Destination buffer.
 * @param cap Buffer capacity.
 * @param out_read Output bytes read.
 * @param out_want Output readiness direction.
 * @return C_ABSTRACT_HTTP_SUCCESS or simulated error.
 */
NO_DISCARD static c_abstract_http_error_t
raw_edge_tls_read(void *sess, void *buf, size_t cap, size_t *out_read,
                  int *out_want) {
  struct RawEdgeTlsState *st = (struct RawEdgeTlsState *)sess;
  const char resp[] = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nOK";
  *out_read = 0;
  *out_want = 0;
  if (st->mode == 9) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  if (st->mode == 10) {
    *out_want = 1;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (st->mode == 11) {
    *out_want = 2;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (st->mode == 12) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (st->mode == 13 && cap >= 4096) {
    st->call_count++;
    if (st->call_count <= 3) {
      memset(buf, 'A', 4000);
      *out_read = 4000;
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  memcpy(buf, resp, sizeof(resp) - 1);
  *out_read = sizeof(resp) - 1;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Mock TLS close hook for raw state-machine edge tests.
 * @param sess Session pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or simulated error.
 */
NO_DISCARD static c_abstract_http_error_t raw_edge_tls_close(void *sess) {
  struct RawEdgeTlsState *st = (struct RawEdgeTlsState *)sess;
  if (st && st->mode == 14) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Streaming upload callback for raw wire builder edge tests.
 * @param ud Pointer to `int *` counter.
 * @param buf Destination buffer.
 * @param cap Capacity.
 * @param out_read Output bytes produced.
 * @return C_ABSTRACT_HTTP_SUCCESS or simulated error.
 */
NO_DISCARD static c_abstract_http_error_t
raw_edge_read_chunk_cb(void *ud, void *buf, size_t cap, size_t *out_read) {
  int *cnt = (int *)ud;
  (void)cap;
  (*cnt)++;
  if (*cnt == -9) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  if (*cnt == 1) {
    memcpy(buf, "chunk", 5);
    *out_read = 5;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  *out_read = 0;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Free heap char buffer pointer and percolate primary error code.
 * @param ptr Address of heap char pointer to free and zero.
 * @param rc Status code to percolate.
 * @return `rc`.
 */
NO_DISCARD static c_abstract_http_error_t
raw_edge_free_ret(char **ptr, c_abstract_http_error_t rc) {
  free(*ptr);
  *ptr = NULL;
  return rc;
}

/**
 * @brief Free heap void buffer pointer and percolate primary error code.
 * @param ptr Address of heap void pointer to free and zero.
 * @param rc Status code to percolate.
 * @return `rc`.
 */
NO_DISCARD static c_abstract_http_error_t
raw_edge_free_void(void **ptr, c_abstract_http_error_t rc) {
  free(*ptr);
  *ptr = NULL;
  return rc;
}

/**
 * @brief Reset integer fault-injection flag and percolate status code.
 * @param flag Pointer to integer flag to zero.
 * @param rc Status code to percolate.
 * @return `rc`.
 */
NO_DISCARD static c_abstract_http_error_t
raw_edge_reset_ret(int *flag, c_abstract_http_error_t rc) {
  *flag = 0;
  return rc;
}

/**
 * @brief Close optional POSIX descriptors, free loop, and percolate status.
 * @param loop Optional event loop to destroy.
 * @param p0 First descriptor (`-1` if unused).
 * @param p1 Second descriptor (`-1` if unused).
 * @param primary_rc Primary status code.
 * @return Loop cleanup error or `primary_rc`.
 */
NO_DISCARD static c_abstract_http_error_t
raw_edge_close_fds_loop(struct ModalityEventLoop *loop, int p0, int p1,
                        c_abstract_http_error_t primary_rc) {
#if defined(_WIN32)
  (void)p0;
  (void)p1;
#else
  if (p0 >= 0) {
    close(p0);
  }
  if (p1 >= 0) {
    close(p1);
  }
#endif
  if (loop) {
    c_abstract_http_error_t lrc = http_loop_free(loop);
    if (lrc != C_ABSTRACT_HTTP_SUCCESS) {
      return lrc;
    }
  }
  return primary_rc;
}

/**
 * @brief Clean up slot, future response, pipes, and loop at end of an edge
 * step.
 * @param slot State-machine slot.
 * @param fut Target future.
 * @param loop Event loop to destroy.
 * @param p0 Optional pipe read fd (`-1` if unused/owned by slot).
 * @param p1 Optional pipe write fd (`-1` if unused).
 * @param primary_rc Status from the tested step.
 * @return Cleanup error or `primary_rc`.
 */
NO_DISCARD static c_abstract_http_error_t
raw_edge_finish_step(struct RawMultiSlot *slot, struct HttpFuture *fut,
                     struct ModalityEventLoop *loop, int p0, int p1,
                     c_abstract_http_error_t primary_rc) {
  c_abstract_http_error_t first_err = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t crc = C_ABSTRACT_HTTP_SUCCESS;

  free(slot->redir_url);
  slot->redir_url = NULL;
  if (fut && fut->response) {
    struct HttpResponse *fres = fut->response;
    fut->response = NULL;
    crc = http_response_free(fres);
    if (crc != C_ABSTRACT_HTTP_SUCCESS) {
      first_err = crc;
      free(fres);
      goto raw_edge_step_teardown;
    }
    free(fres);
  }
raw_edge_step_teardown:;
  crc = raw_sm_teardown_io(slot);
  if (crc != C_ABSTRACT_HTTP_SUCCESS) {
    if (first_err == C_ABSTRACT_HTTP_SUCCESS) {
      first_err = crc;
    }
    goto raw_edge_step_flat;
  }
raw_edge_step_flat:;
  crc = cah_raw_cleanup_effective_req(&slot->flat_req, slot->flattened);
  if (crc != C_ABSTRACT_HTTP_SUCCESS) {
    if (first_err == C_ABSTRACT_HTTP_SUCCESS) {
      first_err = crc;
    }
    goto raw_edge_step_close;
  }
raw_edge_step_close:;
  return raw_edge_close_fds_loop(
      loop, p0, p1,
      (first_err != C_ABSTRACT_HTTP_SUCCESS)
          ? first_err
          : ((primary_rc != C_ABSTRACT_HTTP_SUCCESS) ? primary_rc : crc));
}

/**
 * @brief Exercise internal raw wire-builder, chunked-decoder, and state-machine
 * edge paths for 100% branch and line coverage.
 * @param step Sub-case selector (`0..59`).
 * @return Status of selected sub-case.
 */
NO_DISCARD c_abstract_http_error_t c_abstract_http_test_raw_edges(int step);

NO_DISCARD c_abstract_http_error_t c_abstract_http_test_raw_edges(int step) {
  struct RawEdgeTlsState tls_st;
  struct HttpRawTlsHooks hooks;
  struct RawCtx rctx;
  struct ModalityEventLoop *loop = NULL;
  struct RawMultiBatch batch;
  struct RawMultiSlot slot;
  struct HttpFuture fut;
  struct HttpRequest req;
  struct HttpResponse res;
  struct HttpResponse *res_ptr = NULL;
  char *out_buf = NULL;
  size_t out_len = 0;
  char s_https_url[] = "https://127.0.0.1:1/";
  char s_http_url[] = "http://127.0.0.1:1/";
  char s_up_url[] = "http://example.com/upload";
  char s_bad_url[] = "://bad";
  char s_start_url[] = "http://127.0.0.1:1/start";
  char s_k0[] = "X-Custom";
  char s_v0[] = "v";
  char s_k1[] = "Content-Length";
  char s_v1[] = "5";
  char s_ua[] = "custom-ua";
  char s_pu[] = "pu";
  char s_pp[] = "pp";
  char s_body[] = "12345";
  c_abstract_http_error_t rc;

  memset(&tls_st, 0, sizeof(tls_st));
  memset(&hooks, 0, sizeof(hooks));
  hooks.provider_data = &tls_st;
  hooks.open = raw_edge_tls_open;
  hooks.handshake = raw_edge_tls_handshake;
  hooks.write = raw_edge_tls_write;
  hooks.read = raw_edge_tls_read;
  hooks.close = raw_edge_tls_close;

  memset(&rctx, 0, sizeof(rctx));
  rctx.has_custom_tls = 1;
  rctx.tls_hooks = hooks;
  rctx.config.follow_redirects = 1;

  if (step == 0) {
    char big_chunk[260];
    const char tr_resp[] = "HTTP/1.1 200 OK\r\ntransfer-encoding: "
                           "chunked\r\n\r\n5\r\nHello\r\n0\r\nX-T: 1\r\n\r\n";
    const char tr_inc[] =
        "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n0\r\nX-T: 1\r\n";
    const char no_hdr[] = "HTTP/1.1 200 OK\r\n\r\n";
    const char short_te[] = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chu\r\n\r\n";
    out_len =
        (size_t)(math_cah_raw_strcasestr_has("chu", "chunked") +
                 math_cah_raw_response_complete(short_te, sizeof(short_te) - 1,
                                                HTTP_GET) +
                 math_cah_raw_response_complete(no_hdr, sizeof(no_hdr) - 1,
                                                HTTP_GET) +
                 math_cah_raw_response_complete(tr_inc, sizeof(tr_inc) - 1,
                                                HTTP_GET) +
                 math_cah_raw_response_complete(tr_resp, sizeof(tr_resp) - 1,
                                                HTTP_GET));
    memset(&req, 0, sizeof(req));
    memset(&res, 0, sizeof(res));
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
    sprintf_s(big_chunk, sizeof(big_chunk), "5\r\nHello\r\n96\r\n");
#else
    c89stringutils_snprintf(big_chunk, sizeof(big_chunk),
                            "5\r\nHello\r\n96\r\n");
#endif
    out_len = strlen(big_chunk);
    memset(big_chunk + out_len, 'Z', 150);
    memcpy(big_chunk + out_len + 150, "\r\n0\r\n\r\n", 7);
    return raw_edge_free_void(
        &res.body,
        cah_raw_decode_chunked_body(big_chunk, out_len + 157, &req, &res));
  }

  if (step == 1) {
    memset(&req, 0, sizeof(req));
    req.method = (enum HttpMethod)(-1);
    req.url = s_http_url;
    return cah_raw_build_wire_request(&rctx, &req, "example.com", "/", 0,
                                      &out_buf, &out_len);
  }

  if ((step >= 2 && step <= 6) || step == 53) {
    int cnt = (step == 53) ? -10 : 0;
    struct HttpHeader hdrs[2];
    memset(&req, 0, sizeof(req));
    req.method = (step == 6) ? HTTP_GET : HTTP_POST;
    req.url = s_up_url;
    hdrs[0].key = s_k0;
    hdrs[0].value = s_v0;
    hdrs[1].key = s_k1;
    hdrs[1].value = s_v1;
    req.headers.headers = hdrs;
    req.headers.count = (step == 4 || step == 5) ? 2 : 1;
    rctx.config.user_agent = s_ua;
    rctx.config.proxy_username = s_pu;
    rctx.config.proxy_password = s_pp;
    if (step == 5) {
      req.body = s_body;
      req.body_len = 5;
    } else if (step != 6) {
      req.read_chunk = raw_edge_read_chunk_cb;
      req.read_chunk_user_data = &cnt;
      req.expected_body_len = (step == 3) ? 5 : 0;
    }
    return raw_edge_free_ret(
        &out_buf, cah_raw_build_wire_request(&rctx, &req, "example.com",
                                             "/upload", 1, &out_buf, &out_len));
  }

  if (step == 7 || step == 34) {
    tls_st.mode = (step == 7) ? 8 : 6;
    return cah_raw_io_write_all(0, &hooks, &tls_st, "GET", 3, 1);
  }

  if (step == 8 || step == 35) {
    return raw_edge_free_ret(
        &out_buf,
        cah_raw_resolve_redirect_url((step == 8) ? "://bad" : "http://ex.com/a",
                                     "/rel", &out_buf));
  }

  if (step == 36) {
#if !defined(_WIN32)
    int sv[2] = {-1, -1};
    out_len = (size_t)socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    return raw_edge_close_fds_loop(
        NULL, sv[0], sv[1],
        cah_raw_proxy_connect_tunnel(&rctx, sv[0], "ex.com", 443));
#else
    return C_ABSTRACT_HTTP_SUCCESS;
#endif
  }

  if (step == 37 || step == 38) {
    memset(&req, 0, sizeof(req));
    req.url = s_https_url;
    rctx.has_custom_tls = 0;
    g_mock_raw_send_fail = (step == 37) ? 2 : 3;
    return raw_edge_reset_ret(&g_mock_raw_send_fail,
                              cah_raw_send_single_hop(&rctx, &req, &res_ptr));
  }

  if (step == 39) {
    struct HttpRequest freq;
    c_abstract_http_error_t fin_rc;
    memset(&freq, 0, sizeof(freq));
    res_ptr = (struct HttpResponse *)calloc(1, sizeof(*res_ptr));
    fin_rc =
        cah_raw_finish_send(NULL, &freq, 1, &res_ptr, C_ABSTRACT_HTTP_SUCCESS);
    if (fin_rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(res_ptr);
      return fin_rc;
    }
    free(res_ptr);
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  if (step == 60) {
    char *ph = NULL;
    int pp = 0;
    int sm = 0;
    return cah_raw_parse_proxy_url("ftp://x", &ph, &pp, &sm);
  }

  rc = http_loop_init(&loop);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  if (step == 40) {
    struct RawMultiSlot *ms = (struct RawMultiSlot *)calloc(1, sizeof(*ms));
    if (!ms) {
      return raw_edge_close_fds_loop(loop, -1, -1, C_ABSTRACT_HTTP_ERR_NOMEM);
    }
    memset(&batch, 0, sizeof(batch));
    batch.loop = loop;
    ms[0].batch = &batch;
    ms[0].sock = RAW_INVALID_SOCKET;
    ms[0].timer_id = 9999;
    return raw_finish_multi_cleanup(ms, 1, loop, NULL, C_ABSTRACT_HTTP_SUCCESS);
  }

  memset(&batch, 0, sizeof(batch));
  memset(&slot, 0, sizeof(slot));
  memset(&fut, 0, sizeof(fut));
  batch.rctx = &rctx;
  batch.loop = loop;
  batch.remaining = 1;
  batch.caller_loop = 1;
  slot.batch = &batch;
  slot.future = &fut;
  slot.sock = RAW_INVALID_SOCKET;

  if (step == 59) {
    slot.timer_id = 9999;
    return raw_edge_finish_step(&slot, &fut, loop, -1, -1,
                                C_ABSTRACT_HTTP_SUCCESS);
  }

  if (step >= 9 && step <= 12) {
    int pipe_fds[2] = {-1, -1};
#if !defined(_WIN32)
    if (pipe(pipe_fds) == 0) {
      rc = http_loop_add_fd(loop, pipe_fds[0], HTTP_LOOP_READ, raw_sm_io_cb,
                            &slot);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        return raw_edge_finish_step(&slot, &fut, loop, pipe_fds[0], pipe_fds[1],
                                    rc);
      }
      slot.sock = pipe_fds[0];
      slot.fd_registered = 1;
      pipe_fds[0] = -1;
    }
#endif
    rc = http_loop_add_timer(loop, 500, raw_sm_timer_cb, &slot, &slot.timer_id);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return raw_edge_finish_step(&slot, &fut, loop, pipe_fds[0], pipe_fds[1],
                                  rc);
    }
    if (step == 9 || step == 10) {
      if (step == 9) {
        tls_st.mode = 14;
        slot.tls_hooks = &hooks;
        slot.tls_sess = &tls_st;
      }
      return raw_edge_finish_step(
          &slot, &fut, loop, pipe_fds[0], pipe_fds[1],
          raw_sm_finish_slot(&slot, NULL, C_ABSTRACT_HTTP_SUCCESS));
    }
    slot.timer_id = (step == 11) ? 0 : 9999;
    return raw_edge_finish_step(
        &slot, &fut, loop, pipe_fds[0], pipe_fds[1],
        (step == 11) ? raw_sm_finish_slot(&slot, NULL, C_ABSTRACT_HTTP_SUCCESS)
                     : raw_sm_teardown_io(&slot));
  }

  if (step >= 13 && step <= 17) {
    char ok_redir[] = "HTTP/1.1 302 Found\r\nLocation: /next\r\n\r\n";
    char bad_wire[] =
        "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nZZ\r\n";
    slot.hop_req.url = (step == 16) ? s_bad_url : s_start_url;
    slot.hop_req.method = HTTP_POST;
    if (step == 13) {
      slot.rx_buf = (char *)malloc(sizeof(bad_wire));
      if (slot.rx_buf) {
        memcpy(slot.rx_buf, bad_wire, sizeof(bad_wire));
        slot.rx_len = sizeof(bad_wire) - 1;
      }
    } else {
      slot.rx_buf = (char *)malloc(sizeof(ok_redir));
      if (slot.rx_buf) {
        memcpy(slot.rx_buf, ok_redir, sizeof(ok_redir));
        slot.rx_len = sizeof(ok_redir) - 1;
      }
      if (step == 14) {
        slot.hop_count = RAW_MAX_REDIRECTS;
      } else if (step == 17) {
        slot.timer_id = 9999;
      }
    }
    return raw_edge_finish_step(&slot, &fut, loop, -1, -1,
                                raw_sm_complete_response(&slot));
  }

  if (step >= 18 && step <= 30) {
    slot.tls_hooks = &hooks;
    slot.tls_sess = &tls_st;
    slot.hop_req.url = s_https_url;
    slot.hop_req.method = HTTP_GET;
    slot.tx_buf = (char *)malloc(8);
    if (slot.tx_buf) {
      memcpy(slot.tx_buf, "GET /", 6);
      slot.tx_len = 5;
    }
    if (step == 18) {
      slot.phase = RAW_SM_CONNECTING;
      return raw_edge_finish_step(
          &slot, &fut, loop, -1, -1,
          raw_sm_io_cb(loop, -1, HTTP_LOOP_ERROR, &slot));
    }
    if (step >= 19 && step <= 22) {
      slot.phase = RAW_SM_TLS_HANDSHAKE;
      tls_st.mode = (step == 19) ? 2 : (step == 20) ? 3 : (step == 21) ? 4 : 0;
      return raw_edge_finish_step(
          &slot, &fut, loop, -1, -1,
          raw_sm_io_cb(loop, -1, HTTP_LOOP_WRITE, &slot));
    }
    if (step >= 23 && step <= 26) {
      slot.phase = RAW_SM_WRITE_REQ;
      tls_st.mode = (step == 23) ? 5 : (step == 24) ? 6 : (step == 25) ? 7 : 8;
      return raw_edge_finish_step(
          &slot, &fut, loop, -1, -1,
          raw_sm_io_cb(loop, -1, HTTP_LOOP_WRITE, &slot));
    }
    slot.phase = RAW_SM_READ_RESP;
    tls_st.mode = (step == 27)   ? 9
                  : (step == 28) ? 10
                  : (step == 29) ? 11
                  : (step == 30) ? 13
                                 : 12;
    return raw_edge_finish_step(&slot, &fut, loop, -1, -1,
                                raw_sm_io_cb(loop, -1, HTTP_LOOP_READ, &slot));
  }

  if ((step >= 41 && step <= 48) || (step >= 54 && step <= 57)) {
    struct HttpPart pt;
    memset(&req, 0, sizeof(req));
    memset(&pt, 0, sizeof(pt));
    req.url = (step <= 43 || step == 56) ? s_https_url : s_http_url;
    if (step == 57) {
      pt.name = s_pu;
      pt.data = s_body;
      pt.data_len = 5;
      req.parts.parts = &pt;
      req.parts.count = 1;
    }
    slot.orig_req = &req;
    slot.hop_req = req;
    if (step == 41 || step == 42) {
      rctx.has_custom_tls = 0;
      g_mock_raw_send_fail = (step == 41) ? 2 : 3;
      return raw_edge_finish_step(
          &slot, &fut, loop, -1, -1,
          raw_edge_reset_ret(&g_mock_raw_send_fail, raw_sm_start_hop(&slot)));
    }
    if (step == 43 || step == 56) {
      tls_st.mode = (step == 43) ? 1 : 0;
      return raw_edge_finish_step(&slot, &fut, loop, -1, -1,
                                  raw_sm_start_hop(&slot));
    }
    if (step == 44) {
      rctx.config.proxy_url = s_bad_url;
      return raw_edge_finish_step(&slot, &fut, loop, -1, -1,
                                  raw_sm_start_hop(&slot));
    }
    if (step == 45) {
      g_mock_raw_nonblocking_fail = 1;
      return raw_edge_finish_step(
          &slot, &fut, loop, -1, -1,
          raw_edge_reset_ret(&g_mock_raw_nonblocking_fail,
                             raw_sm_start_hop(&slot)));
    }
    if (step == 46 || step == 54) {
      g_mock_raw_connect_fail = (step == 46) ? 1 : 2;
      return raw_edge_finish_step(&slot, &fut, loop, -1, -1,
                                  raw_edge_reset_ret(&g_mock_raw_connect_fail,
                                                     raw_sm_start_hop(&slot)));
    }
    if (step == 55) {
      return raw_edge_finish_step(&slot, &fut, loop, -1, -1,
                                  raw_sm_start_hop(&slot));
    }
    if (step == 47) {
      slot.future = NULL;
      return raw_edge_finish_step(&slot, NULL, loop, -1, -1,
                                  raw_arm_multi_slot(&slot));
    }
    if (step == 57) {
      return raw_edge_finish_step(&slot, &fut, loop, -1, -1,
                                  raw_arm_multi_slot(&slot));
    }
    slot.orig_req = NULL;
    return raw_edge_finish_step(&slot, &fut, loop, -1, -1,
                                raw_arm_multi_slot(&slot));
  }

  if ((step >= 49 && step <= 52) || step == 58) {
#if !defined(_WIN32)
    int sv[2] = {-1, -1};
    char fill[8192];
    out_len = (size_t)socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    rc = cah_raw_make_socket_nonblocking(sv[0]);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return raw_edge_finish_step(&slot, &fut, loop, sv[0], sv[1], rc);
    }
    slot.sock = sv[0];
    slot.hop_req.url = s_http_url;
    slot.hop_req.method = HTTP_GET;
    slot.tx_buf = (char *)malloc(8);
    if (slot.tx_buf) {
      memcpy(slot.tx_buf, "GET /", 6);
      slot.tx_len = 5;
    }
    if (step == 49) {
      slot.phase = RAW_SM_WRITE_REQ;
      return raw_edge_finish_step(
          &slot, &fut, loop, -1, sv[1],
          raw_sm_io_cb(loop, sv[0], HTTP_LOOP_WRITE, &slot));
    }
    if (step == 58) {
      memset(fill, 'F', sizeof(fill));
      while (send(sv[0], fill, sizeof(fill), 0) > 0) {
      }
      slot.phase = RAW_SM_WRITE_REQ;
      return raw_edge_finish_step(
          &slot, &fut, loop, -1, sv[1],
          raw_sm_io_cb(loop, sv[0], HTTP_LOOP_WRITE, &slot));
    }
    if (step == 50) {
      close(sv[0]);
      close(sv[1]);
      slot.sock = -1;
      slot.phase = RAW_SM_WRITE_REQ;
      return raw_edge_finish_step(
          &slot, &fut, loop, -1, -1,
          raw_sm_io_cb(loop, -1, HTTP_LOOP_WRITE, &slot));
    }
    if (step == 51) {
      close(sv[0]);
      close(sv[1]);
      slot.sock = -1;
      slot.phase = RAW_SM_READ_RESP;
      return raw_edge_finish_step(
          &slot, &fut, loop, -1, -1,
          raw_sm_io_cb(loop, -1, HTTP_LOOP_READ, &slot));
    }
    close(sv[1]);
    slot.phase = RAW_SM_READ_RESP;
    return raw_edge_finish_step(
        &slot, &fut, loop, -1, -1,
        raw_sm_io_cb(loop, sv[0], HTTP_LOOP_READ, &slot));
#else
    return raw_edge_finish_step(&slot, &fut, loop, -1, -1,
                                C_ABSTRACT_HTTP_SUCCESS);
#endif
  }

  {
    int pipe_fds[2] = {-1, -1};
#if !defined(_WIN32)
    if (pipe(pipe_fds) == 0) {
      rc = http_loop_add_fd(loop, pipe_fds[0], HTTP_LOOP_WRITE, raw_sm_io_cb,
                            &slot);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        return raw_edge_finish_step(&slot, &fut, loop, pipe_fds[0], pipe_fds[1],
                                    rc);
      }
      slot.sock = pipe_fds[0];
      slot.fd_registered = 1;
      pipe_fds[0] = -1;
    }
#endif
    slot.tls_hooks = &hooks;
    slot.tls_sess = &tls_st;
    slot.hop_req.url = s_https_url;
    slot.hop_req.method = HTTP_GET;
    slot.tx_buf = (char *)malloc(8);
    if (slot.tx_buf) {
      memcpy(slot.tx_buf, "GET /", 6);
      slot.tx_len = 5;
    }
    slot.phase = (step == 31) ? RAW_SM_TLS_HANDSHAKE : RAW_SM_READ_RESP;
    tls_st.mode = (step == 32) ? 12 : 0;
    return raw_edge_finish_step(
        &slot, &fut, loop, pipe_fds[0], pipe_fds[1],
        raw_sm_io_cb(loop, (int)slot.sock, HTTP_LOOP_WRITE, &slot));
  }
}
#endif

#endif /* !defined(CAH_DOS_NO_WATT32) */
