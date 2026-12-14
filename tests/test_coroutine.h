
#ifndef TEST_COROUTINE_H
#define TEST_COROUTINE_H

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* clang-format off */
#include <errno.h>
#include <greatest.h>
#include <stdlib.h>
#include <string.h>

#include <c_abstract_http/coroutine.h>
#include "mock_alloc.h"
/* clang-format on */

/** @brief Documented */
struct CoroutineTestState {
  /** @brief Documented */
  int counter;
};

NO_DISCARD static c_abstract_http_error_t test_co_cb(void *arg) {
  struct CoroutineTestState *state = (struct CoroutineTestState *)arg;
  c_abstract_http_error_t rc;
  state->counter++;
  rc = abstract_http_coroutine_yield();
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  state->counter++;
  rc = abstract_http_coroutine_yield();
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  state->counter++;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t test_co_cb_fail(void *arg) {
  struct CoroutineTestState *state = (struct CoroutineTestState *)arg;
  c_abstract_http_error_t rc;
  state->counter++;
  rc = abstract_http_coroutine_yield();
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  state->counter++;
  return C_ABSTRACT_HTTP_ERR_IO;
}

TEST test_coroutine_execution(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct AbstractHttpCoroutine *co = NULL;
  struct CoroutineTestState state;
  state.counter = 0;

  rc = abstract_http_coroutine_init(&co, 0, test_co_cb, &state);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  ASSERT_EQ(0, state.counter);
  {
    int is_done = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_coroutine_is_done(co, &is_done));
    ASSERT_EQ(0, is_done);
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_resume(co));
  ASSERT_EQ(1, state.counter);
  {
    int is_done = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_coroutine_is_done(co, &is_done));
    ASSERT_EQ(0, is_done);
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_resume(co));
  ASSERT_EQ(2, state.counter);
  {
    int is_done = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_coroutine_is_done(co, &is_done));
    ASSERT_EQ(0, is_done);
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_resume(co));
  ASSERT_EQ(3, state.counter);
  {
    int is_done = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_coroutine_is_done(co, &is_done));
    ASSERT_EQ(1, is_done);
  }

  /* Calling resume on a finished coroutine should return an error */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_coroutine_resume(co));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_free(co));

  /* Test coroutine body returning non-zero error percolated via resume */
  co = NULL;
  state.counter = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_coroutine_init(&co, 65536, test_co_cb_fail, &state));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_resume(co));
  ASSERT_EQ(1, state.counter);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, abstract_http_coroutine_resume(co));
  ASSERT_EQ(2, state.counter);
  {
    int is_done = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_coroutine_is_done(co, &is_done));
    ASSERT_EQ(1, is_done);
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_free(co));

  /* Regression check: yielding outside any active coroutine after resuming and
   * freeing prior coroutines must return C_ABSTRACT_HTTP_ERR_INVAL rather than
   * dereferencing a dangling thread-local coroutine pointer. */
  {
    void *churn = malloc(2048);
    if (churn) {
      memset(churn, 0xA5, 2048);
      free(churn);
    }
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_coroutine_yield());
  }

  PASS();
}

NO_DISCARD static c_abstract_http_error_t dummy_coroutine_cb(void *arg) {
  if (arg) {
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

static int g_mock_yield_fail_after_first = 0;
NO_DISCARD static c_abstract_http_error_t mock_co_yield_fail_after_first(void) {
  if (g_mock_yield_fail_after_first++ > 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

TEST test_coroutine_errors(void) {
  struct AbstractHttpCoroutine *co = NULL;
  c_abstract_http_error_t rc = abstract_http_coroutine_init(&co, 0, NULL, NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, rc);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_coroutine_init(NULL, 1024, dummy_coroutine_cb, NULL));

  /* Test stack_size == 0 (use 65536 to avoid Wine CreateFiber(0) bug) */
  rc = abstract_http_coroutine_init(&co, 65536, dummy_coroutine_cb, NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_free(co));
  co = NULL;

  /* Test stack_size != 0 */
  rc = abstract_http_coroutine_init(&co, 2048, dummy_coroutine_cb, NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_free(co));
  co = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_coroutine_resume(co));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_coroutine_yield());
  {
    int is_done = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_coroutine_is_done(co, &is_done));
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_free(co));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, dummy_coroutine_cb(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_set_hooks(NULL));

  {
    struct CoroutineTestState direct_state;
    direct_state.counter = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, test_co_cb(&direct_state));
    ASSERT_EQ(1, direct_state.counter);
    direct_state.counter = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, test_co_cb_fail(&direct_state));
    ASSERT_EQ(1, direct_state.counter);
  }

  {
    struct AbstractHttpCoroutineHooks hooks;
    struct CoroutineTestState direct_state;
    memset(&hooks, 0, sizeof(hooks));
    g_mock_yield_fail_after_first = 0;
    hooks.yield = mock_co_yield_fail_after_first;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_coroutine_set_hooks(&hooks));
    direct_state.counter = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, test_co_cb(&direct_state));
    ASSERT_EQ(2, direct_state.counter);

    {
      struct AbstractHttpCoroutineHooks z;
      memset(&z, 0, sizeof(z));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_set_hooks(&z));
    }
  }

  PASS();
}

