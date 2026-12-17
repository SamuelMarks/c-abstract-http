/**
 * @file test_http_apple_cfstream.h
 * @brief Unit tests for Apple transport lifecycle, CFStream engine, OOM faults,
 * and multi-send.
 */

#ifndef C_ABSTRACT_HTTP_TEST_HTTP_APPLE_CFSTREAM_H
#define C_ABSTRACT_HTTP_TEST_HTTP_APPLE_CFSTREAM_H

/* clang-format off */
#include "test_http_apple_common.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if defined(C_ABSTRACT_HTTP_TEST_OOM) && TEST_APPLE_HAVE_CFSTREAM
TEST test_apple_oom_branches(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_init(&ctx));

#if defined(__APPLE__)

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_url_str", &req.url));
  req.method = HTTP_GET;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_apple_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_url", &req.url));
  req.method = HTTP_GET;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_apple_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* fail_url_ref removed because urlRef parsing was optimized out */

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_request_ref", &req.url));
  req.method = HTTP_GET;
  {
    int debug_rc = http_apple_send(ctx, &req, &res);
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, debug_rc);
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_body_data", &req.url));
  req.method = HTTP_POST;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("test", (char **)&req.body));
  req.body_len = 4;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_apple_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_read_stream", &req.url));
  req.method = HTTP_GET;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_apple_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_mock_strdup("http://fail_read_stream_open", &req.url));
  req.method = HTTP_GET;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_apple_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_mutable_data", &req.url));
  req.method = HTTP_POST;
  req.read_chunk = (http_read_chunk_fn)1;
  req.expected_body_len = 10;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_apple_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_cb_rc", &req.url));
  req.method = HTTP_POST;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("test", (char **)&req.body));
  req.body_len = 4;
  req.on_chunk = mock_on_chunk_cb;
  {
    int calls = 0;
    req.on_chunk_user_data = &calls;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_apple_send(ctx, &req, &res));
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_stream_client", &req.url));
  req.method = HTTP_GET;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_apple_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_cb_edges", &req.url));
  req.method = HTTP_GET;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_after_body", &req.url));
  req.method = HTTP_GET;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_apple_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_read_negative", &req.url));
  req.method = HTTP_GET;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_apple_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_body_alloc", &req.url));
  req.method = HTTP_GET;
  {
    int rc_val = http_apple_send(ctx, &req, &res);
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_val, "%d");
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_mock_strdup("http://fail_runloop_with_body", &req.url));
  req.method = HTTP_GET;
  {
    int rc_val = http_apple_send(ctx, &req, &res);
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_IO, rc_val, "%d");
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_mock_strdup("http://fail_extract_response", &req.url));
  req.method = HTTP_GET;
  {
    int rc_val = http_apple_send(ctx, &req, &res);
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_val, "%d");
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_body_malloc", &req.url));
  req.method = HTTP_GET;
  {
    int rc_val = http_apple_send(ctx, &req, &res);
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_val, "%d");
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_cb_edges", &req.url));
  req.method = HTTP_GET;
  {
    int rc_val = http_apple_send(ctx, &req, &res);
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_SUCCESS, rc_val, "%d");
  }
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_free(ctx));
  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_apple_oom(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  {
    int rc_test_tmp = http_apple_context_init(&ctx);
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1;
  {
    int rc_test_tmp = http_apple_context_init(&ctx);
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));

  req.url = "http://example.com";
  req.method = HTTP_GET;

  /* Invalid URL string creating NULL CFURL */
  req.url = "ht tp:// bad";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_apple_send(ctx, &req, &res));

  /* Non-null body with body_len == 0 */
  req.url = "http://example.com";
  req.body = (void *)"dummy";
  req.body_len = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_send(ctx, &req, &res));
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }
  req.body = NULL;

  /* Test 124: malloc for *res fails */
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  {
    int rc_test_tmp = http_apple_send(ctx, &req, &res);
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }

  g_mock_headers_init_fail = 1;
  {
    int rc_val = http_apple_send(ctx, &req, &res);
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_IO, rc_val, "%d");
  }
  g_mock_headers_init_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_free(ctx));
  PASS();
}
#endif

