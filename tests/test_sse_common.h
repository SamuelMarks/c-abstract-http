/**
 * @file test_sse_common.h
 * @brief Shared context and event callbacks for Server-Sent Events (SSE) unit
 * tests.
 */

#ifndef TEST_SSE_COMMON_H
#define TEST_SSE_COMMON_H

/* clang-format off */
#include "greatest.h"

#include "../include/c_abstract_http/http_sse.h"
#include "../include/c_abstract_http/thread_pool.h"
#include "../src/sse_internal.h"
#include "sse_config.h"
#include "mock_alloc.h"
#include <string.h>
#if defined(__linux__) || defined(__APPLE__)
#include <signal.h>
#endif
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Documented */
struct test_sse_ctx {
  /** @brief Documented */
  int error_code;
  /** @brief Documented */
  int close_called;
  /** @brief Documented */
  int event_count;
  /** @brief Documented */
  char last_id[256];
  /** @brief Documented */
  char last_event[256];
  /** @brief Documented */
  char last_data[16384];
};

NO_DISCARD static c_abstract_http_error_t
test_sse_on_event(const struct c_abstract_http_sse_event *ev, void *user_data) {
  struct test_sse_ctx *ctx = (struct test_sse_ctx *)user_data;
  ctx->event_count++;
  if (ev->id) {
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
    strncpy_s(ctx->last_id, sizeof(ctx->last_id), ev->id,
              sizeof(ctx->last_id) - 1);
#else
    strncpy(ctx->last_id, ev->id, sizeof(ctx->last_id) - 1);
#endif
  } else {
    ctx->last_id[0] = '\0';
  }
  if (ev->event) {
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
    strncpy_s(ctx->last_event, sizeof(ctx->last_event), ev->event,
              sizeof(ctx->last_event) - 1);
#else
    strncpy(ctx->last_event, ev->event, sizeof(ctx->last_event) - 1);
#endif
  } else {
    ctx->last_event[0] = '\0';
  }
  if (ev->data) {
    memcpy(ctx->last_data, ev->data, ev->data_len);
    ctx->last_data[ev->data_len] = '\0';
  } else {
    ctx->last_data[0] = '\0';
  }
  return 0;
}

NO_DISCARD static c_abstract_http_error_t test_sse_on_error(int error_code,
                                                            void *user_data) {
  struct test_sse_ctx *ctx = (struct test_sse_ctx *)user_data;
  ctx->error_code = error_code;
  return 0;
}

NO_DISCARD static c_abstract_http_error_t test_sse_on_close(void *user_data) {
  struct test_sse_ctx *ctx = (struct test_sse_ctx *)user_data;
  ctx->close_called = 1;
  return 0;
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_SSE_COMMON_H */