NO_DISCARD static c_abstract_http_error_t
mock_co_init(struct AbstractHttpCoroutine **co, size_t stack_size,
             abstract_http_coroutine_cb cb, void *arg) {
  static void *dummy = NULL;
  if (stack_size || cb || arg) {
  }
  if (co)
    *co = (struct AbstractHttpCoroutine *)(void *)&dummy;
  return C_ABSTRACT_HTTP_SUCCESS;
}
NO_DISCARD static c_abstract_http_error_t
mock_co_free(struct AbstractHttpCoroutine *co) {
  if (co) {
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
NO_DISCARD static c_abstract_http_error_t
mock_co_free_fail(struct AbstractHttpCoroutine *co) {
  if (co) {
  }
  return C_ABSTRACT_HTTP_ERR_IO;
}
NO_DISCARD static c_abstract_http_error_t
mock_co_resume(struct AbstractHttpCoroutine *co) {
  if (co) {
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
NO_DISCARD static c_abstract_http_error_t mock_co_yield(void) {
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
mock_co_is_done(const struct AbstractHttpCoroutine *co, int *out_is_done) {
  printf("mock_co_is_done CALLED\n");
  if (!co || !out_is_done)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  *out_is_done = 1;
  return C_ABSTRACT_HTTP_SUCCESS;
}

TEST test_coroutine_hooks(void) {
  struct AbstractHttpCoroutineHooks hooks;
  struct AbstractHttpCoroutine *co = NULL;

  hooks.init = mock_co_init;
  hooks.free = mock_co_free;
  hooks.resume = mock_co_resume;
  hooks.yield = mock_co_yield;
  hooks.is_done = mock_co_is_done;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_set_hooks(&hooks));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_coroutine_init(&co, 0, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_resume(co));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_yield());
  {
    int is_done = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_coroutine_is_done(co, &is_done));
    ASSERT_EQ(1, is_done);
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_coroutine_is_done(NULL, &is_done));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_coroutine_is_done(co, NULL));
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_free(co));

  hooks.free = mock_co_free_fail;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_set_hooks(&hooks));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, abstract_http_coroutine_free(co));

  {
    struct AbstractHttpCoroutineHooks z;
    memset(&z, 0, sizeof(z));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_set_hooks(&z));
  }

  {
    struct AbstractHttpCoroutine *test_co = NULL;
    int is_done = 0;
    ASSERT_EQ(
        C_ABSTRACT_HTTP_SUCCESS,
        abstract_http_coroutine_init(&test_co, 0, dummy_coroutine_cb, NULL));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_coroutine_is_done(test_co, NULL));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_coroutine_is_done(NULL, &is_done));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_free(test_co));
  }

  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)

#if defined(EMSCRIPTEN) || defined(__EMSCRIPTEN__)
#define ABSTRACT_HTTP_NO_UCONTEXT 1
#endif
#if defined(__APPLE__) && defined(__MACH__)
#define ABSTRACT_HTTP_NO_UCONTEXT 1
#elif defined(__linux__) && !defined(__GLIBC__)
#define ABSTRACT_HTTP_NO_UCONTEXT 1
#endif

#if !defined(_WIN32) && !defined(__WIN32__) && !defined(__WINDOWS__) &&        \
    !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS) &&               \
    defined(ABSTRACT_HTTP_NO_UCONTEXT)
TEST test_coroutine_pthread_create_fail(void) {
  struct AbstractHttpCoroutine *co = NULL;
  c_abstract_http_error_t rc;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_coroutine_init(&co, 0, dummy_coroutine_cb, NULL));

  g_mock_pthread_fail = 1;
  rc = abstract_http_coroutine_resume(co);
  g_mock_pthread_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_free(co));
  PASS();
}
#endif

