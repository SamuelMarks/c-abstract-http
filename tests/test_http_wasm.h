/**
 * @file test_http_wasm.h
 * @brief Unit and integration tests for the wasm backend.
 *
 * @author Samuel Marks
 */

#ifndef TEST_HTTP_WASM_H
#define TEST_HTTP_WASM_H

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* clang-format off */
#include <errno.h>
#include <greatest.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <c_abstract_http/event_loop.h>
#include <c_abstract_http/http_types.h>
#include <c_abstract_http/http_wasm.h>
#include "mock_alloc.h"
/* clang-format on */

/**
 * @brief Helper callback for streaming request read_chunk.
 *
 * @param[in] user_data User context pointer (cast to int *).
 * @param[out] buf Destination buffer.
 * @param[in] max_len Maximum bytes to copy.
 * @param[out] out_read Number of bytes copied.
 * @return 0 on success.
 */
NO_DISCARD static c_abstract_http_error_t
wasm_mock_read_chunk(void *user_data, void *buf, size_t max_len,
                     size_t *out_read) {
  int *called = (int *)user_data;
  if (*called == 0) {
    size_t to_copy = max_len < 10 ? max_len : 10;
    memcpy(buf, "0123456789", to_copy);
    *out_read = to_copy;
    *called = 1;
  } else {
    *out_read = 0;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Helper callback for streaming response on_chunk success.
 *
 * @param[in] user_data User context pointer.
 * @param[in] data Received chunk bytes.
 * @param[in] len Length of received chunk.
 * @return 0 on success.
 */
NO_DISCARD static c_abstract_http_error_t
wasm_mock_on_chunk_success(void *user_data, const void *data, size_t len) {
  if (user_data || data || len) {
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Helper callback for streaming response on_chunk failure.
 *
 * @param[in] user_data User context pointer.
 * @param[in] data Received chunk bytes.
 * @param[in] len Length of received chunk.
 * @return Non-zero error code.
 */
NO_DISCARD static c_abstract_http_error_t
wasm_mock_on_chunk_fail(void *user_data, const void *data, size_t len) {
  if (user_data || data || len) {
  }
  return C_ABSTRACT_HTTP_ERR_INVAL;
}

/**
 * @brief Helper callback for streaming request read_chunk failure.
 *
 * @param[in] user_data User context pointer.
 * @param[out] buf Destination buffer.
 * @param[in] max_len Maximum bytes to copy.
 * @param[out] out_read Number of bytes copied.
 * @return Non-zero error code.
 */
NO_DISCARD static c_abstract_http_error_t
wasm_mock_read_chunk_fail(void *user_data, void *buf, size_t max_len,
                          size_t *out_read) {
  if (user_data || buf || max_len || out_read) {
  }
  return C_ABSTRACT_HTTP_ERR_INVAL;
}

/**
 * @brief Helper callback for streaming request read_chunk that triggers buffer
 * reallocation.
 *
 * @param[in] user_data User context pointer (cast to int *).
 * @param[out] buf Destination buffer.
 * @param[in] max_len Maximum bytes to copy.
 * @param[out] out_read Number of bytes copied.
 * @return 0 on success.
 */
NO_DISCARD static c_abstract_http_error_t
wasm_mock_read_chunk_large(void *user_data, void *buf, size_t max_len,
                           size_t *out_read) {
  int *called = (int *)user_data;
  if (*called < 3) {
    size_t to_copy = max_len < 10 ? max_len : 10;
    memset(buf, 'A', to_copy);
    *out_read = to_copy;
    (*called)++;
  } else {
    *out_read = 0;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Test wasm global environment lifecycle.
 *
 * @return GREATEST_TEST_RES_PASS on success.
 */
TEST test_wasm_global_lifecycle(void) {
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_cleanup());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_cleanup());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_cleanup());
  PASS();
}

/**
 * @brief Test wasm context lifecycle and allocation failures.
 *
 * @return GREATEST_TEST_RES_PASS on success.
 */
TEST test_wasm_context_lifecycle(void) {
  struct HttpTransportContext *ctx;
  ctx = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_init());

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_wasm_context_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_init(&ctx));
  ASSERT(ctx != NULL);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_free(NULL));

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  g_mock_wasm_config_init_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_wasm_context_init(&ctx));
  g_mock_wasm_config_init_fail = 0;

  g_mock_alloc_count = 0;
  g_mock_alloc_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_wasm_context_init(&ctx));
  g_mock_alloc_fail = 0;
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_cleanup());
  PASS();
}

/**
 * @brief Test wasm configuration application.
 *
 * @return GREATEST_TEST_RES_PASS on success.
 */
