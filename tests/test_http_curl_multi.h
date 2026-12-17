/**
 * @file test_http_curl_multi.h
 * @brief Unit tests for libcurl curl_multi event-loop integration, setopt
 * faults, and cleanup.
 */

#ifndef TEST_HTTP_CURL_MULTI_H
#define TEST_HTTP_CURL_MULTI_H

/* clang-format off */
#include "test_http_curl_common.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

TEST test_curl_send_chunked_methods(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  MockServerPtr server = NULL;
  int port;
  int rc;
  struct curl_TestUploadState up_state;
  const char *payload = "data";
  up_state.data = payload;
  up_state.len = strlen(payload);
  up_state.pos = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));
  port = math_mock_server_get_port(server);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));

  /* PUT chunked */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req, port));
  req.method = HTTP_PUT;
  req.read_chunk = curl_mock_upload_cb;
  req.read_chunk_user_data = &up_state;
  req.expected_body_len = 4;
  up_state.pos = 0;
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_SUCCESS, http_curl_send(ctx, &req, &res), "%d");
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    c_abstract_http_mock_free(res);
    res = NULL;
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* PATCH chunked */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req, port));
  req.method = HTTP_PATCH;
  req.read_chunk = curl_mock_upload_cb;
  req.read_chunk_user_data = &up_state;
  req.expected_body_len = 4;
  up_state.pos = 0;
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_SUCCESS, http_curl_send(ctx, &req, &res), "%d");
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    c_abstract_http_mock_free(res);
    res = NULL;
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* QUERY chunked */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req, port));
  req.method = HTTP_QUERY;
  req.read_chunk = curl_mock_upload_cb;
  req.read_chunk_user_data = &up_state;
  req.expected_body_len = 4;
  up_state.pos = 0;
  rc = http_curl_send(ctx, &req, &res);
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_SUCCESS, rc, "%d");
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* GET chunked (default fallback) */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req, port));
  req.method = HTTP_GET;
  req.read_chunk = curl_mock_upload_cb;
  req.read_chunk_user_data = &up_state;
  req.expected_body_len = 4;
  up_state.pos = 0;
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_SUCCESS, http_curl_send(ctx, &req, &res), "%d");
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    c_abstract_http_mock_free(res);
    res = NULL;
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* QUERY payload */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req, port));
  req.method = HTTP_QUERY;
  req.body = (unsigned char *)"data";
  req.body_len = 4;
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_SUCCESS, http_curl_send(ctx, &req, &res), "%d");
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    c_abstract_http_mock_free(res);
    res = NULL;
  }
  req.body = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* Unknown method fallback */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req, port));
  req.method = 999;
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_SUCCESS, http_curl_send(ctx, &req, &res), "%d");
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    c_abstract_http_mock_free(res);
    res = NULL;
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* Unknown method chunked fallback */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req, port));
  req.method = 999;
  req.read_chunk = curl_mock_upload_cb;
  req.read_chunk_user_data = &up_state;
  req.expected_body_len = 4;
  up_state.pos = 0;
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_SUCCESS, http_curl_send(ctx, &req, &res), "%d");
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    c_abstract_http_mock_free(res);
    res = NULL;
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));
  PASS();
}

TEST test_curl_send_multi(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  MockServerPtr server = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req1, req2;
  struct HttpMultiRequest multi;
  struct HttpFuture *future1 = NULL, *future2 = NULL;
  struct HttpFuture *futures[2];
  struct ModalityEventLoop *loop = NULL;
  struct HttpConfig config;
  int port;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));
  port = math_mock_server_get_port(server);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req1, port));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req2, port));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req2));

  future1 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  future2 = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[0] = future1;
  futures[1] = future2;

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_curl_send_multi(NULL, loop, &multi, futures));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_curl_send_multi(ctx, NULL, &multi, futures));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_curl_send_multi(ctx, loop, NULL, futures));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_curl_send_multi(ctx, loop, &multi, NULL));
  {
    void *saved = ((void **)ctx)[2];
    ((void **)ctx)[2] = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              http_curl_send_multi(ctx, loop, &multi, futures));
    ((void **)ctx)[2] = saved;
  }

  rc = http_curl_send_multi(ctx, loop, &multi, futures);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  while (!future1->is_ready || !future2->is_ready) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
  }

  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_SUCCESS, future1->error_code, "%d");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, future2->error_code);
  ASSERT(future1->response != NULL);
  ASSERT(future2->response != NULL);
  ASSERT_EQ(200, future1->response->status_code);
  ASSERT_EQ(200, future2->response->status_code);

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

  /* Test invalid args */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_curl_send_multi(NULL, loop, &multi, futures));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));
  PASS();
}

