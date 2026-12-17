/**
 * @file http_libevent_multi.c
 * @brief libevent2 evhttp effective-request preparation, redirect resolution,
 * `http_libevent_send`, and ModalityEventLoop `http_libevent_send_multi`
 * driver.
 */

/* clang-format off */
#include "http_libevent_multi.h"
/* clang-format on */

/**
 * @brief Flatten multipart `req->parts` into a temporary request copy if
 * present.
 * @param req Input request.
 * @param flat_req Scratch request structure.
 * @param out_flattened Set to 1 if @p flat_req owns memory.
 * @param out_eff Output pointer to effective request.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD static c_abstract_http_error_t
ev_prepare_effective_req(const struct HttpRequest *req,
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

/**
 * @brief Resolve redirect `Location` header relative to current request URL.
 * @param cur_url Current request URL.
 * @param loc Redirect `Location` header value.
 * @param out_url Newly allocated target URL.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
ev_resolve_redirect_url(const char *cur_url, const char *loc, char **out_url) {
  char host[256];
  int port = 80;
  const char *path = "/";
  int is_https = 0;
  size_t need;
  char *buf;
  c_abstract_http_error_t rc;

  if (strncmp(loc, "http://", 7) == 0 || strncmp(loc, "https://", 8) == 0) {
    return c_abstract_http_strdup(loc, out_url);
  }
  rc = cah_ev_parse_url_parts(cur_url, host, sizeof(host), &port, &path,
                              &is_https);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  need = strlen(host) + strlen(loc) + 32;
  buf = (char *)malloc(need);
  if (!buf) {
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
  *out_url = buf;
  return C_ABSTRACT_HTTP_SUCCESS;
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/**
 * @brief Test helper invoking `ev_resolve_redirect_url` with NULL current URL.
 * @return C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_libevent_resolve_null(void);

NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_libevent_resolve_null(void) {
  char *out = NULL;
  return ev_resolve_redirect_url(NULL, "/rel", &out);
}
#endif

/**
 * @brief Execute one single-hop libevent HTTP transaction.
 * @param ctx Transport context.
 * @param req Effective HTTP request.
 * @param res Output response pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD static c_abstract_http_error_t
ev_send_single_hop(struct HttpTransportContext *ctx,
                   const struct HttpRequest *req, struct HttpResponse **res) {
  struct libevent_state state;
  struct event_base *base;
  struct evhttp_request *req_ev = NULL;
  c_abstract_http_error_t rc;

  memset(&state, 0, sizeof(state));
  state.req = req;
  state.res = res;

  base = event_base_new();
  if (!base) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  rc = cah_ev_submit_request_on_base(ctx, base, req, &state, &req_ev);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    event_base_free(base);
    return rc;
  }

  event_base_dispatch(base);

  if (state.error_code != 0) {
    rc = (c_abstract_http_error_t)state.error_code;
    if (*res) {
      struct HttpResponse *tmp_res = *res;
      c_abstract_http_error_t saved_err = rc;
      *res = NULL;
      rc = http_response_free(tmp_res);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        free(tmp_res);
        goto after_ev_err_res_free;
      }
      rc = saved_err;
      free(tmp_res);
    }
  } else if (!*res) {
    rc = (c_abstract_http_error_t)ECONNREFUSED;
  } else {
    rc = C_ABSTRACT_HTTP_SUCCESS;
  }
after_ev_err_res_free:;

#if defined(C_ABSTRACT_HTTP_TEST_OOM) &&                                       \
    !defined(C_ABSTRACT_HTTP_HAVE_REAL_LIBEVENT)
  evhttp_request_free(req_ev);
#endif
  evhttp_connection_free(state.conn);
#if defined(CAH_LIBEVENT_HAVE_MBEDTLS)
  cah_ev_free_mbedtls_state(&state);
#endif
  event_base_free(base);
  return rc;
}

/**
 * @brief Check whether a response triggers an HTTP redirect hop.
 * @param ctx Transport context.
 * @param res Received response.
 * @param out_loc Output pointer receiving Location value when redirecting.
 * @return 1 if redirect should be followed, 0 otherwise.
 */