TEST test_wasm_config_application(void) {
  struct HttpTransportContext *ctx;
  struct HttpConfig config;
  ctx = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_wasm_config_apply(NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_wasm_config_apply(ctx, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_wasm_config_apply(NULL, &config));

  config.timeout_ms = 500;
  config.verify_peer = 0;
  config.follow_redirects = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_config_apply(ctx, &config));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_cleanup());
  PASS();
}

/**
 * @brief Test input validation for http_wasm_send.
 *
 * @return GREATEST_TEST_RES_PASS on success.
 */
TEST test_wasm_send_validation(void) {
  struct HttpTransportContext *ctx;
  struct HttpResponse *res;
  struct HttpRequest req;
  ctx = NULL;
  res = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_wasm_send(NULL, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_wasm_send(ctx, NULL, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_wasm_send(ctx, &req, NULL));

  /* Multipart not flattened check */
  req.parts.count = 1;
  req.body = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_wasm_send(ctx, &req, &res));

  /* Multipart flattened check */
  {
    char *b = (char *)malloc(8);
    ASSERT(b != NULL);
    memcpy(b, "content", 8);
    req.body = b;
    req.body_len = 7;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_send(ctx, &req, &res));
    if (res) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
      free(res);
      res = NULL;
    }
  }
  req.parts.count = 0;

  /* Invalid method */
  req.method = (enum HttpMethod)999;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_wasm_send(ctx, &req, &res));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_cleanup());
  PASS();
}

/**
 * @brief Test sending various HTTP methods using wasm.
 *
 * @return GREATEST_TEST_RES_PASS on success.
 */
TEST test_wasm_send_methods(void) {
  struct HttpTransportContext *ctx;
  struct HttpResponse *res;
  struct HttpRequest req;
  enum HttpMethod methods[7];
  size_t i;
  char *_ast_strdup_0;
  ctx = NULL;
  res = NULL;
  _ast_strdup_0 = NULL;

  methods[0] = HTTP_GET;
  methods[1] = HTTP_POST;
  methods[2] = HTTP_PUT;
  methods[3] = HTTP_DELETE;
  methods[4] = HTTP_HEAD;
  methods[5] = HTTP_OPTIONS;
  methods[6] = HTTP_PATCH;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_init(&ctx));

  for (i = 0; i < 7; i++) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    req.method = methods[i];
    req.url =
        (c_abstract_http_mock_strdup("http://127.0.0.1/test", &_ast_strdup_0) ==
                 C_ABSTRACT_HTTP_SUCCESS
             ? _ast_strdup_0
             : NULL);

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_send(ctx, &req, &res));
    if (res) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
      free(res);
      res = NULL;
    }
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_cleanup());
  PASS();
}

/**
 * @brief Test sending requests with headers, body, and streaming chunks.
 *
 * @return GREATEST_TEST_RES_PASS on success.
 */