TEST test_curl_send_multi_oom(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpMultiRequest multi;
  struct HttpFuture *future = NULL;
  struct HttpFuture *futures[1];
  struct ModalityEventLoop *loop = NULL;
  int i;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req, 59999));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req));

  future = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[0] = future;

  for (i = 0; i < 45; i++) {
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = i;
    {
      int rc_test_tmp = http_curl_send_multi(ctx, loop, &multi, futures);
      g_mock_alloc_fail = 0;
      if (rc_test_tmp == 0) {
        /* Cleanup success task */
        while (!futures[0]->is_ready) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
        }
        futures[0]->is_ready = 0;
        break;
      }
    }
  }

  {
    g_mock_http_loop_fail = 1;
    /* Force timer functions to fail during a multi_socket callback by directly
     * invoking it */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_test_multi_socket_cb(loop, 1, HTTP_LOOP_READ, ctx));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_test_multi_socket_cb(
                                           loop, 1, CURL_POLL_REMOVE, ctx));
    g_mock_http_loop_fail = 0;
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  free(future);
  future = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
  PASS();
}

TEST test_curl_send_multi_setopt_fail(void) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpMultiRequest multi;
  struct HttpFuture *future = NULL;
  struct HttpFuture *futures[1];
  struct ModalityEventLoop *loop = NULL;
  int i;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("http://127.0.0.1:59999", &req.url));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_add(&req.headers, "X", "Y"));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req));

  future = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[0] = future;

  for (i = 0; i < 45; i++) {
    g_mock_curl_setopt_fail = 1;
    g_mock_curl_setopt_count = i;
    if (http_curl_send_multi(ctx, loop, &multi, futures) == 0) {
      g_mock_curl_setopt_fail = 0;
      /* If it succeeded because an ignored setopt failed, we must still clean
       * it up! */
      while (!futures[0]->is_ready) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
      }
      futures[0]->is_ready = 0;
    }
    g_mock_curl_setopt_fail = 0;
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  free(future);
  future = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
#else
  SKIP();
#endif
  PASS();
}

TEST test_curl_send_setopt_fail(void) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  struct HttpTransportContext *ctx = NULL;
  struct HttpConfig config;
  int i;
  int j;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  for (j = 0; j < 9; j++) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));
    if (j == 0) {
      config.version_mask = HTTP_VERSION_3;
      config.http3_fallback = 1;
    } else if (j == 1) {
      config.version_mask = HTTP_VERSION_3;
      config.http3_fallback = 0;
    } else if (j == 2) {
      config.version_mask = HTTP_VERSION_2;
    } else if (j == 3) {
      config.version_mask = HTTP_VERSION_1_1;
    } else if (j == 4) {
      config.version_mask = HTTP_VERSION_1_0;
    } else {
      config.version_mask = 0;
      if (j == 5)
        config.tls_version_mask = HTTP_TLS_VERSION_1_3;
      if (j == 6)
        config.tls_version_mask = HTTP_TLS_VERSION_1_2;
      if (j == 7)
        config.tls_version_mask = HTTP_TLS_VERSION_1_1;
      if (j == 8)
        config.tls_version_mask = HTTP_TLS_VERSION_1_0;
      config.timeout_ms = 1000;
      config.verify_peer = 1;
      config.verify_host = 1;
      config.follow_redirects = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_strdup("http://proxy", &config.proxy_url));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_strdup("user", &config.proxy_username));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_strdup("password", &config.proxy_password));
      config.cookie_jar =
          (struct HttpCookieJar *)calloc(1, sizeof(struct HttpCookieJar));
    }

    for (i = 0; i < 55; i++) {
      g_mock_curl_setopt_fail = 1;
      g_mock_curl_setopt_count = i;
      if (http_curl_config_apply(ctx, &config) == 0) {
        g_mock_curl_setopt_fail = 0;
      }
      g_mock_curl_setopt_fail = 0;
    }
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
    if (config.cookie_jar) {
      c_abstract_http_mock_free(config.cookie_jar);
      config.cookie_jar = NULL;
    }
  }

  {
    struct HttpRequest req;
    struct HttpResponse *res = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_strdup("http://127.0.0.1:59999", &req.url));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_headers_add(&req.headers, "A", "B"));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_headers_add(&req.headers, "C", "D"));
    for (i = 0; i < 15; i++) {
      c_abstract_http_error_t rc_setopt;
      g_mock_curl_setopt_fail = 1;
      g_mock_curl_setopt_count = i;
      rc_setopt = http_curl_send(ctx, &req, &res);
      g_mock_curl_setopt_fail = 0;
      ASSERT(rc_setopt != C_ABSTRACT_HTTP_SUCCESS);
      ASSERT(res == NULL);
    }

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
#else
  SKIP();
#endif
  PASS();
}

TEST test_curl_send_perform_errors(void) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  int i;
  CURLcode codes[] = {
      CURLE_OPERATION_TIMEDOUT, CURLE_SSL_CONNECT_ERROR, CURLE_OUT_OF_MEMORY,
      CURLE_TOO_MANY_REDIRECTS, CURLE_SEND_ERROR,        CURLE_RECV_ERROR,
      CURLE_FAILED_INIT /* default */
  };

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("http://127.0.0.1:59999", &req.url));

  for (i = 0; i < 7; i++) {
    g_mock_curl_perform_res = codes[i];
    {
      c_abstract_http_error_t rc_send = http_curl_send(ctx, &req, &res);
      ASSERT(rc_send != C_ABSTRACT_HTTP_SUCCESS);
    }
  }
  g_mock_curl_perform_res = CURLE_OK;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
#else
  SKIP();
#endif
  PASS();
}

/** @brief Documented */
TEST test_curl_multi_callbacks_coverage(void) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  struct HttpTransportContext *ctx = NULL;
  struct ModalityEventLoop *loop = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_test_set_timer_id(NULL, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_test_set_loop(NULL, NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_test_set_loop(ctx, loop));

  /* 1. Timer function: add timer */
  {
    int tid = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_test_get_timer_id(NULL, &tid));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_test_get_timer_id(ctx, NULL));
    ASSERT_EQ(0, abstract_http_test_multi_timer_function(ctx, 100));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_test_get_timer_id(ctx, &tid));
    ASSERT(tid > 0);
  }

  /* 2. Timer function: cancel previous timer and add new timer */
  ASSERT_EQ(0, abstract_http_test_multi_timer_function(ctx, 200));

  /* 3. Timer function: cancel failure */
  g_mock_http_loop_fail = 1;
  ASSERT_EQ(-1, abstract_http_test_multi_timer_function(ctx, -1));
  g_mock_http_loop_fail = 0;

  /* 4. Timer function: add failure */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_test_set_timer_id(ctx, 0));
  g_mock_http_loop_fail = 1;
  ASSERT_EQ(-1, abstract_http_test_multi_timer_function(ctx, 100));
  g_mock_http_loop_fail = 0;

  /* 5. Socket function: ADD_FD */
  ASSERT_EQ(
      0, abstract_http_test_multi_socket_function(ctx, 42, CURL_POLL_IN, NULL));

  /* 6. Socket function: MOD_FD */
  ASSERT_EQ(0, abstract_http_test_multi_socket_function(ctx, 42, CURL_POLL_OUT,
                                                        (void *)1));

  /* 7. Socket function: REMOVE_FD */
  ASSERT_EQ(0, abstract_http_test_multi_socket_function(
                   ctx, 42, CURL_POLL_REMOVE, (void *)1));

  /* 8. Socket function: ADD_FD failure */
  g_mock_http_loop_fail = 1;
  ASSERT_EQ(-1, abstract_http_test_multi_socket_function(
                    ctx, 42, CURL_POLL_INOUT, NULL));

  /* 9. Socket function: MOD_FD failure */
  ASSERT_EQ(-1, abstract_http_test_multi_socket_function(ctx, 42, CURL_POLL_IN,
                                                         (void *)1));

  /* 10. Socket function: REMOVE_FD failure */
  ASSERT_EQ(-1, abstract_http_test_multi_socket_function(
                    ctx, 42, CURL_POLL_REMOVE, (void *)1));
  g_mock_http_loop_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
#else
  SKIP();
#endif
  PASS();
}

/** @brief Documented */
TEST test_curl_send_setopt_fail_with_headers(void) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  int i;
  int failed = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = "http://127.0.0.1:8080/test";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "X-Custom", "Val"));

  for (i = 0; i < 25; ++i) {
    g_mock_curl_setopt_fail = 1;
    g_mock_curl_setopt_count = i;
    if (http_curl_send(ctx, &req, &res) == C_ABSTRACT_HTTP_ERR_IO) {
      failed = 1;
      g_mock_curl_setopt_fail = 0;
      break;
    }
  }
  g_mock_curl_setopt_fail = 0;
  ASSERT(failed);
  ASSERT(res == NULL);

  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
#else
  SKIP();
#endif
  PASS();
}

/** @brief Documented */
TEST test_curl_send_multi_cleanup_partial(void) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  struct HttpTransportContext *ctx = NULL;
  struct ModalityEventLoop *loop = NULL;
  struct HttpRequest req1;
  struct HttpRequest req2;
  struct HttpMultiRequest multi;
  struct HttpFuture *futures[2];

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req2));
  req1.url = "http://127.0.0.1:8080/test1";
  req2.url = "http://127.0.0.1:8080/test2";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req1.headers, "X-H1", "V1"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req2.headers, "X-H2", "V2"));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req2));

  futures[0] = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));
  futures[1] = (struct HttpFuture *)calloc(1, sizeof(struct HttpFuture));

  g_mock_curl_multi_add_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_curl_send_multi(ctx, loop, &multi, futures));
  g_mock_curl_multi_add_fail = 0;

  g_mock_curl_multi_add_fail = 2;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_curl_send_multi(ctx, loop, &multi, futures));
  g_mock_curl_multi_add_fail = 0;

  free(futures[0]);
  free(futures[1]);

  req1.url = NULL;
  req2.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
#else
  SKIP();
#endif
  PASS();
}

/** @brief Regression tests for curl setup/finish cleanup, active_tasks, and
 * timer teardown */
