/**
 * @file http_client_multi.c
 * @brief Concurrent multi-request batch dispatcher across sync, async event
 * loop, thread-pool, coroutine, actor message-bus, and multiprocess IPC
 * modalities.
 */

/* clang-format off */
#include <stdlib.h>
#include <string.h>

#include <c_abstract_http/actor.h>
#include <c_abstract_http/coroutine.h>
#include <c_abstract_http/event_loop.h>
#include <c_abstract_http/http_types.h>
#include <c_abstract_http/process.h>
#include <c_abstract_http/thread_pool.h>

#include "http_client_internal.h"
#include "http_types_internal.h"
/* clang-format on */

/**
 * @brief Pure predicate checking whether an HttpFuture was pre-cancelled.
 * @param future Future slot to inspect.
 * @return 1 if cancelled, 0 otherwise.
 */
static int math_is_future_cancelled(const struct HttpFuture *future) {
  if (future) {
    struct HttpFutureState *st = NULL;
    if (math_cah_find_future_state(future->internal_state, &st)) {
      return st->is_cancelled;
    }
  }
  return 0;
}

/**
 * @brief Record completion on an HttpFuture slot, signaling any awaiters.
 * @param future Target future slot.
 * @param res Resulting response pointer (NULL on error).
 * @param req_rc Resulting request status enum.
 * @return C_ABSTRACT_HTTP_SUCCESS or synchronization error enum.
 */
NO_DISCARD static c_abstract_http_error_t
http_future_complete_slot(struct HttpFuture *future, struct HttpResponse *res,
                          c_abstract_http_error_t req_rc) {
  struct HttpFutureState *st = NULL;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  if (math_cah_find_future_state(future->internal_state, &st)) {
    rc = abstract_http_mutex_lock(st->mutex);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    future->response = res;
    future->error_code = (int)req_rc;
    future->is_ready = 1;
    return cah_sync_broadcast_and_unlock(st->mutex, st->cond, 1);
  }
  future->response = res;
  future->error_code = (int)req_rc;
  future->is_ready = 1;
  return C_ABSTRACT_HTTP_SUCCESS;

cleanup:
  if (res) {
    c_abstract_http_error_t r_rc;
    r_rc = http_response_free(res);
    if (r_rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(res);
      return r_rc;
    }
    free(res);
  }
  return rc;
}

/**
 * @brief Dispatch a single batch request through middleware or raw transport.
 * @param client HTTP client instance.
 * @param req Request to send.
 * @param res Output response pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or transport error enum.
 */
NO_DISCARD static c_abstract_http_error_t
multi_dispatch_slot_send(struct HttpClient *client, struct HttpRequest *req,
                         struct HttpResponse **res) {
  if (req && req->url &&
      (client->base_url || client->config.cookie_jar || req->parts.count > 0 ||
       (client->config.retry_policy != HTTP_RETRY_NONE &&
        client->config.retry_count > 0))) {
    return http_client_send(client, req, res);
  }
  if (!client->send) {
    return C_ABSTRACT_HTTP_ERR_NOTSUP;
  }
  return client->send(client->transport, req, res);
}

/**
 * @brief Complete an `HttpFuture` slot (freeing `res` if `req_rc != SUCCESS`)
 * and optionally propagate request failure.
 * @param future Target future slot.
 * @param res Resulting response pointer (freed on error).
 * @param req_rc Request execution status enum.
 * @param fail_fast Non-zero to return `req_rc` when `req_rc != SUCCESS`.
 * @return C_ABSTRACT_HTTP_SUCCESS or synchronization/request error enum.
 */
