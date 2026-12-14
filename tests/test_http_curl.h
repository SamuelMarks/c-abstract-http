
/**
 * @file test_http_curl.h
 * @brief Integration tests for Libcurl Backend.
 *
 * Verifies that the Curl wrapper correctly initializes, handles configuration,
 * sends requests, and maps failures to errno.
 *
 * @author Samuel Marks
 */

#ifndef TEST_HTTP_CURL_H
#define TEST_HTTP_CURL_H

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* clang-format off */
#include <errno.h>
#include <greatest.h>
#include <stdio.h>
#include <string.h>

#include <c_abstract_http/http_curl.h>
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
#include <curl/curl.h>
#endif
#include <c_abstract_http/http_types.h>


/* Helper: Build a request to localhost on a port likely to be closed */
#include "abstract_http_test_helpers/mock_server.h"
/* clang-format on */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
extern struct curl_slist *g_mock_curl_cookies;
extern int g_mock_curl_init_fail;
extern int g_mock_curl_check_multi_info_fail;
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_multi_timer_cb(struct ModalityEventLoop *loop, int timer_id,
                                  void *user_data);
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_multi_socket_cb(struct ModalityEventLoop *loop, int fd,
                                   int events, void *user_data);
extern int g_mock_curl_setopt_fail;
extern int g_mock_curl_setopt_count;
extern CURLcode g_mock_curl_perform_res;
extern int g_mock_http_response_init_fail;
extern int g_mock_http_loop_fail;
extern int g_mock_curl_multi_add_fail;
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_multi_timer_function(struct HttpTransportContext *ctx,
                                        long timeout_ms);
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_multi_socket_function(struct HttpTransportContext *ctx,
                                         curl_socket_t s, int what,
                                         void *socketp);
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_set_timer_id(struct HttpTransportContext *ctx, int timer_id);
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_get_timer_id(struct HttpTransportContext *ctx,
                                int *out_timer_id);
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_set_loop(struct HttpTransportContext *ctx,
                            struct ModalityEventLoop *loop);
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_inject_orphan_multi(struct HttpTransportContext *ctx,
                                       int with_dummy_private);
#endif

NO_DISCARD static c_abstract_http_error_t setup_request(struct HttpRequest *req,
                                                        int port) {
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

  req->url = (c_abstract_http_mock_strdup(url, &_ast_strdup_0) ==
                      C_ABSTRACT_HTTP_SUCCESS
                  ? _ast_strdup_0
                  : NULL);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Documented */
TEST test_curl_global_lifecycle(void) {
  /* Should succeed and track ref count internally */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_curl_global_init()); /* Re-entrant check */

  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
  PASS();
}

/** @brief Documented */
TEST test_curl_context_lifecycle(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct HttpTransportContext *ctx = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());

  rc = http_curl_context_init(&ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT(ctx != NULL);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  /* Double free safety check (should be safe with NULL) */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(NULL));

  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
  PASS();
}

/** @brief Documented */
TEST test_curl_config_application(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  char *_ast_strdup_proxy = NULL;
  char *_ast_strdup_user = NULL;
  char *_ast_strdup_pass = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpConfig config;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));

  /* Set some values */
  config.timeout_ms = 500;
  config.verify_peer = 0; /* Insecure for testing logic */
  config.follow_redirects = 0;
  config.proxy_url = (c_abstract_http_mock_strdup("http://proxy.local:8080",
                                                  &_ast_strdup_proxy) ==
                              C_ABSTRACT_HTTP_SUCCESS
                          ? _ast_strdup_proxy
                          : NULL);
  config.proxy_username =
      (c_abstract_http_mock_strdup("admin", &_ast_strdup_user) ==
               C_ABSTRACT_HTTP_SUCCESS
           ? _ast_strdup_user
           : NULL);
  config.proxy_password =
      (c_abstract_http_mock_strdup("secret", &_ast_strdup_pass) ==
               C_ABSTRACT_HTTP_SUCCESS
           ? _ast_strdup_pass
           : NULL);

  rc = http_curl_config_apply(ctx, &config);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
  PASS();
}

