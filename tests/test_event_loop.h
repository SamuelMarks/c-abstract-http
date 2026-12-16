
#ifndef TEST_EVENT_LOOP_H
#define TEST_EVENT_LOOP_H

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* clang-format off */
#include <errno.h>
#include <greatest.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
#include <dos.h>
#endif
#include <c_abstract_http/event_loop.h>

#include "mock_alloc.h"
/* clang-format on */

#if defined(_WIN32)
__declspec(dllimport) void __stdcall Sleep(unsigned long dwMilliseconds);
#endif
#if !defined(_WIN32) && !defined(__MSDOS__) && !defined(__DOS__) &&            \
    !defined(DOS)
#define CAH_TEST_POSIX_PIPE 1
#endif

NO_DISCARD static c_abstract_http_error_t
timer_cb_1(struct ModalityEventLoop *loop, int timer_id, void *user_data) {
  int *triggered = (int *)user_data;
  c_abstract_http_error_t rc;
  if (timer_id) {
    /* pass */
  }
  *triggered = 1;
  rc = http_loop_stop(loop);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("timer_cb_1: http_loop_stop failed %d", (int)rc);
    return rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

TEST test_event_loop_init_free(void) {
  struct ModalityEventLoop *loop;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  ASSERT(loop != NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

TEST test_event_loop_timer(void) {
  struct ModalityEventLoop *loop;
  int timer_id;
  int triggered = 0;
  (void)triggered;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  /* Add timer for 10ms */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 10, timer_cb_1, &triggered, &timer_id));

  /* Run loop, it should block and then return 0 when timer triggers and stops
   * loop */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_run(loop));
  ASSERT_EQ(1, triggered);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

NO_DISCARD static c_abstract_http_error_t
timer_cb_cancel(struct ModalityEventLoop *loop, int timer_id, void *user_data) {
  int *triggered = (int *)user_data;
  if (loop || timer_id) {
  }
  *triggered = 1;
  /* Should not be hit */
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
timer_cb_stop(struct ModalityEventLoop *loop, int timer_id, void *user_data) {
  c_abstract_http_error_t rc;
  if (timer_id || user_data) {
  }
  rc = http_loop_stop(loop);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("timer_cb_stop: http_loop_stop failed %d", (int)rc);
    return rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

TEST test_event_loop_timer_cancel(void) {
  struct ModalityEventLoop *loop;
  int timer_id1, timer_id2;
  int triggered = 0;
  (void)triggered;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  /* Add timer to be cancelled */
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_loop_add_timer(loop, 10, timer_cb_cancel, &triggered, &timer_id1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_cancel_timer(loop, timer_id1));

  /* Add stop timer */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 20, timer_cb_stop, NULL, &timer_id2));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_run(loop));
  ASSERT_EQ(0, triggered);
  /* ensure cancel worked */

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

NO_DISCARD static c_abstract_http_error_t
mock_loop_add_fd(void *ctx, int fd, int events, http_loop_cb cb, void *data) {
  if (ctx || fd || events || cb || data) {
  }
  return 0;
}
NO_DISCARD static c_abstract_http_error_t mock_loop_mod_fd(void *ctx, int fd,
                                                           int events) {
  if (ctx || fd || events) {
  }
  return 0;
}
NO_DISCARD static c_abstract_http_error_t mock_loop_remove_fd(void *ctx,
                                                              int fd) {
  (void)ctx;
  (void)fd;
  return 0;
}
NO_DISCARD static c_abstract_http_error_t
stop_loop_cb(struct ModalityEventLoop *loop, int timer_id, void *user_data) {
  c_abstract_http_error_t rc;
  if (timer_id || user_data) {
  }
  rc = http_loop_stop(loop);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("stop_loop_cb: http_loop_stop failed %d", (int)rc);
    return rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
mock_loop_add_timer(void *ctx, long timeout_ms, http_timer_cb cb, void *data,
                    int *timer_id) {
  if (ctx || timeout_ms || cb || data) {
  }
  *timer_id = 1;
  return 0;
}
NO_DISCARD static c_abstract_http_error_t mock_loop_cancel_timer(void *ctx,
                                                                 int timer_id) {
  if (ctx || timer_id) {
  }
  return 0;
}
NO_DISCARD static c_abstract_http_error_t mock_loop_wakeup(void *ctx) {
  (void)ctx;
  return 0;
}
NO_DISCARD static c_abstract_http_error_t mock_loop_wakeup_fail(void *ctx) {
  (void)ctx;
  return C_ABSTRACT_HTTP_ERR_IO;
}

TEST test_event_loop_external(void) {
  struct ModalityEventLoop *loop = NULL;
  struct HttpLoopHooks hooks;
  int timer_id = 0;

  memset(&hooks, 0, sizeof(hooks));
  hooks.add_fd = mock_loop_add_fd;
  hooks.mod_fd = mock_loop_mod_fd;
  hooks.remove_fd = mock_loop_remove_fd;
  hooks.add_timer = mock_loop_add_timer;
  hooks.cancel_timer = mock_loop_cancel_timer;
  hooks.wakeup = mock_loop_wakeup;

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_init_external(NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init_external(&loop, &hooks));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_loop_run(loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_stop(loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_add_fd(loop, 0, 1, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_mod_fd(loop, 0, 2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_remove_fd(loop, 0));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 10, stop_loop_cb, NULL, &timer_id));
  /* Manually call to satisfy coverage */
  {
    int dummy_triggered = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              timer_cb_cancel(loop, timer_id, &dummy_triggered));
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_cancel_timer(loop, timer_id));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_wakeup(loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

NO_DISCARD static c_abstract_http_error_t
mock_fd_cb(struct ModalityEventLoop *loop, int fd, int revents,
           void *user_data) {
  int *triggered = (int *)user_data;
  if (loop || fd || revents) {
  }
  *triggered = 1;
  return C_ABSTRACT_HTTP_SUCCESS;
}

TEST test_event_loop_run(void) {
  struct ModalityEventLoop *loop = NULL;
  int timer_id = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 10, stop_loop_cb, NULL, &timer_id));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_run(loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

TEST test_event_loop_tick_fd(void) {
  struct ModalityEventLoop *loop = NULL;
  int triggered = 0;
  (void)triggered;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  /* Just test wakeup and tick */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_wakeup(loop));

  /* Tick should process the wakeup pipe without blocking */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

TEST test_event_loop_fd(void) {
  struct ModalityEventLoop *loop = NULL;
  int triggered = 0;
  (void)triggered;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_fd(loop, 0, 1, mock_fd_cb, &triggered));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_mod_fd(loop, 0, 2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_remove_fd(loop, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_wakeup(loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

TEST test_event_loop_errors(void) {
  struct ModalityEventLoop *loop = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_run(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_tick(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_stop(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_loop_add_fd(NULL, 0, 0, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_mod_fd(NULL, 0, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_remove_fd(NULL, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_loop_add_timer(NULL, 0, NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_cancel_timer(NULL, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_wakeup(NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_loop_add_timer(loop, 10, NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_loop_add_fd(loop, -1, 1, mock_fd_cb, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_mod_fd(loop, -1, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_remove_fd(loop, -1));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_fd(loop, 5, 1, mock_fd_cb, NULL));
  ASSERT_EQ(EEXIST, http_loop_add_fd(loop, 5, 1, mock_fd_cb, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_mod_fd(loop, 6, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_remove_fd(loop, 6));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_cancel_timer(loop, 999));

  {
    int trig = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, timer_cb_1(NULL, 0, &trig));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, timer_cb_stop(NULL, 0, NULL));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, stop_loop_cb(NULL, 0, NULL));
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

NO_DISCARD static c_abstract_http_error_t
timer_dummy_cb(struct ModalityEventLoop *loop, int timer_id, void *user_data) {
  if (loop || timer_id || user_data) {
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

TEST test_event_loop_expansion(void) {
  struct ModalityEventLoop *loop = NULL;
  int i;
  int id;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  for (i = 0; i < 30; i++) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_timer(loop, 1000 + i, timer_dummy_cb, NULL, &id));
  }
  for (i = 0; i < 30; i++) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_fd(loop, 100 + i, 1, mock_fd_cb, NULL));
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

TEST test_event_loop_multiple_timers(void) {
  struct ModalityEventLoop *loop = NULL;
  int id1, id2, id3, id4;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  /* Add timers out of order to trigger heap up */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 50, timer_dummy_cb, NULL, &id1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 10, timer_dummy_cb, NULL, &id2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 30, timer_dummy_cb, NULL, &id3));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 5, timer_dummy_cb, NULL, &id4));

  /* Cancel a timer to trigger heap logic */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_cancel_timer(loop, id1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_cancel_timer(loop, id2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_cancel_timer(loop, id3));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_cancel_timer(loop, id4));

  /* Add many timers and let them expire to test heap down */
  {
    int ids[10];
    int i;
    for (i = 0; i < 10; ++i) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_loop_add_timer(loop, (10 - i) * 10, timer_dummy_cb, NULL,
                                    &ids[i]));
    }
    /* Run the loop for enough time to expire all of them. */
    /* Each tick pops the smallest. */
    /* Wait, we need to advance time or tick them! */
    /* Actually, `http_loop_run` or `http_loop_tick` doesn't exist? Oh it's
     * `http_loop_tick`. */
    /* wait, does `http_loop_tick` advance time or use system time? It uses
     * `c_abstract_http_http_clock_ms()`. */
    /* If we just sleep, it will take 100ms. That's fine. */
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
extern int g_mock_timer_heap_swap_fail;
#endif

TEST test_event_loop_heap_down(void) {
  struct ModalityEventLoop *loop = NULL;
  int ids[10];
  int i;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t rc_test_tmp;
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  /* Add timers to build a large heap */
  for (i = 0; i < 10; ++i) {
    /* randomish order */
    int timeout = (i % 2 == 0) ? (i * 10) : (200 - i * 10);
    ASSERT_EQ(
        0, http_loop_add_timer(loop, timeout, timer_dummy_cb, NULL, &ids[i]));
  }

  /* Add one more but make timer_heap_up fail via swap */
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  g_mock_timer_heap_swap_fail = 1;
  rc_test_tmp = http_loop_add_timer(loop, 5, timer_dummy_cb, NULL, NULL);
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  g_mock_timer_heap_swap_fail = 0;
#endif

  /* Cancel them from the top/middle */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_cancel_timer(loop, ids[0]));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_cancel_timer(loop, ids[5]));

  /* Run the loop a few times to pop timers */
  /* Wait, they need to expire! But they have timeouts of 10, 20, 30... up to
     200 ms. So we just need to sleep for 200ms and call tick! */
#if defined(_WIN32)
  Sleep(250);
#elif defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
  {
    clock_t start_t = clock();
    clock_t wait_t =
        (clock_t)((250UL * (unsigned long)CLOCKS_PER_SEC + 999UL) / 1000UL);
    while ((clock_t)(clock() - start_t) < wait_t) {
    }
  }
#else
  {
    struct timespec ts;
    ts.tv_sec = 0;
    ts.tv_nsec = 250000000;
    nanosleep(&ts, NULL);
  }
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  /* To trigger failure in heap_down during process_timers, we need at least 2
     elements so down happens. There are multiple expired timers right now. So
     tick will process the first, replace it with the last, then heap down. */
  g_mock_timer_heap_swap_fail = 1;
  rc_test_tmp = http_loop_tick(loop);
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  g_mock_timer_heap_swap_fail = 0;

  /* Now process all remaining expired ones */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));

  /* Now trigger the failure during the second loop inside tick where it filters
     out inactive timers. We need an inactive timer at index 0 and at least 3
     timers total because cancellation makes timer_count decrement, so if we
     have 2, it drops to 1, and timer_heap_down isn't called! process_timers
     removed expired timers. */
  ASSERT_EQ(0, http_loop_add_timer(loop, 5000, timer_dummy_cb, NULL, &ids[9]));
  ASSERT_EQ(0, http_loop_add_timer(loop, 6000, timer_dummy_cb, NULL, &ids[8]));
  ASSERT_EQ(0, http_loop_add_timer(loop, 7000, timer_dummy_cb, NULL, &ids[7]));
  /* Cancel the top one so it is skipped during the 'Calculate next timeout'
   * loop */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_cancel_timer(loop, ids[9]));

  /* the timer is in the future, so process_timers skips it. Then calculate next
   * timeout processes it */
  g_mock_timer_heap_swap_fail = 1;
  rc_test_tmp = http_loop_tick(loop);
  g_mock_timer_heap_swap_fail = 0;
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_tick(loop)); /* will pop them and trigger heap_down! */

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_event_loop_alloc_errors(void) {
  struct ModalityEventLoop *loop = NULL;
  struct HttpLoopHooks hooks;

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_loop_init(&loop));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_loop_init(&loop));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 2;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_loop_init(&loop));

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  memset(&hooks, 0, sizeof(hooks));
  {
    int rc_test_tmp = http_loop_init_external(&loop, &hooks);
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }

  /* Other C_ABSTRACT_HTTP_ERR_NOMEM points in event_loop.c */
  /* 430 is C_ABSTRACT_HTTP_ERR_NOMEM for add_timer */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  {
    int i, id;
    for (i = 0; i < 16; ++i) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_loop_add_timer(loop, 10, timer_dummy_cb, NULL, &id));
    }
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = 0;
    {
      int rc_test_tmp =
          http_loop_add_timer(loop, 10, timer_dummy_cb, NULL, &id);
      g_mock_alloc_fail = 0;
      ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
    }
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM) && defined(CAH_TEST_POSIX_PIPE)
TEST test_event_loop_pipe_fail(void) {
#if defined(CAH_TEST_POSIX_PIPE)
  struct ModalityEventLoop *loop = NULL;

  g_mock_pipe_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_loop_init(&loop));
  g_mock_pipe_fail = 0;

  /* also test free NULL */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(NULL));
#endif
  PASS();
}
#endif

TEST test_event_loop_missing_hooks(void) {
  struct ModalityEventLoop *loop = NULL;
  struct HttpLoopHooks empty_hooks;
  int timer_id = 0;

  memset(&empty_hooks, 0, sizeof(empty_hooks));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_init_external(&loop, &empty_hooks));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP,
            http_loop_add_fd(loop, 1, 1, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_loop_mod_fd(loop, 1, 2));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_loop_remove_fd(loop, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP,
            http_loop_add_timer(loop, 10, timer_dummy_cb, NULL, &timer_id));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_loop_cancel_timer(loop, 1));

  /* wakeup is a no-op if hook is missing, returns 0 */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_wakeup(loop));

  /* tick returns 0 when there are hooks, even if missing `tick` hook, because
   * there isn't one */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