NO_DISCARD static c_abstract_http_error_t
multi_complete_slot_checked(struct HttpFuture *future, struct HttpResponse *res,
                            c_abstract_http_error_t req_rc, int fail_fast) {
  c_abstract_http_error_t slot_rc;
  if (req_rc != C_ABSTRACT_HTTP_SUCCESS && res) {
    c_abstract_http_error_t r_rc = http_response_free(res);
    if (r_rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(res);
      return http_future_complete_slot(future, NULL, r_rc);
    }
    free(res);
    res = NULL;
  }
  slot_rc = http_future_complete_slot(future, res, req_rc);
  if (slot_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return slot_rc;
  }
  if (fail_fast && req_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return req_rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Execute a single request slot for batch modalities, honoring
 * cancellation and client middleware.
 * @param client HTTP client instance.
 * @param req Request to execute.
 * @param future Target future slot.
 * @param fail_fast Non-zero to return request failure enum immediately.
 * @return C_ABSTRACT_HTTP_SUCCESS or synchronization/request error enum.
 */
NO_DISCARD static c_abstract_http_error_t
multi_execute_single_slot(struct HttpClient *client, struct HttpRequest *req,
                          struct HttpFuture *future, int fail_fast) {
  struct HttpResponse *res = NULL;
  c_abstract_http_error_t req_rc;
  if (math_is_future_cancelled(future)) {
    return multi_complete_slot_checked(future, NULL,
                                       C_ABSTRACT_HTTP_ERR_TIMEOUT, fail_fast);
  }
  req_rc = multi_dispatch_slot_send(client, req, &res);
  if (req_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return multi_complete_slot_checked(future, res, req_rc, fail_fast);
  }
  return multi_complete_slot_checked(future, res, C_ABSTRACT_HTTP_SUCCESS, 0);
}

/** @brief Shared completion barrier for thread-pool batch execution */
struct MultiPoolBarrier {
  /** @brief Mutex protecting remaining counter and worker_err */
  struct AbstractHttpMutex *mutex;
  /** @brief Condition variable signaled when remaining reaches 0 */
  struct AbstractHttpCond *cond;
  /** @brief Number of outstanding tasks */
  size_t remaining;
  /** @brief First synchronization error observed on workers */
  c_abstract_http_error_t worker_err;
};

/** @brief Per-request work item for thread-pool, coroutine, and actor batches
 */
struct MultiBatchItem {
  /** @brief Client executing the request */
  struct HttpClient *client;
  /** @brief Request pointer */
  struct HttpRequest *req;
  /** @brief Future receiving result */
  struct HttpFuture *future;
  /** @brief Optional thread-pool barrier */
  struct MultiPoolBarrier *barrier;
};

/**
 * @brief Decrement thread-pool batch barrier and broadcast on final completion.
 * @param barrier Shared completion barrier.
 * @param slot_rc Synchronization status from worker slot execution.
 * @return C_ABSTRACT_HTTP_SUCCESS or synchronization error enum.
 */
NO_DISCARD static c_abstract_http_error_t
multi_pool_finish_barrier(struct MultiPoolBarrier *barrier,
                          c_abstract_http_error_t slot_rc) {
  c_abstract_http_error_t l_rc;
  int notify_done;
  l_rc = abstract_http_mutex_lock(barrier->mutex);
  if (l_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return l_rc;
  }
  if (slot_rc != C_ABSTRACT_HTTP_SUCCESS &&
      barrier->worker_err == C_ABSTRACT_HTTP_SUCCESS) {
    barrier->worker_err = slot_rc;
  }
  barrier->remaining--;
  notify_done = (barrier->remaining == 0);
  return cah_sync_broadcast_and_unlock(barrier->mutex, barrier->cond,
                                       notify_done);
}

/**
 * @brief Worker task callback for `MODALITY_THREAD_POOL` batch execution.
 * @param arg Pointer to `struct MultiBatchItem`.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t multi_pool_task_cb(void *arg) {
  struct MultiBatchItem *item = (struct MultiBatchItem *)arg;
  c_abstract_http_error_t slot_rc;
  c_abstract_http_error_t b_rc;
  slot_rc = multi_execute_single_slot(item->client, item->req, item->future, 0);
  if (slot_rc != C_ABSTRACT_HTTP_SUCCESS) {
    b_rc = multi_pool_finish_barrier(item->barrier, slot_rc);
    if (b_rc != C_ABSTRACT_HTTP_SUCCESS) {
      return b_rc;
    }
    return slot_rc;
  }
  return multi_pool_finish_barrier(item->barrier, C_ABSTRACT_HTTP_SUCCESS);
}

/**
 * @brief Subtract unpushed task count from barrier when `thread_pool_push`
 * fails.
 * @param barrier Shared completion barrier.
 * @param unpushed Number of tasks that were never enqueued.
 * @return C_ABSTRACT_HTTP_SUCCESS or mutex error enum.
 */
NO_DISCARD static c_abstract_http_error_t
multi_pool_abort_unpushed(struct MultiPoolBarrier *barrier, size_t unpushed) {
  c_abstract_http_error_t rc;
  rc = abstract_http_mutex_lock(barrier->mutex);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  barrier->remaining =
      (barrier->remaining > unpushed) ? (barrier->remaining - unpushed) : 0;
  return abstract_http_mutex_unlock(barrier->mutex);
}

/**
 * @brief Wait until all enqueued tasks on `barrier` complete.
 * @param barrier Shared completion barrier.
 * @return C_ABSTRACT_HTTP_SUCCESS or synchronization/worker error enum.
 */
NO_DISCARD static c_abstract_http_error_t
multi_pool_wait_barrier(struct MultiPoolBarrier *barrier) {
  c_abstract_http_error_t rc;
  c_abstract_http_error_t u_rc;
  c_abstract_http_error_t w_err;
  rc = abstract_http_mutex_lock(barrier->mutex);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  while (barrier->remaining > 0) {
    rc = abstract_http_cond_wait(barrier->cond, barrier->mutex);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      u_rc = abstract_http_mutex_unlock(barrier->mutex);
      if (u_rc != C_ABSTRACT_HTTP_SUCCESS) {
        return u_rc;
      }
      return rc;
    }
  }
  w_err = barrier->worker_err;
  u_rc = abstract_http_mutex_unlock(barrier->mutex);
  if (u_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return u_rc;
  }
  return w_err;
}

/**
 * @brief Release thread-pool batch items and barrier sync primitives.
 * @param barrier Barrier to destroy.
 * @param items Work-item array to free.
 * @param orig_rc Primary status to return if cleanup succeeds.
 * @return Cleanup error enum if cleanup fails, otherwise `orig_rc`.
 */
NO_DISCARD static c_abstract_http_error_t
multi_pool_cleanup(struct MultiPoolBarrier *barrier,
                   struct MultiBatchItem *items,
                   c_abstract_http_error_t orig_rc) {
  c_abstract_http_error_t f_rc;
  free(items);
  f_rc = cah_sync_pair_free(barrier->cond, barrier->mutex);
  if (f_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return f_rc;
  }
  return orig_rc;
}

/**
 * @brief Dispatch a multi-request batch concurrently on `client->thread_pool`.
 * @param client HTTP client with active `thread_pool`.
 * @param requests Array of request pointers.
 * @param num_requests Number of requests.
 * @param futures Output futures array.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
multi_run_thread_pool(struct HttpClient *client,
                      struct HttpRequest *const *requests, size_t num_requests,
                      struct HttpFuture **futures) {
  struct MultiPoolBarrier barrier;
  struct MultiBatchItem *items = NULL;
  c_abstract_http_error_t rc;
  size_t i;
  size_t pushed = 0;

  memset(&barrier, 0, sizeof(barrier));
  items = (struct MultiBatchItem *)calloc(num_requests, sizeof(*items));
  if (!items) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  rc = cah_sync_pair_init(&barrier.mutex, &barrier.cond);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(items);
    return rc;
  }

  barrier.remaining = num_requests;
  barrier.worker_err = C_ABSTRACT_HTTP_SUCCESS;
  for (i = 0; i < num_requests; ++i) {
    items[i].client = client;
    items[i].req = requests[i];
    items[i].future = futures[i];
    items[i].barrier = &barrier;
    rc = abstract_http_thread_pool_push(client->thread_pool, multi_pool_task_cb,
                                        &items[i]);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      c_abstract_http_error_t a_rc;
      c_abstract_http_error_t w_rc;
      a_rc = multi_pool_abort_unpushed(&barrier, num_requests - pushed);
      if (a_rc != C_ABSTRACT_HTTP_SUCCESS) {
        if (pushed == 0) {
          return multi_pool_cleanup(&barrier, items, a_rc);
        }
        goto wait_aborted_pool;
      }
    wait_aborted_pool:;
      w_rc = multi_pool_wait_barrier(&barrier);
      if (w_rc != C_ABSTRACT_HTTP_SUCCESS) {
        return multi_pool_cleanup(
            &barrier, items, (C_ABSTRACT_HTTP_SUCCESS != a_rc) ? a_rc : w_rc);
      }
      return multi_pool_cleanup(&barrier, items,
                                (C_ABSTRACT_HTTP_SUCCESS != a_rc) ? a_rc : rc);
    }
    pushed++;
  }

  rc = multi_pool_wait_barrier(&barrier);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return multi_pool_cleanup(&barrier, items, rc);
  }
  return multi_pool_cleanup(&barrier, items, C_ABSTRACT_HTTP_SUCCESS);
}

/**
 * @brief Coroutine entry point for `MODALITY_GREENTHREAD` batch execution.
 * @param arg Pointer to `struct MultiBatchItem`.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t multi_coroutine_task_cb(void *arg) {
  struct MultiBatchItem *item = (struct MultiBatchItem *)arg;
  c_abstract_http_error_t rc;
  rc = abstract_http_coroutine_yield();
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  return multi_execute_single_slot(item->client, item->req, item->future, 0);
}

/**
 * @brief Recursively free coroutines in `cos[idx..created)` and release scratch
 * arrays.
 * @param cos Array of coroutine pointers.
 * @param idx Current coroutine index.
 * @param created Number of initialized coroutines.
 * @param items Scratch batch items array (freed at base case).
 * @param orig_rc Primary status enum to return if all frees succeed.
 * @return Cleanup error if any `coroutine_free` fails, otherwise `orig_rc`.
 */
NO_DISCARD static c_abstract_http_error_t
multi_free_coroutines_from(struct AbstractHttpCoroutine **cos, size_t idx,
                           size_t created, struct MultiBatchItem *items,
                           c_abstract_http_error_t orig_rc) {
  c_abstract_http_error_t f_rc;
  if (idx >= created) {
    free(items);
    free(cos);
    return orig_rc;
  }
  f_rc = abstract_http_coroutine_free(cos[idx]);
  if (f_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return multi_free_coroutines_from(cos, idx + 1, created, items, f_rc);
  }
  return multi_free_coroutines_from(cos, idx + 1, created, items, orig_rc);
}

/**
 * @brief Schedule and drive cooperative coroutines for `MODALITY_GREENTHREAD`.
 * @param client HTTP client instance.
 * @param requests Array of request pointers.
 * @param num_requests Number of requests.
 * @param futures Output futures array.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
multi_run_greenthreads(struct HttpClient *client,
                       struct HttpRequest *const *requests, size_t num_requests,
                       struct HttpFuture **futures) {
  struct AbstractHttpCoroutine **cos = NULL;
  struct MultiBatchItem *items = NULL;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  size_t i;
  size_t created = 0;

  cos = (struct AbstractHttpCoroutine **)calloc(num_requests, sizeof(*cos));
  if (!cos) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  items = (struct MultiBatchItem *)calloc(num_requests, sizeof(*items));
  if (!items) {
    free(cos);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  for (i = 0; i < num_requests; ++i) {
    items[i].client = client;
    items[i].req = requests[i];
    items[i].future = futures[i];
    rc = abstract_http_coroutine_init(&cos[i], 0, multi_coroutine_task_cb,
                                      &items[i]);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return multi_free_coroutines_from(cos, 0, created, items, rc);
    }
    created++;
  }

  for (;;) {
    size_t done_count = 0;
    for (i = 0; i < created; ++i) {
      int is_done = 0;
      rc = abstract_http_coroutine_is_done(cos[i], &is_done);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        return multi_free_coroutines_from(cos, 0, created, items, rc);
      }
      if (is_done) {
        done_count++;
        continue;
      }
      rc = abstract_http_coroutine_resume(cos[i]);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        return multi_free_coroutines_from(cos, 0, created, items, rc);
      }
      rc = abstract_http_coroutine_is_done(cos[i], &is_done);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        return multi_free_coroutines_from(cos, 0, created, items, rc);
      }
      if (is_done) {
        done_count++;
      }
    }
    if (done_count == created) {
      break;
    }
  }

  return multi_free_coroutines_from(cos, 0, created, items,
                                    C_ABSTRACT_HTTP_SUCCESS);
}

/**
 * @brief Actor handler callback for `MODALITY_MESSAGE_PASSING` batch execution.
 * @param actor Receiving actor handle.
 * @param msg Message carrying `struct MultiBatchItem *` payload.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
multi_actor_handler_cb(struct AbstractHttpActor *actor,
                       struct AbstractHttpMessage *msg) {
  struct MultiBatchItem *item;
  (void)actor;
  item = (struct MultiBatchItem *)msg->payload;
  return multi_execute_single_slot(item->client, item->req, item->future, 0);
}

/**
 * @brief Dispatch requests via Actor Message Bus for
 * `MODALITY_MESSAGE_PASSING`.
 * @param client HTTP client instance.
 * @param requests Array of request pointers.
 * @param num_requests Number of requests.
 * @param futures Output futures array.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
multi_run_message_passing(struct HttpClient *client,
                          struct HttpRequest *const *requests,
                          size_t num_requests, struct HttpFuture **futures) {
  struct AbstractHttpMessageBus *bus = client->message_bus;
  struct AbstractHttpMessageBus *owned_bus = NULL;
  struct AbstractHttpActor *worker = NULL;
  struct MultiBatchItem *items = NULL;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  int processed = 0;
  size_t i;

  items = (struct MultiBatchItem *)calloc(num_requests, sizeof(*items));
  if (!items) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  if (!bus) {
    rc = abstract_http_message_bus_init(&owned_bus);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(items);
      return rc;
    }
    bus = owned_bus;
  }

  rc = abstract_http_actor_find_or_spawn(bus, "cah_multi_worker",
                                         multi_actor_handler_cb, NULL, &worker);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  for (i = 0; i < num_requests; ++i) {
    struct AbstractHttpMessage msg;
    items[i].client = client;
    items[i].req = requests[i];
    items[i].future = futures[i];
    memset(&msg, 0, sizeof(msg));
    msg.type = ABSTRACT_HTTP_MSG_HTTP_SEND;
    msg.payload = &items[i];
    msg.sender = worker;
    msg.receiver = worker;
    rc = abstract_http_actor_send(bus, &msg);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  rc = abstract_http_message_bus_process(bus, &processed);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

cleanup:
  if (rc != C_ABSTRACT_HTTP_SUCCESS && !owned_bus && worker) {
    c_abstract_http_error_t p_rc;
    p_rc = abstract_http_actor_purge_messages(bus, worker);
    if (p_rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(items);
      return p_rc;
    }
  }
  free(items);
  if (owned_bus) {
    c_abstract_http_error_t b_rc;
    b_rc = abstract_http_message_bus_free(owned_bus);
    if (b_rc != C_ABSTRACT_HTTP_SUCCESS) {
      return b_rc;
    }
  }
  return rc;
}

/**
 * @brief Free response on IPC error (if non-NULL) and complete future slot.
 * @param res Response object (freed if `status != C_ABSTRACT_HTTP_SUCCESS`).
 * @param future Target future slot.
 * @param status Final IPC status.
 * @return C_ABSTRACT_HTTP_SUCCESS or synchronization error enum.
 */
NO_DISCARD static c_abstract_http_error_t
multi_ipc_finish_slot(struct HttpResponse *res, struct HttpFuture *future,
                      c_abstract_http_error_t status) {
  return multi_complete_slot_checked(future, res, status, 0);
}

/**
 * @brief Wait for IPC child process (after pipes are closed) and complete
 * future slot.
 * @param proc Child process handle (may be NULL).
 * @param res Response object (freed if status != SUCCESS).
 * @param future Target future slot.
 * @param status Accumulated IPC status.
 * @return C_ABSTRACT_HTTP_SUCCESS or synchronization error enum.
 */
NO_DISCARD static c_abstract_http_error_t cah_types_ipc_wait_and_finish(
    struct AbstractHttpProcess *proc, struct HttpResponse *res,
    struct HttpFuture *future, c_abstract_http_error_t status) {
  if (proc) {
    c_abstract_http_error_t w_rc;
    int exit_code = 0;
    w_rc = abstract_http_process_wait_and_free(proc, &exit_code);
    if (w_rc != C_ABSTRACT_HTTP_SUCCESS) {
      return multi_ipc_finish_slot(
          res, future, status != C_ABSTRACT_HTTP_SUCCESS ? status : w_rc);
    }
  }
  return multi_ipc_finish_slot(res, future, status);
}

/**
 * @brief Close child-to-parent IPC pipe, wait for child process, and complete
 * future slot.
 * @param proc Child process handle (may be NULL).
 * @param c2p Child-to-parent pipe.
 * @param res Response object (freed if status != SUCCESS).
 * @param future Target future slot.
 * @param status Accumulated IPC status.
 * @return C_ABSTRACT_HTTP_SUCCESS or synchronization error enum.
 */
NO_DISCARD static c_abstract_http_error_t cah_types_ipc_close_c2p_and_wait(
    struct AbstractHttpProcess *proc, struct AbstractHttpIpcPipe *c2p,
    struct HttpResponse *res, struct HttpFuture *future,
    c_abstract_http_error_t status) {
  c_abstract_http_error_t p_rc;
  p_rc = abstract_http_ipc_pipe_free(c2p);
  if (p_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return cah_types_ipc_wait_and_finish(proc, res, future, p_rc);
  }
  return cah_types_ipc_wait_and_finish(proc, res, future, status);
}

/**
 * @brief Clean up IPC pipes before waiting on child-process, completing the
 * future slot.
 * @param proc Child process handle (may be NULL).
 * @param p2c Parent-to-child pipe.
 * @param c2p Child-to-parent pipe.
 * @param req_buf Serialized request buffer to free.
 * @param res_buf Serialized response buffer to free.
 * @param res Response object (owned by future on success, freed on error).
 * @param future Target future slot.
 * @param orig_rc Primary IPC execution status.
 * @return C_ABSTRACT_HTTP_SUCCESS or synchronization/cleanup error enum.
 */
NO_DISCARD static c_abstract_http_error_t multi_ipc_cleanup_and_complete(
    struct AbstractHttpProcess *proc, struct AbstractHttpIpcPipe *p2c,
    struct AbstractHttpIpcPipe *c2p, char *req_buf, char *res_buf,
    struct HttpResponse *res, struct HttpFuture *future,
    c_abstract_http_error_t orig_rc) {
  c_abstract_http_error_t p_rc;
  free(req_buf);
  free(res_buf);
  p_rc = abstract_http_ipc_pipe_free(p2c);
  if (p_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return cah_types_ipc_close_c2p_and_wait(proc, c2p, res, future, p_rc);
  }
  return cah_types_ipc_close_c2p_and_wait(proc, c2p, res, future, orig_rc);
}

/**
 * @brief Execute a single request over IPC child-process serialization for
 * `MODALITY_MULTIPROCESS`.
 * @param req Request to serialize and send.
 * @param future Future slot receiving deserialized response.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
multi_ipc_execute_one(const struct HttpRequest *req,
                      struct HttpFuture *future) {
  struct AbstractHttpIpcPipe p2c;
  struct AbstractHttpIpcPipe c2p;
  struct AbstractHttpProcess *proc = NULL;
  char *req_buf = NULL;
  size_t req_len = 0;
  char *res_buf = NULL;
  size_t res_len = 0;
  struct HttpResponse *res = NULL;
  c_abstract_http_error_t rc;

  if (math_is_future_cancelled(future)) {
    return http_future_complete_slot(future, NULL, C_ABSTRACT_HTTP_ERR_TIMEOUT);
  }

  memset(&p2c, 0, sizeof(p2c));
  memset(&c2p, 0, sizeof(c2p));
  rc = abstract_http_ipc_pipe_init(&p2c);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return http_future_complete_slot(future, NULL, rc);
  }
  rc = abstract_http_ipc_pipe_init(&c2p);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return multi_ipc_cleanup_and_complete(NULL, &p2c, &c2p, NULL, NULL, NULL,
                                          future, rc);
  }
  rc = abstract_http_process_spawn(&proc, &p2c, &c2p);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return multi_ipc_cleanup_and_complete(NULL, &p2c, &c2p, NULL, NULL, NULL,
                                          future, rc);
  }
  rc = abstract_http_ipc_serialize_request(req, &req_buf, &req_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return multi_ipc_cleanup_and_complete(proc, &p2c, &c2p, req_buf, res_buf,
                                          NULL, future, rc);
  }
  rc = abstract_http_ipc_write(p2c.write_handle, &req_len, sizeof(req_len));
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return multi_ipc_cleanup_and_complete(proc, &p2c, &c2p, req_buf, res_buf,
                                          NULL, future, rc);
  }
  rc = abstract_http_ipc_write(p2c.write_handle, req_buf, req_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return multi_ipc_cleanup_and_complete(proc, &p2c, &c2p, req_buf, res_buf,
                                          NULL, future, rc);
  }
  rc = abstract_http_ipc_read(c2p.read_handle, &res_len, sizeof(res_len));
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return multi_ipc_cleanup_and_complete(proc, &p2c, &c2p, req_buf, res_buf,
                                          NULL, future, rc);
  }
  res_buf = (char *)malloc(res_len > 0 ? res_len : 1);
  if (!res_buf) {
    return multi_ipc_cleanup_and_complete(proc, &p2c, &c2p, req_buf, NULL, NULL,
                                          future, C_ABSTRACT_HTTP_ERR_NOMEM);
  }
  rc = abstract_http_ipc_read(c2p.read_handle, res_buf, res_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return multi_ipc_cleanup_and_complete(proc, &p2c, &c2p, req_buf, res_buf,
                                          NULL, future, rc);
  }
  res = (struct HttpResponse *)calloc(1, sizeof(*res));
  if (!res) {
    return multi_ipc_cleanup_and_complete(proc, &p2c, &c2p, req_buf, res_buf,
                                          NULL, future,
                                          C_ABSTRACT_HTTP_ERR_NOMEM);
  }
  rc = abstract_http_ipc_deserialize_response(res_buf, res_len, res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(res);
    return multi_ipc_cleanup_and_complete(proc, &p2c, &c2p, req_buf, res_buf,
                                          NULL, future, rc);
  }
  return multi_ipc_cleanup_and_complete(proc, &p2c, &c2p, req_buf, res_buf, res,
                                        future, C_ABSTRACT_HTTP_SUCCESS);
}

/**
 * @brief Evaluate `progress_cb` and `fail_fast` across completed batch futures.
 * @param futures Array of futures.
 * @param num_requests Number of requests in batch.
 * @param progress_cb Optional progress callback.
 * @param user_data User context for progress callback.
 * @param fail_fast Non-zero to return first future error.
 * @return C_ABSTRACT_HTTP_SUCCESS or first failure/abort enum.
 */
NO_DISCARD static c_abstract_http_error_t
multi_finalize_batch(struct HttpFuture **futures, size_t num_requests,
                     http_multi_progress_cb progress_cb, void *user_data,
                     int fail_fast) {
  size_t i;
  size_t completed = 0;
  c_abstract_http_error_t first_err = C_ABSTRACT_HTTP_SUCCESS;
  for (i = 0; i < num_requests; ++i) {
    if (futures[i] && futures[i]->is_ready) {
      completed++;
      if (first_err == C_ABSTRACT_HTTP_SUCCESS &&
          futures[i]->error_code != (int)C_ABSTRACT_HTTP_SUCCESS) {
        first_err = (c_abstract_http_error_t)futures[i]->error_code;
      }
    }
  }
  if (progress_cb) {
    c_abstract_http_error_t cb_rc;
    cb_rc = progress_cb(completed, num_requests, user_data);
    if (cb_rc != C_ABSTRACT_HTTP_SUCCESS) {
      return cb_rc;
    }
  }
  if (fail_fast && first_err != C_ABSTRACT_HTTP_SUCCESS) {
    return first_err;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Send multiple HTTP requests using the client's configured modality */
NO_DISCARD c_abstract_http_error_t http_client_send_multi(
    struct HttpClient *client, struct HttpRequest *const *requests,
    size_t num_requests, struct HttpFuture **futures,
    http_multi_progress_cb progress_cb, void *user_data, int fail_fast) {
  size_t i;
  c_abstract_http_error_t rc;
  struct HttpMultiRequest multi;

  if (!client || !requests || num_requests == 0 || !futures) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  rc = http_multi_request_init(&multi);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  for (i = 0; i < num_requests; ++i) {
    rc = http_multi_request_add(&multi, requests[i]);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup_multi;
    }
    if (!futures[i]) {
      rc = C_ABSTRACT_HTTP_ERR_INVAL;
      goto cleanup_multi;
    }
  }

  /* Dispatch based on modality */
  switch ((int)client->config.modality) {
  case MODALITY_ASYNC: {
    if (client->send_multi && client->loop) {
      for (i = 0; i < num_requests; ++i) {
        if (futures[i] && !math_is_future_cancelled(futures[i])) {
          futures[i]->is_ready = 0;
          futures[i]->error_code = 0;
          futures[i]->response = NULL;
        }
      }
      rc = client->send_multi(client->transport, client->loop, &multi, futures);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup_multi;
      }
      goto finalize_multi;
    }
    rc = C_ABSTRACT_HTTP_ERR_NOTSUP;
    goto cleanup_multi;
  }

  case MODALITY_THREAD_POOL: {
    if (client->thread_pool) {
      rc = multi_run_thread_pool(client, requests, num_requests, futures);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup_multi;
      }
      goto finalize_multi;
    }
    goto sequential_exec;
  }

  case MODALITY_GREENTHREAD: {
    rc = multi_run_greenthreads(client, requests, num_requests, futures);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup_multi;
    }
    goto finalize_multi;
  }

  case MODALITY_MESSAGE_PASSING: {
    rc = multi_run_message_passing(client, requests, num_requests, futures);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup_multi;
    }
    goto finalize_multi;
  }

  case MODALITY_MULTIPROCESS: {
    if (client->use_multiprocess_ipc) {
      rc = C_ABSTRACT_HTTP_SUCCESS;
      for (i = 0; i < num_requests; ++i) {
        rc = multi_ipc_execute_one(requests[i], futures[i]);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          goto cleanup_multi;
        }
        if (progress_cb) {
          rc = progress_cb(i + 1, num_requests, user_data);
          if (rc != C_ABSTRACT_HTTP_SUCCESS) {
            goto cleanup_multi;
          }
        }
        if (fail_fast &&
            futures[i]->error_code != (int)C_ABSTRACT_HTTP_SUCCESS) {
          rc = (c_abstract_http_error_t)futures[i]->error_code;
          goto cleanup_multi;
        }
      }
      goto cleanup_multi;
    }
    goto sequential_exec;
  }

  case MODALITY_SYNC:
  default:
  sequential_exec: {
    int direct_ff = (fail_fast && !progress_cb) ? 1 : 0;
    rc = C_ABSTRACT_HTTP_SUCCESS;
    for (i = 0; i < num_requests; ++i) {
      rc =
          multi_execute_single_slot(client, requests[i], futures[i], direct_ff);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup_multi;
      }

      if (progress_cb) {
        rc = progress_cb(i + 1, num_requests, user_data);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          goto cleanup_multi;
        }
      }

      if (futures[i]->error_code != (int)C_ABSTRACT_HTTP_SUCCESS && fail_fast) {
        rc = (c_abstract_http_error_t)futures[i]->error_code;
        goto cleanup_multi;
      }
    }
    goto cleanup_multi;
  }
  }

finalize_multi:;
  rc = multi_finalize_batch(futures, num_requests, progress_cb, user_data,
                            fail_fast);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup_multi;
  }

cleanup_multi: {
  c_abstract_http_error_t rch;
  rch = http_multi_request_free(&multi);
  if (rch != C_ABSTRACT_HTTP_SUCCESS)
    return rch;
}
  return rc;
}