/** @brief Documented */
TEST test_curl_send_connection_failure(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  /* Expect mapped error (ECONNREFUSED or C_ABSTRACT_HTTP_ERR_TIMEOUT or
   * EHOSTUNREACH) */
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpConfig config;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));

  /* Fast timeout for test speed */
  config.timeout_ms = 50;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));

  /* Use an invalid port */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req, 59999));

  rc = http_curl_send(ctx, &req, &res);

  /* Verify mapping logic.
     Note: On some systems connection refused happens instanly (ECONNREFUSED),
     on others it times out (C_ABSTRACT_HTTP_ERR_TIMEOUT). Both are valid error
     mappings for this test. */
  ASSERT(rc == ECONNREFUSED || rc == C_ABSTRACT_HTTP_ERR_TIMEOUT ||
         rc == EHOSTUNREACH || rc == C_ABSTRACT_HTTP_ERR_IO);
  ASSERT(res == NULL); /* Should not be allocated on failure */

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
  PASS();
}

/** @brief Documented */
TEST test_curl_send_invalid_arguments(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpResponse *res = NULL;
  struct HttpRequest req;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));

  /* NULL ctx */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_curl_context_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_curl_send(NULL, &req, &res));

  /* NULL req */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_curl_send(ctx, NULL, &res));

  /* NULL res pointer */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_curl_send(ctx, &req, NULL));

  /* Invalid parts */
  req.parts.count = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_curl_send(ctx, &req, &res));
  req.parts.count = 0;

  /* NULL internal config application */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_curl_config_apply(NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_curl_config_apply(ctx, NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
  PASS();
}

/*
 * NOTE: Testing a successful request requires a running server.
 * We skip strictly specific success tests here (mocking libcurl
 * internals requires complex LD_PRELOAD or weak symbols which is beyond
 * standard C89 unit test scope without heavy frameworks).
 * The failure cases prove the logic integration.
 */

/** @brief Documented */
struct curl_TestChunkState {
  /** @brief Documented */
  int call_count;
  /** @brief Documented */
  size_t total_bytes;
  /** @brief Documented */
  int abort_on_call;
};

NO_DISCARD static c_abstract_http_error_t
curl_mock_chunk_cb(void *user_data, const void *chunk, size_t chunk_len) {
  struct curl_TestChunkState *state = (struct curl_TestChunkState *)user_data;
  (void)chunk;
  state->call_count++;
  state->total_bytes += chunk_len;
  if (state->abort_on_call > 0 && state->call_count >= state->abort_on_call) {
    return ECANCELED; /* Abort */
  }
  return 0;
}

/** @brief Documented */
TEST test_curl_send_chunked(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  MockServerPtr server = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpConfig config;
  struct curl_TestChunkState state;

  /* Start mock server */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            setup_request(&req, math_mock_server_get_port(server)));

  /* Setup chunk callback */
  state.call_count = 0;
  state.total_bytes = 0;
  state.abort_on_call = 0;
  req.on_chunk = curl_mock_chunk_cb;
  req.on_chunk_user_data = &state;

  rc = http_curl_send(ctx, &req, &res);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT(res != NULL);
  ASSERT_EQ(200, res->status_code);
  /* Body should not be populated when on_chunk is used */
  ASSERT_EQ(NULL, res->body);
  ASSERT_EQ(0, res->body_len);

  /* Verify chunk callback was called and read data ("OK" from mock server) */
  ASSERT(state.call_count > 0);
  printf("CALL COUNT IS %d\n", (int)state.call_count);
  printf("TOTAL BYTES IS %d\n", (int)state.total_bytes);
  ASSERT(state.total_bytes > 0);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  g_mock_http_response_init_fail = 1;
  {
    int debug_rc = http_curl_send(ctx, &req, &res);
    g_mock_http_response_init_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_INVAL, debug_rc, "%d");
  }
  g_mock_http_response_init_fail = 1;
  g_mock_response_free_fail = 1;
  {
    int debug_rc = http_curl_send(ctx, &req, &res);
    g_mock_response_free_fail = 0;
    g_mock_http_response_init_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_IO, debug_rc, "%d");
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));
  PASS();
}

