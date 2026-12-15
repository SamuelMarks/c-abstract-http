
#ifndef TEST_THREAD_POOL_H
#define TEST_THREAD_POOL_H

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* clang-format off */
#include <errno.h>
#include <greatest.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) || defined(__WIN32__) || defined(__WINDOWS__)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#elif defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
#include <dos.h>
#include <time.h>
#else
#if !defined(_MSC_VER)
#include <unistd.h>
#endif
#endif

#include <c_abstract_http/thread_pool.h>

#include "mock_alloc.h"
/* clang-format on */

#if defined(C_ABSTRACT_HTTP_TEST_OOM) && !defined(__EMSCRIPTEN__) &&           \
    !defined(_WIN32)
TEST test_thread_pool_init_lock_fail(void) {
  struct AbstractHttpThreadPool *pool = NULL;
  c_abstract_http_error_t rc;

  /* Fail on second thread so it locks and unlocks during cleanup */
  g_mock_pthread_fail = 2;
  g_mock_alloc_count = 1;
  /* Make lock fail during cleanup */
  g_mock_mutex_fail = 1;

  rc = abstract_http_thread_pool_init(&pool, 2);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  g_mock_pthread_fail = 2;
  g_mock_alloc_count = 1;
  g_mock_mutex_fail = 1;
  g_mock_cond_fail = 3;
  rc = abstract_http_thread_pool_init(&pool, 2);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  g_mock_pthread_fail = 0;
  g_mock_mutex_fail = 0;
  g_mock_cond_fail = 0;
  PASS();
}

TEST test_thread_pool_init_unlock_fail(void) {
  struct AbstractHttpThreadPool *pool = NULL;
  c_abstract_http_error_t rc;

  /* Fail on second thread so it locks and unlocks during cleanup */
  g_mock_pthread_fail = 2;
  g_mock_alloc_count = 1;
  /* Make unlock fail during cleanup */
  g_mock_mutex_fail = 2;

  rc = abstract_http_thread_pool_init(&pool, 2);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  g_mock_pthread_fail = 2;
  g_mock_alloc_count = 1;
  g_mock_mutex_fail = 2;
  g_mock_cond_fail = 3;
  rc = abstract_http_thread_pool_init(&pool, 2);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  g_mock_pthread_fail = 0;
  g_mock_mutex_fail = 0;
  g_mock_cond_fail = 0;
  PASS();
}
#endif

NO_DISCARD extern c_abstract_http_error_t
abstract_http_thread_pool_test_set_stop(struct AbstractHttpThreadPool *pool);
NO_DISCARD extern c_abstract_http_error_t
abstract_http_thread_pool_test_inject_task(struct AbstractHttpThreadPool *pool);

static void sleep_ms(int ms) {
#if defined(_WIN32) || defined(__WIN32__) || defined(__WINDOWS__)
  Sleep((unsigned long)ms);
#elif defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
  if (ms > 0) {
    clock_t start_t = clock();
    clock_t wait_t =
        (clock_t)(((unsigned long)ms * (unsigned long)CLOCKS_PER_SEC + 999UL) /
                  1000UL);
    while ((clock_t)(clock() - start_t) < wait_t) {
    }
  }
#else
  usleep((unsigned int)ms * 1000U);
#endif
}

/** @brief Documented */
struct TestTaskData {
  /** @brief Documented */
  struct AbstractHttpMutex *lock;
  /** @brief Documented */
  int *counter;
};

NO_DISCARD static c_abstract_http_error_t test_task_cb(void *arg) {
  struct TestTaskData *data = (struct TestTaskData *)arg;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  if (!data) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  sleep_ms(5); /* Simulate work */
  rc = abstract_http_mutex_lock(data->lock);
  if (rc == C_ABSTRACT_HTTP_SUCCESS) {
    (*data->counter)++;
    rc = abstract_http_mutex_unlock(data->lock);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      LOG_DEBUG("test_task_cb: mutex unlock failed %d", (int)rc);
    }
  }
  free(data);
  return rc;
}

TEST test_thread_pool_execution(void) {
  struct AbstractHttpThreadPool *pool = NULL;
  struct AbstractHttpMutex *lock = NULL;
  int counter = 0;
  int i;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_mutex_init(&lock));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_init(&pool, 4));

  for (i = 0; i < 50; ++i) {
    struct TestTaskData *data =
        (struct TestTaskData *)malloc(sizeof(struct TestTaskData));
    data->lock = lock;
    data->counter = &counter;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_push(pool, test_task_cb, data));
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_free(pool));
  /* Blocks until all tasks complete */

  ASSERT_EQ(50, counter);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_mutex_free(lock));
  PASS();
}