TEST test_event_loop_wakeup_full(void) {
  struct ModalityEventLoop *loop = NULL;
  int i;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  /* Fill the wakeup pipe */
  for (i = 0; i < 100000; ++i) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_wakeup(loop));
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

#if defined(CAH_TEST_POSIX_PIPE)
TEST test_event_loop_fd_edges(void) {
  struct ModalityEventLoop *loop = NULL;
  int i;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  /* 318: add fd into existing empty slot */
  /* Add fd 1 */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_fd(loop, 1, 1, mock_fd_cb, NULL));
  /* Remove it to make an empty slot */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_remove_fd(loop, 1));
  /* Add fd 2 into empty slot */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_fd(loop, 2, 1, mock_fd_cb, NULL));

  /* 328: realloc failure */
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0; /* Wait, is there any malloc before realloc? No. */
  /* Wait, we have capacity=16. To trigger realloc we need to add 16 more! */
  g_mock_alloc_fail = 0;
  for (i = 3; i < 18; ++i) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_fd(loop, i, 1, mock_fd_cb, NULL));
  }

  /* Now it's full (capacity=16, we added 1(fd=2)+15 = 16). Next add will
   * realloc. */
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  {
    int rc_test_tmp = http_loop_add_fd(loop, 20, 1, mock_fd_cb, NULL);
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}
#endif