TEST test_curl_cleanup_and_multi_regressions(void) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  MockServerPtr server = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpTransportContext *ctx2 = NULL;
  struct ModalityEventLoop *loop = NULL;
  struct HttpConfig config;
  struct HttpCookieJar jar;
  struct HttpRequest req1;
  struct HttpRequest req2;
  struct HttpResponse dummy_res;
  struct HttpResponse *res = NULL;
  struct HttpMultiRequest multi;
  struct HttpMultiRequest bad_multi;
  struct HttpFuture fut1;
  struct HttpFuture fut2;
  struct HttpFuture *futures[2];
  const char *cval = NULL;
  int sentinel1 = 101;
  int sentinel2 = 202;
  int port = 0;
  int tid = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));
  port = math_mock_server_get_port(server);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));
  config.cookie_jar = &jar;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));

  /* 1. http_curl_send zeroes *res on entry even when setup fails */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  req1.parts.count = 1;
  memset(&dummy_res, 0, sizeof(dummy_res));
  res = &dummy_res;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_curl_send(ctx, &req1, &res));
  ASSERT(res == NULL);
  req1.parts.count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));

  /* 2. mock_curl_easy_getinfo slist copy OOM cleanup on 2nd cookie */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req1, port));
  g_mock_curl_cookies =
      curl_slist_append(NULL, "example.com\tFALSE\t/\tFALSE\t0\tc_oom1\tv1");
  g_mock_curl_cookies = curl_slist_append(
      g_mock_curl_cookies, "example.com\tFALSE\t/\tFALSE\t0\tc_oom2\tv2");
  g_mock_curl_setopt_fail = 1;
  g_mock_curl_setopt_count = 3;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_send(ctx, &req1, &res));
  g_mock_curl_setopt_fail = 0;
  ASSERT(res != NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_cookie_jar_get(&jar, "c_oom1", &cval));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;
  curl_slist_free_all(g_mock_curl_cookies);
  g_mock_curl_cookies = NULL;

  /* 3. multi_timer_cb resets ctx->timer_id only when timer_id matches */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_test_set_loop(ctx, loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_test_set_timer_id(ctx, 77));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_multi_timer_cb(loop, 88, ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_get_timer_id(ctx, &tid));
  ASSERT_EQ(77, tid);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_multi_timer_cb(loop, 77, ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_get_timer_id(ctx, &tid));
  ASSERT_EQ(0, tid);

  /* 4. http_curl_send_multi validation, rollback, and timer cancel failure */
  memset(&bad_multi, 0, sizeof(bad_multi));
  bad_multi.count = 1;
  bad_multi.requests = NULL;
  futures[0] = &fut1;
  futures[1] = &fut2;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_curl_send_multi(ctx, loop, &bad_multi, futures));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req2, port));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req2));

  /* Null future[1] rolls back slot 0 and cancels timer */
  memset(&fut1, 0, sizeof(fut1));
  memset(&fut2, 0, sizeof(fut2));
  fut1.internal_state = &sentinel1;
  futures[0] = &fut1;
  futures[1] = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_curl_send_multi(ctx, loop, &multi, futures));
  ASSERT(fut1.internal_state == &sentinel1);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_get_timer_id(ctx, &tid));
  ASSERT_EQ(0, tid);

  /* Null requests[1] rolls back slot 0; also test timer cancel failure on
   * rollback */
  futures[1] = &fut2;
  multi.requests[1] = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_curl_send_multi(ctx, loop, &multi, futures));
  ASSERT_EQ(0, abstract_http_test_multi_timer_function(ctx, 200));
  multi.requests[0] = NULL;
  g_mock_http_loop_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_curl_send_multi(ctx, loop, &multi, futures));
  g_mock_http_loop_fail = 0;
  multi.requests[0] = &req1;
  multi.requests[1] = &req2;

  /* 5. Non-head active_tasks unlink + preservation of future->internal_state */
  free(req1.url);
  req1.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("badprotocol://localhost/", &req1.url));
  memset(&fut1, 0, sizeof(fut1));
  memset(&fut2, 0, sizeof(fut2));
  fut1.internal_state = &sentinel1;
  fut2.internal_state = &sentinel2;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_curl_send_multi(ctx, loop, &multi, futures));
  while (!fut1.is_ready || !fut2.is_ready) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));
  }
  ASSERT(fut1.internal_state == &sentinel1);
  ASSERT(fut2.internal_state == &sentinel2);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, fut1.error_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, fut2.error_code);
  if (fut2.response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(fut2.response));
    free(fut2.response);
  }

  /* 5b. curl_unlink_multi_task error percolation on NULL / unlisted private */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_test_inject_orphan_multi(NULL, 0));
  g_mock_curl_setopt_fail = 1;
  g_mock_curl_setopt_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            abstract_http_test_inject_orphan_multi(ctx, 0));
  g_mock_curl_setopt_fail = 0;
  g_mock_curl_setopt_count = 0;
  g_mock_curl_multi_add_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            abstract_http_test_inject_orphan_multi(ctx, 0));
  g_mock_curl_multi_add_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_inject_orphan_multi(ctx, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_test_multi_timer_cb(loop, 0, ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_inject_orphan_multi(ctx, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_test_multi_timer_cb(loop, 0, ctx));

  /* 6. http_curl_context_free cancels active timer and frees lingering tasks */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req1, port));
  memset(&fut1, 0, sizeof(fut1));
  memset(&fut2, 0, sizeof(fut2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_curl_send_multi(ctx, loop, &multi, futures));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_get_timer_id(ctx, &tid));
  ASSERT(tid > 0);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  ctx = NULL;
  /* Ticking loop after ctx is freed must not fire stale timer callback */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_tick(loop));

  /* 7. http_curl_context_free percolates timer cancel failure */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_test_set_loop(ctx2, loop));
  ASSERT_EQ(0, abstract_http_test_multi_timer_function(ctx2, 500));
  g_mock_http_loop_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_curl_context_free(ctx2));
  g_mock_http_loop_fail = 0;
  ctx2 = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_cleanup());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));
#else
  SKIP();
#endif
  PASS();
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_CURL_MULTI_H */