TEST test_wasm_send_headers_and_body(void) {
  struct HttpTransportContext *ctx;
  struct HttpConfig config;
  struct HttpResponse *res;
  struct HttpRequest req;
  char *_ast_strdup_0;
  int read_called;
  ctx = NULL;
  res = NULL;
  _ast_strdup_0 = NULL;
  read_called = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));
  config.timeout_ms = 1000;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_config_apply(ctx, &config));

  /* Request with headers and body */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url =
      (c_abstract_http_mock_strdup("http://127.0.0.1/post", &_ast_strdup_0) ==
               C_ABSTRACT_HTTP_SUCCESS
           ? _ast_strdup_0
           : NULL);
  req.method = HTTP_POST;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "Content-Type", "application/json"));
  {
    char *b = (char *)malloc(16);
    ASSERT(b != NULL);
    memcpy(b, "{\"key\":\"value\"}", 16);
    req.body = b;
    req.body_len = 15;
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_send(ctx, &req, &res));
  ASSERT(res != NULL);
  ASSERT_EQ(200, res->status_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* Request with read_chunk and on_chunk (success) */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url =
      (c_abstract_http_mock_strdup("http://127.0.0.1/chunk", &_ast_strdup_0) ==
               C_ABSTRACT_HTTP_SUCCESS
           ? _ast_strdup_0
           : NULL);
  req.read_chunk = wasm_mock_read_chunk;
  req.read_chunk_user_data = &read_called;
  req.on_chunk = wasm_mock_on_chunk_success;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_send(ctx, &req, &res));
  ASSERT(res != NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* Request with read_chunk_large causing buffer growth */
  read_called = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url =
      (c_abstract_http_mock_strdup("http://127.0.0.1/chunk_large",
                                   &_ast_strdup_0) == C_ABSTRACT_HTTP_SUCCESS
           ? _ast_strdup_0
           : NULL);
  req.expected_body_len = 10;
  req.read_chunk = wasm_mock_read_chunk_large;
  req.read_chunk_user_data = &read_called;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_send(ctx, &req, &res));
  ASSERT(res != NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* Request with read_chunk failure */
  read_called = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url =
      (c_abstract_http_mock_strdup("http://127.0.0.1/fail_read_chunk",
                                   &_ast_strdup_0) == C_ABSTRACT_HTTP_SUCCESS
           ? _ast_strdup_0
           : NULL);
  req.read_chunk = wasm_mock_read_chunk_fail;
  ASSERT_EQ(ECANCELED, http_wasm_send(ctx, &req, &res));
  ASSERT(res == NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* Request with on_chunk failure */
  read_called = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url =
      (c_abstract_http_mock_strdup("http://127.0.0.1/fail_chunk",
                                   &_ast_strdup_0) == C_ABSTRACT_HTTP_SUCCESS
           ? _ast_strdup_0
           : NULL);
  req.on_chunk = wasm_mock_on_chunk_fail;
  ASSERT_EQ(ECANCELED, http_wasm_send(ctx, &req, &res));
  ASSERT(res == NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_cleanup());
  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_wasm_helpers(void);
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_set_wasm_op_fail(int op, int countdown);

NO_DISCARD static c_abstract_http_error_t
wasm_mock_read_chunk_nomem(void *user_data, void *buf, size_t max_len,
                           size_t *out_read) {
  (void)user_data;
  (void)buf;
  (void)max_len;
  *out_read = 0;
  return C_ABSTRACT_HTTP_ERR_NOMEM;
}

NO_DISCARD static c_abstract_http_error_t
wasm_mock_on_chunk_nomem(void *user_data, const void *data, size_t len) {
  (void)user_data;
  (void)data;
  (void)len;
  return C_ABSTRACT_HTTP_ERR_NOMEM;
}
#endif

/**
 * @brief Test failure paths for http_wasm_send under OOM/simulated errors.
 *
 * @return GREATEST_TEST_RES_PASS on success.
 */
TEST test_wasm_send_failures(void) {
  struct HttpTransportContext *ctx;
  struct HttpResponse *res;
  struct HttpRequest req;
  char *_ast_strdup_0;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t rc;
  int read_called;
  struct HttpConfig cfg0;
#endif
  ctx = NULL;
  res = NULL;
  if (res) {
  }
  _ast_strdup_0 = NULL;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  read_called = 0;
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url =
      (c_abstract_http_mock_strdup("http://127.0.0.1/test", &_ast_strdup_0) ==
               C_ABSTRACT_HTTP_SUCCESS
           ? _ast_strdup_0
           : NULL);

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  /* Simulated fetch fail */
  g_mock_wasm_fetch_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_wasm_send(ctx, &req, &res));
  ASSERT(res == NULL);
  g_mock_wasm_fetch_fail = 0;

  /* Simulated fetch timeout */
  g_mock_wasm_fetch_timeout = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_TIMEOUT, http_wasm_send(ctx, &req, &res));
  ASSERT(res == NULL);
  g_mock_wasm_fetch_timeout = 0;

  /* Simulated http_response_init failure */
  g_mock_wasm_response_init_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_wasm_send(ctx, &req, &res));
  ASSERT(res == NULL);
  g_mock_wasm_response_init_fail = 0;

  /* Simulated calloc failure inside emscripten_fetch */
  g_mock_alloc_count = 0;
  g_mock_alloc_fail = 1;
  rc = http_wasm_send(ctx, &req, &res);
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  ASSERT(res == NULL);

  /* Simulated calloc failure for HttpResponse */
  g_mock_alloc_count = 2;
  g_mock_alloc_fail = 1;
  rc = http_wasm_send(ctx, &req, &res);
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  ASSERT(res == NULL);

  /* Simulated body malloc failure */
  g_mock_alloc_count = 3;
  g_mock_alloc_fail = 1;
  rc = http_wasm_send(ctx, &req, &res);
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  ASSERT(res == NULL);

  /* Headers add failure during response header parsing */
  g_mock_wasm_header_add_fail = 1;
  rc = http_wasm_send(ctx, &req, &res);
  g_mock_wasm_header_add_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  ASSERT(res == NULL);

  /* Headers allocation failure */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "X-Fail", "Value"));
  g_mock_alloc_count = 0;
  g_mock_alloc_fail = 1;
  rc = http_wasm_send(ctx, &req, &res);
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  ASSERT(res == NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_free(&req.headers));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_init(&req.headers));

  /* Body buffer allocation failure */
  req.read_chunk = wasm_mock_read_chunk;
  g_mock_alloc_count = 0;
  g_mock_alloc_fail = 1;
  rc = http_wasm_send(ctx, &req, &res);
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  ASSERT(res == NULL);
  req.read_chunk = NULL;

  /* Body buffer realloc failure */
  read_called = 0;
  req.read_chunk = wasm_mock_read_chunk_large;
  req.read_chunk_user_data = &read_called;
  req.expected_body_len = 10;
  g_mock_alloc_count = 1;
  g_mock_alloc_fail = 1;
  rc = http_wasm_send(ctx, &req, &res);
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  ASSERT(res == NULL);
  req.read_chunk = NULL;

  /* Run test wasm helpers */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_test_wasm_helpers());

  /* Simulated hdrs_buf malloc failure */
  g_mock_alloc_count = 4;
  g_mock_alloc_fail = 1;
  rc = http_wasm_send(ctx, &req, &res);
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  ASSERT(res == NULL);

  /* Dual parse failure + close failure */
  g_mock_wasm_header_add_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_set_wasm_op_fail(2, 0));
  rc = http_wasm_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_set_wasm_op_fail(0, 0));
  g_mock_wasm_header_add_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  ASSERT(res == NULL);

  /* Simulated fetch timeout cases */
  g_mock_wasm_fetch_timeout = 2;
  rc = http_wasm_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }
  g_mock_wasm_fetch_timeout = 3;
  rc = http_wasm_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }
  g_mock_wasm_fetch_timeout = 0;

  /* Simulated zero length headers */
  g_mock_wasm_headers_len_zero = 1;
  rc = http_wasm_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }
  g_mock_wasm_headers_len_zero = 2;
  rc = http_wasm_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }
  g_mock_wasm_headers_len_zero = 0;

  /* Simulated timeout_ms == 0 */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg0));
  cfg0.timeout_ms = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_config_apply(ctx, &cfg0));
  rc = http_wasm_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg0));
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_cleanup());
  PASS();
}