static int math_ev_should_redirect(const struct HttpTransportContext *ctx,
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
        math_cah_ev_strcasecmp(res->headers.headers[i].key, "Location") == 0) {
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

/**
 * @brief Clean up redirect and flattened request buffers at end of
 * `http_libevent_send`.
 * @param redir_url Heap redirect URL or NULL.
 * @param flat_req Flattened scratch request.
 * @param flattened Non-zero when `flat_req` owns heap resources.
 * @param primary_rc Primary send status to return when cleanup succeeds.
 * @return Cleanup error if cleanup fails and `primary_rc` succeeded, else
 * `primary_rc`.
 */
NO_DISCARD static c_abstract_http_error_t
ev_finish_send_cleanup(char *redir_url, struct HttpRequest *flat_req,
                       int flattened, c_abstract_http_error_t primary_rc) {
  free(redir_url);
  if (flattened) {
    c_abstract_http_error_t cl_rc;
    free(flat_req->body);
    cl_rc = http_headers_free(&flat_req->headers);
    if (cl_rc != C_ABSTRACT_HTTP_SUCCESS) {
      return primary_rc != C_ABSTRACT_HTTP_SUCCESS ? primary_rc : cl_rc;
    }
  }
  return primary_rc;
}

/* Send an HTTP request using libevent (with parts flattening & redirects). */
NO_DISCARD c_abstract_http_error_t
http_libevent_send(struct HttpTransportContext *ctx,
                   const struct HttpRequest *req, struct HttpResponse **res) {
  struct HttpRequest flat_req;
  const struct HttpRequest *eff_req = NULL;
  struct HttpRequest hop_req;
  char *redir_url = NULL;
  int flattened = 0;
  int hop;
  c_abstract_http_error_t rc;

  cah_cppcheck_mut_ptr((void *)ctx);
  if (!ctx || !req || !res) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *res = NULL;

  rc = ev_prepare_effective_req(req, &flat_req, &flattened, &eff_req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  hop_req = *eff_req;
  for (hop = 0; hop <= LIBEVENT_MAX_REDIRECTS; ++hop) {
    const char *loc = NULL;
    char *next_url = NULL;
    c_abstract_http_error_t frc;
    int status;

    rc = ev_send_single_hop(ctx, &hop_req, res);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return ev_finish_send_cleanup(redir_url, &flat_req, flattened, rc);
    }
    if (!math_ev_should_redirect(ctx, *res, &loc)) {
      break;
    }
    status = (*res)->status_code;
    if (hop == LIBEVENT_MAX_REDIRECTS) {
      frc = http_response_free(*res);
      if (frc != C_ABSTRACT_HTTP_SUCCESS) {
        free(*res);
        *res = NULL;
        return ev_finish_send_cleanup(redir_url, &flat_req, flattened, frc);
      }
      free(*res);
      *res = NULL;
      return ev_finish_send_cleanup(redir_url, &flat_req, flattened,
                                    C_ABSTRACT_HTTP_ERR_LOOP);
    }
    rc = ev_resolve_redirect_url(hop_req.url, loc, &next_url);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      frc = http_response_free(*res);
      if (frc != C_ABSTRACT_HTTP_SUCCESS) {
        free(*res);
        *res = NULL;
        return ev_finish_send_cleanup(redir_url, &flat_req, flattened, frc);
      }
      free(*res);
      *res = NULL;
      return ev_finish_send_cleanup(redir_url, &flat_req, flattened, rc);
    }
    frc = http_response_free(*res);
    if (frc != C_ABSTRACT_HTTP_SUCCESS) {
      free(*res);
      *res = NULL;
      free(next_url);
      return ev_finish_send_cleanup(redir_url, &flat_req, flattened, frc);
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

  return ev_finish_send_cleanup(redir_url, &flat_req, flattened,
                                C_ABSTRACT_HTTP_SUCCESS);
}

/** @brief Per-slot state for concurrent `http_libevent_send_multi` */
struct ev_multi_slot {
  struct libevent_state st;      /**< Per-request libevent callback state */
  struct HttpRequest flat_req;   /**< Flattened scratch multipart request */
  int flattened;                 /**< Non-zero if flat_req owns heap memory */
  struct evhttp_request *req_ev; /**< Active evhttp_request handle */
  struct HttpResponse *res;      /**< Populated HTTP response */
  struct HttpFuture *future;     /**< Target future slot */
  int settled;                   /**< Non-zero once future is resolved */
};

/** @brief Batch coordinator bridging `event_base_loop(EVLOOP_NONBLOCK)` */
struct ev_multi_batch {
  struct event_base *base;           /**< Shared libevent base */
  struct ev_multi_slot *slots;       /**< Array of per-request slots */
  size_t count;                      /**< Total slot count */
  int caller_loop;                   /**< Non-zero when caller owns loop */
  int pump_timer_id;                 /**< Active ModalityEventLoop timer ID */
  c_abstract_http_error_t first_err; /**< First error observed across batch */
};

/**
 * @brief Settle one completed or failed libevent batch slot.
 * @param batch Parent batch state.
 * @param sl Slot to settle.
 * @return Slot error code (`C_ABSTRACT_HTTP_SUCCESS` on success).
 */
NO_DISCARD static c_abstract_http_error_t
ev_settle_multi_slot(struct ev_multi_batch *batch, struct ev_multi_slot *sl) {
  c_abstract_http_error_t rc;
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
  } else if (!sl->res) {
    rc = (c_abstract_http_error_t)ECONNREFUSED;
  } else {
    rc = C_ABSTRACT_HTTP_SUCCESS;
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
 * @brief `ModalityEventLoop` callback driving
 * `event_base_loop(EVLOOP_NONBLOCK)`.
 * @param loop Active `ModalityEventLoop`.
 * @param timer_id Fired timer ID.
 * @param user_data Pointer to `struct ev_multi_batch`.
 * @return C_ABSTRACT_HTTP_SUCCESS or loop control error.
 */
NO_DISCARD static c_abstract_http_error_t
ev_pump_nonblock_cb(struct ModalityEventLoop *loop, int timer_id,
                    void *user_data) {
  struct ev_multi_batch *batch = (struct ev_multi_batch *)user_data;
  size_t i;
  size_t pending = 0;
  int lrc;
  (void)timer_id;

  batch->pump_timer_id = 0;
  lrc = event_base_loop(batch->base, EVLOOP_NONBLOCK);

  for (i = 0; i < batch->count; ++i) {
    struct ev_multi_slot *sl = &batch->slots[i];
    if (sl->settled) {
      continue;
    }
    if (sl->st.done || lrc != 0) {
      c_abstract_http_error_t src_rc = ev_settle_multi_slot(batch, sl);
      if (src_rc != C_ABSTRACT_HTTP_SUCCESS) {
        return src_rc;
      }
    } else {
      pending++;
    }
  }

  if (pending > 0) {
    return http_loop_add_timer(loop, 1, ev_pump_nonblock_cb, batch,
                               &batch->pump_timer_id);
  }
  if (batch->caller_loop) {
    return http_loop_stop(loop);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Prepare and submit a single slot onto `base` for `send_multi`.
 * @param ctx Transport context.
 * @param batch Batch coordinator.
 * @param req Input HTTP request.
 * @param slot Target slot structure.
 * @param out_active Incremented when the slot is armed asynchronously.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t
ev_arm_multi_slot(struct HttpTransportContext *ctx,
                  struct ev_multi_batch *batch, const struct HttpRequest *req,
                  struct ev_multi_slot *slot, size_t *out_active) {
  const struct HttpRequest *eff_req = NULL;
  c_abstract_http_error_t rc;

  if (!slot->future || !req) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  rc = ev_prepare_effective_req(req, &slot->flat_req, &slot->flattened,
                                &eff_req);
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
  slot->st.req = eff_req;
  slot->st.res = &slot->res;
  rc = cah_ev_submit_request_on_base(ctx, batch->base, eff_req, &slot->st,
                                     &slot->req_ev);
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
  (*out_active)++;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Arm timer and run `active_loop` for `http_libevent_send_multi`.
 * @param active_loop Event loop to drive.
 * @param batch Active batch state.
 * @return C_ABSTRACT_HTTP_SUCCESS or loop error code.
 */
NO_DISCARD static c_abstract_http_error_t
ev_drive_multi_loop(struct ModalityEventLoop *active_loop,
                    struct ev_multi_batch *batch) {
  c_abstract_http_error_t rc;

  rc = http_loop_add_timer(active_loop, 0, ev_pump_nonblock_cb, batch,
                           &batch->pump_timer_id);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  return http_loop_run(active_loop);
}

/**
 * @brief Tear down `http_libevent_send_multi` resources and finalize loop.
 * @param batch Batch coordinator state.
 * @param slots Slot array to release.
 * @param count Number of slots.
 * @param base Shared `event_base`.
 * @param owned_loop Internally owned loop or NULL.
 * @param caller_loop Caller-supplied loop or NULL.
 * @param primary_rc Primary batch status.
 * @return Final `c_abstract_http_error_t`.
 */
NO_DISCARD static c_abstract_http_error_t ev_finish_multi_cleanup(
    struct ev_multi_batch *batch, struct ev_multi_slot *slots, size_t count,
    struct event_base *base, struct ModalityEventLoop *owned_loop,
    struct ModalityEventLoop *caller_loop, c_abstract_http_error_t primary_rc) {
  size_t i;
  c_abstract_http_error_t cleanup_err = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  for (i = 0; i < count; ++i) {
    if (!slots[i].settled) {
      if (slots[i].res) {
        struct HttpResponse *tmp_res = slots[i].res;
        slots[i].res = NULL;
        rc = http_response_free(tmp_res);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          if (cleanup_err == C_ABSTRACT_HTTP_SUCCESS) {
            cleanup_err = rc;
          }
          goto ev_slot_free_res_ptr;
        }
      ev_slot_free_res_ptr:;
        free(tmp_res);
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
#if defined(C_ABSTRACT_HTTP_TEST_OOM) &&                                       \
    !defined(C_ABSTRACT_HTTP_HAVE_REAL_LIBEVENT)
    evhttp_request_free(slots[i].req_ev);
#endif
    evhttp_connection_free(slots[i].st.conn);
#if defined(CAH_LIBEVENT_HAVE_MBEDTLS)
    cah_ev_free_mbedtls_state(&slots[i].st);
#endif
    if (slots[i].flattened) {
      free(slots[i].flat_req.body);
      rc = http_headers_free(&slots[i].flat_req.headers);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        if (cleanup_err == C_ABSTRACT_HTTP_SUCCESS) {
          cleanup_err = rc;
        }
        goto ev_slot_next;
      }
    }
  ev_slot_next:;
  }
  free(slots);
  event_base_free(base);

  if (caller_loop && batch->pump_timer_id > 0) {
    int tid = batch->pump_timer_id;
    batch->pump_timer_id = 0;
    rc = http_loop_cancel_timer(caller_loop, tid);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (cleanup_err == C_ABSTRACT_HTTP_SUCCESS) {
        cleanup_err = rc;
      }
      goto ev_finish_loop_state;
    }
  }
ev_finish_loop_state:;

  if (owned_loop) {
    rc = http_loop_free(owned_loop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (cleanup_err == C_ABSTRACT_HTTP_SUCCESS) {
        cleanup_err = rc;
      }
      goto ev_multi_done;
    }
  } else if (caller_loop) {
    rc = abstract_http_event_loop_test_unstop(caller_loop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (cleanup_err == C_ABSTRACT_HTTP_SUCCESS) {
        cleanup_err = rc;
      }
      goto ev_wakeup_caller;
    }
  ev_wakeup_caller:;
    rc = http_loop_wakeup(caller_loop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (cleanup_err == C_ABSTRACT_HTTP_SUCCESS) {
        cleanup_err = rc;
      }
      goto ev_multi_done;
    }
  }
ev_multi_done:;
  if (cleanup_err != C_ABSTRACT_HTTP_SUCCESS) {
    return cleanup_err;
  }
  return (primary_rc != C_ABSTRACT_HTTP_SUCCESS) ? primary_rc : rc;
}

/* Multiplex multiple requests via event_base_loop(EVLOOP_NONBLOCK) on
 * ModalityEventLoop. */
NO_DISCARD c_abstract_http_error_t http_libevent_send_multi(
    struct HttpTransportContext *ctx, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *multi, struct HttpFuture **futures) {
  struct ModalityEventLoop *owned_loop = NULL;
  struct ModalityEventLoop *active_loop;
  struct event_base *base = NULL;
  struct ev_multi_batch batch;
  struct ev_multi_slot *slots;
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

  base = event_base_new();
  if (!base) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  slots = (struct ev_multi_slot *)calloc(multi->count, sizeof(*slots));
  if (!slots) {
    event_base_free(base);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  if (loop) {
    active_loop = loop;
  } else {
    rc = http_loop_init(&owned_loop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(slots);
      event_base_free(base);
      return rc;
    }
    active_loop = owned_loop;
  }

  memset(&batch, 0, sizeof(batch));
  batch.base = base;
  batch.slots = slots;
  batch.count = multi->count;
  batch.caller_loop = (loop != NULL) ? 1 : 0;
  batch.first_err = C_ABSTRACT_HTTP_SUCCESS;

  for (i = 0; i < multi->count; ++i) {
    slots[i].future = futures[i];
    rc = ev_arm_multi_slot(ctx, &batch, multi->requests[i], &slots[i],
                           &active_slots);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (!slots[i].settled) {
        return ev_finish_multi_cleanup(&batch, slots, multi->count, base,
                                       owned_loop, loop, rc);
      }
      goto next_ev_multi_slot;
    }
  next_ev_multi_slot:;
  }

  if (active_slots > 0) {
    rc = ev_drive_multi_loop(active_loop, &batch);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return ev_finish_multi_cleanup(
          &batch, slots, multi->count, base, owned_loop, loop,
          batch.first_err != C_ABSTRACT_HTTP_SUCCESS ? batch.first_err : rc);
    }
  }

  return ev_finish_multi_cleanup(&batch, slots, multi->count, base, owned_loop,
                                 loop, batch.first_err);
}