/** @brief Documented */
TEST test_curl_send_chunked_abort(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  MockServerPtr server = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpConfig config;
  struct curl_TestChunkState state;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            setup_request(&req, math_mock_server_get_port(server)));

  state.call_count = 0;
  state.total_bytes = 0;
  state.abort_on_call = 1; /* Abort immediately on first chunk */
  req.on_chunk = curl_mock_chunk_cb;
  req.on_chunk_user_data = &state;

  rc = http_curl_send(ctx, &req, &res);

  /* Should return the error code returned by our callback (ECANCELED) */
  ASSERT_EQ(ECANCELED, rc);
  ASSERT(res == NULL);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));
  PASS();
}

/** @brief Documented */
struct curl_TestUploadState {
  /** @brief Documented */
  const char *data;
  /** @brief Documented */
  size_t len;
  /** @brief Documented */
  size_t pos;
};

NO_DISCARD static c_abstract_http_error_t
curl_mock_upload_cb(void *user_data, void *buf, size_t buf_len,
                    size_t *out_read) {
  struct curl_TestUploadState *state = (struct curl_TestUploadState *)user_data;
  size_t remaining = state->len - state->pos;
  size_t to_copy = (remaining < buf_len) ? remaining : buf_len;

  if (to_copy > 0) {
    memcpy(buf, state->data + state->pos, to_copy);
    state->pos += to_copy;
  }
  *out_read = to_copy;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Documented */
TEST test_curl_send_upload_chunked(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  MockServerPtr server = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpConfig config;
  struct curl_TestUploadState up_state;
  const char *payload = "UPLOAD_TEST_DATA";

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            setup_request(&req, math_mock_server_get_port(server)));
  req.method = HTTP_POST;

  /* Disable Expect: 100-continue to prevent curl from waiting or aborting early
   */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "Expect", ""));

  up_state.data = payload;
  up_state.len = strlen(payload);
  up_state.pos = 0;

  req.read_chunk = curl_mock_upload_cb;
  req.read_chunk_user_data = &up_state;
  req.expected_body_len = up_state.len;

  rc = http_curl_send(ctx, &req, &res);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT(res != NULL);
  ASSERT_EQ(200, res->status_code);

  /* Also test with expected_body_len = 0 */
  up_state.pos = 0;
  req.expected_body_len = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;
  rc = http_curl_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT(res != NULL);
  ASSERT_EQ(200, res->status_code);

  /* Read the payload back to verify? Our mock server doesn't echo it, but it
     reads it. We just check that it completed successfully and our pos
     advanced. */
  ASSERT_EQ(up_state.len, up_state.pos);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));
  PASS();
}