/**
 * @brief Mock loop wakeup callback that simulates failure.
 *
 * @param[in] loop Event loop pointer.
 * @return C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD static c_abstract_http_error_t
wasm_test_mock_loop_wakeup_fail(void *loop) {
  if (loop) {
  }
  return C_ABSTRACT_HTTP_ERR_IO;
}

/**
 * @brief Test sending multiple requests concurrently via wasm.
 *
 * @return GREATEST_TEST_RES_PASS on success.
 */
TEST test_wasm_send_multi(void) {
  struct HttpTransportContext *ctx;
  struct HttpMultiRequest multi;
  struct HttpRequest req1;
  struct HttpRequest req2;
  struct HttpRequest *requests[2];
  struct HttpFuture *futures[2];
  struct ModalityEventLoop *loop;
  char *_ast_strdup_1;
  char *_ast_strdup_2;
  ctx = NULL;
  loop = NULL;
  _ast_strdup_1 = NULL;
  _ast_strdup_2 = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_init(&ctx));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req2));

  req1.url =
      (c_abstract_http_mock_strdup("http://127.0.0.1/1", &_ast_strdup_1) ==
               C_ABSTRACT_HTTP_SUCCESS
           ? _ast_strdup_1
           : NULL);
  req2.url =
      (c_abstract_http_mock_strdup("http://127.0.0.1/2", &_ast_strdup_2) ==
               C_ABSTRACT_HTTP_SUCCESS
           ? _ast_strdup_2
           : NULL);

  requests[0] = &req1;
  requests[1] = &req2;
  multi.requests = requests;
  multi.count = 2;

  futures[0] = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[1] = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  ASSERT(futures[0] != NULL);
  ASSERT(futures[1] != NULL);

  /* Validation checks */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_wasm_send_multi(NULL, NULL, &multi, futures));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_wasm_send_multi(ctx, NULL, NULL, futures));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_wasm_send_multi(ctx, NULL, &multi, NULL));
  multi.requests = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_wasm_send_multi(ctx, NULL, &multi, futures));
  multi.requests = requests;

  /* Multi send without loop */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_wasm_send_multi(ctx, NULL, &multi, futures));
  ASSERT_EQ(1, futures[0]->is_ready);
  ASSERT_EQ(1, futures[1]->is_ready);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, futures[0]->error_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, futures[1]->error_code);
  if (futures[0]->response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_response_free(futures[0]->response));
    free(futures[0]->response);
  }
  if (futures[1]->response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_response_free(futures[1]->response));
    free(futures[1]->response);
  }

  /* Multi send with loop */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_wasm_send_multi(ctx, loop, &multi, futures));
  if (futures[0]->response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_response_free(futures[0]->response));
    free(futures[0]->response);
  }
  if (futures[1]->response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_response_free(futures[1]->response));
    free(futures[1]->response);
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));

  /* Multi send with loop wakeup failure */
  {
    struct HttpLoopHooks hooks;
    memset(&hooks, 0, sizeof(hooks));
    hooks.wakeup = wasm_test_mock_loop_wakeup_fail;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init_external(&loop, &hooks));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_wasm_send_multi(ctx, loop, &multi, futures));
    if (futures[0]->response) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_response_free(futures[0]->response));
      free(futures[0]->response);
    }
    if (futures[1]->response) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_response_free(futures[1]->response));
      free(futures[1]->response);
    }
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  }

  /* Multi send with partial request failures across slots */
  memset(futures[0], 0, sizeof(*futures[0]));
  memset(futures[1], 0, sizeof(*futures[1]));
  req1.parts.count = 1;
  req1.body = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_wasm_send_multi(ctx, NULL, &multi, futures));
  ASSERT_EQ(1, futures[0]->is_ready);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, futures[0]->error_code);
  ASSERT(futures[0]->response == NULL);
  ASSERT_EQ(1, futures[1]->is_ready);
  if (futures[1]->response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_response_free(futures[1]->response));
    free(futures[1]->response);
  }
  req1.parts.count = 0;

  /* Slot 0 succeeds, slot 1 fails validation (NULL req, NULL url, NULL future,
   * and unflattened multipart) */
  memset(futures[0], 0, sizeof(*futures[0]));
  memset(futures[1], 0, sizeof(*futures[1]));
  requests[1] = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_wasm_send_multi(ctx, NULL, &multi, futures));
  ASSERT_EQ(1, futures[0]->is_ready);
  ASSERT_EQ(1, futures[1]->is_ready);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, futures[1]->error_code);
  if (futures[0]->response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_response_free(futures[0]->response));
    free(futures[0]->response);
  }
  requests[1] = &req2;

  {
    char *saved_url2 = req2.url;
    req2.url = NULL;
    memset(futures[0], 0, sizeof(*futures[0]));
    memset(futures[1], 0, sizeof(*futures[1]));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              http_wasm_send_multi(ctx, NULL, &multi, futures));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, futures[1]->error_code);
    if (futures[0]->response) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_response_free(futures[0]->response));
      free(futures[0]->response);
    }
    req2.url = saved_url2;
  }

  {
    struct HttpFuture *saved_f1 = futures[1];
    futures[1] = NULL;
    memset(futures[0], 0, sizeof(*futures[0]));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              http_wasm_send_multi(ctx, NULL, &multi, futures));
    if (futures[0]->response) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_response_free(futures[0]->response));
      free(futures[0]->response);
    }
    futures[1] = saved_f1;
  }

  memset(futures[0], 0, sizeof(*futures[0]));
  memset(futures[1], 0, sizeof(*futures[1]));
  req2.parts.count = 1;
  req2.body = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_wasm_send_multi(ctx, NULL, &multi, futures));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, futures[1]->error_code);
  if (futures[0]->response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_response_free(futures[0]->response));
    free(futures[0]->response);
  }
  req2.parts.count = 0;

  free(futures[0]);
  free(futures[1]);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_cleanup());
  PASS();
}

TEST test_wasm_async_timeouts_ua_and_limits(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpConfig cfg;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpMultiRequest multi;
  struct HttpFuture f1;
  struct HttpFuture *futs[1];
  struct ModalityEventLoop *loop = NULL;
  int read_called = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));

  /* Browser Fetch API limitation checks -> ERR_NOTSUP */
  cfg.proxy_url = (char *)"http://127.0.0.1:8080";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_wasm_config_apply(ctx, &cfg));
  cfg.proxy_url = NULL;
  cfg.cert_pin_sha256 = (char *)"sha256//pin=";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_wasm_config_apply(ctx, &cfg));
  cfg.cert_pin_sha256 = NULL;
  cfg.ca_path = (char *)"ca.pem";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_wasm_config_apply(ctx, &cfg));
  cfg.ca_path = NULL;
  cfg.ca_buffer = (unsigned char *)"PEM";
  cfg.ca_buffer_len = 3;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_wasm_config_apply(ctx, &cfg));
  cfg.ca_buffer = NULL;
  cfg.ca_buffer_len = 0;
  cfg.client_cert_path = (char *)"cli.pem";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_wasm_config_apply(ctx, &cfg));
  cfg.client_cert_path = NULL;

  /* Granular timeouts & custom user_agent */
  cfg.timeout_ms = 0;
  cfg.connect_timeout_ms = 1000;
  cfg.read_timeout_ms = 2000;
  cfg.write_timeout_ms = 3000;
  free(cfg.user_agent);
  cfg.user_agent = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("WasmCustomUA/2.0", &cfg.user_agent));
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_wasm_config_apply(ctx, &cfg));
  g_mock_alloc_fail = 0;
#endif
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_config_apply(ctx, &cfg));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = (char *)"https://example.com/ua";
  req.method = HTTP_POST;
  req.read_chunk = wasm_mock_read_chunk;
  req.read_chunk_user_data = &read_called;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_send(ctx, &req, &res));
  ASSERT_EQ(200, res->status_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  /* Explicit User-Agent header overrides config user_agent */
  read_called = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "user-agent", "OverrideUA/1.0"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  /* Async send_multi: empty batch, timeout/error callback, OOM */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  futs[0] = &f1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_wasm_send_multi(ctx, NULL, &multi, futs));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_wasm_send_multi(ctx, loop, &multi, futs));

  read_called = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req));
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            http_wasm_send_multi(ctx, loop, &multi, futs));
  g_mock_alloc_fail = 0;

  read_called = 0;
  g_mock_wasm_fetch_timeout = 1;
  memset(&f1, 0, sizeof(f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_TIMEOUT,
            http_wasm_send_multi(ctx, loop, &multi, futs));
  ASSERT_EQ(1, f1.is_ready);
  g_mock_wasm_fetch_timeout = 0;

  read_called = 0;
  g_mock_wasm_fetch_fail = 1;
  memset(&f1, 0, sizeof(f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_wasm_send_multi(ctx, loop, &multi, futs));
  g_mock_wasm_fetch_fail = 0;
#endif
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  {
    int k;
    for (k = 0; k < 25; ++k) {
      c_abstract_http_error_t orc;
      res = NULL;
      g_mock_alloc_count = k;
      g_mock_alloc_fail = 1;
      orc = http_wasm_config_apply(ctx, &cfg);
      g_mock_alloc_fail = 0;
      ASSERT((int)orc >= -2000 && (int)orc <= 2000);

      g_mock_alloc_count = k;
      g_mock_alloc_fail = 1;
      orc = http_wasm_send(ctx, &req, &res);
      g_mock_alloc_fail = 0;
      if (orc == C_ABSTRACT_HTTP_SUCCESS && res) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
        free(res);
        res = NULL;
      }

      memset(&f1, 0, sizeof(f1));
      g_mock_alloc_count = k;
      g_mock_alloc_fail = 1;
      orc = http_wasm_send_multi(ctx, NULL, &multi, futs);
      g_mock_alloc_fail = 0;
      ASSERT((int)orc >= -2000 && (int)orc <= 2000);
      if (f1.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
        free(f1.response);
      }
    }
    g_mock_alloc_count = 0;
    {
      struct HttpTransportContext *c2 = NULL;
      req.url = (char *)"http://127.0.0.1:8080/empty";
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_send(ctx, &req, &res));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
      free(res);
      res = NULL;
      req.url = (char *)"http://127.0.0.1:8080/w";

      g_mock_alloc_count = 1;
      g_mock_alloc_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_wasm_context_init(&c2));
      g_mock_alloc_fail = 0;
      g_mock_alloc_count = 0;

      g_mock_headers_init_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_wasm_send(ctx, &req, &res));
      g_mock_headers_init_fail = 0;

      g_mock_config_free_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_wasm_context_free(ctx));
      g_mock_config_free_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_init(&ctx));

      {
        struct ModalityEventLoop *wloop = NULL;
        int op_i;
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&wloop));

        req.method = (enum HttpMethod)999;
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_wasm_send(ctx, &req, &res));
        req.method = HTTP_GET;

        for (op_i = 10; op_i <= 13; ++op_i) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                    c_abstract_http_test_set_wasm_op_fail(op_i, 0));
          ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
                    c_abstract_http_test_wasm_helpers());
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                    c_abstract_http_test_set_wasm_op_fail(0, 0));
        }
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_wasm_op_fail(14, 0));
        for (op_i = 0; op_i < 3; ++op_i) {
          g_mock_alloc_fail = 1;
          g_mock_alloc_count = op_i;
          ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
                    c_abstract_http_test_wasm_helpers());
          g_mock_alloc_fail = 0;
          g_mock_alloc_count = 0;
        }
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_test_wasm_helpers());
        g_mock_wasm_fetch_fail = 1;
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_test_wasm_helpers());
        g_mock_wasm_fetch_fail = 0;
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_wasm_op_fail(0, 0));

        for (op_i = 1; op_i <= 5; ++op_i) {
          int cd;
          c_abstract_http_error_t hrc;
          for (cd = 0; cd < 6; ++cd) {
            ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                      c_abstract_http_test_set_wasm_op_fail(op_i, cd));
            hrc = c_abstract_http_test_wasm_helpers();
            ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                      c_abstract_http_test_set_wasm_op_fail(0, 0));
            ASSERT((int)hrc >= -2000 && (int)hrc <= 2000);
          }
          g_mock_wasm_fetch_fail = 1;
          hrc = c_abstract_http_test_wasm_helpers();
          g_mock_wasm_fetch_fail = 0;
          ASSERT((int)hrc >= -2000 && (int)hrc <= 2000);

          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                    c_abstract_http_test_set_wasm_op_fail(op_i, 0));
          res = NULL;
          hrc = http_wasm_send(ctx, &req, &res);
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                    c_abstract_http_test_set_wasm_op_fail(0, 0));
          ASSERT(hrc != C_ABSTRACT_HTTP_SUCCESS);
          if (res) {
            ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
            free(res);
            res = NULL;
          }
        }

        {
          c_abstract_http_error_t trc;
          int k_oom;
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                    c_abstract_http_test_set_wasm_op_fail(3, 0));
          g_mock_response_free_fail = 1;
          trc = http_wasm_send(ctx, &req, &res);
          g_mock_response_free_fail = 0;
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                    c_abstract_http_test_set_wasm_op_fail(0, 0));
          ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, trc);

          req.read_chunk = wasm_mock_read_chunk_nomem;
          trc = http_wasm_send(ctx, &req, &res);
          req.read_chunk = NULL;
          ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, trc);

          req.on_chunk = wasm_mock_on_chunk_nomem;
          trc = http_wasm_send(ctx, &req, &res);
          req.on_chunk = NULL;
          ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, trc);

          req.on_chunk = wasm_mock_on_chunk_fail;
          g_mock_response_free_fail = 1;
          trc = http_wasm_send(ctx, &req, &res);
          g_mock_response_free_fail = 0;
          req.on_chunk = NULL;
          ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, trc);

          for (k_oom = 0; k_oom < 8; ++k_oom) {
            res = NULL;
            g_mock_alloc_count = k_oom;
            g_mock_alloc_fail = 1;
            trc = http_wasm_send(ctx, &req, &res);
            g_mock_alloc_fail = 0;
            g_mock_alloc_count = 0;
            ASSERT((int)trc >= -2000 && (int)trc <= 2000);
            if (res) {
              ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
              free(res);
              res = NULL;
            }
          }

          for (k_oom = 0; k_oom < 6; ++k_oom) {
            res = NULL;
            g_mock_wasm_fetch_timeout = 2;
            g_mock_alloc_count = k_oom;
            g_mock_alloc_fail = 1;
            trc = http_wasm_send(ctx, &req, &res);
            g_mock_alloc_fail = 0;
            g_mock_alloc_count = 0;
            g_mock_wasm_fetch_timeout = 0;
            ASSERT((int)trc >= -2000 && (int)trc <= 2000);
            if (res) {
              ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
              free(res);
              res = NULL;
            }
          }
        }

        memset(&f1, 0, sizeof(f1));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_wasm_op_fail(2, 0));
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                  http_wasm_send_multi(ctx, wloop, &multi, futs));
        ASSERT(f1.response == NULL);

        memset(&f1, 0, sizeof(f1));
        g_mock_wasm_fetch_timeout = 1;
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_wasm_op_fail(2, 0));
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_TIMEOUT,
                  http_wasm_send_multi(ctx, wloop, &multi, futs));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_wasm_op_fail(0, 0));
        g_mock_wasm_fetch_timeout = 0;
        ASSERT(f1.response == NULL);

        memset(&f1, 0, sizeof(f1));
        g_mock_wasm_fetch_timeout = 2;
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_TIMEOUT,
                  http_wasm_send_multi(ctx, wloop, &multi, futs));
        ASSERT_EQ(1, f1.is_ready);
        ASSERT(f1.response == NULL);

        memset(&f1, 0, sizeof(f1));
        g_mock_wasm_fetch_timeout = 3;
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                  http_wasm_send_multi(ctx, wloop, &multi, futs));
        g_mock_wasm_fetch_timeout = 0;
        ASSERT_EQ(1, f1.is_ready);
        ASSERT(f1.response == NULL);

        memset(&f1, 0, sizeof(f1));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_wasm_op_fail(5, 0));
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                  http_wasm_send_multi(ctx, wloop, &multi, futs));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_wasm_op_fail(0, 0));
        ASSERT_EQ(1, f1.is_ready);
        ASSERT(f1.response == NULL);

        memset(&f1, 0, sizeof(f1));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_wasm_op_fail(2, 0));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_loop_op_fail(3, 0));
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                  http_wasm_send_multi(ctx, wloop, &multi, futs));
        if (f1.response) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
          free(f1.response);
        }

        memset(&f1, 0, sizeof(f1));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_loop_op_fail(3, 0));
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                  http_wasm_send_multi(ctx, wloop, &multi, futs));
        if (f1.response) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
          free(f1.response);
        }
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(wloop));
      }
    }
  }
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));

  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_cleanup());
  PASS();
}

static c_abstract_http_error_t g_wasm_prog_chunk_rc = C_ABSTRACT_HTTP_SUCCESS;
NO_DISCARD static c_abstract_http_error_t
wasm_prog_chunk_cb(void *user_data, const void *chunk, size_t len) {
  size_t *acc = (size_t *)user_data;
  (void)chunk;
  if (acc) {
    *acc += len;
  }
  return g_wasm_prog_chunk_rc;
}

TEST test_wasm_cookies_and_streaming_progress(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpConfig cfg;
  struct HttpCookieJar jar;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpMultiRequest multi;
  struct HttpFuture fut;
  struct HttpFuture *futs[1];
  const char *cval = NULL;
  size_t streamed_total = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_set(&jar, "init_k", "init_v"));
  cfg.cookie_jar = &jar;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_config_apply(ctx, &cfg));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://example.com/wasm", &req.url));

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  g_mock_wasm_headers_len_zero = 3;
#endif
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_send(ctx, &req, &res));
  ASSERT(res != NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  g_mock_wasm_headers_len_zero = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_get(&jar, "wasm_sid", &cval));
  ASSERT_STR_EQ("xyz123", cval);

  /* OOM on cookie_hdr build / Set-Cookie parse / headers alloc with cookie */
  {
    int step;
    g_mock_wasm_headers_len_zero = 3;
    for (step = 0; step <= 28; ++step) {
      c_abstract_http_error_t orc;
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = step;
      orc = http_wasm_send(ctx, &req, &res);
      g_mock_alloc_fail = 0;
      g_mock_alloc_count = 0;
      if (orc == C_ABSTRACT_HTTP_SUCCESS && res) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
        free(res);
        res = NULL;
      }
    }
    g_mock_wasm_headers_len_zero = 0;
  }
#endif

  /* Explicit Cookie header skips jar header synthesis */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "Cookie", "manual=1"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  /* Async send_multi incremental onprogress -> req->on_chunk delivery */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req));
  futs[0] = &fut;

  req.on_chunk = wasm_prog_chunk_cb;
  req.on_chunk_user_data = &streamed_total;
  g_wasm_prog_chunk_rc = C_ABSTRACT_HTTP_SUCCESS;
  memset(&fut, 0, sizeof(fut));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_wasm_send_multi(ctx, NULL, &multi, futs));
  ASSERT_EQ(1, fut.is_ready);
  ASSERT(streamed_total > 0);
  if (fut.response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(fut.response));
    free(fut.response);
  }

  /* Async onprogress chunk callback cancellation (ERR_CANCELED & ERR_NOMEM) */
#if !defined(__EMSCRIPTEN__) || defined(C_ABSTRACT_HTTP_TEST_OOM)
  g_wasm_prog_chunk_rc = C_ABSTRACT_HTTP_ERR_CANCELED;
  memset(&fut, 0, sizeof(fut));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_CANCELED,
            http_wasm_send_multi(ctx, NULL, &multi, futs));

  g_wasm_prog_chunk_rc = C_ABSTRACT_HTTP_ERR_NOMEM;
  memset(&fut, 0, sizeof(fut));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            http_wasm_send_multi(ctx, NULL, &multi, futs));
  g_wasm_prog_chunk_rc = C_ABSTRACT_HTTP_SUCCESS;
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wasm_global_cleanup());
  PASS();
}

/**
 * @brief Suite definition for wasm backend.
 */
SUITE(http_wasm_suite) {
  RUN_TEST(test_wasm_global_lifecycle);
  RUN_TEST(test_wasm_context_lifecycle);
  RUN_TEST(test_wasm_config_application);
  RUN_TEST(test_wasm_send_validation);
  RUN_TEST(test_wasm_send_methods);
  RUN_TEST(test_wasm_send_headers_and_body);
  RUN_TEST(test_wasm_send_failures);
  RUN_TEST(test_wasm_send_multi);
  RUN_TEST(test_wasm_async_timeouts_ua_and_limits);
  RUN_TEST(test_wasm_cookies_and_streaming_progress);
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_WASM_H */