TEST test_mutex_lock_unlock(void) {
  struct AbstractHttpMutex *lock = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_mutex_init(&lock));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_mutex_lock(lock));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_mutex_unlock(lock));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_mutex_free(lock));
  PASS();
}

TEST test_thread_pool_task_cb_branches(void) {
  struct TestTaskData *tdata = NULL;
  struct AbstractHttpMutex *lock = NULL;
  int counter = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, test_task_cb(NULL));

  tdata = (struct TestTaskData *)malloc(sizeof(struct TestTaskData));
  ASSERT(tdata != NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_mutex_init(&lock));
  tdata->lock = lock;
  tdata->counter = &counter;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  g_mock_mutex_fail = 2;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, test_task_cb(tdata));
  g_mock_mutex_fail = 0;
#else
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, test_task_cb(tdata));
#endif
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_mutex_free(lock));
  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_thread_pool_errors(void) {
  struct AbstractHttpMutex *lock = NULL;
  struct AbstractHttpCond *cond = NULL;
  struct AbstractHttpThreadPool *pool = NULL;
  struct AbstractHttpThreadPoolHooks hooks;

  memset(&hooks, 0, sizeof(hooks));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_mutex_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_mutex_lock(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_mutex_unlock(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_mutex_free(NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_cond_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_cond_wait(NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_mutex_init(&lock));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_cond_init(&cond));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_cond_wait(NULL, lock));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_cond_wait(cond, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_cond_signal(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_cond_broadcast(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_cond_free(NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_cond_signal(cond));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_cond_broadcast(cond));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_cond_free(cond));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_mutex_free(lock));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_thread_pool_init(NULL, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_thread_pool_init(&pool, 0));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_thread_pool_push(NULL, dummy_cb_thread, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_thread_pool_push(
                (struct AbstractHttpThreadPool *)(size_t)1, NULL, NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_thread_pool_init_external(NULL, &hooks));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_thread_pool_init_external(&pool, NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_free(NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_test_set_stop(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_thread_pool_test_inject_task(NULL));

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            abstract_http_thread_pool_init(&pool, 1));
  g_mock_alloc_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_init(&pool, 1));

  g_mock_pthread_fail = 3;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_thread_pool_test_set_stop(pool));
  g_mock_pthread_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_test_set_stop(pool));
  /* Wait for the thread to exit now that stop is set */
  sleep_ms(50);

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            abstract_http_thread_pool_test_inject_task(pool));
  g_mock_alloc_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_test_inject_task(pool));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_free(pool));

  PASS();
}

#endif
NO_DISCARD extern c_abstract_http_error_t dummy_cb_thread(void *arg);

TEST test_thread_pool_external(void) {
  struct AbstractHttpThreadPool *pool;
  struct AbstractHttpThreadPoolHooks hooks;
  memset(&hooks, 0, sizeof(hooks));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_init_external(&pool, &hooks));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP,
            abstract_http_thread_pool_push(pool, dummy_cb_thread, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_free(pool));
  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD extern c_abstract_http_error_t
abstract_http_thread_pool_test_worker(struct AbstractHttpThreadPool *pool);
NO_DISCARD extern c_abstract_http_error_t
abstract_http_thread_pool_test_clear_stop(struct AbstractHttpThreadPool *pool);
NO_DISCARD extern c_abstract_http_error_t
abstract_http_thread_pool_test_create_dummy(
    struct AbstractHttpThreadPool **out);