/** @brief Documented */
TEST test_curl_http3_config(void) {
  struct HttpConfig config;
  struct HttpTransportContext *ctx = NULL;
  int ret;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));
  config.version_mask = HTTP_VERSION_3;
  config.http3_fallback = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));

  ret = http_curl_config_apply(ctx, &config);
  ASSERT(ret == 0 || ret == C_ABSTRACT_HTTP_ERR_IO);

  config.http3_fallback = 1;
  ret = http_curl_config_apply(ctx, &config);
  ASSERT(ret == 0 || ret == C_ABSTRACT_HTTP_ERR_IO);

  config.version_mask = HTTP_VERSION_3 | HTTP_VERSION_2;
  config.http3_fallback = 0;
  ret = http_curl_config_apply(ctx, &config);
  ASSERT(ret == 0 || ret == C_ABSTRACT_HTTP_ERR_IO);

  /* Force setopt failure on CURLOPT_HTTP_VERSION with CURL_HTTP_VERSION_3 */
  config.version_mask = HTTP_VERSION_3;
  config.http3_fallback = 1;
  g_mock_curl_setopt_fail = 1;
  g_mock_curl_setopt_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_curl_config_apply(ctx, &config));
  g_mock_curl_setopt_fail = 0;

  /* Force setopt failure on CURLOPT_HTTP_VERSION with CURL_HTTP_VERSION_3ONLY
   */
  config.version_mask = HTTP_VERSION_3;
  config.http3_fallback = 0;
  g_mock_curl_setopt_fail = 1;
  g_mock_curl_setopt_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_curl_config_apply(ctx, &config));
  g_mock_curl_setopt_fail = 0;

  /* HTTP/3 only success */
  config.version_mask = HTTP_VERSION_3;
  config.http3_fallback = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));

  /* Config versions failure tests */
  config.version_mask = HTTP_VERSION_2;
  g_mock_curl_setopt_fail = 1;
  g_mock_curl_setopt_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_curl_config_apply(ctx, &config));
  g_mock_curl_setopt_fail = 0;

  config.version_mask = HTTP_VERSION_1_1;
  g_mock_curl_setopt_fail = 1;
  g_mock_curl_setopt_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_curl_config_apply(ctx, &config));
  g_mock_curl_setopt_fail = 0;

  config.version_mask = HTTP_VERSION_1_0;
  g_mock_curl_setopt_fail = 1;
  g_mock_curl_setopt_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_curl_config_apply(ctx, &config));
  g_mock_curl_setopt_fail = 0;

  /* TLS version permutations */
  config.version_mask = 0;
  config.tls_version_mask = HTTP_TLS_VERSION_1_3;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));

  config.tls_version_mask = HTTP_TLS_VERSION_1_0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));

  config.tls_version_mask = HTTP_TLS_VERSION_1_2;
  g_mock_curl_setopt_fail = 1;
  g_mock_curl_setopt_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_curl_config_apply(ctx, &config));
  g_mock_curl_setopt_fail = 0;

  /* follow_redirects */
  config.tls_version_mask = 0;
  config.follow_redirects = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));

  /* proxy permutations */
  config.proxy_url = "http://127.0.0.1:8080";
  config.proxy_username = NULL;
  config.proxy_password = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));

  config.proxy_username = "user";
  config.proxy_password = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));

  /* proxy with username and password */
  config.proxy_password = "pwd";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));

  /* config without user_agent */
  free(config.user_agent);
  config.user_agent = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));

  /* granular connect_timeout_ms, read_timeout_ms, and write_timeout_ms */
  config.proxy_url = NULL;
  config.proxy_username = NULL;
  config.proxy_password = NULL;
  config.connect_timeout_ms = 1500;
  config.read_timeout_ms = 2500;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));
  config.read_timeout_ms = 0;
  config.write_timeout_ms = 3500;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));
  {
    int step;
    for (step = 0; step < 8; ++step) {
      g_mock_curl_setopt_fail = 1;
      g_mock_curl_setopt_count = step;
      ret = http_curl_config_apply(ctx, &config);
      g_mock_curl_setopt_fail = 0;
      ASSERT(ret == C_ABSTRACT_HTTP_SUCCESS || ret == C_ABSTRACT_HTTP_ERR_IO);
    }
  }
  config.connect_timeout_ms = 0;
  config.write_timeout_ms = 0;

  /* Custom TLS CA, mTLS client cert/key, and SPKI SHA-256 pinning */
  {
    unsigned char mock_ca_pem[] = "-----BEGIN CERTIFICATE-----\n";
    int step;
    config.ca_path = "/tmp/mock-ca.pem";
    config.ca_buffer = mock_ca_pem;
    config.ca_buffer_len = sizeof(mock_ca_pem) - 1U;
    config.client_cert_path = "/tmp/mock-client.pem";
    config.client_key_path = "/tmp/mock-client.key";
    config.cert_pin_sha256 =
        "sha256//AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=";
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));
    for (step = 0; step < 12; ++step) {
      g_mock_curl_setopt_fail = 1;
      g_mock_curl_setopt_count = step;
      ret = http_curl_config_apply(ctx, &config);
      g_mock_curl_setopt_fail = 0;
      ASSERT(ret == C_ABSTRACT_HTTP_SUCCESS || ret == C_ABSTRACT_HTTP_ERR_IO);
    }
    config.ca_path = NULL;
    config.ca_buffer_len = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));
    config.ca_buffer = NULL;
    config.client_cert_path = NULL;
    config.client_key_path = NULL;
    config.cert_pin_sha256 = NULL;
  }

  /* ctx->curl == NULL */
  {
    void *saved = *(void **)ctx;
    *(void **)ctx = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_curl_config_apply(ctx, &config));
    *(void **)ctx = saved;
  }

  config.proxy_url = NULL;
  config.proxy_username = NULL;
  config.proxy_password = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
    rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
  PASS();
}

/** @brief Documented */
TEST test_curl_edge_cases(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  int i;

  memset(&req, 0, sizeof(req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));

  /* Missing parameters */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_curl_send(NULL, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_curl_send(ctx, NULL, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_curl_send(ctx, &req, NULL));
  {
    void *saved = *(void **)ctx;
    *(void **)ctx = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_curl_send(ctx, &req, &res));
    *(void **)ctx = saved;
  }

  /* Multipart with body */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.parts.count = 1;
  req.body = (void *)"x";
  req.body_len = 1;
  req.url = "http://127.0.0.1:1";
  ASSERT(http_curl_send(ctx, &req, &res) != C_ABSTRACT_HTTP_SUCCESS);
  req.parts.count = 0;

  /* Body with body_len == 0 */
  req.body = (void *)"x";
  req.body_len = 0;
  ASSERT(http_curl_send(ctx, &req, &res) != C_ABSTRACT_HTTP_SUCCESS);
  req.body = NULL;
  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* Bad URL */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = "badurl://";
  /* ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_curl_send(ctx, &req, &res)); */

  /* OOM loop for http_curl_send */
  for (i = 0; i < 25; i++) {
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = i;
    {
      int rc_test_tmp = http_curl_send(ctx, &req, &res);
      g_mock_alloc_fail = 0;
      ASSERT(rc_test_tmp != C_ABSTRACT_HTTP_SUCCESS);
      ASSERT(res == NULL);
    }
  }

  /* Force header allocation failure */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = "badurl://";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_add(&req.headers, "X", "Y"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "X2", "Y2"));
  for (i = 0; i < 25; i++) {
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = i;
    {
      int rc_test_tmp = http_curl_send(ctx, &req, &res);
      g_mock_alloc_fail = 0;
      ASSERT(rc_test_tmp != C_ABSTRACT_HTTP_SUCCESS);
      ASSERT(res == NULL);
    }
  }
  g_mock_alloc_fail = 0;

  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  PASS();
}

/** @brief Documented */
TEST test_curl_send_write_oom(void) {
  MockServerPtr server = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  char url_buf[128];

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(url_buf, sizeof(url_buf), "http://127.0.0.1:%d",
            math_mock_server_get_port(server));
#else
  c89stringutils_snprintf(url_buf, sizeof(url_buf), "http://127.0.0.1:%d",
                          math_mock_server_get_port(server));
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = url_buf;
  req.method = HTTP_GET;

  {
    int i;
    for (i = 0; i < 20; i++) {
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = i;
      if (http_curl_send(ctx, &req, &res) == 0) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
        free(res);
        res = NULL;
        g_mock_alloc_fail = 0;
        break;
      }
      g_mock_alloc_fail = 0;
      ASSERT(res == NULL);
    }
  }

  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));

  PASS();
}

/** @brief Documented */
TEST test_curl_send_unsupported_protocol(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = "badprotocol://localhost/";
  req.method = HTTP_GET;

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_curl_send(ctx, &req, &res));

  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  PASS();
}

/** @brief Documented */
TEST test_curl_send_resolve_error(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = "http://this.domain.does.not.exist.at.all.test/";
  req.method = HTTP_GET;

  rc = http_curl_send(ctx, &req, &res);
  ASSERT(rc == EHOSTUNREACH || rc == ECONNREFUSED ||
         rc == C_ABSTRACT_HTTP_ERR_IO);

  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  PASS();
}

/** @brief Documented */
TEST test_curl_unsupported_methods(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = "badprotocol://localhost/";
  req.method = HTTP_GET;

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_curl_send(ctx, &req, &res));
  ASSERT(res == NULL);

  req.method = HTTP_DELETE;
  ASSERT(http_curl_send(ctx, &req, &res) != 0);
  ASSERT(res == NULL);

  req.method = HTTP_HEAD;
  ASSERT(http_curl_send(ctx, &req, &res) != 0);
  ASSERT(res == NULL);

  req.method = HTTP_PATCH;
  ASSERT(http_curl_send(ctx, &req, &res) != 0);
  ASSERT(res == NULL);

  req.method = HTTP_PUT;
  ASSERT(http_curl_send(ctx, &req, &res) != 0);
  ASSERT(res == NULL);

  req.method = HTTP_POST;
  ASSERT(http_curl_send(ctx, &req, &res) != 0);
  ASSERT(res == NULL);

  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  PASS();
}