/** @brief Documented */
TEST test_apple_send_mock_server(void) {
#if defined(__APPLE__)
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  MockServerPtr server = NULL;
  int port = 0;
  char url[256];
  int on_chunk_calls = 0;
  struct MockServerRequest mock_req;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));
  port = math_mock_server_get_port(server);
  ASSERT(port > 0);
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(url, sizeof(url), "http://127.0.0.1:%d/echo", port);
#else
  c89stringutils_snprintf(url, sizeof(url), "http://127.0.0.1:%d/echo", port);
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_init(&ctx));

  /* Normal request */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = (char *)malloc(strlen(url) + 1);
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  strcpy_s(req.url, strlen(url) + 1, url);
#else
  strcpy(req.url, url);
#endif
  req.method = HTTP_POST;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("Hello Apple!", (char **)&req.body));
  req.body_len = strlen("Hello Apple!");

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_send(ctx, &req, &res));
  ASSERT(res != NULL);
  ASSERT_EQ(200, res->status_code);
  ASSERT(res->body_len > 0);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  res = NULL;

  /* On-chunk request */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            mock_server_wait_for_request(server, &mock_req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_request_cleanup(&mock_req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = (char *)malloc(strlen(url) + 1);
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  strcpy_s(req.url, strlen(url) + 1, url);
#else
  strcpy(req.url, url);
#endif
  req.method = HTTP_GET;
  req.on_chunk = mock_on_chunk_cb;
  req.on_chunk_user_data = &on_chunk_calls;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_send(ctx, &req, &res));
  ASSERT(res != NULL);
  ASSERT_EQ(200, res->status_code);
  ASSERT(on_chunk_calls > 0);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            mock_server_wait_for_request(server, &mock_req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_request_cleanup(&mock_req));

  /* Test real on_chunk returning non-zero error */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = url;
  req.method = HTTP_GET;
  req.on_chunk = mock_on_chunk_abort_cb;
  res = NULL;
  ASSERT_NEQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_send(ctx, &req, &res));
  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            mock_server_wait_for_request(server, &mock_req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_request_cleanup(&mock_req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));
#endif
  PASS();
}

/** @brief Documented */
TEST test_apple_lifecycle(void) {
  struct HttpTransportContext *ctx = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_global_init());

  /* Init */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_apple_context_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_init(&ctx));
  ASSERT(ctx != NULL);

  /* Free */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_free(NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_global_cleanup());

  PASS();
}

/** @brief Documented */
TEST test_apple_config(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpConfig cfg;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_init(&ctx));
  ASSERT(ctx != NULL);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_apple_config_apply(NULL, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_apple_config_apply(ctx, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_config_apply(ctx, &cfg));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_free(ctx));
  PASS();
}

/** @brief Documented */
TEST test_apple_send_invalid(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_apple_send(NULL, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_apple_send(ctx, NULL, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_apple_send(ctx, &req, NULL));

#if defined(__APPLE__)
  /* Valid input but we need to mock a real URL so it fails gracefully */
  req.url = (char *)malloc(sizeof("http://localhost:1"));
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  strcpy_s(req.url, sizeof("http://localhost:1"), "http://localhost:1");
#else
  strcpy(req.url, "http://localhost:1");
#endif
  req.method = HTTP_GET;
  /* Might fail with C_ABSTRACT_HTTP_ERR_IO due to no connection or return an
   * allocated res */
  {
    c_abstract_http_error_t rc = http_apple_send(ctx, &req, &res);
    ASSERT(rc != 0);
  }
#else
  /* Valid input but not implemented (or no Apple OS) should return ENOSYS */
  ASSERT_EQ(ENOSYS, http_apple_send(ctx, &req, &res));
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_free(ctx));
  PASS();
}