NO_DISCARD static c_abstract_http_error_t
dummy_hook_push(void *ctx, abstract_http_thread_task_cb cb, void *arg) {
  (void)ctx;
  (void)cb;
  (void)arg;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t dummy_failing_task_cb(void *arg) {
  (void)arg;
  return C_ABSTRACT_HTTP_ERR_IO;
}

TEST test_thread_pool_edge_cases(void) {
  struct AbstractHttpThreadPool *pool;
  struct AbstractHttpThreadPoolHooks hooks;
  memset(&hooks, 0, sizeof(hooks));

  /* 470: pool == NULL */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_thread_pool_init_external(NULL, &hooks));

  /* 498: test hook push */
  memset(&hooks, 0, sizeof(hooks));
  hooks.push = dummy_hook_push;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_init_external(&pool, &hooks));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_push(pool, dummy_cb_thread, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_free(pool));

  /* 516-519: push when stopped */
  /* and 563-565: tasks left in queue */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_init(&pool, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_test_set_stop(pool));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_thread_pool_push(pool, dummy_cb_thread, NULL));

  /* Stop the pool first, let it join threads, THEN inject task to test cleanup
   */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_free(pool));

  /* Test push and free failure branches using g_mock_mutex_fail and
   * g_mock_cond_fail */
  {
    struct AbstractHttpThreadPool *test_pool = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_test_create_dummy(&test_pool));

    /* push: mutex_lock fail */
    g_mock_mutex_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_thread_pool_push(test_pool, dummy_cb_thread, NULL));
    g_mock_mutex_fail = 0;

    /* push: mutex_lock fail type 3 (fails on NEXT call) */
    g_mock_mutex_fail = 3;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_push(test_pool, dummy_cb_thread, NULL));
    g_mock_mutex_fail = 0;

    /* push: cond_signal fail */
    g_mock_cond_fail = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_thread_pool_push(test_pool, dummy_cb_thread, NULL));
    g_mock_cond_fail = 0;

    /* push: cond_signal fail type 4 (fails on NEXT call) */
    g_mock_cond_fail = 4;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_push(test_pool, dummy_cb_thread, NULL));
    g_mock_cond_fail = 0;

    /* push: unlock fail after signal */
    g_mock_mutex_fail = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_thread_pool_push(test_pool, dummy_cb_thread, NULL));
    g_mock_mutex_fail = 0;

    /* push: unlock fail type 4 (fails on NEXT call) */
    g_mock_mutex_fail = 4;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_push(test_pool, dummy_cb_thread, NULL));
    g_mock_mutex_fail = 0;

    /* test_set_stop: unlock fail */
    g_mock_mutex_fail = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_thread_pool_test_set_stop(test_pool));
    g_mock_mutex_fail = 0;

    /* stop the pool */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_test_set_stop(test_pool));

    /* push when stopped: unlock fail */
    g_mock_mutex_fail = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_thread_pool_push(test_pool, dummy_cb_thread, NULL));
    g_mock_mutex_fail = 0;

    /* free: mutex_lock fail (completes full single-call teardown) */
    g_mock_mutex_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_thread_pool_free(test_pool));
    g_mock_mutex_fail = 0;
    test_pool = NULL;

    /* free: cond_broadcast fail */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_test_create_dummy(&test_pool));
    g_mock_cond_fail = 3;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_thread_pool_free(test_pool));
    g_mock_cond_fail = 0;
    test_pool = NULL;

    /* free: unlock fail after broadcast */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_test_create_dummy(&test_pool));
    g_mock_mutex_fail = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_thread_pool_free(test_pool));
    g_mock_mutex_fail = 0;
    test_pool = NULL;

    /* free successfully */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_test_create_dummy(&test_pool));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_free(test_pool));
  }

  /* Test worker_thread branches via dummy pool */
  {
    struct AbstractHttpThreadPool *dummy_pool = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_thread_pool_test_create_dummy(NULL));

    /* dummy create alloc fail */
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
              abstract_http_thread_pool_test_create_dummy(&dummy_pool));
    g_mock_alloc_fail = 0;

#if !defined(_WIN32)
    /* dummy create mutex_init fail */
    g_mock_pthread_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_thread_pool_test_create_dummy(&dummy_pool));
    g_mock_pthread_fail = 0;
#endif

    /* dummy create cond_init fail */
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
              abstract_http_thread_pool_test_create_dummy(&dummy_pool));
    g_mock_alloc_fail = 0;

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_test_clear_stop(NULL));

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_test_create_dummy(&dummy_pool));

    /* Case 1: worker_thread mutex_lock fail */
    g_mock_mutex_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_thread_pool_test_worker(dummy_pool));
    g_mock_mutex_fail = 0;

    /* Case 2: worker_thread cond_wait fail */
    g_mock_cond_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_thread_pool_test_worker(dummy_pool));
    g_mock_cond_fail = 0;

    /* Case 3: worker_thread cond_wait fail + unlock fail */
    g_mock_cond_fail = 1;
    g_mock_mutex_fail = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_thread_pool_test_worker(dummy_pool));
    g_mock_cond_fail = 0;
    g_mock_mutex_fail = 0;

    /* Case 4: pool->stop == 1 + unlock fail */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_test_set_stop(dummy_pool));
    g_mock_mutex_fail = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_thread_pool_test_worker(dummy_pool));
    g_mock_mutex_fail = 0;

    /* Case 5: task popped + unlock fail (succeeding & failing callbacks) */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_test_clear_stop(dummy_pool));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_test_inject_task(dummy_pool));
    g_mock_mutex_fail = 2;
    g_mock_cond_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_thread_pool_test_worker(dummy_pool));
    g_mock_mutex_fail = 0;
    g_mock_cond_fail = 0;

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_push(dummy_pool, dummy_failing_task_cb,
                                             NULL));
    g_mock_mutex_fail = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_thread_pool_test_worker(dummy_pool));
    g_mock_mutex_fail = 0;

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_free(dummy_pool));
  }

  PASS();
}

#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM) && !defined(__EMSCRIPTEN__)
TEST test_thread_pool_pthread_create_failures(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct AbstractHttpThreadPool *pool = NULL;

#if !defined(_WIN32)
  /* Fail on first thread */
  g_mock_alloc_fail = 0;
  g_mock_pthread_fail = 2;
  g_mock_alloc_count = 0;
  rc = abstract_http_thread_pool_init(&pool, 2);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  /* Fail on second thread */
  g_mock_pthread_fail = 2;
  g_mock_alloc_count = 1;
  rc = abstract_http_thread_pool_init(&pool, 2);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  /* Fail on third thread, broadcast fails and both joins fail */
  g_mock_pthread_fail = 6;
  g_mock_cond_fail = 3;
  g_mock_alloc_count = 2;
  rc = abstract_http_thread_pool_init(&pool, 3);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  g_mock_pthread_fail = 0;
  g_mock_cond_fail = 0;

  /* Free with join failure across 2 threads */
  rc = abstract_http_thread_pool_init(&pool, 2);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  g_mock_pthread_fail = 3;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, abstract_http_thread_pool_free(pool));
  g_mock_pthread_fail = 0;
#endif

  /* also test external init failure */
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  {
    struct AbstractHttpThreadPoolHooks hooks;
    memset(&hooks, 0, sizeof(hooks));
    rc = abstract_http_thread_pool_init_external(&pool, &hooks);
  }
  {
    int rc_test_tmp = rc;
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }

  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM) && !defined(__EMSCRIPTEN__)
TEST test_thread_pool_pthread_failures(void) {
#if !defined(_WIN32)
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct AbstractHttpMutex *lock = NULL;
  struct AbstractHttpCond *cond = NULL;

  g_mock_pthread_fail = 1;
  rc = abstract_http_mutex_init(&lock);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  ASSERT_EQ(NULL, lock);

  rc = abstract_http_cond_init(&cond);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  ASSERT_EQ(NULL, cond);

  g_mock_pthread_fail = 0;
#endif

  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM) && !defined(__EMSCRIPTEN__)
TEST test_thread_pool_fallback_paths(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct AbstractHttpThreadPool *pool = NULL;
  struct AbstractHttpMutex *lock = NULL;
  struct AbstractHttpCond *cond = NULL;

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  rc = abstract_http_mutex_init(&lock);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  ASSERT_EQ(NULL, lock);

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  rc = abstract_http_cond_init(&cond);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  ASSERT_EQ(NULL, cond);

  g_mock_alloc_fail = 1;
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1;
  rc = abstract_http_thread_pool_init(&pool, 1);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 2;
  rc = abstract_http_thread_pool_init(&pool, 1);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 3;
  rc = abstract_http_thread_pool_init(&pool, 1);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 3;
  g_mock_mutex_free_fail = 1;
  rc = abstract_http_thread_pool_init(&pool, 1);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  g_mock_alloc_fail = 0;
  g_mock_mutex_free_fail = 0;

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 2;
  g_mock_mutex_free_fail = 1;
  rc = abstract_http_thread_pool_test_create_dummy(&pool);
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_IO, rc, "%d");
  g_mock_alloc_fail = 0;
  g_mock_mutex_free_fail = 0;

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 2;
  rc = abstract_http_thread_pool_test_create_dummy(&pool);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  g_mock_alloc_fail = 0;

