/**
 * @file test_http_winhttp.h
 * @brief Integration and unit tests for WinHTTP Backend.
 *
 * Verifies initialization, handle lifecycle management, configuration
 * application, synchronous/asynchronous sending, OOM conditions, and error
 * handling.
 *
 * @author Samuel Marks
 */

#ifndef TEST_HTTP_WINHTTP_H
#define TEST_HTTP_WINHTTP_H

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* clang-format off */
#include <errno.h>
#include <greatest.h>
#include <stdlib.h>
#include <string.h>

#include <c_abstract_http/event_loop.h>
#include <c_abstract_http/http_types.h>
#include <c_abstract_http/http_winhttp.h>
#include "mock_alloc.h"
#include "abstract_http_test_helpers/mock_server.h"
/* clang-format on */

#if defined(_WIN32)
__declspec(dllimport) void __stdcall Sleep(unsigned long dwMilliseconds);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_winhttp_slot_guard(int mode);
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_winhttp_wincrypt_fault(int kind, int val);
#endif

/** @brief Helper structure for chunk testing */
struct winhttp_TestChunkState {
  /** @brief Call count */
  int call_count;
  /** @brief Total bytes */
  size_t total_bytes;
  /** @brief Abort on call */
  int abort_on_call;
};

NO_DISCARD static c_abstract_http_error_t
winhttp_chunk_cb(void *user_data, const void *data, size_t length) {
  struct winhttp_TestChunkState *state =
      (struct winhttp_TestChunkState *)user_data;
  (void)data;
  state->call_count++;
  state->total_bytes += length;
  if (state->abort_on_call > 0 && state->call_count >= state->abort_on_call) {
    return 1;
  }
  return 0;
}

NO_DISCARD static c_abstract_http_error_t winhttp_read_cb(void *user_data,
                                                          void *buffer,
                                                          size_t max_len,
                                                          size_t *out_len) {
  struct winhttp_TestChunkState *state =
      (struct winhttp_TestChunkState *)user_data;
  state->call_count++;
  if (state->abort_on_call > 0 && state->call_count >= state->abort_on_call) {
    return 1;
  }
  if (state->call_count == 1) {
    size_t to_copy = (max_len < 5) ? max_len : 5;
    memcpy(buffer, "CHUNK", to_copy);
    *out_len = to_copy;
    return 0;
  }
  *out_len = 0; /* EOF */
  return 0;
}

/** @brief Test WinHTTP lifecycle */
TEST test_winhttp_lifecycle(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct HttpTransportContext *ctx = NULL;

  /* Global init/cleanup */
  rc = http_winhttp_global_init();
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  rc = http_winhttp_global_cleanup();
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  /* Context init NULL check */
  rc = http_winhttp_context_init(NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, rc);

  /* Context init success */
  rc = http_winhttp_context_init(&ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT(ctx != NULL);

  /* Free NULL and ctx */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_free(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_free(ctx));

#if !defined(_WIN32)
  g_mock_winhttp_context_init_fail = 1;
  rc = http_winhttp_context_init(&ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  g_mock_winhttp_context_init_fail = 0;

  g_mock_winhttp_open_fail = 1;
  rc = http_winhttp_context_init(&ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  g_mock_winhttp_open_fail = 0;

  g_mock_alloc_fail = 1;
  rc = http_winhttp_context_init(&ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  g_mock_alloc_fail = 0;
#endif

  PASS();
}

/** @brief Test WinHTTP configuration */
TEST test_winhttp_config_usage(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  char *_ast_strdup_0 = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpConfig cfg;

  rc = http_winhttp_context_init(&ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  rc = http_config_init(&cfg);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  /* NULL checks */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_winhttp_config_apply(NULL, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_winhttp_config_apply(ctx, NULL));

  /* Various timeouts */
  cfg.timeout_ms = 5000;
  cfg.connect_timeout_ms = 1000;
  cfg.read_timeout_ms = 2000;
  cfg.write_timeout_ms = 3000;
  cfg.verify_peer = 0;
  cfg.verify_host = 0;
  cfg.follow_redirects = 0;

  rc = http_winhttp_config_apply(ctx, &cfg);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  cfg.follow_redirects = 1;
  rc = http_winhttp_config_apply(ctx, &cfg);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  /* Proxy config */
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_mock_strdup("http://127.0.0.1:8888", &_ast_strdup_0));
  cfg.proxy_url = _ast_strdup_0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("admin", &_ast_strdup_0));
  cfg.proxy_username = _ast_strdup_0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("secret", &_ast_strdup_0));
  cfg.proxy_password = _ast_strdup_0;

  rc = http_winhttp_config_apply(ctx, &cfg);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

#if !defined(_WIN32)
  g_mock_winhttp_set_timeouts_fail = 1;
  rc = http_winhttp_config_apply(ctx, &cfg);
  g_mock_winhttp_set_timeouts_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  g_mock_alloc_fail = 1;
  rc = http_winhttp_config_apply(ctx, &cfg);
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);

  g_mock_winhttp_set_option_fail = 1;
  rc = http_winhttp_config_apply(ctx, &cfg);
  g_mock_winhttp_set_option_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
#endif

  /* Timeout ms only */
  cfg.timeout_ms = 1000;
  cfg.connect_timeout_ms = 0;
  cfg.read_timeout_ms = 0;
  cfg.write_timeout_ms = 0;
  rc = http_winhttp_config_apply(ctx, &cfg);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  /* Read and write timeout only */
  cfg.timeout_ms = 0;
  cfg.connect_timeout_ms = 0;
  cfg.read_timeout_ms = 100;
  cfg.write_timeout_ms = 100;
  rc = http_winhttp_config_apply(ctx, &cfg);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  /* Proxy without credentials */
  free((void *)cfg.proxy_username);
  cfg.proxy_username = NULL;
  free((void *)cfg.proxy_password);
  cfg.proxy_password = NULL;
  rc = http_winhttp_config_apply(ctx, &cfg);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  /* No proxy (default proxy) */
  free((void *)cfg.proxy_url);
  cfg.proxy_url = NULL;
  rc = http_winhttp_config_apply(ctx, &cfg);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_free(ctx));
  PASS();
}

/** @brief Test WinHTTP send validation */
TEST test_winhttp_send_null_checks(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;

  rc = http_winhttp_context_init(&ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  rc = http_request_init(&req);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  /* Null checks */
  rc = http_winhttp_send(NULL, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, rc);
  rc = http_winhttp_send(ctx, NULL, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, rc);
  rc = http_winhttp_send(ctx, &req, NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, rc);
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, rc);
  {
    void *saved = *(void **)ctx;
    *(void **)ctx = NULL;
    rc = http_winhttp_send(ctx, &req, &res);
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, rc);
    *(void **)ctx = saved;
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_free(ctx));
  PASS();
}

/** @brief Test WinHTTP send failure paths */
TEST test_winhttp_send_fail(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  char *_ast_strdup_1 = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;

  rc = http_winhttp_context_init(&ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  rc = http_request_init(&req);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  /* Invalid URL syntax */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("not_a_url", &_ast_strdup_1));
  req.url = _ast_strdup_1;

  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, rc);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_free(ctx));
  PASS();
}

/** @brief Test WinHTTP methods and headers */
TEST test_winhttp_send_methods_and_headers(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  char *url_dup = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  enum HttpMethod methods[11];
  size_t i;
#if defined(_WIN32)
  MockServerPtr server = NULL;
  char url_buf[128];
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(url_buf, sizeof(url_buf), "http://127.0.0.1:%d/test",
            math_mock_server_get_port(server));
#else
  c89stringutils_snprintf(url_buf, sizeof(url_buf), "http://127.0.0.1:%d/test",
                          math_mock_server_get_port(server));
#endif
#endif

  methods[0] = HTTP_GET;
  methods[1] = HTTP_POST;
  methods[2] = HTTP_PUT;
  methods[3] = HTTP_DELETE;
  methods[4] = HTTP_HEAD;
  methods[5] = HTTP_OPTIONS;
  methods[6] = HTTP_TRACE;
  methods[7] = HTTP_QUERY;
  methods[8] = HTTP_CONNECT;
  methods[9] = HTTP_PATCH;
  methods[10] = (enum HttpMethod)99;

  rc = http_winhttp_context_init(&ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  for (i = 0; i < 11; ++i) {
    rc = http_request_init(&req);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

#if defined(_WIN32)
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_mock_strdup(url_buf, &url_dup));
#else
    ASSERT_EQ(
        C_ABSTRACT_HTTP_SUCCESS,
        c_abstract_http_mock_strdup("https://127.0.0.1:8443/test", &url_dup));
#endif
    req.url = url_dup;
    req.method = methods[i];

    rc = http_headers_add(&req.headers, "X-Custom", "Value");
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

    res = NULL;
    rc = http_winhttp_send(ctx, &req, &res);
    if (methods[i] == HTTP_CONNECT) {
      if (res) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
        free(res);
      }
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
      continue;
    }
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
    ASSERT(res != NULL);
    ASSERT_EQ(200, res->status_code);

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }

#if defined(_WIN32)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));
#endif
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_free(ctx));
  PASS();
}

/** @brief Test WinHTTP cookies handling */
TEST test_winhttp_send_cookies(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  char *url_dup = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpCookieJar jar;
#if defined(_WIN32)
  MockServerPtr server = NULL;
  char url_buf[128];
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(url_buf, sizeof(url_buf), "http://127.0.0.1:%d/test",
            math_mock_server_get_port(server));
#else
  c89stringutils_snprintf(url_buf, sizeof(url_buf), "http://127.0.0.1:%d/test",
                          math_mock_server_get_port(server));
#endif
#endif

  rc = http_winhttp_context_init(&ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  rc = http_cookie_jar_init(&jar);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  rc = http_cookie_jar_set(&jar, "session", "xyz123");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  {
    struct HttpConfig cfg;
    rc = http_config_init(&cfg);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
    cfg.cookie_jar = &jar;
    rc = http_winhttp_config_apply(ctx, &cfg);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));
  }

  rc = http_request_init(&req);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

#if defined(_WIN32)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup(url_buf, &url_dup));
#else
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_mock_strdup("http://127.0.0.1:8080/cookies", &url_dup));
#endif
  req.url = url_dup;

#if !defined(_WIN32)
  g_mock_winhttp_cookie_count = 1;
#endif

  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT(res != NULL);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));
#if defined(_WIN32)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));
#endif
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_free(ctx));
  PASS();
}

/** @brief Test WinHTTP chunked streaming response */
TEST test_winhttp_send_chunked(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  char *url_dup = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct winhttp_TestChunkState state;
#if defined(_WIN32)
  MockServerPtr server = NULL;
  char url_buf[128];
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(url_buf, sizeof(url_buf), "http://127.0.0.1:%d/test",
            math_mock_server_get_port(server));
#else
  c89stringutils_snprintf(url_buf, sizeof(url_buf), "http://127.0.0.1:%d/test",
                          math_mock_server_get_port(server));
#endif
#endif
  memset(&state, 0, sizeof(state));

  rc = http_winhttp_context_init(&ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  rc = http_request_init(&req);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

#if defined(_WIN32)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup(url_buf, &url_dup));
#else
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_mock_strdup("http://127.0.0.1:8080/stream", &url_dup));
#endif
  req.url = url_dup;
  req.on_chunk = winhttp_chunk_cb;
  req.on_chunk_user_data = &state;

#if !defined(_WIN32)
  g_mock_winhttp_read_chunks = 2;
#endif

  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT(res != NULL);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
#if defined(_WIN32)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));
#endif
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_free(ctx));
  PASS();
}

/** @brief Test WinHTTP chunked response abort */
TEST test_winhttp_send_chunked_abort(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  char *url_dup = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct winhttp_TestChunkState state;
#if defined(_WIN32)
  MockServerPtr server = NULL;
  char url_buf[128];
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(url_buf, sizeof(url_buf), "http://127.0.0.1:%d/test",
            math_mock_server_get_port(server));
#else
  c89stringutils_snprintf(url_buf, sizeof(url_buf), "http://127.0.0.1:%d/test",
                          math_mock_server_get_port(server));
#endif
#endif
  memset(&state, 0, sizeof(state));
  state.abort_on_call = 1;

  rc = http_winhttp_context_init(&ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  rc = http_request_init(&req);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

#if defined(_WIN32)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup(url_buf, &url_dup));
#else
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_mock_strdup("http://127.0.0.1:8080/abort", &url_dup));
#endif
  req.url = url_dup;
  req.on_chunk = winhttp_chunk_cb;
  req.on_chunk_user_data = &state;

#if !defined(_WIN32)
  g_mock_winhttp_read_chunks = 2;
#endif

  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT(rc != C_ABSTRACT_HTTP_SUCCESS);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
#if defined(_WIN32)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));
#endif
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_free(ctx));
  PASS();
}

/** @brief Test WinHTTP upload chunked */
TEST test_winhttp_send_upload_chunked(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  char *url_dup = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct winhttp_TestChunkState state;
#if defined(_WIN32)
  MockServerPtr server = NULL;
  char url_buf[128];
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(url_buf, sizeof(url_buf), "http://127.0.0.1:%d/test",
            math_mock_server_get_port(server));
#else
  c89stringutils_snprintf(url_buf, sizeof(url_buf), "http://127.0.0.1:%d/test",
                          math_mock_server_get_port(server));
#endif
#endif
  memset(&state, 0, sizeof(state));

  rc = http_winhttp_context_init(&ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  rc = http_request_init(&req);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

#if defined(_WIN32)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup(url_buf, &url_dup));
#else
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_mock_strdup("http://127.0.0.1:8080/upload", &url_dup));
#endif
  req.url = url_dup;
  req.method = HTTP_POST;
  req.read_chunk = winhttp_read_cb;
  req.read_chunk_user_data = &state;
  req.expected_body_len = 5;

  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT(res != NULL);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* Upload chunk abort */
  rc = http_request_init(&req);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
#if defined(_WIN32)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup(url_buf, &url_dup));
#else
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://127.0.0.1:8080/upload_abort",
                                        &url_dup));
#endif
  req.url = url_dup;
  req.method = HTTP_POST;
  memset(&state, 0, sizeof(state));
  state.abort_on_call = 1;
  req.read_chunk = winhttp_read_cb;
  req.read_chunk_user_data = &state;
  req.expected_body_len = 5;

  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT(rc != C_ABSTRACT_HTTP_SUCCESS);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

#if defined(_WIN32)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));
#endif
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_free(ctx));
  PASS();
}

/** @brief Test WinHTTP send multi */
TEST test_winhttp_send_multi(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  char *url_dup = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct ModalityEventLoop *loop = NULL;
  struct HttpRequest req;
  struct HttpMultiRequest multi;
  struct HttpFuture *futures[1];
  struct HttpRequest *reqs[1];
  struct HttpFuture f1;
#if defined(_WIN32)
  MockServerPtr server = NULL;
  char url_buf[128];
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_init(&server));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_start(server));
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(url_buf, sizeof(url_buf), "http://127.0.0.1:%d/test",
            math_mock_server_get_port(server));
#else
  c89stringutils_snprintf(url_buf, sizeof(url_buf), "http://127.0.0.1:%d/test",
                          math_mock_server_get_port(server));
#endif
#endif

  rc = http_winhttp_context_init(&ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  rc = http_loop_init(&loop);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  rc = http_request_init(&req);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
#if defined(_WIN32)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup(url_buf, &url_dup));
#else
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_mock_strdup("http://127.0.0.1:8080/multi", &url_dup));
#endif
  req.url = url_dup;

  reqs[0] = &req;
  multi.requests = reqs;
  multi.count = 1;

  memset(&f1, 0, sizeof(f1));
  futures[0] = &f1;

  /* Null checks */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_winhttp_send_multi(NULL, loop, &multi, futures));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_winhttp_send_multi(ctx, loop, NULL, futures));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_winhttp_send_multi(ctx, loop, &multi, NULL));

  /* Empty multi batch with NULL loop and active loop */
  multi.count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_winhttp_send_multi(ctx, NULL, &multi, futures));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_winhttp_send_multi(ctx, loop, &multi, futures));
  multi.count = 1;

  rc = http_winhttp_send_multi(ctx, loop, &multi, futures);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

#if defined(_WIN32)
  {
    int wait_cycles = 0;
    while (!f1.is_ready && wait_cycles < 500) {
      Sleep(10);
      wait_cycles++;
    }
  }
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
  memset(&f1, 0, sizeof(f1));

#if !defined(_WIN32)
  g_mock_winhttp_queue_work_item_fail = 1;
  rc = http_winhttp_send_multi(ctx, loop, &multi, futures);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  ASSERT_EQ(1, f1.is_ready);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, f1.error_code);
  ASSERT(f1.response == NULL);
  g_mock_winhttp_queue_work_item_fail = 0;

  memset(&f1, 0, sizeof(f1));
  g_mock_alloc_fail = 1;
  rc = http_winhttp_send_multi(ctx, loop, &multi, futures);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  ASSERT_EQ(1, f1.is_ready);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, f1.error_code);
  ASSERT(f1.response == NULL);
  g_mock_alloc_fail = 0;
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
#if defined(_WIN32)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(server));
#endif
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_free(ctx));
  PASS();
}

#if !defined(_WIN32)
NO_DISCARD static c_abstract_http_error_t
mock_winhttp_fail_wakeup(void *user_ctx) {
  (void)user_ctx;
  return 1;
}

/** @brief Test WinHTTP send mock failure branches */
TEST test_winhttp_send_mock_failures(void) {
  c_abstract_http_error_t rc;
  char *url_dup = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;

  rc = http_winhttp_context_init(&ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  rc = http_request_init(&req);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_mock_strdup("http://127.0.0.1:8080/test", &url_dup));
  req.url = url_dup;

  /* wUrl alloc fail */
  g_mock_alloc_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  g_mock_alloc_fail = 0;

  /* crack url fail */
  g_mock_winhttp_crack_url_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, rc);
  g_mock_winhttp_crack_url_fail = 0;

  /* URL without path */
  free(url_dup);
  url_dup = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("http://127.0.0.1:8080", &url_dup));
  req.url = url_dup;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }
  free(url_dup);
  url_dup = NULL;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_mock_strdup("http://127.0.0.1:8080/test", &url_dup));
  req.url = url_dup;

  /* hostName / urlPath alloc fail */
  g_mock_alloc_fail = 2;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  g_mock_alloc_fail = 0;

  /* WinHttpConnect fail */
  g_mock_winhttp_connect_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  g_mock_winhttp_connect_fail = 0;

  /* WinHttpOpenRequest fail */
  g_mock_winhttp_open_request_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  g_mock_winhttp_open_request_fail = 0;

  /* WinHttpSendRequest fail */
  g_mock_winhttp_send_request_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  g_mock_winhttp_send_request_fail = 0;

  /* WinHttpReceiveResponse fail */
  g_mock_winhttp_receive_response_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  g_mock_winhttp_receive_response_fail = 0;

  /* WinHttpQueryHeaders fail */
  g_mock_winhttp_query_headers_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  g_mock_winhttp_query_headers_fail = 0;

  /* readBuf alloc fail */
  g_mock_winhttp_read_buf_alloc_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  g_mock_winhttp_read_buf_alloc_fail = 0;

  /* QueryDataAvailable fail */
  g_mock_winhttp_query_data_available_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  g_mock_winhttp_query_data_available_fail = 0;

  /* ReadData fail */
  g_mock_winhttp_read_chunks = 1;
  g_mock_winhttp_read_data_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  g_mock_winhttp_read_data_fail = 0;
  g_mock_winhttp_read_chunks = 0;

  /* totalBody realloc fail (chunk 1 and chunk 2 without double-free) */
  g_mock_winhttp_read_chunks = 1;
  g_mock_winhttp_total_body_realloc_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  ASSERT(res == NULL);
  g_mock_winhttp_total_body_realloc_fail = 0;
  g_mock_winhttp_read_chunks = 0;

  g_mock_winhttp_read_chunks = 2;
  g_mock_winhttp_total_body_realloc_fail = 2;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  ASSERT(res == NULL);
  g_mock_winhttp_total_body_realloc_fail = 0;
  g_mock_winhttp_read_chunks = 0;

  /* res alloc fail */
  g_mock_winhttp_res_alloc_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  g_mock_winhttp_res_alloc_fail = 0;

  /* response_init fail */
  g_mock_winhttp_response_init_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  g_mock_winhttp_response_init_fail = 0;

  /* POST body without read_chunk */
  req.method = HTTP_POST;
  req.body = "payload";
  req.body_len = 7;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }
  req.body = NULL;
  req.body_len = 0;
  req.method = HTTP_GET;

  /* read_chunk with send_request fail */
  {
    struct winhttp_TestChunkState state;
    memset(&state, 0, sizeof(state));
    req.read_chunk = winhttp_read_cb;
    req.read_chunk_user_data = &state;
    req.expected_body_len = 5;
    g_mock_winhttp_send_request_fail = 1;
    rc = http_winhttp_send(ctx, &req, &res);
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
    g_mock_winhttp_send_request_fail = 0;

    /* read_chunk with write_data fail */
    memset(&state, 0, sizeof(state));
    g_mock_winhttp_write_data_fail = 1;
    rc = http_winhttp_send(ctx, &req, &res);
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
    g_mock_winhttp_write_data_fail = 0;
    req.read_chunk = NULL;
  }

  /* headers_to_wide_block fail */
  rc = http_headers_add(&req.headers, "X-Fail", "Val");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  g_mock_alloc_count = 3;
  g_mock_alloc_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_alloc_fail = 0;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_free(ctx));
  PASS();
}

/** @brief Test WinHTTP coverage branches */
TEST test_winhttp_coverage_branches(void) {
  c_abstract_http_error_t rc;
  char *url_dup = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpConfig cfg;
  struct HttpCookieJar jar;
  struct winhttp_TestChunkState state;

  /* 1. Context init config failure */
  g_mock_alloc_count = 1;
  g_mock_alloc_fail = 1;
  rc = http_winhttp_context_init(&ctx);
  g_mock_alloc_fail = 0;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);

  /* 2. Context init */
  rc = http_winhttp_context_init(&ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  rc = http_config_init(&cfg);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  /* 3. Config apply proxy user/pass alloc fail */
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_mock_strdup("http://127.0.0.1:8888", &cfg.proxy_url));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("admin", &cfg.proxy_username));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("secret", &cfg.proxy_password));
  g_mock_alloc_count = 1;
  g_mock_alloc_fail = 1;
  rc = http_winhttp_config_apply(ctx, &cfg);
  g_mock_alloc_fail = 0;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);

  g_mock_alloc_count = 2;
  g_mock_alloc_fail = 1;
  rc = http_winhttp_config_apply(ctx, &cfg);
  g_mock_alloc_fail = 0;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));

  /* 4. Send with hostName alloc fail (alloc 1) and urlPath alloc fail (alloc 2)
   */
  rc = http_request_init(&req);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_mock_strdup("http://127.0.0.1:8080/path", &url_dup));
  req.url = url_dup;

  g_mock_alloc_count = 1;
  g_mock_alloc_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_alloc_fail = 0;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);

  g_mock_alloc_count = 2;
  g_mock_alloc_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_alloc_fail = 0;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);

  /* 5. Send with connect fail and open_request fail */
  g_mock_winhttp_connect_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_winhttp_connect_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  g_mock_winhttp_open_request_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_winhttp_open_request_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  /* 6. Send with security_flags, disable_redirects, cookies in jar, and headers
   * add fail */
  rc = http_cookie_jar_init(&jar);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  rc = http_cookie_jar_set(&jar, "cookie1", "val1");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  rc = http_config_init(&cfg);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  cfg.verify_peer = 0;
  cfg.verify_host = 0;
  cfg.follow_redirects = 0;
  cfg.cookie_jar = &jar;
  rc = http_winhttp_config_apply(ctx, &cfg);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));

  rc = http_headers_add(&req.headers, "X-Header", "Value");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  g_mock_winhttp_add_request_headers_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_winhttp_add_request_headers_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  /* 7. Send request fail without read_chunk */
  g_mock_winhttp_send_request_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_winhttp_send_request_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  /* 8. Receive response fail, query headers fail, read buf alloc fail */
  g_mock_winhttp_receive_response_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_winhttp_receive_response_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  g_mock_winhttp_query_headers_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_winhttp_query_headers_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  g_mock_winhttp_read_buf_alloc_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_winhttp_read_buf_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);

  /* 9. Query data available fail, read data fail, on_chunk abort */
  g_mock_winhttp_query_data_available_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_winhttp_query_data_available_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  g_mock_winhttp_read_chunks = 1;
  g_mock_winhttp_read_data_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_winhttp_read_data_fail = 0;
  g_mock_winhttp_read_chunks = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  memset(&state, 0, sizeof(state));
  state.abort_on_call = 1;
  req.on_chunk = winhttp_chunk_cb;
  req.on_chunk_user_data = &state;
  g_mock_winhttp_read_chunks = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_winhttp_read_chunks = 0;
  ASSERT(rc != C_ABSTRACT_HTTP_SUCCESS);
  req.on_chunk = NULL;

  /* 10. totalBody realloc fail, res alloc fail, response_init fail */
  g_mock_winhttp_read_chunks = 1;
  g_mock_winhttp_total_body_realloc_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_winhttp_total_body_realloc_fail = 0;
  g_mock_winhttp_read_chunks = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);

  g_mock_winhttp_res_alloc_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_winhttp_res_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);

  g_mock_winhttp_response_init_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_winhttp_response_init_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);

  /* totalBody freed on cleanup */
  g_mock_winhttp_read_chunks = 1;
  g_mock_winhttp_res_alloc_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_winhttp_read_chunks = 0;
  g_mock_winhttp_res_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);

  /* Large chunk > 8192 and status code 404 */
  g_mock_winhttp_read_chunks = 3;
  g_mock_winhttp_status_code = 404;
  rc = http_winhttp_send(ctx, &req, &res);
  g_mock_winhttp_read_chunks = 0;
  g_mock_winhttp_status_code = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }

  /* 11. Cookie parsing in response with semicolon */
  g_mock_winhttp_cookie_count = 2;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }

  /* 11b. Cookie set failure */
  g_mock_winhttp_cookie_count = 1;
  g_mock_winhttp_cookie_set_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }
  g_mock_winhttp_cookie_set_fail = 0;

  /* 11c. Close handle failure */
  g_mock_winhttp_close_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }
  g_mock_winhttp_close_fail = 2;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }
  /* Close handle failure when rc is already an error */
  g_mock_winhttp_close_fail = 1;
  g_mock_winhttp_send_request_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  g_mock_winhttp_send_request_fail = 0;
  g_mock_winhttp_close_fail = 0;
  /* Close handle failure on hConnect when rc is already an error */
  g_mock_winhttp_close_fail = 2;
  g_mock_winhttp_send_request_fail = 1;
  rc = http_winhttp_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  g_mock_winhttp_send_request_fail = 0;
  g_mock_winhttp_close_fail = 0;

  /* 11d. 5-char scheme other than https */
  free(url_dup);
  url_dup = NULL;
  req.url = NULL;
  {
    char *u = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_strdup("gtest://127.0.0.1:8080/test", &u));
    req.url = u;
    rc = http_winhttp_send(ctx, &req, &res);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
    if (res) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
      free(res);
      res = NULL;
    }
    free(u);
  }

  /* 11e. URL without port */
  {
    char *u = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_strdup("http://127.0.0.1/test", &u));
    req.url = u;
    rc = http_winhttp_send(ctx, &req, &res);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
    if (res) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
      free(res);
      res = NULL;
    }
    free(u);
  }

  /* 11f. URL without port and without path */
  {
    char *u = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_strdup("http://127.0.0.1", &u));
    req.url = u;
    rc = http_winhttp_send(ctx, &req, &res);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
    if (res) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
      free(res);
      res = NULL;
    }
    free(u);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_strdup("http://127.0.0.1:8080/test", &u));
    req.url = u;
  }

  /* 11g. Config timeouts and proxy permutations */
  {
    struct HttpConfig tcfg_perm;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&tcfg_perm));
    tcfg_perm.timeout_ms = 0;
    tcfg_perm.connect_timeout_ms = 10;
    rc = http_winhttp_config_apply(ctx, &tcfg_perm);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
    tcfg_perm.connect_timeout_ms = 0;
    tcfg_perm.read_timeout_ms = 10;
    rc = http_winhttp_config_apply(ctx, &tcfg_perm);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
    tcfg_perm.read_timeout_ms = 0;
    tcfg_perm.write_timeout_ms = 10;
    rc = http_winhttp_config_apply(ctx, &tcfg_perm);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
    tcfg_perm.write_timeout_ms = 0;
    rc = http_winhttp_config_apply(ctx, &tcfg_perm);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
    /* Proxy username without password */
    ASSERT_EQ(
        C_ABSTRACT_HTTP_SUCCESS,
        c_abstract_http_strdup("http://127.0.0.1:8080", &tcfg_perm.proxy_url));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_strdup("user", &tcfg_perm.proxy_username));
    tcfg_perm.proxy_password = NULL;
    rc = http_winhttp_config_apply(ctx, &tcfg_perm);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&tcfg_perm));
  }

  /* 11h. Cookie jar with count == 0 */
  {
    struct HttpCookieJar empty_jar;
    struct HttpConfig jcfg;
    memset(&empty_jar, 0, sizeof(empty_jar));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&jcfg));
    jcfg.cookie_jar = &empty_jar;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &jcfg));
    rc = http_winhttp_send(ctx, &req, &res);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
    if (res) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
      free(res);
      res = NULL;
    }
    jcfg.cookie_jar = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &jcfg));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&jcfg));
  }

  /* 12. Send multi with loop wakeup failure and queue fail */
  {
    struct ModalityEventLoop *loop = NULL;
    struct HttpLoopHooks hooks;
    struct HttpMultiRequest multi;
    struct HttpFuture *futures[1];
    struct HttpRequest *reqs[1];
    struct HttpFuture f1;

    memset(&hooks, 0, sizeof(hooks));
    hooks.wakeup = mock_winhttp_fail_wakeup;
    rc = http_loop_init_external(&loop, &hooks);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

    reqs[0] = &req;
    multi.requests = reqs;
    multi.count = 1;
    memset(&f1, 0, sizeof(f1));
    futures[0] = &f1;

    rc = http_winhttp_send_multi(ctx, loop, &multi, futures);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));

    memset(&f1, 0, sizeof(f1));
    rc = http_winhttp_send_multi(ctx, NULL, &multi, futures);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));

    memset(&f1, 0, sizeof(f1));
    g_mock_winhttp_queue_work_item_fail = 1;
    rc = http_winhttp_send_multi(ctx, loop, &multi, futures);
    g_mock_winhttp_queue_work_item_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_free(ctx));
  PASS();
}
#endif

TEST test_winhttp_protocol_user_agent_and_async_callback(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpConfig cfg;
  struct HttpRequest r1, r2;
  struct HttpMultiRequest multi;
  struct HttpFuture f1, f2;
  struct HttpFuture *futs[2];
  struct ModalityEventLoop *loop = NULL;
  struct winhttp_TestChunkState up_st;
  char *u1 = NULL;
  char *u2 = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));

  free(cfg.user_agent);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("CustomWinHttpUA/2.0", &cfg.user_agent));
  cfg.version_mask = HTTP_VERSION_2 | HTTP_VERSION_3;
  cfg.http3_fallback = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));

#if !defined(_WIN32)
  cfg.version_mask = HTTP_VERSION_3;
  cfg.http3_fallback = 0;
  g_mock_winhttp_set_option_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_winhttp_config_apply(ctx, &cfg));
  cfg.http3_fallback = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));
  g_mock_winhttp_set_option_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("https://127.0.0.1:8443/a1", &u1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("http://127.0.0.1:8080/a2", &u2));
  r1.url = u1;
  memset(&up_st, 0, sizeof(up_st));
  r1.method = HTTP_POST;
  r1.read_chunk = winhttp_read_cb;
  r1.read_chunk_user_data = &up_st;
  r1.expected_body_len = 5;
  r2.url = u2;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &r1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &r2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  memset(&f1, 0, sizeof(f1));
  memset(&f2, 0, sizeof(f2));
  futs[0] = &f1;
  futs[1] = &f2;

  g_mock_winhttp_read_chunks = 2;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_winhttp_send_multi(ctx, loop, &multi, futs));
  ASSERT_EQ(1, f1.is_ready);
  ASSERT_EQ(1, f2.is_ready);
  ASSERT_EQ(200, f1.response->status_code);
  ASSERT_EQ(200, f2.response->status_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));
  g_mock_winhttp_read_chunks = 0;

  {
    int k;
    struct HttpRequest bad_req;
    struct HttpMultiRequest m1;
    struct HttpFuture bf;
    struct HttpFuture *bfs[1];
    bfs[0] = &bf;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&bad_req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&m1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&m1, &bad_req));
    memset(&bf, 0, sizeof(bf));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              http_winhttp_send_multi(ctx, loop, &m1, bfs));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&m1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&bad_req));

    g_mock_winhttp_open_fail = 1;
    memset(&f1, 0, sizeof(f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_winhttp_send_multi(ctx, loop, &multi, futs));
    g_mock_winhttp_open_fail = 0;

    g_mock_winhttp_crack_url_fail = 1;
    memset(&f1, 0, sizeof(f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              http_winhttp_send_multi(ctx, loop, &multi, futs));
    g_mock_winhttp_crack_url_fail = 0;

    g_mock_winhttp_connect_fail = 1;
    memset(&f1, 0, sizeof(f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_winhttp_send_multi(ctx, loop, &multi, futs));
    g_mock_winhttp_connect_fail = 0;

    g_mock_winhttp_open_request_fail = 1;
    memset(&f1, 0, sizeof(f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_winhttp_send_multi(ctx, loop, &multi, futs));
    g_mock_winhttp_open_request_fail = 0;

    g_mock_winhttp_send_request_fail = 1;
    memset(&f1, 0, sizeof(f1));
    memset(&f2, 0, sizeof(f2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_winhttp_send_multi(ctx, loop, &multi, futs));
    g_mock_winhttp_send_request_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));

    g_mock_winhttp_receive_response_fail = 1;
    up_st.call_count = 0;
    memset(&f1, 0, sizeof(f1));
    memset(&f2, 0, sizeof(f2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_winhttp_send_multi(ctx, loop, &multi, futs));
    g_mock_winhttp_receive_response_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));

    g_mock_winhttp_query_headers_fail = 1;
    up_st.call_count = 0;
    memset(&f1, 0, sizeof(f1));
    memset(&f2, 0, sizeof(f2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_winhttp_send_multi(ctx, loop, &multi, futs));
    g_mock_winhttp_query_headers_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));

    g_mock_winhttp_query_data_available_fail = 1;
    up_st.call_count = 0;
    memset(&f1, 0, sizeof(f1));
    memset(&f2, 0, sizeof(f2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_winhttp_send_multi(ctx, loop, &multi, futs));
    g_mock_winhttp_query_data_available_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));

    g_mock_winhttp_read_data_fail = 1;
    g_mock_winhttp_read_chunks = 1;
    up_st.call_count = 0;
    memset(&f1, 0, sizeof(f1));
    memset(&f2, 0, sizeof(f2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_winhttp_send_multi(ctx, loop, &multi, futs));
    g_mock_winhttp_read_data_fail = 0;
    g_mock_winhttp_read_chunks = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));

    cfg.verify_peer = 0;
    cfg.follow_redirects = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_headers_add(&r1.headers, "X-Win", "1"));
    r1.on_chunk = winhttp_chunk_cb;
    {
      struct winhttp_TestChunkState dst;
      memset(&dst, 0, sizeof(dst));
      r1.on_chunk_user_data = &dst;
      g_mock_winhttp_read_chunks = 3;
      up_st.call_count = 0;
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_winhttp_send_multi(ctx, loop, &multi, futs));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));
      g_mock_winhttp_read_chunks = 0;
    }
    r1.on_chunk = NULL;

    g_mock_winhttp_write_data_fail = 1;
    up_st.call_count = 0;
    memset(&f1, 0, sizeof(f1));
    memset(&f2, 0, sizeof(f2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_winhttp_send_multi(ctx, loop, &multi, futs));
    g_mock_winhttp_write_data_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));

    {
      struct HttpResponse *sres = NULL;
      struct HttpCookieJar jar;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));
      cfg.cookie_jar = &jar;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));
      g_mock_winhttp_close_fail = 2;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_winhttp_send(ctx, &r2, &sres));
      g_mock_winhttp_close_fail = 0;
      if (sres) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(sres));
        free(sres);
        sres = NULL;
      }

      g_mock_winhttp_send_request_fail = 1;
      g_mock_winhttp_close_fail = 2;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_winhttp_send(ctx, &r2, &sres));
      g_mock_winhttp_send_request_fail = 0;
      g_mock_winhttp_close_fail = 0;

      for (k = 0; k < 15; ++k) {
        c_abstract_http_error_t wrc;
        sres = NULL;
        g_mock_winhttp_cookie_count = 1;
        g_mock_alloc_count = k;
        g_mock_alloc_fail = 1;
        wrc = http_winhttp_send(ctx, &r2, &sres);
        g_mock_alloc_fail = 0;
        g_mock_winhttp_cookie_count = 0;
        ASSERT((int)wrc >= -2000 && (int)wrc <= 2000);
        if (sres) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(sres));
          free(sres);
        }
      }
      g_mock_alloc_count = 0;
      cfg.cookie_jar = NULL;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));
    }

    for (k = 0; k < 20; ++k) {
      c_abstract_http_error_t orc;
      up_st.call_count = 0;
      g_mock_winhttp_read_chunks = 1;
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      g_mock_alloc_count = k;
      g_mock_alloc_fail = 1;
      orc = http_winhttp_send_multi(ctx, loop, &multi, futs);
      g_mock_alloc_fail = 0;
      ASSERT((int)orc >= -2000 && (int)orc <= 2000);
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));
    }
    g_mock_alloc_count = 0;
    g_mock_winhttp_read_chunks = 0;

    {
      struct HttpTransportContext *c2 = NULL;
      struct HttpResponse *sres = NULL;
      struct HttpCookieJar jar;
      struct winhttp_TestChunkState cb_st;

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_winhttp_slot_guard(0));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_winhttp_slot_guard(1));

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_init(&c2));
      g_mock_config_free_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_winhttp_context_free(c2));
      g_mock_config_free_fail = 0;
      c2 = NULL;

      /* user_agent malloc OOM in config_apply */
      for (k = 0; k < 8; ++k) {
        c_abstract_http_error_t arc;
        g_mock_alloc_count = k;
        g_mock_alloc_fail = 1;
        arc = http_winhttp_config_apply(ctx, &cfg);
        g_mock_alloc_fail = 0;
        ASSERT((int)arc >= -2000 && (int)arc <= 2000);
      }
      g_mock_alloc_count = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));

      /* sync response_init fail via g_mock_headers_init_fail */
      g_mock_headers_init_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_winhttp_send(ctx, &r2, &sres));
      g_mock_headers_init_fail = 0;

      /* cookie_jar_set fail + response_free fail */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));
      cfg.cookie_jar = &jar;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));
      for (k = 0; k < 15; ++k) {
        c_abstract_http_error_t wrc;
        sres = NULL;
        g_mock_winhttp_cookie_count = 1;
        g_mock_alloc_count = k;
        g_mock_alloc_fail = 1;
        g_mock_response_free_fail = 1;
        wrc = http_winhttp_send(ctx, &r2, &sres);
        g_mock_response_free_fail = 0;
        g_mock_alloc_fail = 0;
        g_mock_alloc_count = 0;
        g_mock_winhttp_cookie_count = 0;
        ASSERT((int)wrc >= -2000 && (int)wrc <= 2000);
        if (sres) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(sres));
          free(sres);
          sres = NULL;
        }
      }
      cfg.cookie_jar = NULL;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));

      /* dual handle close failure (rc == SUCCESS and rc != SUCCESS) */
      {
        c_abstract_http_error_t wrc;
        g_mock_winhttp_close_fail = -1;
        wrc = http_winhttp_send(ctx, &r2, &sres);
        g_mock_winhttp_close_fail = 0;
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, wrc);
        if (sres) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(sres));
          free(sres);
          sres = NULL;
        }
        g_mock_winhttp_close_fail = -1;
        g_mock_winhttp_send_request_fail = 1;
        wrc = http_winhttp_send(ctx, &r2, &sres);
        g_mock_winhttp_send_request_fail = 0;
        g_mock_winhttp_close_fail = 0;
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, wrc);
      }

      /* async response_init fail (+ wakeup fail & wakeup ok) */
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      up_st.call_count = 0;
      g_mock_headers_init_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_winhttp_send_multi(ctx, loop, &multi, futs));
      g_mock_headers_init_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));

      /* proxy_username without password OOM + send_multi NULL future + active
       * slots abort on mid-batch failure & context_free */
      {
        struct HttpConfig pcfg;
        struct HttpTransportContext *c3 = NULL;
        struct HttpMultiRequest m3;
        struct HttpRequest r_bad;
        struct HttpFuture f3;
        struct HttpFuture *futs3[3];
        struct HttpFuture *null_futs[2];

        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&pcfg));
        pcfg.proxy_url = (char *)"http://127.0.0.1:8080";
        pcfg.proxy_username = (char *)"user_only";
        pcfg.proxy_password = NULL;
        g_mock_alloc_fail = 1;
        g_mock_alloc_count = 1;
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
                  http_winhttp_config_apply(ctx, &pcfg));
        g_mock_alloc_fail = 0;
        g_mock_alloc_count = 0;
        pcfg.proxy_url = NULL;
        pcfg.proxy_username = NULL;
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&pcfg));

        null_futs[0] = &f1;
        null_futs[1] = NULL;
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
                  http_winhttp_send_multi(ctx, loop, &multi, null_futs));

        memset(&r_bad, 0, sizeof(r_bad));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&m3));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&m3, &r1));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&m3, &r_bad));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&m3, &r2));
        futs3[0] = &f1;
        futs3[1] = &f2;
        futs3[2] = &f3;

        memset(&f1, 0, sizeof(f1));
        memset(&f2, 0, sizeof(f2));
        memset(&f3, 0, sizeof(f3));
        up_st.call_count = 0;
        g_mock_winhttp_send_request_fail = 3;
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
                  http_winhttp_send_multi(ctx, loop, &m3, futs3));
        ASSERT_EQ(1, f1.is_ready);
        ASSERT_EQ(1, f2.is_ready);
        ASSERT_EQ(1, f3.is_ready);

        memset(&f1, 0, sizeof(f1));
        memset(&f2, 0, sizeof(f2));
        memset(&f3, 0, sizeof(f3));
        up_st.call_count = 0;
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_loop_op_fail(3, 0));
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                  http_winhttp_send_multi(ctx, loop, &m3, futs3));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_loop_op_fail(0, 0));

        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_init(&c3));
        memset(&f1, 0, sizeof(f1));
        memset(&f2, 0, sizeof(f2));
        up_st.call_count = 0;
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  http_winhttp_send_multi(c3, loop, &multi, futs));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_loop_op_fail(3, 0));
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_winhttp_context_free(c3));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_loop_op_fail(0, 0));
        g_mock_winhttp_send_request_fail = 0;
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&m3));
      }

      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      up_st.call_count = 0;
      g_mock_headers_init_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(3, 0));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_winhttp_send_multi(ctx, loop, &multi, futs));
      g_mock_headers_init_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));

      /* async read_chunks == 3 (avail > 4096 + unknown status) */
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      up_st.call_count = 0;
      g_mock_winhttp_read_chunks = 3;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_winhttp_send_multi(ctx, loop, &multi, futs));
      g_mock_winhttp_read_chunks = 0;
      if (f1.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
        free(f1.response);
      }
      if (f2.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
        free(f2.response);
      }

      /* async WinHttpReadData fail */
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      up_st.call_count = 0;
      g_mock_winhttp_read_chunks = 1;
      g_mock_winhttp_read_data_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_winhttp_send_multi(ctx, loop, &multi, futs));
      g_mock_winhttp_read_data_fail = 0;
      g_mock_winhttp_read_chunks = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));

      /* async second QueryDataAvailable fail after read */
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      up_st.call_count = 0;
      g_mock_winhttp_read_chunks = 1;
      g_mock_winhttp_query_data_available_fail = 2;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_winhttp_send_multi(ctx, loop, &multi, futs));
      g_mock_winhttp_query_data_available_fail = 0;
      g_mock_winhttp_read_chunks = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));

      /* async read_chunk abort & on_chunk abort */
      memset(&cb_st, 0, sizeof(cb_st));
      cb_st.abort_on_call = 1;
      r1.read_chunk = winhttp_read_cb;
      r1.read_chunk_user_data = &cb_st;
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_winhttp_send_multi(ctx, loop, &multi, futs));
      if (f2.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
        free(f2.response);
      }
      r1.read_chunk = winhttp_read_cb;
      r1.read_chunk_user_data = &up_st;
      up_st.call_count = 0;

      memset(&cb_st, 0, sizeof(cb_st));
      cb_st.abort_on_call = 1;
      r1.on_chunk = winhttp_chunk_cb;
      r1.on_chunk_user_data = &cb_st;
      g_mock_winhttp_read_chunks = 2;
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_winhttp_send_multi(ctx, loop, &multi, futs));
      g_mock_winhttp_read_chunks = 0;
      r1.on_chunk = NULL;
      up_st.call_count = 0;
      if (f2.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
        free(f2.response);
      }

      /* async READ_COMPLETE with dwStatusInformationLength == 0 */
      g_mock_winhttp_read_chunks = 2;
      g_mock_winhttp_read_data_fail = 2;
      up_st.call_count = 0;
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_winhttp_send_multi(ctx, loop, &multi, futs));
      g_mock_winhttp_read_data_fail = 0;
      g_mock_winhttp_read_chunks = 0;
      if (f1.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
        free(f1.response);
      }
      if (f2.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
        free(f2.response);
      }

      /* async WinHttpSendRequest synchronous return 0 */
      g_mock_winhttp_send_request_fail = 2;
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      up_st.call_count = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                http_winhttp_send_multi(ctx, loop, &multi, futs));
      g_mock_winhttp_send_request_fail = 0;
    }
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&r1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&r2));
#else
  (void)r1;
  (void)r2;
  (void)multi;
  (void)f1;
  (void)f2;
  (void)futs;
  (void)loop;
  (void)up_st;
  (void)u1;
  (void)u2;
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_free(ctx));
  PASS();
}

#if !defined(_WIN32)
TEST test_winhttp_utf8_and_async_timeouts(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpConfig cfg;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpMultiRequest multi;
  struct HttpFuture fut;
  struct HttpFuture *futs[1];
  struct HttpCookieJar jar;
  /* Contains 2-byte (C3 A9), 3-byte (E2 82 AC), 4-byte (F0 9F 98 80), and
   * invalid (FF) */
  const char utf8_hdr[] = "v-\xC3\xA9-\xE2\x82\xAC-\xF0\x9F\x98\x80-\xFF";

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));
  cfg.cookie_jar = &jar;
  cfg.connect_timeout_ms = 100;
  cfg.write_timeout_ms = 200;
  cfg.read_timeout_ms = 300;
  cfg.version_mask = HTTP_VERSION_2 | HTTP_VERSION_3;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("http://127.0.0.1:8080/utf8", &req.url));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "X-Utf8", utf8_hdr));
  g_mock_winhttp_cookie_count = 99;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_send(ctx, &req, &res));
  g_mock_winhttp_cookie_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req));
  futs[0] = &fut;
  memset(&fut, 0, sizeof(fut));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_winhttp_send_multi(ctx, NULL, &multi, futs));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&fut));

  cfg.connect_timeout_ms = 0;
  cfg.write_timeout_ms = 0;
  cfg.read_timeout_ms = 0;
  cfg.timeout_ms = 0;
  cfg.version_mask = HTTP_VERSION_DEFAULT;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));
  memset(&fut, 0, sizeof(fut));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_winhttp_send_multi(ctx, NULL, &multi, futs));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&fut));

  {
    int cd;
    for (cd = 2; cd <= 10; ++cd) {
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
                c_abstract_http_test_winhttp_slot_guard(cd));
    }
    cfg.proxy_url = "http://127.0.0.1:8888";
    cfg.proxy_username = "u";
    cfg.proxy_password = "p";
    free(cfg.user_agent);
    cfg.user_agent = "custom-winhttp/2.0";
    for (cd = 1; cd <= 5; ++cd) {
      c_abstract_http_error_t crc;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_winhttp_slot_guard(-cd));
      crc = http_winhttp_config_apply(ctx, &cfg);
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_winhttp_slot_guard(-999));
      ASSERT((int)crc >= -2000 && (int)crc <= 2000);
    }
    cfg.proxy_password = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_test_winhttp_slot_guard(-2));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_winhttp_config_apply(ctx, &cfg));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_test_winhttp_slot_guard(-999));
    cfg.proxy_url = NULL;
    cfg.proxy_username = NULL;
    cfg.user_agent = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_set(&jar, "ck", "cv"));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_headers_add(&req.headers, "X-K", "V"));
    g_mock_winhttp_cookie_count = 1;
    for (cd = 1; cd <= 12; ++cd) {
      struct HttpResponse *r2 = NULL;
      c_abstract_http_error_t src;
      g_mock_winhttp_cookie_count = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_winhttp_slot_guard(-cd));
      src = http_winhttp_send(ctx, &req, &r2);
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_winhttp_slot_guard(-999));
      if (r2) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(r2));
        free(r2);
      }
      ASSERT((int)src >= -2000 && (int)src <= 2000);
    }
    g_mock_winhttp_cookie_count = 0;

    for (cd = 1; cd <= 3; ++cd) {
      c_abstract_http_error_t mrc;
      memset(&fut, 0, sizeof(fut));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_winhttp_slot_guard(-cd));
      mrc = http_winhttp_send_multi(ctx, NULL, &multi, futs);
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_winhttp_slot_guard(-999));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&fut));
      ASSERT((int)mrc >= -2000 && (int)mrc <= 2000);
    }
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_free(ctx));
  PASS();
}

/** @brief Verify WinHTTP custom CA, mTLS client certs, and SPKI SHA-256 pin */
TEST test_winhttp_tls_ca_mtls_and_spki_pinning(void) {
  static const unsigned char k_srv_cert[] = {
      0x30, 0x1C, 0x30, 0x15, 0xA0, 0x03, 0x02, 0x01, 0x02, 0x02,
      0x01, 0x01, 0x30, 0x00, 0x30, 0x00, 0x30, 0x00, 0x30, 0x00,
      0x30, 0x03, 0x61, 0x62, 0x63, 0x30, 0x00, 0x03, 0x01, 0x00};
  static const unsigned char k_other_cert[] = {
      0x30, 0x1C, 0x30, 0x15, 0xA0, 0x03, 0x02, 0x01, 0x02, 0x02,
      0x01, 0x02, 0x30, 0x00, 0x30, 0x00, 0x30, 0x00, 0x30, 0x00,
      0x30, 0x03, 0x78, 0x79, 0x7A, 0x30, 0x00, 0x03, 0x01, 0x00};
  static const unsigned char k_pfx_valid[] = {0x30, 0x06, 'P',  'F',
                                              'X',  '1',  0x00, 0x00};
  static const unsigned char k_pfx_empty[] = {0x30, 0x06, 'P', 'F',
                                              'X',  '1',  'E', 0x00};
  static const unsigned char k_bad_bytes[] = {'B', 'A', 'D'};
  const char *ca_file = "cah_winhttp_ca_tmp.der";
  const char *cert_file = "cah_winhttp_cli_tmp.der";
  const char *key_file = "cah_winhttp_key_tmp.der";
  const char *pfx_file = "cah_winhttp_cli_tmp.pfx";
  const char *pfx_empty_file = "cah_winhttp_empty_tmp.pfx";
  const char *bad_file = "cah_winhttp_bad_tmp.bin";
  struct HttpTransportContext *ctx = NULL;
  struct HttpConfig cfg;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpMultiRequest multi;
  struct HttpFuture fut;
  struct HttpFuture *futs[1];
  FILE *fp = NULL;

#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
#define CAH_WINHTTP_TEST_FOPEN_WB(out_fp, path) fopen_s(&(out_fp), (path), "wb")
#else
#define CAH_WINHTTP_TEST_FOPEN_WB(out_fp, path) ((out_fp) = fopen((path), "wb"))
#endif

  CAH_WINHTTP_TEST_FOPEN_WB(fp, ca_file);
  ASSERT(fp != NULL);
  ASSERT_EQ(sizeof(k_other_cert),
            fwrite(k_other_cert, 1, sizeof(k_other_cert), fp));
  fclose(fp);

  CAH_WINHTTP_TEST_FOPEN_WB(fp, cert_file);
  ASSERT(fp != NULL);
  ASSERT_EQ(sizeof(k_srv_cert), fwrite(k_srv_cert, 1, sizeof(k_srv_cert), fp));
  fclose(fp);

  CAH_WINHTTP_TEST_FOPEN_WB(fp, key_file);
  ASSERT(fp != NULL);
  ASSERT_EQ(sizeof(k_srv_cert), fwrite(k_srv_cert, 1, sizeof(k_srv_cert), fp));
  fclose(fp);

  CAH_WINHTTP_TEST_FOPEN_WB(fp, pfx_file);
  ASSERT(fp != NULL);
  ASSERT_EQ(sizeof(k_pfx_valid),
            fwrite(k_pfx_valid, 1, sizeof(k_pfx_valid), fp));
  fclose(fp);

  CAH_WINHTTP_TEST_FOPEN_WB(fp, pfx_empty_file);
  ASSERT(fp != NULL);
  ASSERT_EQ(sizeof(k_pfx_empty),
            fwrite(k_pfx_empty, 1, sizeof(k_pfx_empty), fp));
  fclose(fp);

  CAH_WINHTTP_TEST_FOPEN_WB(fp, bad_file);
  ASSERT(fp != NULL);
  ASSERT_EQ(sizeof(k_bad_bytes),
            fwrite(k_bad_bytes, 1, sizeof(k_bad_bytes), fp));
  fclose(fp);

#undef CAH_WINHTTP_TEST_FOPEN_WB

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = (char *)"https://127.0.0.1:8443/tls";

  /* 1. Validation errors in winhttp_apply_tls_materials */
  cfg.client_cert_path = (char *)cert_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_winhttp_config_apply(ctx, &cfg));
  cfg.client_cert_path = NULL;
  cfg.client_key_path = (char *)key_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_winhttp_config_apply(ctx, &cfg));
  cfg.client_key_path = NULL;
  cfg.ca_buffer_len = 4;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_winhttp_config_apply(ctx, &cfg));
  cfg.ca_buffer_len = 0;

  /* Missing/bad CA & mTLS files */
  cfg.ca_path = (char *)"nonexistent_winhttp_ca.der";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_winhttp_config_apply(ctx, &cfg));
  cfg.ca_path = (char *)bad_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_winhttp_config_apply(ctx, &cfg));
  cfg.ca_path = NULL;
  cfg.ca_buffer = (unsigned char *)k_bad_bytes;
  cfg.ca_buffer_len = sizeof(k_bad_bytes);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_winhttp_config_apply(ctx, &cfg));
  cfg.ca_buffer = NULL;
  cfg.ca_buffer_len = 0;

  cfg.client_cert_path = (char *)"nonexistent_cli.der";
  cfg.client_key_path = (char *)key_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_winhttp_config_apply(ctx, &cfg));
  cfg.client_cert_path = (char *)cert_file;
  cfg.client_key_path = (char *)"nonexistent_key.der";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_winhttp_config_apply(ctx, &cfg));
  cfg.client_cert_path = (char *)bad_file;
  cfg.client_key_path = (char *)key_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_winhttp_config_apply(ctx, &cfg));
  cfg.client_cert_path = (char *)cert_file;
  cfg.client_key_path = (char *)bad_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_winhttp_config_apply(ctx, &cfg));
  cfg.client_cert_path = (char *)pfx_empty_file;
  cfg.client_key_path = (char *)key_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_winhttp_config_apply(ctx, &cfg));

  /* CryptoAPI fault injections during config_apply */
  cfg.client_cert_path = NULL;
  cfg.client_key_path = NULL;
  cfg.ca_buffer = (unsigned char *)k_srv_cert;
  cfg.ca_buffer_len = sizeof(k_srv_cert);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_winhttp_wincrypt_fault(1, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_winhttp_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_winhttp_wincrypt_fault(1, 0));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_winhttp_wincrypt_fault(2, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_winhttp_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_winhttp_wincrypt_fault(2, 0));

  cfg.ca_buffer = NULL;
  cfg.ca_buffer_len = 0;
  cfg.client_cert_path = (char *)cert_file;
  cfg.client_key_path = (char *)key_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_winhttp_wincrypt_fault(3, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_winhttp_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_winhttp_wincrypt_fault(3, 0));

  /* 2.Untrusted custom CA (ca_file has k_other_cert != server's k_srv_cert) */
  cfg.client_cert_path = NULL;
  cfg.client_key_path = NULL;
  cfg.ca_path = (char *)ca_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_winhttp_send(ctx, &req, &res));

  /* 3. Multi-anchor CA store (ca_file = k_other_cert + ca_buffer = k_srv_cert)
   * + PFX mTLS + valid SPKI SHA-256 pin! */
  cfg.ca_buffer = (unsigned char *)k_srv_cert;
  cfg.ca_buffer_len = sizeof(k_srv_cert);
  cfg.client_cert_path = (char *)pfx_file;
  cfg.client_key_path = (char *)key_file;
  cfg.cert_pin_sha256 =
      (char *)"sha256//Ex7vOCsDJdr7kko0gFFm0sy5PMSgMpcBc1RY2ieing0=";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_send(ctx, &req, &res));
  ASSERT_EQ(200, res->status_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  /* Also re-apply with PEM/DER client_cert_ctx (replaces PFX client_store!) */
  cfg.client_cert_path = (char *)cert_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  /* Client cert WinHttpSetOption failure in send and send_multi */
  g_mock_winhttp_set_option_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_winhttp_send(ctx, &req, &res));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req));
  futs[0] = &fut;
  memset(&fut, 0, sizeof(fut));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES,
            http_winhttp_send_multi(ctx, NULL, &multi, futs));
  g_mock_winhttp_set_option_fail = 0;

  /* Async send_multi success with CA + mTLS + SPKI pin */
  memset(&fut, 0, sizeof(fut));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_winhttp_send_multi(ctx, NULL, &multi, futs));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, fut.error_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&fut));

  /* 4. SPKI pin mismatch & server cert query / chain fault modes */
  cfg.cert_pin_sha256 =
      (char *)"sha256//AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_winhttp_send(ctx, &req, &res));
  memset(&fut, 0, sizeof(fut));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_winhttp_send_multi(ctx, NULL, &multi, futs));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, fut.error_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&fut));

  cfg.cert_pin_sha256 =
      (char *)"sha256//Ex7vOCsDJdr7kko0gFFm0sy5PMSgMpcBc1RY2ieing0=";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));

  /* query_cert_mode = 1 (WinHttpQueryOption fail) & 2 (malformed DER SPKI) */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_winhttp_wincrypt_fault(5, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_winhttp_send(ctx, &req, &res));
  cfg.ca_path = NULL;
  cfg.ca_buffer = NULL;
  cfg.ca_buffer_len = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_winhttp_wincrypt_fault(5, 2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_winhttp_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_winhttp_wincrypt_fault(5, 0));

  /* chain_mode = 1 (CertGetCertificateChain fail), 2 (bad trust status),
   * 3 (empty chain) */
  cfg.ca_buffer = (unsigned char *)k_srv_cert;
  cfg.ca_buffer_len = sizeof(k_srv_cert);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx, &cfg));
  {
    int cm;
    for (cm = 1; cm <= 3; ++cm) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_winhttp_wincrypt_fault(4, cm));
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_winhttp_send(ctx, &req, &res));
    }
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_test_winhttp_wincrypt_fault(4, 0));
  }

  /* 5. OOM sweep across winhttp_apply_tls_materials & release_tls_fail */
  {
    int step;
    cfg.ca_path = (char *)cert_file;
    for (step = 0; step < 16; ++step) {
      c_abstract_http_error_t orc;
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = step;
      orc = http_winhttp_config_apply(ctx, &cfg);
      g_mock_alloc_fail = 0;
      g_mock_alloc_count = 0;
      ASSERT((int)orc >= -2000 && (int)orc <= 2000);
    }
  }

  /* Rollback in cleanup: of winhttp_apply_tls_materials & release_tls_fail */
  {
    struct HttpTransportContext *ctx_rb = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_context_init(&ctx_rb));
    cfg.ca_path = (char *)ca_file;
    cfg.client_cert_path = (char *)"nonexistent_rb_cli.der";
    cfg.client_key_path = (char *)key_file;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES,
              http_winhttp_config_apply(ctx_rb, &cfg));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_test_winhttp_wincrypt_fault(6, -2));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_winhttp_config_apply(ctx_rb, &cfg));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_test_winhttp_wincrypt_fault(6, 0));

    cfg.client_cert_path = (char *)cert_file;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_winhttp_config_apply(ctx_rb, &cfg));
    g_mock_config_free_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_winhttp_context_free(ctx_rb));
    g_mock_config_free_fail = 0;
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_winhttp_wincrypt_fault(6, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_winhttp_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_winhttp_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_winhttp_wincrypt_fault(6, 0));

  /* Context free with NULL hSession handle */
  {
    struct HttpTransportContext *ctx_null_sess = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_winhttp_context_init(&ctx_null_sess));
    *(void **)ctx_null_sess = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_winhttp_context_free(ctx_null_sess));
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  cfg.ca_path = NULL;
  cfg.ca_buffer = NULL;
  cfg.ca_buffer_len = 0;
  cfg.client_cert_path = NULL;
  cfg.client_key_path = NULL;
  cfg.cert_pin_sha256 = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));

  remove(ca_file);
  remove(cert_file);
  remove(key_file);
  remove(pfx_file);
  remove(pfx_empty_file);
  remove(bad_file);
  PASS();
}
#endif

/** @brief WinHTTP test suite */
SUITE(http_winhttp_suite) {
  RUN_TEST(test_winhttp_lifecycle);
  RUN_TEST(test_winhttp_config_usage);
  RUN_TEST(test_winhttp_send_null_checks);
  RUN_TEST(test_winhttp_send_fail);
  RUN_TEST(test_winhttp_send_methods_and_headers);
  RUN_TEST(test_winhttp_send_cookies);
  RUN_TEST(test_winhttp_send_chunked);
  RUN_TEST(test_winhttp_send_chunked_abort);
  RUN_TEST(test_winhttp_send_upload_chunked);
  RUN_TEST(test_winhttp_send_multi);
  RUN_TEST(test_winhttp_protocol_user_agent_and_async_callback);
#if !defined(_WIN32)
  RUN_TEST(test_winhttp_utf8_and_async_timeouts);
  RUN_TEST(test_winhttp_send_mock_failures);
  RUN_TEST(test_winhttp_coverage_branches);
  RUN_TEST(test_winhttp_tls_ca_mtls_and_spki_pinning);
#endif
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_WINHTTP_H */