/** @brief Documented */
TEST test_apple_send_all_methods(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpConfig cfg;
  int i;
  const enum HttpMethod methods[] = {

      HTTP_POST,    HTTP_PUT,   HTTP_DELETE,  HTTP_PATCH,         HTTP_HEAD,
      HTTP_OPTIONS, HTTP_TRACE, HTTP_CONNECT, (enum HttpMethod)99 /* Invalid
                                                                     method */
  };

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));
  cfg.verify_peer = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));

  for (i = 0; i < 9; i++) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    req.url = (char *)malloc(sizeof("http://localhost:1"));
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
    strcpy_s(req.url, sizeof("http://localhost:1"), "http://localhost:1");
#else
    strcpy(req.url, "http://localhost:1");
#endif
    req.method = methods[i];
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_headers_add(&req.headers, "X-Test", "Value"));

    if (i == 8) {
      /* Invalid method may fail differently, let's just see if it crashes */
      c_abstract_http_error_t rc_invalid = http_apple_send(ctx, &req, &res);
      ASSERT(rc_invalid != C_ABSTRACT_HTTP_SUCCESS);
    } else {
      c_abstract_http_error_t rc = http_apple_send(ctx, &req, &res);
      ASSERT(rc != 0);
    }
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_free(ctx));
  PASS();
}

NO_DISCARD static c_abstract_http_error_t
mock_read_chunk(void *user_data, void *buf, size_t buf_len, size_t *out_read) {
  int *calls = (int *)user_data;
  if (*calls >= 2) {
    *out_read = 0;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  (*calls)++;
  if (buf_len > 4)
    buf_len = 4;
  memcpy(buf, "test", buf_len);
  *out_read = buf_len;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
mock_read_chunk_fail(void *user_data, void *buf, size_t buf_len,
                     size_t *out_read) {
  (void)user_data;
  (void)buf;
  (void)buf_len;
  (void)out_read;
  return C_ABSTRACT_HTTP_ERR_IO;
}

/** @brief Documented */
TEST test_apple_read_chunk(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpConfig cfg;
  int calls = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));
  cfg.verify_peer = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));

  /* Success chunk */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = (char *)malloc(sizeof("http://localhost:1"));
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  strcpy_s(req.url, sizeof("http://localhost:1"), "http://localhost:1");
#else
  strcpy(req.url, "http://localhost:1");
#endif
  req.method = HTTP_POST;
  req.read_chunk = mock_read_chunk;
  req.read_chunk_user_data = &calls;
  req.expected_body_len = 8;

  /* Will fail to connect but it hits the read_chunk loop */
  ASSERT(http_apple_send(ctx, &req, &res) != C_ABSTRACT_HTTP_SUCCESS);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }

  /* Fail chunk */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = (char *)malloc(sizeof("http://localhost:1"));
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  strcpy_s(req.url, sizeof("http://localhost:1"), "http://localhost:1");
#else
  strcpy(req.url, "http://localhost:1");
#endif
  req.method = HTTP_POST;
  req.read_chunk = mock_read_chunk_fail;
  req.read_chunk_user_data = NULL;
  req.expected_body_len = 8;

  /* Will fail with C_ABSTRACT_HTTP_ERR_IO */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_apple_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_free(ctx));
  PASS();
}

/** @brief Documented */