/** @brief Documented */
TEST test_curl_payload_methods(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpConfig config;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));
  config.timeout_ms = 50;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("http://127.0.0.1:59999/", &req.url));
  req.body = (unsigned char *)malloc(4);
  memcpy(req.body, "data", 4);
  req.body_len = 4;

  req.method = HTTP_PATCH;
  ASSERT(http_curl_send(ctx, &req, &res) != 0);
  ASSERT(res == NULL);

  req.method = HTTP_QUERY;
  ASSERT(http_curl_send(ctx, &req, &res) != 0);
  ASSERT(res == NULL);

  req.method = HTTP_PUT;
  ASSERT(http_curl_send(ctx, &req, &res) != 0);
  ASSERT(res == NULL);

  req.method = HTTP_POST;
  ASSERT(http_curl_send(ctx, &req, &res) != 0);
  ASSERT(res == NULL);

  req.body_len = 0;

  req.method = HTTP_PATCH;
  ASSERT(http_curl_send(ctx, &req, &res) != 0);
  ASSERT(res == NULL);

  req.method = HTTP_QUERY;
  ASSERT(http_curl_send(ctx, &req, &res) != 0);
  ASSERT(res == NULL);

  req.method = HTTP_PUT;
  ASSERT(http_curl_send(ctx, &req, &res) != 0);
  ASSERT(res == NULL);

  req.method = HTTP_POST;
  ASSERT(http_curl_send(ctx, &req, &res) != 0);
  ASSERT(res == NULL);

  free(req.body);
  req.body = NULL;
  req.body_len = 0;

  req.method = HTTP_QUERY;
  ASSERT(http_curl_send(ctx, &req, &res) != 0);
  ASSERT(res == NULL);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  PASS();
}

/** @brief Documented */
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
extern struct curl_slist *g_mock_curl_cookies;
extern int g_mock_curl_init_fail;
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_multi_socket_cb(struct ModalityEventLoop *loop, int fd,
                                   int events, void *user_data);
extern int g_mock_curl_setopt_fail;
extern int g_mock_curl_setopt_count;
extern CURLcode g_mock_curl_perform_res;
extern int g_mock_http_response_init_fail;
extern int g_mock_http_loop_fail;
#endif

TEST test_curl_send_cookies(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  MockServerPtr server = NULL;
  int port;
  struct HttpConfig config;
  struct HttpCookieJar jar;
  struct curl_slist *cookies = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));
  port = math_mock_server_get_port(server);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));
  config.cookie_jar = &jar;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_config_apply(ctx, &config));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req, port));

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  cookies =
      curl_slist_append(NULL, "example.com\tFALSE\t/\tFALSE\t0\tname\tvalue");
  cookies = curl_slist_append(cookies, "invalid_format_cookie");
  g_mock_curl_cookies = cookies;
#endif

  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_SUCCESS, http_curl_send(ctx, &req, &res), "%d");
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    c_abstract_http_mock_free(res);
    res = NULL;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  curl_slist_free_all(cookies);
  cookies = NULL;
  g_mock_curl_cookies = NULL;
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_SUCCESS, http_curl_send(ctx, &req, &res), "%d");
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    c_abstract_http_mock_free(res);
    res = NULL;
  }
#endif

  {
    int i;
    for (i = 0; i < 10; i++) {
      int rc_test_tmp;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
      g_mock_curl_cookies = curl_slist_append(
          NULL, "example.com\tFALSE\t/\tFALSE\t0\tname\tvalue");
#endif
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = i;
      rc_test_tmp = http_curl_send(ctx, &req, &res);
      g_mock_alloc_fail = 0;
      if (res) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
        c_abstract_http_mock_free(res);
        res = NULL;
      }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
      if (g_mock_curl_cookies) {
        curl_slist_free_all(g_mock_curl_cookies);
        g_mock_curl_cookies = NULL;
      }
#endif
      if (rc_test_tmp == 0)
        break;
    }
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_multi_socket_cb(NULL, 0, HTTP_LOOP_ERROR, ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_multi_timer_cb(NULL, 0, ctx));
  g_mock_curl_check_multi_info_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            abstract_http_test_multi_socket_cb(NULL, 0, HTTP_LOOP_ERROR, ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            abstract_http_test_multi_timer_cb(NULL, 0, ctx));
  g_mock_curl_check_multi_info_fail = 0;
  g_mock_curl_cookies = NULL;
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));
  PASS();
}

NO_DISCARD static c_abstract_http_error_t
curl_mock_upload_cb_abort(void *user_data, void *buffer, size_t max_bytes,
                          size_t *out_bytes_read) {
  (void)user_data;
  (void)buffer;
  (void)max_bytes;
  (void)out_bytes_read;
  return C_ABSTRACT_HTTP_ERR_INVAL;
}

TEST test_curl_send_upload_chunked_abort(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  MockServerPtr server = NULL;
  int port;
  struct curl_TestUploadState up_state;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));
  port = math_mock_server_get_port(server);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req, port));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "Expect", ""));
  req.method = HTTP_POST;
  req.read_chunk = curl_mock_upload_cb_abort;
  req.read_chunk_user_data = &up_state;
  req.expected_body_len = 4;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_curl_send(ctx, &req, &res));
  ASSERT(res == NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_free(ctx));
  {
    c_abstract_http_error_t rc_cleanup = http_curl_global_cleanup();
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_cleanup);
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));
  PASS();
}

TEST test_curl_init_fails(void) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  struct HttpTransportContext *ctx = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_cleanup());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_cleanup());
  g_mock_curl_init_fail = 3;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_curl_global_init());
  g_mock_curl_init_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_curl_context_init(&ctx));
  g_mock_curl_init_fail = 2;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_curl_context_init(&ctx));
  g_mock_curl_init_fail = 0;

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_curl_context_init(&ctx));
  g_mock_alloc_fail = 0;
#else
  SKIP();
#endif
  PASS();
}

TEST test_curl_send_oom(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  MockServerPtr server = NULL;
  int port;
  int i;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));
  port = math_mock_server_get_port(server);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_curl_context_init(&ctx));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_request(&req, port));

  for (i = 0; i < 15; i++) {
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = i;
    {
      int rc_test_tmp = http_curl_send(ctx, &req, &res);
      g_mock_alloc_fail = 0;
      if (rc_test_tmp == 0) {
        if (res) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
          free(res);
          res = NULL;
        }
        break;
      }
    }
    g_mock_alloc_fail = 0;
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

SUITE(http_curl_suite) {
  RUN_TEST(test_curl_send_cookies);
  RUN_TEST(test_curl_send_upload_chunked_abort);
  RUN_TEST(test_curl_init_fails);
  RUN_TEST(test_curl_send_oom);
  RUN_TEST(test_curl_send_chunked_methods);
  RUN_TEST(test_curl_send_multi);
  RUN_TEST(test_curl_send_multi_oom);
  RUN_TEST(test_curl_send_multi_setopt_fail);
  RUN_TEST(test_curl_multi_callbacks_coverage);
  RUN_TEST(test_curl_send_setopt_fail_with_headers);
  RUN_TEST(test_curl_send_multi_cleanup_partial);
  RUN_TEST(test_curl_cleanup_and_multi_regressions);
  RUN_TEST(test_curl_send_setopt_fail);
  RUN_TEST(test_curl_send_perform_errors);
  RUN_TEST(test_curl_payload_methods);

  RUN_TEST(test_curl_unsupported_methods);

  RUN_TEST(test_curl_send_unsupported_protocol);
  RUN_TEST(test_curl_send_resolve_error);

  RUN_TEST(test_curl_send_write_oom);

  RUN_TEST(test_curl_edge_cases);

  RUN_TEST(test_curl_global_lifecycle);
  RUN_TEST(test_curl_context_lifecycle);
  RUN_TEST(test_curl_config_application);
  RUN_TEST(test_curl_http3_config);
  RUN_TEST(test_curl_send_connection_failure);
  RUN_TEST(test_curl_send_invalid_arguments);
  RUN_TEST(test_curl_send_chunked);
  RUN_TEST(test_curl_send_chunked_abort);
  RUN_TEST(test_curl_send_upload_chunked);
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_CURL_H */
