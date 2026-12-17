/**
 * @file http_client_internal.h
 * @brief Shared internal HttpFuture synchronization state and batch helpers.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_CLIENT_INTERNAL_H
#define C_ABSTRACT_HTTP_HTTP_CLIENT_INTERNAL_H

/* clang-format off */
#include <c_abstract_http/http_types.h>
#include <c_abstract_http/thread_pool.h>
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Internal synchronization and cancellation state for HttpFuture */
struct HttpFutureState {
  /** @brief Non-zero once cancellation was requested */
  int is_cancelled;
  /** @brief Mutex protecting state transitions */
  struct AbstractHttpMutex *mutex;
  /** @brief Condition variable woken on completion or cancellation */
  struct AbstractHttpCond *cond;
  /** @brief Intrusive singly-linked list pointer of active future states */
  struct HttpFutureState *next;
};

/**
 * @brief Pure predicate looking up a library-allocated `HttpFutureState`
 * without dereferencing unknown pointers.
 * @param ptr Candidate `future->internal_state` pointer.
 * @param out_state Output pointer receiving matching `struct HttpFutureState
 * *`.
 * @return 1 if found, 0 otherwise.
 */
int math_cah_find_future_state(const void *ptr,
                               struct HttpFutureState **out_state);

/**
 * @brief Initialize a paired mutex and condition variable.
 * @param out_mutex Output mutex pointer.
 * @param out_cond Output condition variable pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_sync_pair_init(
    struct AbstractHttpMutex **out_mutex, struct AbstractHttpCond **out_cond);

/**
 * @brief Free a paired condition variable and mutex, percolating errors.
 * @param cond Condition variable to free.
 * @param mutex Mutex to free.
 * @return C_ABSTRACT_HTTP_SUCCESS or first failure enum.
 */
NO_DISCARD c_abstract_http_error_t cah_sync_pair_free(
    struct AbstractHttpCond *cond, struct AbstractHttpMutex *mutex);

/**
 * @brief Broadcast a condition variable (if `do_broadcast` is non-zero) and
 * unlock its associated mutex.
 * @param mutex Locked mutex to unlock.
 * @param cond Condition variable to broadcast.
 * @param do_broadcast Non-zero to broadcast before unlocking.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_sync_broadcast_and_unlock(struct AbstractHttpMutex *mutex,
                              struct AbstractHttpCond *cond, int do_broadcast);

/**
 * @brief Ensure `future->internal_state` is allocated and initialized.
 * @param future Target future.
 * @param out_state Output pointer receiving internal state struct.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on allocation/sync init
 * failure.
 */
NO_DISCARD c_abstract_http_error_t cah_http_future_ensure_state(
    struct HttpFuture *future, struct HttpFutureState **out_state);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_CLIENT_INTERNAL_H */