/** @brief Documented */
TEST test_apple_send_multi(void) {
#if defined(__APPLE__)
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  MockServerPtr server = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req1, req2;
  struct HttpMultiRequest multi;
  struct HttpFuture *future1 = NULL, *future2 = NULL;
  struct HttpFuture *futures[2];
  struct ModalityEventLoop *loop = NULL;
  int port;
  char url[256];

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));
  port = math_mock_server_get_port(server);
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(url, sizeof(url), "http://127.0.0.1:%d/echo", port);
#else
  c89stringutils_snprintf(url, sizeof(url), "http://127.0.0.1:%d/echo", port);
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup(url, &req1.url));
  req1.method = HTTP_GET;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup(url, &req2.url));
  req2.method = HTTP_GET;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req2));

  future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  future2 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[0] = future1;
  futures[1] = future2;

  rc = http_apple_send_multi(ctx, loop, &multi, futures);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  while (!future1->is_ready || !future2->is_ready) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
  }

  ASSERT_EQ(200, future1->response->status_code);
  ASSERT_EQ(200, future2->response->status_code);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(future1->response));
  free(future1->response);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(future2->response));
  free(future2->response);
  free(future1);
  free(future2);

  /* Test invalid args */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_apple_send_multi(NULL, loop, &multi, futures));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_apple_send_multi(ctx, loop, NULL, futures));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_apple_send_multi(ctx, loop, &multi, NULL));

  /* Test NULL loop */
  future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  future2 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[0] = future1;
  futures[1] = future2;
  g_mock_pthread_create_sync = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_apple_send_multi(ctx, NULL, &multi, futures));
  g_mock_pthread_create_sync = 0;
  if (future1->response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(future1->response));
    free(future1->response);
  }
  if (future2->response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(future2->response));
    free(future2->response);
  }
  free(future1);
  free(future2);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));
#endif
  PASS();
}

NO_DISCARD static c_abstract_http_error_t dummy_apple_fail_wakeup(void *ctx) {
  (void)ctx;
  return C_ABSTRACT_HTTP_ERR_IO;
}

NO_DISCARD static c_abstract_http_error_t
dummy_apple_add_fd_fail(void *ctx, int fd, int events, http_loop_cb cb,
                        void *user_data) {
  (void)ctx;
  (void)fd;
  (void)events;
  (void)cb;
  (void)user_data;
  return C_ABSTRACT_HTTP_ERR_IO;
}

NO_DISCARD static c_abstract_http_error_t
dummy_apple_add_fd_capture(void *ctx, int fd, int events, http_loop_cb cb,
                           void *user_data) {
  void **pack = (void **)ctx;
  (void)events;
  *(http_loop_cb *)pack[0] = cb;
  *(int *)pack[1] = fd;
  *(void **)pack[2] = user_data;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t dummy_apple_rm_fd_fail(void *ctx,
                                                                 int fd) {
  (void)ctx;
  (void)fd;
  return C_ABSTRACT_HTTP_ERR_IO;
}

TEST test_apple_send_multi_branches(void) {
#if defined(__APPLE__)
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req1;
  struct HttpMultiRequest multi;
  struct HttpFuture *future1 = NULL;
  struct HttpFuture *futures[2];
  struct ModalityEventLoop *loop = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  /* Test all methods with payload and verify_peer = 0 */
  {
    enum HttpMethod methods[8];
    size_t m;
    methods[0] = HTTP_POST;
    methods[1] = HTTP_PUT;
    methods[2] = HTTP_DELETE;
    methods[3] = HTTP_PATCH;
    methods[4] = HTTP_HEAD;
    methods[5] = HTTP_OPTIONS;
    methods[6] = HTTP_TRACE;
    methods[7] = HTTP_CONNECT;
    for (m = 0; m < sizeof(methods) / sizeof(methods[0]); ++m) {
      struct HttpRequest req_m;
      struct HttpConfig cfg;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req_m));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_mock_strdup("http://127.0.0.1:1/nonexistent",
                                            &req_m.url));
      req_m.method = methods[m];
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_headers_add(&req_m.headers, "X-Multi-Test", "Value"));
      ASSERT_EQ(
          C_ABSTRACT_HTTP_SUCCESS,
          c_abstract_http_mock_strdup("sample payload", (char **)&req_m.body));
      req_m.body_len = strlen("sample payload");
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_multi_request_add(&multi, &req_m));
      future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
      futures[0] = future1;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));
      cfg.verify_peer = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_config_apply(ctx, &cfg));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_apple_send_multi(ctx, loop, &multi, futures));
      while (!future1->is_ready) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
      }
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));
      cfg.verify_peer = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_config_apply(ctx, &cfg));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));
      if (future1->response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  http_response_free(future1->response));
        free(future1->response);
      }
      free(future1);
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req_m));
    }
  }

  /* Test fail_multi_url_str */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  req1.url = "ht tp:// bad";
  req1.method = HTTP_GET;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
  future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[0] = future1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_apple_send_multi(ctx, loop, &multi, futures));
  while (!future1->is_ready) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, future1->error_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(future1));
  free(future1);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));

  /* Test non-null body with body_len == 0 in multi */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  req1.url = "http://example.com";
  req1.method = HTTP_POST;
  req1.body = (void *)"dummy";
  req1.body_len = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
  future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[0] = future1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_apple_send_multi(ctx, loop, &multi, futures));
  while (!future1->is_ready) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
  }
  if (future1->response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(future1->response));
    free(future1->response);
  }
  free(future1);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  req1.body = NULL;

  /* Test invalid method in multi */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  req1.url = "http://127.0.0.1:1/badmethod";
  req1.method = (enum HttpMethod)999;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
  future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[0] = future1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_apple_send_multi(ctx, loop, &multi, futures));
  while (!future1->is_ready) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, future1->error_code);
  if (future1->response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(future1->response));
    free(future1->response);
  }
  free(future1);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));

#if defined(C_ABSTRACT_HTTP_TEST_OOM) && TEST_APPLE_HAVE_CFSTREAM
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_mock_strdup("http://fail_multi_url_str", &req1.url));
  req1.method = HTTP_GET;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
  future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[0] = future1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_apple_send_multi(ctx, loop, &multi, futures));
  while (!future1->is_ready) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, future1->error_code);
  ASSERT(future1->response == NULL);
  free(future1);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));

  /* Test NULL req, NULL url, and invalid UTF-8 url in CFStream multi */
  {
    struct HttpRequest req_null_url;
    struct HttpRequest req_bad_utf8;
    struct HttpFuture f_a;
    struct HttpFuture f_b;
    struct HttpFuture f_c;
    struct HttpFuture *f_arr[3];
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req_null_url));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req_bad_utf8));
    req_bad_utf8.url = (char *)"http://\xff\xfe";
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_multi_request_add(&multi, &req_null_url));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_multi_request_add(&multi, &req_null_url));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_multi_request_add(&multi, &req_bad_utf8));
    multi.requests[0] = NULL;
    memset(&f_a, 0, sizeof(f_a));
    memset(&f_b, 0, sizeof(f_b));
    memset(&f_c, 0, sizeof(f_c));
    f_arr[0] = &f_a;
    f_arr[1] = &f_b;
    f_arr[2] = &f_c;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_apple_send_multi(ctx, loop, &multi, f_arr));
    while (!f_a.is_ready || !f_b.is_ready || !f_c.is_ready) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
    }
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, f_a.error_code);
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, f_b.error_code);
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, f_c.error_code);
    ASSERT(f_a.response == NULL);
    ASSERT(f_b.response == NULL);
    ASSERT(f_c.response == NULL);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
    req_bad_utf8.url = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req_bad_utf8));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req_null_url));
  }

  /* Test fail_multi_url */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_multi_url", &req1.url));
  req1.method = HTTP_GET;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
  future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[0] = future1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_apple_send_multi(ctx, loop, &multi, futures));
  while (!future1->is_ready) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
  }
  if (future1->response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(future1->response));
    free(future1->response);
  }
  free(future1);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));

  /* Test fail_multi_request_ref */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_mock_strdup("http://fail_multi_request_ref", &req1.url));
  req1.method = HTTP_GET;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
  future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[0] = future1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_apple_send_multi(ctx, loop, &multi, futures));
  while (!future1->is_ready) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
  }
  if (future1->response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(future1->response));
    free(future1->response);
  }
  free(future1);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));

  /* Test fail_multi_stream */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_multi_stream", &req1.url));
  req1.method = HTTP_GET;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
  future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[0] = future1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_apple_send_multi(ctx, loop, &multi, futures));
  while (!future1->is_ready) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
  }
  if (future1->response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(future1->response));
    free(future1->response);
  }
  free(future1);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));

  /* Test fail_multi_client */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_multi_client", &req1.url));
  req1.method = HTTP_GET;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
  future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[0] = future1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_apple_send_multi(ctx, loop, &multi, futures));
  do {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
  } while (!future1->is_ready);
  if (future1->response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(future1->response));
    free(future1->response);
  }
  free(future1);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));

  /* Test fail_multi_open */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://fail_multi_open", &req1.url));
  req1.method = HTTP_GET;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
  future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[0] = future1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_apple_send_multi(ctx, loop, &multi, futures));
  while (!future1->is_ready) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
  }
  if (future1->response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(future1->response));
    free(future1->response);
  }
  free(future1);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));

  /* Test wctx malloc and pthread_create failure */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://example.com", &req1.url));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
  future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[0] = future1;

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            http_apple_send_multi(ctx, loop, &multi, futures));
  g_mock_alloc_fail = 0;

  g_mock_pthread_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_apple_send_multi(ctx, loop, &multi, futures));
  g_mock_pthread_fail = 0;

  free(future1);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));

  /* Test sync worker mock failures */
  g_mock_pthread_create_sync = 1;

  /* states alloc fail */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://example.com", &req1.url));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
  future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[0] = future1;

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_apple_send_multi(ctx, loop, &multi, futures));
  g_mock_alloc_fail = 0;

  /* streams alloc fail */
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 2;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_apple_send_multi(ctx, loop, &multi, futures));
  g_mock_alloc_fail = 0;

  /* res alloc fail */
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 3;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_apple_send_multi(ctx, loop, &multi, futures));
  g_mock_alloc_fail = 0;

  /* res init fail */
  g_mock_headers_init_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_apple_send_multi(ctx, loop, &multi, futures));
  g_mock_headers_init_fail = 0;

  free(future1);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));
  g_mock_pthread_create_sync = 0;

  /* Test wakeup failure */
  {
    struct ModalityEventLoop *fail_loop = NULL;
    struct HttpLoopHooks hooks;
    memset(&hooks, 0, sizeof(hooks));
    hooks.wakeup = dummy_apple_fail_wakeup;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_loop_init_external(&fail_loop, &hooks));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_mock_strdup("http://example.com", &req1.url));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
    future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
    futures[0] = future1;

    g_mock_pthread_create_sync = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_apple_send_multi(ctx, fail_loop, &multi, futures));
    g_mock_pthread_create_sync = 0;

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(future1));
    free(future1);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(fail_loop));
  }

  /* Test extract_response failure in apple_multi_worker */
  {
    MockServerPtr srv_ext = NULL;
    char ext_url[128];
    struct MockServerRequest mock_ext_req;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&srv_ext));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(srv_ext));
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
    sprintf_s(ext_url, sizeof(ext_url),
              "http://127.0.0.1:%d/fail_extract_response",
              math_mock_server_get_port(srv_ext));
#else
    c89stringutils_snprintf(ext_url, sizeof(ext_url),
                            "http://127.0.0.1:%d/fail_extract_response",
                            math_mock_server_get_port(srv_ext));
#endif
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_mock_strdup(ext_url, &req1.url));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
    future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
    futures[0] = future1;
    g_mock_pthread_create_sync = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_apple_send_multi(ctx, loop, &multi, futures));
    g_mock_pthread_create_sync = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, future1->error_code);
    if (future1->response) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(future1->response));
      free(future1->response);
    }
    free(future1);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              mock_server_wait_for_request(srv_ext, &mock_ext_req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              mock_server_request_cleanup(&mock_ext_req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(srv_ext));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));
  }
#endif /* defined(C_ABSTRACT_HTTP_TEST_OOM) && TEST_APPLE_HAVE_CFSTREAM */

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_apple_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
#endif
  PASS();
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_TEST_HTTP_APPLE_CFSTREAM_H */