#if !defined(_WIN32) && !defined(__WIN32__) && !defined(__WINDOWS__)
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_coroutine_reset_fallback(void);

TEST test_coroutine_fallback_paths(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct AbstractHttpCoroutine *co = NULL;

  struct CoroutineTestState state;
  state.counter = 0;

#if defined(ABSTRACT_HTTP_NO_UCONTEXT) && !defined(_WIN32)
  /* coverage for init_fallback_key failure in coroutine_init and
   * coroutine_yield */
  {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_test_coroutine_reset_fallback());

    g_mock_pthread_fail = 1;
    /* Invalid args must fail with ERR_INVAL before init_fallback_key() runs */
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_coroutine_init(NULL, 0, dummy_coroutine_cb, NULL));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_coroutine_init(&co, 0, NULL, NULL));

    rc = abstract_http_coroutine_init(&co, 0, dummy_coroutine_cb, NULL);
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
    ASSERT_EQ(NULL, co);

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_test_coroutine_reset_fallback());

    rc = abstract_http_coroutine_yield();
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
    g_mock_pthread_fail = 0;

    /* Ensure fallback key is initialized, then test mutex/cond init rollbacks
     */
    rc = abstract_http_coroutine_init(&co, 0, dummy_coroutine_cb, NULL);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_free(co));
    co = NULL;

    /* 1. pthread_mutex_init failure */
    g_mock_pthread_fail = 1;
    rc = abstract_http_coroutine_init(&co, 0, dummy_coroutine_cb, NULL);
    g_mock_pthread_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
    ASSERT_EQ(NULL, co);

    /* 2. First pthread_cond_init (cond_resume) failure -> destroys mutex */
    g_mock_pthread_fail = 4;
    rc = abstract_http_coroutine_init(&co, 0, dummy_coroutine_cb, NULL);
    g_mock_pthread_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
    ASSERT_EQ(NULL, co);

    /* 3. Second pthread_cond_init (cond_yield) failure -> destroys cond_resume
     * & mutex */
    g_mock_pthread_fail = 5;
    rc = abstract_http_coroutine_init(&co, 0, dummy_coroutine_cb, NULL);
    g_mock_pthread_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
    ASSERT_EQ(NULL, co);
  }
#endif

  /* coverage for C_ABSTRACT_HTTP_ERR_NOMEM */
  g_mock_alloc_count = 0;
  g_mock_alloc_fail = 1;
  rc = abstract_http_coroutine_init(&co, 0, test_co_cb, &state);
  g_mock_alloc_fail = 0;
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc, "%d");

  /* coverage for free while running */
  rc = abstract_http_coroutine_init(&co, 0, test_co_cb, &state);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  /* We start it, let it yield, then free it */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_resume(co));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_free(co));

  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_coroutine_edge_cases(void) {
  struct AbstractHttpCoroutine *co = NULL;

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1;
  /* Need a valid callback so we don't hit C_ABSTRACT_HTTP_ERR_INVAL at line 267
   */
#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__EMSCRIPTEN__) &&     \
    !defined(ABSTRACT_HTTP_NO_UCONTEXT)
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            abstract_http_coroutine_init(
                &co, 0, (abstract_http_coroutine_cb)(size_t)1, NULL));
#else
  {
    int edge_rc =

        abstract_http_coroutine_init(
            &co, 65536, (abstract_http_coroutine_cb)(size_t)1, NULL);
    if (edge_rc == 0)
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_coroutine_free(co));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, edge_rc);
  }
#endif
  g_mock_alloc_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_coroutine_yield());

  PASS();
}
#endif
#endif /* C_ABSTRACT_HTTP_TEST_OOM */

SUITE(coroutine_suite) {

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_coroutine_edge_cases);
#endif

  RUN_TEST(test_coroutine_errors);
  RUN_TEST(test_coroutine_execution);
  RUN_TEST(test_coroutine_hooks);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
#if !defined(_WIN32) && !defined(__WIN32__) && !defined(__WINDOWS__)
  RUN_TEST(test_coroutine_fallback_paths);
#endif
#if !defined(_WIN32) && !defined(__WIN32__) && !defined(__WINDOWS__) &&        \
    !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS) &&               \
    defined(ABSTRACT_HTTP_NO_UCONTEXT)
  RUN_TEST(test_coroutine_pthread_create_fail);
#endif

#endif
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif
