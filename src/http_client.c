/*
 * @file http_client.c
 * @brief HTTP client lifecycle, ModalityContext, HttpFuture, HttpMultiRequest,
 * and unified single-request middleware pipeline.
 */

/* clang-format off */
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <c_abstract_http/actor.h>
#include <c_abstract_http/coroutine.h>
#include <c_abstract_http/event_loop.h>
#include <c_abstract_http/http_types.h>
#include <c_abstract_http/process.h>
#include <c_abstract_http/thread_pool.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
/** @brief Exclude rarely-used APIs from Win32 headers */
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#elif defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
#include <dos.h>
#else
#include <sys/select.h>
#include <sys/time.h>
#include <sys/types.h>
#if !defined(_MSC_VER)
#include <unistd.h>
#endif
#endif

#include "http_client_internal.h"
#include "http_types_internal.h"
/* clang-format on */

#if defined(_WIN32)
/**
 * @brief Suspend the calling Win32 thread for the specified interval.
 * @param dwMilliseconds Duration in milliseconds.
 */
__declspec(dllimport) void __stdcall Sleep(unsigned long dwMilliseconds);
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Fault-injection flag for http_multi_request_init */
extern int g_mock_multi_init_fail;
/** @brief Fault-injection flag for http_multi_request_free */
extern int g_mock_multi_free_fail;
#endif

/** @brief Initialize an HTTP client */
NO_DISCARD c_abstract_http_error_t http_client_init(struct HttpClient *client) {
  if (!client)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  memset(client, 0, sizeof(struct HttpClient));
  return http_config_init(&client->config);
}

/** @brief Free an HTTP client */
NO_DISCARD c_abstract_http_error_t http_client_free(struct HttpClient *client) {
  c_abstract_http_error_t rc;
  if (!client)
    return C_ABSTRACT_HTTP_SUCCESS;

  free(client->base_url);
  client->base_url = NULL;

  rc = http_config_free(&client->config);
  if (rc != C_ABSTRACT_HTTP_SUCCESS)
    return rc;

  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Initialize a modality execution context */
NO_DISCARD c_abstract_http_error_t
http_modality_context_init(struct ModalityContext *ctx) {
  if (!ctx)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  ctx->modality = MODALITY_SYNC;
  ctx->internal_ctx = NULL;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Free a modality execution context */
NO_DISCARD c_abstract_http_error_t
http_modality_context_free(struct ModalityContext *ctx) {
  void *raw;
  if (!ctx)
    return C_ABSTRACT_HTTP_SUCCESS;
  raw = ctx->internal_ctx;
  ctx->internal_ctx = NULL;
  if (!raw)
    return C_ABSTRACT_HTTP_SUCCESS;

  switch ((int)ctx->modality) {
  case MODALITY_ASYNC: {
    return http_loop_free((struct ModalityEventLoop *)raw);
  }
  case MODALITY_THREAD_POOL: {
    return abstract_http_thread_pool_free((struct AbstractHttpThreadPool *)raw);
  }
  case MODALITY_GREENTHREAD: {
    return abstract_http_coroutine_free((struct AbstractHttpCoroutine *)raw);
  }
  case MODALITY_MESSAGE_PASSING: {
    return abstract_http_message_bus_free((struct AbstractHttpMessageBus *)raw);
  }
  case MODALITY_MULTIPROCESS: {
    return abstract_http_process_wait_and_free(
        (struct AbstractHttpProcess *)raw, NULL);
  }
  case MODALITY_SYNC:
  default:
    free(raw);
    return C_ABSTRACT_HTTP_SUCCESS;
  }
}

/* @brief Head of active library-owned HttpFutureState instances */
static struct HttpFutureState *g_active_future_states = NULL;

/**
 * @brief Pure predicate looking up a library-allocated `HttpFutureState`
 * without dereferencing unknown pointers.
 * @param ptr Candidate `future->internal_state` pointer.
 * @param out_state Output pointer receiving matching `struct HttpFutureState
 * *`.
 * @return 1 if found, 0 otherwise.
 */
int math_cah_find_future_state(const void *ptr,
                               struct HttpFutureState **out_state) {
  struct HttpFutureState *cur;
  *out_state = NULL;
  if (!ptr) {
    return 0;
  }
  for (cur = g_active_future_states; cur != NULL; cur = cur->next) {
    if ((const void *)cur == ptr) {
      *out_state = cur;
      return 1;
    }
  }
  return 0;
}

/*
 * @brief Initialize a paired mutex and condition variable.
 * @param out_mutex Output mutex pointer.
 * @param out_cond Output condition variable pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_sync_pair_init(
    struct AbstractHttpMutex **out_mutex, struct AbstractHttpCond **out_cond) {
  c_abstract_http_error_t rc;
  rc = abstract_http_mutex_init(out_mutex);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = abstract_http_cond_init(out_cond);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    struct AbstractHttpMutex *m = *out_mutex;
    c_abstract_http_error_t m_rc;
    *out_mutex = NULL;
    m_rc = abstract_http_mutex_free(m);
    if (m_rc != C_ABSTRACT_HTTP_SUCCESS) {
      return m_rc;
    }
    return rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Free a paired condition variable and mutex, percolating errors.
 * @param cond Condition variable to free.
 * @param mutex Mutex to free.
 * @return C_ABSTRACT_HTTP_SUCCESS or first failure enum.
 */
NO_DISCARD c_abstract_http_error_t cah_sync_pair_free(
    struct AbstractHttpCond *cond, struct AbstractHttpMutex *mutex) {
  c_abstract_http_error_t c_rc;
  c_abstract_http_error_t m_rc;
  c_rc = abstract_http_cond_free(cond);
  if (c_rc != C_ABSTRACT_HTTP_SUCCESS) {
    m_rc = abstract_http_mutex_free(mutex);
    if (m_rc != C_ABSTRACT_HTTP_SUCCESS) {
      return m_rc;
    }
    return c_rc;
  }
  m_rc = abstract_http_mutex_free(mutex);
  if (m_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return m_rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Broadcast a condition variable (if `do_broadcast` is non-zero) and
 * unlock its associated mutex.
 * @param mutex Locked mutex to unlock.
 * @param cond Condition variable to broadcast.
 * @param do_broadcast Non-zero to broadcast before unlocking.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_sync_broadcast_and_unlock(struct AbstractHttpMutex *mutex,
                              struct AbstractHttpCond *cond, int do_broadcast) {
  c_abstract_http_error_t u_rc;
  if (do_broadcast) {
    c_abstract_http_error_t b_rc;
    b_rc = abstract_http_cond_broadcast(cond);
    if (b_rc != C_ABSTRACT_HTTP_SUCCESS) {
      u_rc = abstract_http_mutex_unlock(mutex);
      if (u_rc != C_ABSTRACT_HTTP_SUCCESS) {
        return u_rc;
      }
      return b_rc;
    }
  }
  u_rc = abstract_http_mutex_unlock(mutex);
  if (u_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return u_rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Ensure `future->internal_state` is allocated and initialized.
 * @param future Target future.
 * @param out_state Output pointer receiving internal state struct.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on allocation/sync init
 * failure.
 */
NO_DISCARD c_abstract_http_error_t cah_http_future_ensure_state(
    struct HttpFuture *future, struct HttpFutureState **out_state) {
  struct HttpFutureState *st = NULL;
  c_abstract_http_error_t rc;
  if (math_cah_find_future_state(future->internal_state, &st)) {
    *out_state = st;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  st = (struct HttpFutureState *)calloc(1, sizeof(*st));
  if (!st) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  rc = cah_sync_pair_init(&st->mutex, &st->cond);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(st);
    return rc;
  }
  st->next = g_active_future_states;
  g_active_future_states = st;
  future->internal_state = st;
  *out_state = st;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Initialize an asynchronous HTTP future */
NO_DISCARD c_abstract_http_error_t http_future_init(struct HttpFuture *future) {
  if (!future)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  future->is_ready = 0;
  future->error_code = 0;
  future->response = NULL;
  future->internal_state = NULL;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Free an asynchronous HTTP future */
NO_DISCARD c_abstract_http_error_t http_future_free(struct HttpFuture *future) {
  struct HttpFutureState *st = NULL;
  c_abstract_http_error_t rrc = C_ABSTRACT_HTTP_SUCCESS;
  if (!future)
    return C_ABSTRACT_HTTP_SUCCESS;
  if (future->response) {
    struct HttpResponse *r = future->response;
    future->response = NULL;
    rrc = http_response_free(r);
    if (rrc != C_ABSTRACT_HTTP_SUCCESS) {
      free(r);
      goto free_future_state;
    }
    free(r);
  }
free_future_state:;
  if (math_cah_find_future_state(future->internal_state, &st)) {
    struct HttpFutureState **pp = &g_active_future_states;
    c_abstract_http_error_t rc;
    while (*pp) {
      if (*pp == st) {
        *pp = st->next;
        break;
      }
      pp = &(*pp)->next;
    }
    future->internal_state = NULL;
    rc = cah_sync_pair_free(st->cond, st->mutex);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(st);
      return rc;
    }
    free(st);
    return rrc;
  }
  future->internal_state = NULL;
  return rrc;
}

/** @brief Wait for a deferred HttpFuture to complete */
NO_DISCARD c_abstract_http_error_t
http_future_await(struct HttpFuture *future) {
  struct HttpFutureState *st = NULL;
  if (!future)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  if (math_cah_find_future_state(future->internal_state, &st)) {
    c_abstract_http_error_t rc;
    c_abstract_http_error_t u_rc;
    rc = abstract_http_mutex_lock(st->mutex);
    if (rc != C_ABSTRACT_HTTP_SUCCESS)
      return rc;
    while (!future->is_ready) {
      rc = abstract_http_cond_wait(st->cond, st->mutex);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        u_rc = abstract_http_mutex_unlock(st->mutex);
        if (u_rc != C_ABSTRACT_HTTP_SUCCESS)
          return u_rc;
        return rc;
      }
    }
    u_rc = abstract_http_mutex_unlock(st->mutex);
    if (u_rc != C_ABSTRACT_HTTP_SUCCESS)
      return u_rc;
  } else if (!future->is_ready) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  return (c_abstract_http_error_t)future->error_code;
}

/** @brief Mark an HttpFuture as cancelled and wake waiting callers */
NO_DISCARD c_abstract_http_error_t
http_future_cancel(struct HttpFuture *future) {
  struct HttpFutureState *st = NULL;
  c_abstract_http_error_t rc;
  if (!future)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  rc = cah_http_future_ensure_state(future, &st);
  if (rc != C_ABSTRACT_HTTP_SUCCESS)
    return rc;
  rc = abstract_http_mutex_lock(st->mutex);
  if (rc != C_ABSTRACT_HTTP_SUCCESS)
    return rc;
  st->is_cancelled = 1;
  if (!future->is_ready) {
    future->error_code = (int)C_ABSTRACT_HTTP_ERR_TIMEOUT;
    future->is_ready = 1;
  }
  return cah_sync_broadcast_and_unlock(st->mutex, st->cond, 1);
}

/** @brief Initialize a multi-request batch */
NO_DISCARD c_abstract_http_error_t
http_multi_request_init(struct HttpMultiRequest *multi) {
  if (!multi)
    return C_ABSTRACT_HTTP_ERR_INVAL;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_multi_init_fail)
    return C_ABSTRACT_HTTP_ERR_IO;
#endif
  multi->requests = NULL;
  multi->count = 0;
  multi->capacity = 0;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Free a multi-request batch */
NO_DISCARD c_abstract_http_error_t
http_multi_request_free(struct HttpMultiRequest *multi) {
  if (multi) {
    if (multi->requests) {
      /* Does not free the actual HttpRequest objects, just the array */
      free(multi->requests);
      multi->requests = NULL;
    }
    multi->count = 0;
    multi->capacity = 0;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_multi_free_fail) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Add an HTTP request to a multi-request batch */
NO_DISCARD c_abstract_http_error_t http_multi_request_add(
    struct HttpMultiRequest *multi, struct HttpRequest *req) {
  if (!multi || !req)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  if (multi->count >= multi->capacity) {
    size_t new_cap = (multi->capacity == 0) ? 4 : multi->capacity * 2;
    struct HttpRequest **new_arr = (struct HttpRequest **)realloc(
        multi->requests, new_cap * sizeof(struct HttpRequest *));
    if (!new_arr)
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    multi->requests = new_arr;
    multi->capacity = new_cap;
  }

  multi->requests[multi->count++] = req;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Build a normalized joined URL from `base_url` and relative `rel_url`.
 * @param base_url Base URL prefix.
 * @param rel_url Relative path suffix.
 * @param out_url Output pointer receiving newly allocated joined URL.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
client_join_base_url(const char *base_url, const char *rel_url,
                     char **out_url) {
  size_t blen = strlen(base_url);
  size_t rlen;
  char *buf;
  while (blen > 0 && base_url[blen - 1] == '/') {
    blen--;
  }
  while (*rel_url == '/') {
    rel_url++;
  }
  rlen = strlen(rel_url);
  buf = (char *)malloc(blen + 1 + rlen + 1);
  if (!buf) {
    *out_url = NULL;
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memcpy(buf, base_url, blen);
  buf[blen] = '/';
  memcpy(buf + blen + 1, rel_url, rlen);
  buf[blen + 1 + rlen] = '\0';
  *out_url = buf;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Pure helper computing retry delay in milliseconds from policy and
 * response headers.
 * @param policy Configured retry policy.
 * @param attempt Zero-based retry attempt index.
 * @param res Optional HTTP response inspected for `Retry-After` seconds.
 * @return Non-negative delay in milliseconds.
 */
static long math_compute_retry_delay_ms(enum HttpRetryPolicy policy,
                                        size_t attempt,
                                        const struct HttpResponse *res) {
  if (res) {
    size_t i;
    for (i = 0; i < res->headers.count; ++i) {
      const char *k = res->headers.headers[i].key;
      const char *v = res->headers.headers[i].value;
      if (k && v && strlen(k) == 11 && tolower((unsigned char)k[0]) == 'r' &&
          tolower((unsigned char)k[6]) == 'a') {
        long sec = atol(v);
        if (sec > 0) {
          return sec * 1000L;
        }
      }
    }
  }
  if (policy == HTTP_RETRY_EXPONENTIAL) {
    size_t shift = attempt < 6 ? attempt : 6;
    return (long)(1u << shift);
  }
  return (long)(attempt + 1);
}

/** @brief Stack-scoped progress and cancellation proxy state for client send */
struct CahClientProgressState {
  /** @brief Original download chunk callback */
  http_on_chunk_fn orig_on_chunk;
  /** @brief Original download chunk user data */
  void *orig_on_chunk_ud;
  /** @brief Original upload chunk callback */
  http_read_chunk_fn orig_read_chunk;
  /** @brief Original upload chunk user data */
  void *orig_read_chunk_ud;
  /** @brief Active progress callback */
  http_on_progress_fn on_progress;
  /** @brief Active progress user data */
  void *on_progress_ud;
  /** @brief Optional cooperative cancellation flag */
  const volatile int *cancel_token;
  /** @brief Expected upload total size */
  size_t expected_upload_len;
  /** @brief Cumulative uploaded bytes */
  size_t uploaded_bytes;
  /** @brief Cumulative downloaded bytes */
  size_t downloaded_bytes;
};

/**
 * @brief Proxy `on_chunk` callback enforcing `cancel_token` and `on_progress`.
 * @param user_data Pointer to `struct CahClientProgressState`.
 * @param chunk Received body bytes.
 * @param len Byte length of `chunk`.
 * @return C_ABSTRACT_HTTP_SUCCESS or cancellation/error enum.
 */
NO_DISCARD static c_abstract_http_error_t
client_progress_on_chunk_cb(void *user_data, const void *chunk, size_t len) {
  struct CahClientProgressState *st =
      (struct CahClientProgressState *)user_data;
  c_abstract_http_error_t rc;
  if (st->cancel_token && *st->cancel_token) {
    return C_ABSTRACT_HTTP_ERR_CANCELED;
  }
  st->downloaded_bytes += len;
  if (st->on_progress) {
    rc = st->on_progress(st->downloaded_bytes, st->downloaded_bytes,
                         st->on_progress_ud);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return (rc == C_ABSTRACT_HTTP_ERR_NOMEM) ? rc
                                               : C_ABSTRACT_HTTP_ERR_CANCELED;
    }
  }
  return st->orig_on_chunk(st->orig_on_chunk_ud, chunk, len);
}

/**
 * @brief Proxy `read_chunk` callback enforcing `cancel_token` and
 * `on_progress`.
 * @param user_data Pointer to `struct CahClientProgressState`.
 * @param buf Destination upload buffer.
 * @param buf_len Capacity of `buf`.
 * @param out_read Output bytes produced.
 * @return C_ABSTRACT_HTTP_SUCCESS or cancellation/error enum.
 */
NO_DISCARD static c_abstract_http_error_t
client_progress_read_chunk_cb(void *user_data, void *buf, size_t buf_len,
                              size_t *out_read) {
  struct CahClientProgressState *st =
      (struct CahClientProgressState *)user_data;
  c_abstract_http_error_t rc;
  if (st->cancel_token && *st->cancel_token) {
    return C_ABSTRACT_HTTP_ERR_CANCELED;
  }
  rc = st->orig_read_chunk(st->orig_read_chunk_ud, buf, buf_len, out_read);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  if (*out_read > 0) {
    size_t total = st->expected_upload_len > 0
                       ? st->expected_upload_len
                       : (st->uploaded_bytes + *out_read);
    st->uploaded_bytes += *out_read;
    if (st->on_progress) {
      rc = st->on_progress(st->uploaded_bytes, total, st->on_progress_ud);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        return (rc == C_ABSTRACT_HTTP_ERR_NOMEM) ? rc
                                                 : C_ABSTRACT_HTTP_ERR_CANCELED;
      }
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Invoke `req->on_progress` for a buffered response and normalize
 * cancellation errors.
 * @param req Completed HTTP request.
 * @param total Total body bytes (clamped to >= 1).
 * @return C_ABSTRACT_HTTP_SUCCESS, C_ABSTRACT_HTTP_ERR_NOMEM, or
 * C_ABSTRACT_HTTP_ERR_CANCELED.
 */
NO_DISCARD static c_abstract_http_error_t
client_notify_final_progress(const struct HttpRequest *req, size_t total) {
  c_abstract_http_error_t rc =
      req->on_progress(total, total, req->on_progress_user_data);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return (rc == C_ABSTRACT_HTTP_ERR_NOMEM) ? rc
                                             : C_ABSTRACT_HTTP_ERR_CANCELED;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Send a single HTTP request through the unified client pipeline */
NO_DISCARD c_abstract_http_error_t http_client_send(struct HttpClient *client,
                                                    struct HttpRequest *req,
                                                    struct HttpResponse **res) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  char *orig_url = NULL;
  char *resolved_url = NULL;
  char *cookie_hdr = NULL;
  int added_cookie = 0;
  int wrapped_progress = 0;
  struct CahClientProgressState prog_state;
  size_t max_retries = 0;
  size_t attempt = 0;
  struct HttpResponse *attempt_res = NULL;

  if (!client || !req || !res || !req->url) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *res = NULL;
  if (!client->send) {
    return C_ABSTRACT_HTTP_ERR_NOTSUP;
  }
  if (req->cancel_token && *req->cancel_token) {
    return C_ABSTRACT_HTTP_ERR_CANCELED;
  }

  memset(&prog_state, 0, sizeof(prog_state));
  orig_url = req->url;
  if (client->base_url && !strstr(req->url, "://")) {
    rc = client_join_base_url(client->base_url, req->url, &resolved_url);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    req->url = resolved_url;
  }

  if (req->parts.count > 0 && !req->body) {
    rc = http_request_flatten_parts(req);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (req->on_progress || req->cancel_token) {
    prog_state.orig_on_chunk = req->on_chunk;
    prog_state.orig_on_chunk_ud = req->on_chunk_user_data;
    prog_state.orig_read_chunk = req->read_chunk;
    prog_state.orig_read_chunk_ud = req->read_chunk_user_data;
    prog_state.on_progress = req->on_progress;
    prog_state.on_progress_ud = req->on_progress_user_data;
    prog_state.cancel_token = req->cancel_token;
    prog_state.expected_upload_len = req->expected_body_len;
    if (req->on_chunk) {
      req->on_chunk = client_progress_on_chunk_cb;
      req->on_chunk_user_data = &prog_state;
    }
    if (req->read_chunk) {
      req->read_chunk = client_progress_read_chunk_cb;
      req->read_chunk_user_data = &prog_state;
    }
    wrapped_progress = 1;
  }

  if (client->config.cookie_jar) {
    rc = http_cookie_jar_build_header(client->config.cookie_jar, req->url,
                                      &cookie_hdr);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    if (cookie_hdr) {
      size_t hi;
      int has_cookie_hdr = 0;
      for (hi = 0; hi < req->headers.count; ++hi) {
        int diff = 0;
        rc = cah_strcasecmp_portable(req->headers.headers[hi].key, "Cookie",
                                     &diff);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          goto cleanup;
        }
        if (diff == 0) {
          has_cookie_hdr = 1;
          break;
        }
      }
      if (!has_cookie_hdr) {
        rc = http_headers_add(&req->headers, "Cookie", cookie_hdr);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          goto cleanup;
        }
        added_cookie = 1;
      }
    }
  }

  if (client->config.retry_policy != HTTP_RETRY_NONE &&
      client->config.retry_count > 0) {
    max_retries = (size_t)client->config.retry_count;
  }

  for (attempt = 0; attempt <= max_retries; ++attempt) {
    int should_retry = 0;
    if (req->cancel_token && *req->cancel_token) {
      rc = C_ABSTRACT_HTTP_ERR_CANCELED;
      goto cleanup;
    }
    prog_state.uploaded_bytes = 0;
    prog_state.downloaded_bytes = 0;
    attempt_res = NULL;
    rc = client->send(client->transport, req, &attempt_res);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (attempt < max_retries &&
          (rc == C_ABSTRACT_HTTP_ERR_IO || rc == C_ABSTRACT_HTTP_ERR_TIMEOUT)) {
        should_retry = 1;
      } else {
        goto cleanup;
      }
    } else if (attempt < max_retries && attempt_res &&
               (attempt_res->status_code == 429 ||
                attempt_res->status_code == 502 ||
                attempt_res->status_code == 503 ||
                attempt_res->status_code == 504)) {
      should_retry = 1;
    }
    if (should_retry) {
      long delay_ms = math_compute_retry_delay_ms(client->config.retry_policy,
                                                  attempt, attempt_res);
      if (attempt_res) {
        rc = http_response_free(attempt_res);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          free(attempt_res);
          attempt_res = NULL;
          goto cleanup;
        }
        free(attempt_res);
        attempt_res = NULL;
      }
#if defined(_WIN32)
      Sleep((unsigned long)delay_ms);
#elif defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
      if (delay_ms > 0) {
        clock_t start_t = clock();
        clock_t wait_t =
            (clock_t)(((unsigned long)delay_ms * (unsigned long)CLOCKS_PER_SEC +
                       999UL) /
                      1000UL);
        while ((clock_t)(clock() - start_t) < wait_t) {
        }
      }
#else
      {
        struct timeval tv;
        tv.tv_sec = delay_ms / 1000L;
        tv.tv_usec = (int)((delay_ms % 1000L) * 1000L);
        select(0, NULL, NULL, NULL, &tv);
      }
#endif
      continue;
    }
    break;
  }

  if (rc == C_ABSTRACT_HTTP_SUCCESS && attempt_res &&
      client->config.cookie_jar) {
    size_t hi;
    for (hi = 0; hi < attempt_res->headers.count; ++hi) {
      int diff = 0;
      rc = cah_strcasecmp_portable(attempt_res->headers.headers[hi].key,
                                   "Set-Cookie", &diff);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      if (diff == 0 && attempt_res->headers.headers[hi].value) {
        rc = http_cookie_jar_parse_set_cookie(
            client->config.cookie_jar, attempt_res->headers.headers[hi].value);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          goto cleanup;
        }
      }
    }
  }

  if (rc == C_ABSTRACT_HTTP_SUCCESS && attempt_res) {
    if (req->cancel_token && *req->cancel_token) {
      rc = C_ABSTRACT_HTTP_ERR_CANCELED;
      goto cleanup;
    }
    if (req->on_progress && !prog_state.orig_on_chunk) {
      size_t total = attempt_res->body_len > 0 ? attempt_res->body_len : 1U;
      rc = client_notify_final_progress(req, total);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
    }
  }

  if (rc == C_ABSTRACT_HTTP_SUCCESS) {
    *res = attempt_res;
    attempt_res = NULL;
  }

cleanup:
  if (wrapped_progress) {
    req->on_chunk = prog_state.orig_on_chunk;
    req->on_chunk_user_data = prog_state.orig_on_chunk_ud;
    req->read_chunk = prog_state.orig_read_chunk;
    req->read_chunk_user_data = prog_state.orig_read_chunk_ud;
  }
  if (added_cookie && req->headers.count > 0) {
    size_t ci = req->headers.count - 1;
    free(req->headers.headers[ci].key);
    free(req->headers.headers[ci].value);
    req->headers.count--;
  }
  req->url = orig_url;
  free(resolved_url);
  free(cookie_hdr);
  if (attempt_res) {
    c_abstract_http_error_t rf_rc;
    rf_rc = http_response_free(attempt_res);
    if (rf_rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(attempt_res);
      return rf_rc;
    }
    free(attempt_res);
  }
  return rc;
}