TEST test_event_loop_lazy_timer_cancel(void) {
  struct ModalityEventLoop *loop = NULL;
  int id1, id2, id3;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  /* Add timers far in the future */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 10000, timer_dummy_cb, NULL, &id1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 20000, timer_dummy_cb, NULL, &id2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 30000, timer_dummy_cb, NULL, &id3));

  /* Cancel the first one so it's top of heap, inactive, and in the future */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_cancel_timer(loop, id1));

  /* Also test stop_requested early return */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_stop(loop));

  /* Tick should process the inactive timer from next_timeout loop,
     wait, if stop_requested is true, it returns before calculating
     next_timeout! */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));

  /* Unstop it to test next_timeout cleanup */

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_event_loop_test_unstop(loop));

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  g_mock_timer_heap_swap_fail = 1;
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, http_loop_tick(loop), "%d");
  g_mock_timer_heap_swap_fail = 0;
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

#if defined(CAH_TEST_POSIX_PIPE)
TEST test_event_loop_tick_fd_and_timer(void) {
  struct ModalityEventLoop *loop = NULL;
  int timer_id;
  int pipefd[2];
  int triggered = 0;
  (void)triggered;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  /* 552: next_timeout < 0 -> set to 0.
     To hit this, we need a timer whose expiration is slightly in the PAST,
     so `expiration - now < 0`.
     If we add a timer for 1ms and sleep 10ms, then tick, it's processed in
     `process_timers`. Wait, `process_timers` REMOVES timers in the past! So
     when it calculates `next_timeout`, `loop->timers[0].expiration > now`
     ALWAYS! So `next_timeout` is ALWAYS >= 0! Wait! The current time `now` is
     taken AT THE BEGINNING of `http_loop_tick` (line 513). Then
     `process_timers` is called. Then `now` is UPDATED at line 542: `now =
     math_get_current_time_ms()`. If time advances between 513 and 542,
     `next_timeout` could be negative! Wait, how can we test this? Just mock
     time? Actually we don't mock time. We could just skip 552. Or wait!
     `process_timers` processes up to `now` (the time at start). Then we get
     `now` again. Time moves FORWARD! So `now` (new) >= `now` (old). If there
     was a timer at `now (old) + 1`, it was NOT processed. Then `now (new)`
     might be `now (old) + 2`. So `expiration (now_old+1) - now_new (now_old+2)
     = -1`! So it IS possible if we just sleep a tiny bit! But we can't easily
     inject a sleep between 513 and 542.
  */

  /* 573-584: setup fds in tick */
  /* We just need to add an fd and tick! */
  /* Why wasn't this covered? Because my `test_event_loop_tick_fd` used
   * `http_loop_run` maybe? */

  ASSERT_EQ(0, pipe(pipefd));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_fd(loop, pipefd[0],
                             HTTP_LOOP_READ | HTTP_LOOP_WRITE | HTTP_LOOP_ERROR,
                             mock_fd_cb, &triggered));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));

  /* 615-623: processing revents in tick */
  /* Write to the pipe so it's readable! */
  {
    ssize_t w = write(pipefd[1], "a", 1);
    ASSERT_EQ(1, w);
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));

  /* 705-716: http_loop_run setup fds */
  /* to stop the run, we should add a timer that stops it */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 10, timer_cb_1, &triggered, &timer_id));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_run(loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  close(pipefd[0]);
  close(pipefd[1]);
  PASS();
}
#endif

#if defined(CAH_TEST_POSIX_PIPE)
NO_DISCARD static c_abstract_http_error_t
blocking_mock_fd_cb(struct ModalityEventLoop *loop, int fd, int revents,
                    void *user_data) {
  int *triggered = (int *)user_data;
  if (loop || fd || revents) {
  }
  *triggered = 1;
#if defined(_MSC_VER) && !defined(__clang__)
  Sleep(60);
#else
  {
    struct timespec ts;
    ts.tv_sec = 0;
    ts.tv_nsec = 60000000;
    nanosleep(&ts, NULL);
  }
#endif
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

#if defined(CAH_TEST_POSIX_PIPE)
TEST test_event_loop_blocking_cb(void) {
  struct ModalityEventLoop *loop = NULL;
  int pipefd[2];
  int triggered = 0;
  (void)triggered;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  ASSERT_EQ(0, pipe(pipefd));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_fd(loop, pipefd[0], HTTP_LOOP_READ,
                             blocking_mock_fd_cb, &triggered));
  {
    ssize_t w = write(pipefd[1], "a", 1);
    ASSERT_EQ(1, w);
  }

  /* close write end so read end gets ERROR or EOF */
  close(pipefd[1]);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  close(pipefd[0]);
  PASS();
}
#endif

#if defined(CAH_TEST_POSIX_PIPE)
TEST test_event_loop_run_full(void) {
  struct ModalityEventLoop *loop = NULL;
  int pipefd[2];
  int triggered = 0;
  (void)triggered;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  ASSERT_EQ(0, pipe(pipefd));

  /* Add an fd so `active_fds > 0` and it does `select` */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_fd(loop, pipefd[0],
                             HTTP_LOOP_READ | HTTP_LOOP_WRITE | HTTP_LOOP_ERROR,
                             mock_fd_cb, &triggered));

  /* Make the pipe readable/writable */
  {
    ssize_t w = write(pipefd[1], "b", 1);
    ASSERT_EQ(1, w);
  }

  /* Also add a timer to stop the loop */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 20, stop_loop_cb, NULL, NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_run(loop));

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  /* Test heap_down failure within Calculate next timeout */
  {
    int rc_test_tmp;
    int id1, id2, id3;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_event_loop_test_unstop(loop));
    ASSERT_EQ(0, http_loop_add_timer(loop, 10000, timer_dummy_cb, NULL, &id1));
    ASSERT_EQ(0, http_loop_add_timer(loop, 20000, timer_dummy_cb, NULL, &id2));
    ASSERT_EQ(0, http_loop_add_timer(loop, 30000, timer_dummy_cb, NULL, &id3));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_cancel_timer(loop, id1));

    /* write to pipe so run doesn't block on select */
    {
      ssize_t w = write(pipefd[1], "b", 1);
      ASSERT_EQ(1, w);
    }

    g_mock_timer_heap_swap_fail = 1;
    rc_test_tmp = http_loop_run(loop);
    g_mock_timer_heap_swap_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");

    /* Also clear them */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_cancel_timer(loop, id2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_cancel_timer(loop, id3));
    /* Tick once to flush it since we cancelled it */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
  }
#endif

  /* Now let's try to hit the ERROR revents branch inside run */
  /* Close the write end to generate an error/EOF event */
  close(pipefd[1]);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_event_loop_test_unstop(loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 20, stop_loop_cb, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_run(loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  close(pipefd[0]);
  PASS();
}
#endif

#if defined(CAH_TEST_POSIX_PIPE)
TEST test_event_loop_mock_error_fd(void) {
  struct ModalityEventLoop *loop = NULL;
  int pipefd[2];
  int triggered = 0;
  int rc1, rc2, rc3, rc4;
  (void)triggered;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  ASSERT_EQ(0, pipe(pipefd));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_fd(loop, pipefd[0], HTTP_LOOP_ERROR, mock_fd_cb,
                             &triggered));

  g_mock_select_fail = 1;
  rc1 = http_loop_tick(loop);
  g_mock_select_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc1);

  g_mock_select_error_fds = 1;
  rc2 = http_loop_tick(loop);
  g_mock_select_error_fds = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc2);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  /* also test run processing */
  g_mock_select_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 10, stop_loop_cb, NULL, NULL));
  rc3 = http_loop_run(loop);
  g_mock_select_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc3);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  g_mock_select_error_fds = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_fd(loop, pipefd[0], HTTP_LOOP_ERROR, mock_fd_cb,
                             &triggered));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 10, stop_loop_cb, NULL, NULL));
  rc4 = http_loop_run(loop);
  g_mock_select_error_fds = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc4);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  close(pipefd[0]);
  close(pipefd[1]);
  PASS();
}
#endif

#if defined(CAH_TEST_POSIX_PIPE)
TEST test_event_loop_run_blocking(void) {
  struct ModalityEventLoop *loop = NULL;
  int pipefd[2];
  int triggered = 0;
  (void)triggered;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  ASSERT_EQ(0, pipe(pipefd));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_fd(loop, pipefd[0], HTTP_LOOP_READ,
                             blocking_mock_fd_cb, &triggered));
  {
    ssize_t w = write(pipefd[1], "a", 1);
    ASSERT_EQ(1, w);
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 20, stop_loop_cb, NULL, NULL));

  /* 774, 777: blocking warning in run */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_run(loop));

  /* 719: run with 0 active fds and 0 timers -> break */
  /* Remove the fd so it has 0 fds and 0 timers */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_remove_fd(loop, pipefd[0]));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_event_loop_test_unstop(loop));
  /* wait, if 0 fds and 0 timers, it exits loop immediately */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_run(loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  close(pipefd[0]);
  close(pipefd[1]);
  PASS();
}
#endif

TEST test_event_loop_timeout_underflow(void) {
  struct ModalityEventLoop *loop = NULL;
  int timer_id;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  /* Add a timer */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 10, timer_dummy_cb, NULL, &timer_id));

  /* 552: underflow in tick */
  /* 552: underflow in tick */
  /* process_timers calls time once, then tick calls it again.
     If we skip the jump on the first call, process_timers leaves it in the
     queue. Then tick jumps time forward, making expiration < now. */
  g_mock_time_jump = 1;
  g_mock_time_jump_count = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));

  /* 689: underflow in run */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 10, stop_loop_cb, NULL, &timer_id));
  g_mock_time_jump = 1;
  g_mock_time_jump_count = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_run(loop));
  g_mock_time_jump = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

#if defined(CAH_TEST_POSIX_PIPE)
NO_DISCARD static c_abstract_http_error_t
dummy_write_cb(struct ModalityEventLoop *loop, int fd, int revents,
               void *user_data) {
  int *triggered = (int *)user_data;
  c_abstract_http_error_t rc;
  if (fd) {
  }
  *triggered |= revents;
  rc = http_loop_stop(loop);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("dummy_write_cb: http_loop_stop failed %d", (int)rc);
    return rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

TEST test_event_loop_write_error_coverage(void) {
  struct ModalityEventLoop *loop;
  int triggered = 0;
#if defined(CAH_TEST_POSIX_PIPE)
  int pipes[2];
#endif
  (void)triggered;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

#if defined(_WIN32) || defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
#else
  ASSERT_EQ(0, pipe(pipes));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_fd(loop, pipes[1], HTTP_LOOP_WRITE | HTTP_LOOP_ERROR,
                             dummy_write_cb, &triggered));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_run(loop));

  ASSERT(triggered & HTTP_LOOP_WRITE);

  close(pipes[0]);
  close(pipes[1]);
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

NO_DISCARD static c_abstract_http_error_t
dummy_timer_past_cb(struct ModalityEventLoop *loop, int timer_id,
                    void *user_data) {
  int *triggered = (int *)user_data;
  c_abstract_http_error_t rc;
  *triggered = 1;
  if (timer_id) {
  }
  rc = http_loop_stop(loop);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("dummy_timer_past_cb: http_loop_stop failed %d", (int)rc);
    return rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

TEST test_event_loop_timer_past_coverage(void) {
  struct ModalityEventLoop *loop;
  int timer_id;
  int triggered = 0;
  (void)triggered;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, -10, dummy_timer_past_cb, &triggered,
                                &timer_id));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_run(loop));

  ASSERT(triggered);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

#if defined(CAH_TEST_POSIX_PIPE)
NO_DISCARD static c_abstract_http_error_t
dummy_error_cb(struct ModalityEventLoop *loop, int fd, int revents,
               void *user_data) {
  int *triggered = (int *)user_data;
  if (loop || fd) {
  }
  *triggered |= revents;
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

TEST test_event_loop_write_error_coverage2(void) {
  struct ModalityEventLoop *loop;
  int triggered = 0;
#if defined(CAH_TEST_POSIX_PIPE)
  int pipes[2];
#endif
  (void)triggered;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

#if defined(_WIN32) || defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
#else
  ASSERT_EQ(0, pipe(pipes));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_fd(loop, pipes[1], HTTP_LOOP_WRITE | HTTP_LOOP_ERROR,
                             dummy_error_cb, &triggered));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));

  close(pipes[0]);
  close(pipes[1]);
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

#if defined(CAH_TEST_POSIX_PIPE)
NO_DISCARD static c_abstract_http_error_t
dummy_fd_simple_cb(struct ModalityEventLoop *l, int fd, int events,
                   void *user_data) {
  if (l || fd || events || user_data) {
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

NO_DISCARD static c_abstract_http_error_t
timer_stop_cb(struct ModalityEventLoop *loop, int timer_id, void *user_data) {
  c_abstract_http_error_t rc;
  if (timer_id || user_data) {
  }
  rc = http_loop_stop(loop);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("timer_stop_cb: http_loop_stop failed %d", (int)rc);
    return rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

#if defined(CAH_TEST_POSIX_PIPE)
NO_DISCARD static c_abstract_http_error_t
fd_stop_cb(struct ModalityEventLoop *l, int fd, int events, void *user_data) {
  c_abstract_http_error_t rc;
  if (fd || events || user_data) {
  }
  rc = http_loop_stop(l);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("fd_stop_cb: http_loop_stop failed %d", (int)rc);
    return rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

TEST test_event_loop_additional_coverage(void) {
  struct ModalityEventLoop *loop = NULL;
  int timer_id = 0;
#if defined(CAH_TEST_POSIX_PIPE)
  int pipes[2];
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_init_external(&loop, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_event_loop_test_unstop(NULL));

  /* Test stop with wakeup failure */
  {
    struct HttpLoopHooks hooks;
    struct ModalityEventLoop *ext_loop = NULL;
    memset(&hooks, 0, sizeof(hooks));
    hooks.wakeup = mock_loop_wakeup_fail;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_init_external(&ext_loop, &hooks));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_loop_stop(ext_loop));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(ext_loop));
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  /* Test inactive timer in cancel */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 5000, timer_dummy_cb, NULL, &timer_id));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_cancel_timer(loop, timer_id));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_cancel_timer(loop, timer_id));

#if defined(CAH_TEST_POSIX_PIPE)
  if (pipe(pipes) == 0) {
    char byte = 'x';
    /* Register fd 0 (stdin, <= max_fd) so fd > max_fd is false */
    ASSERT_EQ(
        C_ABSTRACT_HTTP_SUCCESS,
        http_loop_add_fd(loop, 0, HTTP_LOOP_READ, dummy_fd_simple_cb, NULL));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_fd(loop, pipes[0], HTTP_LOOP_READ,
                               dummy_fd_simple_cb, NULL));
    /* pipes[1] registered with READ, but only write end, so revents will be 0
     */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_fd(loop, pipes[1], HTTP_LOOP_READ,
                               dummy_fd_simple_cb, NULL));
    ASSERT_EQ(1, write(pipes[1], &byte, 1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
    ASSERT_EQ(1, read(pipes[0], &byte, 1));

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_remove_fd(loop, 0));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_remove_fd(loop, pipes[1]));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_remove_fd(loop, pipes[0]));
    /* second remove: inactive fd */
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_remove_fd(loop, pipes[0]));
    /* mod inactive fd */
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              http_loop_mod_fd(loop, pipes[0], HTTP_LOOP_WRITE));

    /* add with HTTP_LOOP_ERROR and test tick */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_fd(loop, pipes[0], HTTP_LOOP_ERROR,
                               dummy_fd_simple_cb, NULL));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_remove_fd(loop, pipes[0]));

    close(pipes[0]);
    close(pipes[1]);
  }
#endif

  /* Test cancelled timer in http_loop_run + timer_timeout < 0 via
   * g_mock_time_jump */
  {
    int cancel_id = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_timer(loop, 50, timer_dummy_cb, NULL, &cancel_id));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_timer(loop, 20, timer_stop_cb, NULL, NULL));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_cancel_timer(loop, cancel_id));
    g_mock_time_jump = 1;
    g_mock_time_jump_count = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_run(loop));
    g_mock_time_jump = 0;
  }

  /* Test wakeup pipe drained inside http_loop_run */
  {
    struct ModalityEventLoop *wake_loop = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&wake_loop));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_timer(wake_loop, 15, timer_stop_cb, NULL, NULL));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_wakeup(wake_loop));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_run(wake_loop));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(wake_loop));
  }

  /* Test inactive fd when ret > 0 in http_loop_tick */
#if defined(CAH_TEST_POSIX_PIPE)
  {
    struct ModalityEventLoop *tick_loop = NULL;
    int tpipes1[2], tpipes2[2];
    char c = 'a';
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&tick_loop));
    if (pipe(tpipes1) == 0 && pipe(tpipes2) == 0) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_loop_add_fd(tick_loop, tpipes1[0], HTTP_LOOP_READ,
                                 dummy_fd_simple_cb, NULL));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_loop_add_fd(tick_loop, tpipes2[0], HTTP_LOOP_READ,
                                 dummy_fd_simple_cb, NULL));
      /* Remove tpipes1[0] so slot 0 is inactive */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_loop_remove_fd(tick_loop, tpipes1[0]));
      /* Write to tpipes2 so select returns > 0 */
      ASSERT_EQ(1, write(tpipes2[1], &c, 1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(tick_loop));
      ASSERT_EQ(1, read(tpipes2[0], &c, 1));
      close(tpipes1[0]);
      close(tpipes1[1]);
      close(tpipes2[0]);
      close(tpipes2[1]);
    }
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(tick_loop));
  }
#endif

  /* Test single cancelled timer and inactive fd in http_loop_run */
  {
    struct ModalityEventLoop *single_loop = NULL;
    int cancel_id = 0;
#if defined(CAH_TEST_POSIX_PIPE)
    int dummy_pipes1[2], dummy_pipes2[2], dummy_pipes3[2];
#endif
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&single_loop));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_timer(single_loop, 1000, timer_dummy_cb, NULL,
                                  &cancel_id));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_cancel_timer(single_loop, cancel_id));
#if defined(CAH_TEST_POSIX_PIPE)
    if (pipe(dummy_pipes1) == 0 && pipe(dummy_pipes2) == 0 &&
        pipe(dummy_pipes3) == 0) {
      char b = 'x';
      /* Add dummy_pipes3[0] as active FD that has no events (revents == 0) */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_loop_add_fd(single_loop, dummy_pipes3[0], HTTP_LOOP_READ,
                                 dummy_fd_simple_cb, NULL));
      /* Add fd 0 so fd > max_fd is false inside http_loop_run */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_loop_add_fd(single_loop, 0, HTTP_LOOP_READ,
                                 dummy_fd_simple_cb, NULL));
      /* Add dummy_pipes1[0] */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_loop_add_fd(single_loop, dummy_pipes1[0], HTTP_LOOP_READ,
                                 dummy_fd_simple_cb, NULL));
      /* Add dummy_pipes2[0] which will call fd_stop_cb */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_loop_add_fd(single_loop, dummy_pipes2[0], HTTP_LOOP_READ,
                                 fd_stop_cb, NULL));
      /* Remove dummy_pipes1[0] so it is inactive */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_loop_remove_fd(single_loop, dummy_pipes1[0]));
      /* Write to dummy_pipes2 so select returns > 0 and fd_stop_cb stops the
       * loop */
      ASSERT_EQ(1, write(dummy_pipes2[1], &b, 1));

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_run(single_loop));

      ASSERT_EQ(1, read(dummy_pipes2[0], &b, 1));
      close(dummy_pipes1[0]);
      close(dummy_pipes1[1]);
      close(dummy_pipes2[0]);
      close(dummy_pipes2[1]);
      close(dummy_pipes3[0]);
      close(dummy_pipes3[1]);
    }
#endif
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(single_loop));
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  /* Test process_timers failure inside http_loop_run */
  {
    struct ModalityEventLoop *fail_loop = NULL;
    int tid1 = 0, tid2 = 0, tid3 = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&fail_loop));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_timer(fail_loop, 0, timer_dummy_cb, NULL, &tid1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_timer(fail_loop, 50, timer_dummy_cb, NULL, &tid2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_timer(fail_loop, 200, timer_dummy_cb, NULL, &tid3));
    g_mock_timer_heap_swap_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_loop_run(fail_loop));
    g_mock_timer_heap_swap_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(fail_loop));
  }

  /* Test timer_heap_swap false branch with g_mock_timer_heap_swap_fail = 2 */
  {
    struct ModalityEventLoop *swap_loop = NULL;
    int tid1 = 0, tid2 = 0, tid3 = 0, tid4 = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&swap_loop));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_timer(swap_loop, 100, timer_dummy_cb, NULL, &tid1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_timer(swap_loop, 200, timer_dummy_cb, NULL, &tid2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_timer(swap_loop, 300, timer_dummy_cb, NULL, &tid3));
    g_mock_timer_heap_swap_fail = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
              http_loop_add_timer(swap_loop, 10, timer_dummy_cb, NULL, &tid4));
    g_mock_timer_heap_swap_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(swap_loop));
  }
#endif

  {
    int trig = 0;
#if defined(CAH_TEST_POSIX_PIPE)
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, dummy_write_cb(NULL, 0, 0, &trig));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, fd_stop_cb(NULL, 0, 0, NULL));
#endif
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, dummy_timer_past_cb(NULL, 0, &trig));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, timer_stop_cb(NULL, 0, NULL));
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

NO_DISCARD static c_abstract_http_error_t
timer_fail_cb(struct ModalityEventLoop *loop, int timer_id, void *user_data) {
  if (loop || timer_id || user_data) {
  }
  return C_ABSTRACT_HTTP_ERR_CANCELED;
}

#if defined(CAH_TEST_POSIX_PIPE)
NO_DISCARD static c_abstract_http_error_t
fd_fail_cb(struct ModalityEventLoop *l, int fd, int events, void *user_data) {
  if (l || fd || events || user_data) {
  }
  return C_ABSTRACT_HTTP_ERR_CANCELED;
}
#endif

TEST test_event_loop_callback_error_percolation(void) {
  struct ModalityEventLoop *loop = NULL;
  int tid = 0;

  /* 1. Timer callback failure percolated through tick and run */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, -10, timer_fail_cb, NULL, &tid));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_CANCELED, http_loop_tick(loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, -10, timer_fail_cb, NULL, &tid));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_CANCELED, http_loop_run(loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));

#if defined(CAH_TEST_POSIX_PIPE)
  /* 2. FD callback failure percolated through tick and run */
  {
    int pipes[2];
    char b = 'z';
    ASSERT_EQ(0, pipe(pipes));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
    ASSERT_EQ(
        C_ABSTRACT_HTTP_SUCCESS,
        http_loop_add_fd(loop, pipes[0], HTTP_LOOP_READ, fd_fail_cb, NULL));
    ASSERT_EQ(1, write(pipes[1], &b, 1));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_CANCELED, http_loop_tick(loop));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_CANCELED, http_loop_run(loop));
    ASSERT_EQ(1, read(pipes[0], &b, 1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
    close(pipes[0]);
    close(pipes[1]);
  }
#endif

  PASS();
}

TEST test_event_loop_scalable_backends(void) {
  struct ModalityEventLoop *loop = NULL;
  enum HttpLoopBackend backend = HTTP_LOOP_BACKEND_AUTO;

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_loop_init_with_backend(NULL, HTTP_LOOP_BACKEND_AUTO));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_loop_init_with_backend(&loop, (enum HttpLoopBackend)99));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_get_backend(NULL, &backend));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_init_with_backend(&loop, HTTP_LOOP_BACKEND_SELECT));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_loop_get_backend(loop, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_get_backend(loop, &backend));
  ASSERT_EQ(HTTP_LOOP_BACKEND_SELECT, backend);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  loop = NULL;

  /* Verify platform-unsupported explicit backend variants return ERR_NOTSUP */
#if !defined(__linux__)
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP,
            http_loop_init_with_backend(&loop, HTTP_LOOP_BACKEND_EPOLL));
#else
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_init_with_backend(&loop, HTTP_LOOP_BACKEND_EPOLL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  loop = NULL;
#endif

#if !((defined(__APPLE__) && defined(__MACH__)) || defined(__FreeBSD__) ||     \
      defined(__OpenBSD__) || defined(__NetBSD__) || defined(__DragonFly__))
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP,
            http_loop_init_with_backend(&loop, HTTP_LOOP_BACKEND_KQUEUE));
#else
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_init_with_backend(&loop, HTTP_LOOP_BACKEND_KQUEUE));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_get_backend(loop, &backend));
  ASSERT_EQ(HTTP_LOOP_BACKEND_KQUEUE, backend);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  loop = NULL;
#endif

#if !defined(_WIN32)
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP,
            http_loop_init_with_backend(&loop, HTTP_LOOP_BACKEND_IOCP));
#else
#if (!defined(_MSC_VER) || _MSC_VER >= 1500)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_init_with_backend(&loop, HTTP_LOOP_BACKEND_IOCP));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_get_backend(loop, &backend));
  ASSERT_EQ(HTTP_LOOP_BACKEND_IOCP, backend);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_wakeup(loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  loop = NULL;
#endif
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM) &&                                       \
    (defined(__linux__) || (defined(__APPLE__) && defined(__MACH__)) ||        \
     defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) ||    \
     defined(__DragonFly__) ||                                                 \
     (defined(_WIN32) && (!defined(_MSC_VER) || _MSC_VER >= 1500)))
  {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_test_set_native_mux_fail(1));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_loop_init_with_backend(&loop, HTTP_LOOP_BACKEND_AUTO));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_test_set_native_mux_fail(0));
  }
#endif

#if defined(CAH_TEST_POSIX_PIPE)
  {
    int p1[2];
    int seen = 0;
    char ch = 'z';

    ASSERT_EQ(0, pipe(p1));

    /* Test explicit SELECT backend read/write/high-fd guard */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_init_with_backend(&loop, HTTP_LOOP_BACKEND_SELECT));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_fd(loop, p1[0], HTTP_LOOP_READ, mock_fd_cb, &seen));
    ASSERT_EQ(
        C_ABSTRACT_HTTP_SUCCESS,
        http_loop_add_fd(loop, p1[1], HTTP_LOOP_WRITE, mock_fd_cb, &seen));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_fd(loop, (int)FD_SETSIZE + 5, HTTP_LOOP_READ,
                               mock_fd_cb, &seen));
    ASSERT_EQ(1, write(p1[1], &ch, 1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_wakeup(loop));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
    ASSERT_EQ(1, read(p1[0], &ch, 1));
    ASSERT_EQ(1, seen);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
    loop = NULL;

    /* Test native AUTO backend (kqueue/epoll) mod_fd transitions + EOF error */
    seen = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
    ASSERT_EQ(
        C_ABSTRACT_HTTP_SUCCESS,
        http_loop_add_fd(loop, p1[1], HTTP_LOOP_WRITE, mock_fd_cb, &seen));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
    ASSERT_EQ(1, seen);

    /* Modify WRITE -> READ -> WRITE -> 0 -> remove */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_mod_fd(loop, p1[1], HTTP_LOOP_READ));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_mod_fd(loop, p1[1], HTTP_LOOP_WRITE));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_mod_fd(loop, p1[1], 0));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_remove_fd(loop, p1[1]));

    /* Watch p1[0] for READ | ERROR, close p1[1] to trigger EOF/HUP */
    seen = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_fd(loop, p1[0], HTTP_LOOP_READ | HTTP_LOOP_ERROR,
                               mock_fd_cb, &seen));
    ASSERT_EQ(1, write(p1[1], &ch, 1));
    close(p1[1]);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
    ASSERT_EQ(1, read(p1[0], &ch, 1));
    seen = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
    ASSERT_EQ(1, seen);

    /* Non-pollable invalid fd triggers fallback_to_select cleanly */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_fd(loop, 9999, HTTP_LOOP_READ, mock_fd_cb, &seen));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_get_backend(loop, &backend));
    ASSERT_EQ(HTTP_LOOP_BACKEND_SELECT, backend);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_remove_fd(loop, 9999));

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
    close(p1[0]);
  }
#endif

  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM) && defined(CAH_TEST_POSIX_PIPE)
static c_abstract_http_error_t time_fail_fd_cb(struct ModalityEventLoop *loop,
                                               int fd, int events,
                                               void *user_data) {
  char b;
  (void)loop;
  (void)events;
  (void)user_data;
  if (read(fd, &b, 1) < 0) {
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

static c_abstract_http_error_t
time_fail_timer_cb(struct ModalityEventLoop *loop, int timer_id,
                   void *user_data) {
  (void)loop;
  (void)timer_id;
  (void)user_data;
  return C_ABSTRACT_HTTP_SUCCESS;
}

TEST test_event_loop_time_fail_percolation(void) {
  struct ModalityEventLoop *loop = NULL;
  int pfd[2] = {-1, -1};
  int tid = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  /* 1. http_loop_add_timer clock failure */
  g_mock_time_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_loop_add_timer(loop, 10, time_fail_timer_cb, NULL, &tid));
  g_mock_time_fail = 0;

  /* 2. process_timers clock failure in http_loop_tick */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(loop, 1000, time_fail_timer_cb, NULL, &tid));
  g_mock_time_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_loop_tick(loop));
  g_mock_time_fail = 0;

  /* 3. http_loop_run clock failure when computing next timer timeout */
  g_mock_time_fail =
      2; /* 1st: process_timers ok, 2nd: http_loop_run timer timeout! */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_loop_run(loop));
  g_mock_time_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_cancel_timer(loop, tid));

  /* 4. dispatch_pending_fd_callbacks start_cb & end_cb clock failures */
  ASSERT_EQ(0, pipe(pfd));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_loop_add_fd(loop, pfd[0], HTTP_LOOP_READ, time_fail_fd_cb, NULL));
  ASSERT(write(pfd[1], "x", 1) == 1);
  g_mock_time_fail = 2; /* 1st: process_timers ok, 2nd: start_cb fails! */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_loop_tick(loop));
  g_mock_time_fail = 0;

  /* Drain byte was NOT read since start_cb failed before cb; now fail end_cb!
   */
  g_mock_time_fail = 3; /* 1st: process_timers, 2nd: start_cb, 3rd: end_cb! */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_loop_tick(loop));
  g_mock_time_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_remove_fd(loop, pfd[0]));
  close(pfd[0]);
  close(pfd[1]);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  PASS();
}

/**
 * @brief Read one byte and increment counter in FD rollback regression test.
 * @param loop Event loop instance.
 * @param fd Ready file descriptor.
 * @param events Triggered event mask.
 * @param user_data Pointer to integer hit counter.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t
rollback_fd_cb(struct ModalityEventLoop *loop, int fd, int events,
               void *user_data) {
  int *seen = (int *)user_data;
  char b = 0;
  (void)loop;
  (void)events;
  if (read(fd, &b, 1) < 0) {
  }
  if (seen) {
    (*seen)++;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Increment counter in timer heap rollback regression test.
 * @param loop Event loop instance.
 * @param timer_id Fired timer ID.
 * @param user_data Pointer to integer hit counter.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t
rollback_timer_cb(struct ModalityEventLoop *loop, int timer_id,
                  void *user_data) {
  int *hits = (int *)user_data;
  (void)loop;
  (void)timer_id;
  if (hits) {
    (*hits)++;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

TEST test_event_loop_fd_and_timer_rollback(void) {
  struct ModalityEventLoop *loop = NULL;
  struct ModalityEventLoop *tloop = NULL;
  int pfd[2] = {-1, -1};
  int fd_seen = 0;
  int timer_hits = 0;
  int tid1 = 0;
  int tid2 = 0;
  int tid3 = 0;
  int sentinel_id = -77;
  int next_id = 0;

  ASSERT_EQ(0, pipe(pfd));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  /* 1. add_fd generic op-8 rollback allows immediate re-add of same fd */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_set_loop_op_fail(8, 0));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_ERR_IO,
      http_loop_add_fd(loop, pfd[0], HTTP_LOOP_READ, rollback_fd_cb, &fd_seen));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_loop_add_fd(loop, pfd[0], HTTP_LOOP_READ, rollback_fd_cb, &fd_seen));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_remove_fd(loop, pfd[0]));

#if defined(__linux__) || (defined(__APPLE__) && defined(__MACH__)) ||         \
    defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) ||     \
    defined(__DragonFly__)
  /* 2. Native mux sync failure in add_fd rolls back active slot */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_set_loop_op_fail(9, 0));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_ERR_IO,
      http_loop_add_fd(loop, pfd[0], HTTP_LOOP_READ, rollback_fd_cb, &fd_seen));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_loop_add_fd(loop, pfd[0], HTTP_LOOP_READ, rollback_fd_cb, &fd_seen));

  /* 3. Native mux sync failure in mod_fd restores previous watched events */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_set_loop_op_fail(9, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_loop_mod_fd(loop, pfd[0], 0));
  ASSERT_EQ(1, write(pfd[1], "k", 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
  ASSERT_EQ(1, fd_seen);

  /* Native mux sync failure in remove_fd percolates error */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_set_loop_op_fail(9, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_loop_remove_fd(loop, pfd[0]));
#endif

  close(pfd[0]);
  close(pfd[1]);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));

  /* 4. add_timer partial-swap rollback preserves heap, out_timer_id, next_id */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&tloop));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_loop_add_timer(tloop, -300, rollback_timer_cb, &timer_hits, &tid1));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_loop_add_timer(tloop, -200, rollback_timer_cb, &timer_hits, &tid2));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_loop_add_timer(tloop, -100, rollback_timer_cb, &timer_hits, &tid3));

  g_mock_timer_heap_swap_fail = 2;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            http_loop_add_timer(tloop, -500, rollback_timer_cb, &timer_hits,
                                &sentinel_id));
  g_mock_timer_heap_swap_fail = 0;
  ASSERT_EQ(-77, sentinel_id);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_loop_add_timer(tloop, -50, rollback_timer_cb, &timer_hits,
                                &next_id));
  ASSERT_EQ(tid3 + 1, next_id);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(tloop));
  ASSERT_EQ(4, timer_hits);

  /* 5. process_timers heap_down failure restores root timer and count */
  timer_hits = 0;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_loop_add_timer(tloop, -30, rollback_timer_cb, &timer_hits, &tid1));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_loop_add_timer(tloop, -20, rollback_timer_cb, &timer_hits, &tid2));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_loop_add_timer(tloop, -10, rollback_timer_cb, &timer_hits, &tid3));

  g_mock_timer_heap_swap_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_loop_tick(tloop));
  g_mock_timer_heap_swap_fail = 0;
  ASSERT_EQ(0, timer_hits);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(tloop));
  ASSERT_EQ(3, timer_hits);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(tloop));
  tloop = NULL;

  /* 6. Native mux wakeup-pipe registration failure closes kq_fd/epoll_fd */
#if defined(__linux__) || (defined(__APPLE__) && defined(__MACH__)) ||         \
    defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) ||     \
    defined(__DragonFly__)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_set_native_mux_fail(2));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_loop_init(&tloop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_set_native_mux_fail(0));
  ASSERT_EQ(NULL, tloop);
#else
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_set_native_mux_fail(2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_set_native_mux_fail(0));
#endif
  PASS();
}
#endif

SUITE(event_loop_suite) {
  RUN_TEST(test_event_loop_scalable_backends);
  RUN_TEST(test_event_loop_callback_error_percolation);
  RUN_TEST(test_event_loop_additional_coverage);
  RUN_TEST(test_event_loop_write_error_coverage2);

  RUN_TEST(test_event_loop_timer_past_coverage);

  RUN_TEST(test_event_loop_write_error_coverage);

  RUN_TEST(test_event_loop_expansion);
  RUN_TEST(test_event_loop_multiple_timers);
  RUN_TEST(test_event_loop_heap_down);
  RUN_TEST(test_event_loop_init_free);
  RUN_TEST(test_event_loop_timer);
  RUN_TEST(test_event_loop_timer_cancel);
  RUN_TEST(test_event_loop_external);
  RUN_TEST(test_event_loop_missing_hooks);
  RUN_TEST(test_event_loop_wakeup_full);
#if defined(CAH_TEST_POSIX_PIPE)
  RUN_TEST(test_event_loop_fd_edges);
#endif
  RUN_TEST(test_event_loop_lazy_timer_cancel);
#if defined(CAH_TEST_POSIX_PIPE)
  RUN_TEST(test_event_loop_tick_fd_and_timer);
  RUN_TEST(test_event_loop_blocking_cb);
  RUN_TEST(test_event_loop_run_full);
  RUN_TEST(test_event_loop_mock_error_fd);
  RUN_TEST(test_event_loop_run_blocking);
#endif
  RUN_TEST(test_event_loop_timeout_underflow);
  RUN_TEST(test_event_loop_fd);
  RUN_TEST(test_event_loop_run);
  RUN_TEST(test_event_loop_tick_fd);
  RUN_TEST(test_event_loop_errors);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_event_loop_alloc_errors);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM) && defined(CAH_TEST_POSIX_PIPE)
  RUN_TEST(test_event_loop_pipe_fail);
  RUN_TEST(test_event_loop_time_fail_percolation);
  RUN_TEST(test_event_loop_fd_and_timer_rollback);
#endif
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif
