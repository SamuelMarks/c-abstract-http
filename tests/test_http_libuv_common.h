/**
 * @file test_http_libuv_common.h
 * @brief Shared structures, external loop hooks, and request helpers for libuv
 * backend tests.
 */

#ifndef TEST_HTTP_LIBUV_COMMON_H
#define TEST_HTTP_LIBUV_COMMON_H

/* clang-format off */
#include <errno.h>
#include <greatest.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <c_abstract_http/http_libuv.h>
#include <c_abstract_http/http_types.h>
#include "abstract_http_test_helpers/mock_server.h"
#include "mock_alloc.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/**
 * @brief External event-loop add_timer hook assigning synthetic timer ID 77.
 * @param ctx External context.
 * @param timeout_ms Timeout in ms.
 * @param cb Timer callback.
 * @param user_data Callback context.
 * @param out_timer_id Output timer ID.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t
uv_test_ext_add_timer(void *ctx, long timeout_ms, http_timer_cb cb,
                      void *user_data, int *out_timer_id) {
  (void)ctx;
  (void)timeout_ms;
  (void)cb;
  (void)user_data;
  if (out_timer_id) {
    *out_timer_id = 77;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief External event-loop cancel_timer hook controlled by integer flag.
 * @param ctx Pointer to int fail flag.
 * @param timer_id Timer ID to cancel.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD static c_abstract_http_error_t
uv_test_ext_cancel_timer(void *ctx, int timer_id) {
  int *fail_cancel = (int *)ctx;
  (void)timer_id;
  return (fail_cancel && *fail_cancel) ? C_ABSTRACT_HTTP_ERR_IO
                                       : C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief External event-loop wakeup no-op hook.
 * @param ctx External context.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t uv_test_ext_wakeup_ok(void *ctx) {
  (void)ctx;
  return C_ABSTRACT_HTTP_SUCCESS;
}

struct libuv_TestChunkState {
  /** @brief Documented */
  int call_count;
  /** @brief Documented */
  size_t total_bytes;
  /** @brief Documented */
  int abort_on_call;
};

struct libuv_TestUploadState {
  /** @brief Documented */
  const char *data;
  /** @brief Documented */
  size_t len;
  /** @brief Documented */
  size_t pos;
};

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_libuv_method_str(enum HttpMethod method,
                                      const char **out_str);
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_libuv_helpers(void);
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_set_libuv_helper_step(int step);
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_set_libuv_socks_reply(const unsigned char *data,
                                           size_t len, int send_eof);
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_set_libuv_pool_close_fail(int fail);
#endif

NO_DISCARD static c_abstract_http_error_t
libuv_mock_upload_cb_err(void *user_data, void *buf, size_t buf_len,
                         size_t *out_read) {
  if (user_data || buf || buf_len || out_read) {
    /* pass */
  }
  return C_ABSTRACT_HTTP_ERR_INVAL;
}

/**
 * @brief Helper to initialize request for testing.
 *
 * @param[out] req Request.
 * @param[in] port Port.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code otherwise.
 */
NO_DISCARD static c_abstract_http_error_t
setup_libuv_request(struct HttpRequest *req, int port) {
  c_abstract_http_error_t rc;
  char *_ast_strdup_0 = NULL;
  char url[64];

  rc = http_request_init(req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS)
    return rc;

#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(url, sizeof(url), "http://127.0.0.1:%d/test", port);
#else
  c89stringutils_snprintf(url, sizeof(url), "http://127.0.0.1:%d/test", port);
#endif

  rc = c_abstract_http_strdup(url, &_ast_strdup_0);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    {
      c_abstract_http_error_t free_rc = http_request_free(req);
      if (free_rc != C_ABSTRACT_HTTP_SUCCESS) {
        /* ignore */
      }
    }
    return rc;
  }
  req->url = _ast_strdup_0;
  return C_ABSTRACT_HTTP_SUCCESS;
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_LIBUV_COMMON_H */