#if !defined(_WIN32)
  g_mock_pthread_fail = 2;
  g_mock_alloc_count = 0;
  g_mock_cond_free_fail = 1;
  rc = abstract_http_thread_pool_init(&pool, 1);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  g_mock_cond_free_fail = 0;
  g_mock_pthread_fail = 0;

  g_mock_pthread_fail = 2;
  g_mock_alloc_count = 0;
  g_mock_mutex_free_fail = 1;
  rc = abstract_http_thread_pool_init(&pool, 1);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  g_mock_mutex_free_fail = 0;
  g_mock_pthread_fail = 0;
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_init(&pool, 1));
  g_mock_cond_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, abstract_http_thread_pool_free(pool));
  g_mock_cond_free_fail = 0;
  /* Instead of trying to recover the partially freed pool, just leak it for the
   * test */

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_init(&pool, 1));
  g_mock_mutex_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, abstract_http_thread_pool_free(pool));
  g_mock_mutex_free_fail = 0;
  /* Instead of trying to recover the partially freed pool, just leak it for the
   * test */

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 3;
  rc = abstract_http_thread_pool_init(&pool, 1);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);

  g_mock_alloc_fail = 0;
  rc = abstract_http_thread_pool_init(&pool, 1);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  rc = abstract_http_thread_pool_push(pool, test_task_cb, NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  g_mock_alloc_fail = 0;

  /* Combined cond_signal + mutex_unlock failure in push */
  g_mock_cond_fail = 2;
  g_mock_mutex_fail = 2;
  rc = abstract_http_thread_pool_push(pool, test_task_cb, NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  g_mock_cond_fail = 0;
  g_mock_mutex_fail = 0;

  /* Combined cond_broadcast + mutex_unlock failure in free (tears down in one
   * call) */
  g_mock_cond_fail = 3;
  g_mock_mutex_fail = 2;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, abstract_http_thread_pool_free(pool));
  g_mock_cond_fail = 0;
  g_mock_mutex_fail = 0;

  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Context for tracking task rollback in dummy thread pool tests. */
struct RollbackTaskArg {
  /** @brief Accumulator pointer updated when callback runs. */
  int *acc;
  /** @brief Delta added to accumulator. */
  int delta;
};

/**
 * @brief Callback adding delta to accumulator for push rollback verification.
 * @param arg Pointer to struct RollbackTaskArg.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t rollback_track_cb(void *arg) {
  struct RollbackTaskArg *r = (struct RollbackTaskArg *)arg;
  if (r && r->acc) {
    *(r->acc) += r->delta;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

TEST test_thread_pool_push_rollback_and_inject(void) {
  struct AbstractHttpThreadPool *pool = NULL;
  int acc = 0;
  struct RollbackTaskArg a1;
  struct RollbackTaskArg a2;
  struct RollbackTaskArg a3;

  a1.acc = &acc;
  a1.delta = 10;
  a2.acc = &acc;
  a2.delta = 100;
  a3.acc = &acc;
  a3.delta = 1000;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_test_create_dummy(&pool));

  /* 1. Empty queue (prev_tail == NULL) signal failure unlinks head & tail */
  g_mock_cond_fail = 2;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            abstract_http_thread_pool_push(pool, rollback_track_cb, &a1));
  g_mock_cond_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_test_set_stop(pool));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_test_worker(pool));
  ASSERT_EQ(0, acc);

  /* 2. Non-empty queue (prev_tail != NULL) signal failure restores tail */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_test_clear_stop(pool));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_push(pool, rollback_track_cb, &a1));

  g_mock_cond_fail = 2;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            abstract_http_thread_pool_push(pool, rollback_track_cb, &a2));
  g_mock_cond_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_push(pool, rollback_track_cb, &a3));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_test_set_stop(pool));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_test_worker(pool));
  ASSERT_EQ(1010, acc);

  /* 3. Inject twice on empty queue to exercise both !pool->tail branches */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_test_inject_task(pool));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_test_inject_task(pool));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_free(pool));
  PASS();
}
#endif

SUITE(thread_pool_suite) {
  RUN_TEST(test_thread_pool_external);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_thread_pool_errors);
#endif
  RUN_TEST(test_mutex_lock_unlock);
  RUN_TEST(test_thread_pool_execution);
  RUN_TEST(test_thread_pool_task_cb_branches);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_thread_pool_edge_cases);
  RUN_TEST(test_thread_pool_push_rollback_and_inject);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM) && !defined(__EMSCRIPTEN__)
  RUN_TEST(test_thread_pool_pthread_create_failures);
#if !defined(_WIN32)
  RUN_TEST(test_thread_pool_init_unlock_fail);
  RUN_TEST(test_thread_pool_init_lock_fail);
#endif
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM) && !defined(__EMSCRIPTEN__)
  RUN_TEST(test_thread_pool_pthread_failures);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM) && !defined(__EMSCRIPTEN__) &&           \
    !defined(__EMSCRIPTEN__)
  RUN_TEST(test_thread_pool_fallback_paths);
#endif
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif
