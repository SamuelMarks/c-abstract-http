/**
 * @file test_http_libsoup3.h
 * @brief Integration tests for Libsoup3 Backend.
 *
 * Verifies that the Libsoup3 wrapper correctly initializes, handles
 * configuration, sends requests, and maps failures to error enums.
 *
 * @author Samuel Marks
 */

#ifndef TEST_HTTP_LIBSOUP3_H
#define TEST_HTTP_LIBSOUP3_H

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* clang-format off */
#include <errno.h>
#include <greatest.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <c_abstract_http/http_libsoup3.h>
#include <c_abstract_http/http_types.h>
#include "mock_alloc.h"
/* clang-format on */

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
soup_test_ext_add_timer(void *ctx, long timeout_ms, http_timer_cb cb,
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
soup_test_ext_cancel_timer(void *ctx, int timer_id) {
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
NO_DISCARD static c_abstract_http_error_t soup_test_ext_wakeup_ok(void *ctx) {
  (void)ctx;
  return C_ABSTRACT_HTTP_SUCCESS;
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_libsoup3_method_str(enum HttpMethod method,
                                         const char **out);
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_libsoup3_helpers(void);
#endif

struct libsoup3_TestChunkState {
  /** @brief Call count */
  int call_count;
  /** @brief Total bytes */
  size_t total_bytes;
  /** @brief Abort on call */
  int abort_on_call;
};

struct libsoup3_TestUploadState {
  /** @brief Upload data */
  const char *data;
  /** @brief Length */
  size_t len;
  /** @brief Current position */
  size_t pos;
  /** @brief Should abort flag */
  int should_abort;
};

NO_DISCARD static c_abstract_http_error_t
libsoup3_mock_chunk_cb(void *user_data, const void *chunk, size_t chunk_len) {
  struct libsoup3_TestChunkState *state;
  if (chunk) {
    /* pass */
  }
  state = (struct libsoup3_TestChunkState *)user_data;
  state->call_count++;
  state->total_bytes += chunk_len;
  if (state->abort_on_call < 0) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  if (state->abort_on_call > 0 && state->call_count >= state->abort_on_call) {
    return (int)ECANCELED;
  }
  return 0;
}

NO_DISCARD static c_abstract_http_error_t
libsoup3_mock_upload_cb(void *user_data, void *buf, size_t buf_len,
                        size_t *out_read) {
  struct libsoup3_TestUploadState *state =
      (struct libsoup3_TestUploadState *)user_data;
  size_t remaining;
  size_t to_copy;

  if (state->should_abort) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  remaining = state->len - state->pos;
  to_copy = (remaining < buf_len) ? remaining : buf_len;

  if (to_copy > 0) {
    memcpy(buf, state->data + state->pos, to_copy);
    state->pos += to_copy;
  }
  *out_read = to_copy;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
setup_libsoup3_request(struct HttpRequest *req, int port) {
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
    c_abstract_http_error_t free_rc = http_request_free(req);
    if (free_rc != C_ABSTRACT_HTTP_SUCCESS) {
      return free_rc;
    }
    return rc;
  }
  req->url = _ast_strdup_0;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Documented */
TEST test_libsoup3_global_lifecycle(void) {
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_init());

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_cleanup());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_cleanup());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_cleanup());

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  g_mock_libsoup3_global_init_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_libsoup3_global_init());
  g_mock_libsoup3_global_init_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_test_libsoup3_helpers());
#endif

  PASS();
}

/** @brief Documented */
TEST test_libsoup3_context_lifecycle(void) {
  struct HttpTransportContext *ctx = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_init());

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_libsoup3_context_init(NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_init(&ctx));
  ASSERT(ctx != NULL);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_free(NULL));

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  g_mock_libsoup3_context_init_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_libsoup3_context_init(&ctx));
  g_mock_libsoup3_context_init_fail = 0;

  g_mock_libsoup3_config_init_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_libsoup3_context_init(&ctx));
  g_mock_libsoup3_config_init_fail = 0;

  g_mock_libsoup3_session_new_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_libsoup3_context_init(&ctx));
  g_mock_libsoup3_session_new_fail = 0;
#if !defined(C_ABSTRACT_HTTP_HAVE_REAL_LIBSOUP3)
  {
    struct HttpTransportContext *c_null_sess = NULL;
    void *saved_sess;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_libsoup3_context_init(&c_null_sess));
    saved_sess = *(void **)c_null_sess;
    *(void **)c_null_sess = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_free(c_null_sess));
    free(saved_sess);
  }
#endif
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_cleanup());
  PASS();
}

/** @brief Documented */
TEST test_libsoup3_config_application(void) {
  char *_ast_strdup_agent = NULL;
  char *_ast_strdup_proxy = NULL;
  char *_ast_strdup_user = NULL;
  char *_ast_strdup_pass = NULL;
  struct HttpTransportContext *ctx = NULL;
  struct HttpConfig config;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_libsoup3_config_apply(NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_libsoup3_config_apply(ctx, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_libsoup3_config_apply(NULL, &config));

  config.timeout_ms = 500;
  config.verify_peer = 0;
  config.follow_redirects = 0;
  free(config.user_agent);
  config.user_agent = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("agent", &_ast_strdup_agent));
  config.user_agent = _ast_strdup_agent;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_strdup("http://proxy.local:8080", &_ast_strdup_proxy));
  config.proxy_url = _ast_strdup_proxy;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("admin", &_ast_strdup_user));
  config.proxy_username = _ast_strdup_user;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("secret", &_ast_strdup_pass));
  config.proxy_password = _ast_strdup_pass;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &config));

  /* Re-apply with same strings to test replacement */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &config));

  /* Test cookie jar */
  config.cookie_jar = (struct HttpCookieJar *)1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &config));
  config.cookie_jar = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &config));

  /* Test invalid proxy URL */
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  g_mock_libsoup3_uri_parse_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &config));
  g_mock_libsoup3_uri_parse_fail = 0;
#endif

  /* Re-apply with NULL strings to test clearing */
  config.user_agent = NULL;
  config.proxy_url = NULL;
  config.proxy_username = NULL;
  config.proxy_password = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &config));

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  {
    struct HttpConfig cfg;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));
    free(cfg.user_agent);
    cfg.user_agent = (char *)"agent";
    g_mock_libsoup3_config_init_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_libsoup3_config_apply(ctx, &cfg));
    cfg.user_agent = NULL;

    cfg.proxy_url = (char *)"proxy";
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_libsoup3_config_apply(ctx, &cfg));
    g_mock_libsoup3_uri_parse_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_libsoup3_config_apply(ctx, &cfg));
    g_mock_libsoup3_uri_parse_fail = 0;
    cfg.proxy_url = NULL;

    cfg.proxy_username = (char *)"user";
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_libsoup3_config_apply(ctx, &cfg));
    cfg.proxy_username = NULL;

    cfg.proxy_password = (char *)"pwd";
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_libsoup3_config_apply(ctx, &cfg));
    g_mock_libsoup3_config_init_fail = 0;
  }
#endif

  config.timeout_ms = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &config));

  {
    void *saved = *(void **)ctx;
    *(void **)ctx = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              http_libsoup3_config_apply(ctx, &config));
    *(void **)ctx = saved;
  }

  free(_ast_strdup_agent);
  free(_ast_strdup_proxy);
  free(_ast_strdup_user);
  free(_ast_strdup_pass);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_cleanup());
  PASS();
}

/** @brief Documented */
TEST test_libsoup3_send_invalid_arguments(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpResponse *res = NULL;
  struct HttpRequest req;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_libsoup3_send(NULL, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_libsoup3_send(ctx, NULL, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_libsoup3_send(ctx, &req, NULL));

  {
    void *saved = *(void **)ctx;
    *(void **)ctx = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_libsoup3_send(ctx, &req, &res));
    *(void **)ctx = saved;
  }

  /* Multipart with no body */
  req.parts.count = 1;
  req.body = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_libsoup3_send(ctx, &req, &res));

  /* Multipart with body */
  req.body = (void *)"x";
  req.body_len = 1;
  req.url = "http://example.com";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_send(ctx, &req, &res));
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }
  req.parts.count = 0;

  /* Body with body_len == 0 */
  req.body = (void *)"x";
  req.body_len = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_send(ctx, &req, &res));
  if (res) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
  }
  req.body = NULL;
  req.url = NULL;

  /* Invalid method */
  req.method = (enum HttpMethod)999;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_libsoup3_send(ctx, &req, &res));
  req.method = HTTP_GET;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_cleanup());
  PASS();
}

/** @brief Documented */
TEST test_libsoup3_send_connection_failure(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpConfig config;
  c_abstract_http_error_t rc;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));

  config.timeout_ms = 50;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &config));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, setup_libsoup3_request(&req, 59999));

  rc = http_libsoup3_send(ctx, &req, &res);
  ASSERT(rc == (c_abstract_http_error_t)ECONNREFUSED ||
         rc == C_ABSTRACT_HTTP_ERR_TIMEOUT ||
         rc == (c_abstract_http_error_t)EHOSTUNREACH ||
         rc == C_ABSTRACT_HTTP_ERR_IO);
  ASSERT(res == NULL);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_cleanup());
  PASS();
}

/** @brief Documented */
TEST test_libsoup3_send_success(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpResponse *res = NULL;
  struct HttpRequest req;
  struct HttpConfig config;
  char *_ast_url = NULL;
  char *body_copy = NULL;
  c_abstract_http_error_t rc;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &config));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("http://127.0.0.1:8080/test", &_ast_url));
  req.url = _ast_url;
  req.method = HTTP_POST;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("POST_DATA", &body_copy));
  req.body = body_copy;
  req.body_len = 9;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "X-Custom", "Val"));

  rc = http_libsoup3_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_NEQ(NULL, res);
  ASSERT_EQ(200, res->status_code);
  ASSERT_STR_EQ("OK", (char *)res->body);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_cleanup());
  PASS();
}

/** @brief Documented */
TEST test_libsoup3_send_chunked_and_upload(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpResponse *res = NULL;
  struct HttpRequest req;
  struct HttpConfig config;
  struct libsoup3_TestChunkState state;
  struct libsoup3_TestUploadState up_st;
  char *_ast_url = NULL;
  c_abstract_http_error_t rc;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &config));

  /* Chunked receive */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("http://127.0.0.1:8080/test", &_ast_url));
  req.url = _ast_url;
  state.call_count = 0;
  state.total_bytes = 0;
  state.abort_on_call = 0;
  req.on_chunk = libsoup3_mock_chunk_cb;
  req.on_chunk_user_data = &state;

  rc = http_libsoup3_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_NEQ(NULL, res);
  ASSERT_EQ(NULL, res->body);
  ASSERT_EQ(0, res->body_len);
  ASSERT(state.call_count > 0);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* Chunked receive abort */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  _ast_url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("http://127.0.0.1:8080/test", &_ast_url));
  req.url = _ast_url;
  state.call_count = 0;
  state.total_bytes = 0;
  state.abort_on_call = 1;
  req.on_chunk = libsoup3_mock_chunk_cb;
  req.on_chunk_user_data = &state;

  rc = http_libsoup3_send(ctx, &req, &res);
  ASSERT_EQ((c_abstract_http_error_t)ECANCELED, rc);
  ASSERT_EQ(NULL, res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* Upload chunked */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  _ast_url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("http://127.0.0.1:8080/test", &_ast_url));
  req.url = _ast_url;
  req.method = HTTP_POST;
  up_st.data = "01234567890123456789012345678901234567890123456789"
               "01234567890123456789012345678901234567890123456789"
               "01234567890123456789012345678901234567890123456789"
               "01234567890123456789012345678901234567890123456789";
  up_st.len = 200;
  up_st.pos = 0;
  up_st.should_abort = 0;
  req.read_chunk = libsoup3_mock_upload_cb;
  req.read_chunk_user_data = &up_st;

  rc = http_libsoup3_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_NEQ(NULL, res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* Upload chunked abort */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  _ast_url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("http://127.0.0.1:8080/test", &_ast_url));
  req.url = _ast_url;
  req.method = HTTP_POST;
  up_st.data = "UPLOAD";
  up_st.len = 6;
  up_st.pos = 0;
  up_st.should_abort = 1;
  req.read_chunk = libsoup3_mock_upload_cb;
  req.read_chunk_user_data = &up_st;

  rc = http_libsoup3_send(ctx, &req, &res);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  ASSERT_EQ(NULL, res);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_cleanup());
  PASS();
}

/** @brief Documented */
TEST test_libsoup3_send_faults(void) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  struct HttpTransportContext *ctx = NULL;
  struct HttpResponse *res = NULL;
  struct HttpRequest req;
  struct HttpConfig config;
  char *_ast_url = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &config));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("http://127.0.0.1:8080/test", &_ast_url));
  req.url = _ast_url;

  /* msg new fail */
  g_mock_libsoup3_msg_new_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_libsoup3_send(ctx, &req, &res));
  g_mock_libsoup3_msg_new_fail = 3;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_libsoup3_send(ctx, &req, &res));
  g_mock_libsoup3_msg_new_fail = 0;

  /* send fail: connection refused */
  g_mock_libsoup3_send_fail = 1;
  ASSERT_EQ((c_abstract_http_error_t)ECONNREFUSED,
            http_libsoup3_send(ctx, &req, &res));

  /* send fail: timeout */
  g_mock_libsoup3_send_fail = 2;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_TIMEOUT, http_libsoup3_send(ctx, &req, &res));

  /* send fail: generic io */
  g_mock_libsoup3_send_fail = 3;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_libsoup3_send(ctx, &req, &res));
  g_mock_libsoup3_send_fail = 0;

  /* res alloc fail */
  g_mock_libsoup3_res_alloc_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_libsoup3_send(ctx, &req, &res));
  g_mock_libsoup3_res_alloc_fail = 0;

  /* res init fail */
  g_mock_libsoup3_res_init_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_libsoup3_send(ctx, &req, &res));
  g_mock_libsoup3_res_init_fail = 0;

  /* body alloc fail */
  g_mock_libsoup3_body_alloc_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_libsoup3_send(ctx, &req, &res));
  g_mock_libsoup3_body_alloc_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_cleanup());
#endif
  PASS();
}

/** @brief Documented */
TEST test_libsoup3_methods(void) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  const char *str = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            c_abstract_http_test_libsoup3_method_str(HTTP_GET, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_libsoup3_method_str(HTTP_GET, &str));
  ASSERT_STR_EQ("GET", str);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_libsoup3_method_str(HTTP_POST, &str));
  ASSERT_STR_EQ("POST", str);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_libsoup3_method_str(HTTP_PUT, &str));
  ASSERT_STR_EQ("PUT", str);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_libsoup3_method_str(HTTP_DELETE, &str));
  ASSERT_STR_EQ("DELETE", str);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_libsoup3_method_str(HTTP_HEAD, &str));
  ASSERT_STR_EQ("HEAD", str);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_libsoup3_method_str(HTTP_PATCH, &str));
  ASSERT_STR_EQ("PATCH", str);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_libsoup3_method_str(HTTP_QUERY, &str));
  ASSERT_STR_EQ("QUERY", str);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_libsoup3_method_str(HTTP_OPTIONS, &str));
  ASSERT_STR_EQ("OPTIONS", str);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_libsoup3_method_str(HTTP_TRACE, &str));
  ASSERT_STR_EQ("TRACE", str);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_libsoup3_method_str(HTTP_CONNECT, &str));
  ASSERT_STR_EQ("CONNECT", str);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, c_abstract_http_test_libsoup3_method_str(
                                           (enum HttpMethod)999, &str));
  {
    struct HttpRequest req_test;
    g_mock_headers_init_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, setup_libsoup3_request(&req_test, 80));
    g_mock_headers_init_fail = 0;

    g_mock_alloc_count = 0;
    g_mock_alloc_fail = 1;
    {
      c_abstract_http_error_t s_rc = setup_libsoup3_request(&req_test, 80);
      g_mock_alloc_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, s_rc);
    }
  }
#endif
  PASS();
}

TEST test_libsoup3_send_multi_and_proxy_tls(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpConfig cfg;
  struct HttpRequest r1, r2;
  struct HttpResponse *res = NULL;
  struct HttpMultiRequest multi;
  struct HttpFuture f1, f2;
  struct HttpFuture *futs[2];
  struct ModalityEventLoop *loop = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));

  cfg.tls_version_mask = 0xFF00U;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_libsoup3_config_apply(ctx, &cfg));
  cfg.tls_version_mask = HTTP_TLS_VERSION_1_2 | HTTP_TLS_VERSION_1_3;
  cfg.timeout_ms = 0;
  cfg.connect_timeout_ms = 1200;
  cfg.read_timeout_ms = 2400;
  cfg.write_timeout_ms = 3600;
  cfg.verify_host = 1;
  cfg.follow_redirects = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("http://127.0.0.1:8080", &cfg.proxy_url));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("soup_user", &cfg.proxy_username));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("soup_pass", &cfg.proxy_password));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &cfg));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r2));
  r1.url = (char *)"http://127.0.0.1:8080/one";
  r2.url = (char *)"http://127.0.0.1:8080/two";

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_send(ctx, &r1, &res));
  ASSERT_EQ(200, res->status_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_libsoup3_send_multi(NULL, NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  futs[0] = &f1;
  futs[1] = &f2;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));

  /* Empty batch */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_libsoup3_send_multi(ctx, NULL, &multi, futs));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_libsoup3_send_multi(ctx, loop, &multi, futs));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &r1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &r2));
  memset(&f1, 0, sizeof(f1));
  memset(&f2, 0, sizeof(f2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_libsoup3_send_multi(ctx, loop, &multi, futs));
  ASSERT_EQ(1, f1.is_ready);
  ASSERT_EQ(1, f2.is_ready);
  ASSERT_EQ(200, f1.response->status_code);
  ASSERT_EQ(200, f2.response->status_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
  free(f1.response);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
  free(f2.response);

  memset(&f1, 0, sizeof(f1));
  memset(&f2, 0, sizeof(f2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_libsoup3_send_multi(ctx, NULL, &multi, futs));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
  free(f1.response);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
  free(f2.response);

  /* Error in one request of multi */
  r2.method = (enum HttpMethod)999;
  memset(&f1, 0, sizeof(f1));
  memset(&f2, 0, sizeof(f2));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_libsoup3_send_multi(ctx, NULL, &multi, futs));
  if (f1.response) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
    free(f1.response);
  }

  /* Invalid multi->requests, NULL request entry, and NULL future entry */
  {
    struct HttpMultiRequest bad_multi;
    struct HttpRequest *null_reqs[2];
    struct HttpFuture *bad_futs[2];

    r2.method = HTTP_GET;
    memset(&bad_multi, 0, sizeof(bad_multi));
    bad_multi.count = 1;
    bad_multi.requests = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              http_libsoup3_send_multi(ctx, NULL, &bad_multi, futs));

    null_reqs[0] = &r1;
    null_reqs[1] = NULL;
    bad_multi.count = 2;
    bad_multi.requests = null_reqs;
    memset(&f1, 0, sizeof(f1));
    memset(&f2, 0, sizeof(f2));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              http_libsoup3_send_multi(ctx, NULL, &bad_multi, futs));
    ASSERT_EQ(1, f2.is_ready);
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, f2.error_code);

    bad_futs[0] = &f1;
    bad_futs[1] = NULL;
    memset(&f1, 0, sizeof(f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              http_libsoup3_send_multi(ctx, NULL, &multi, bad_futs));
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  r2.method = HTTP_GET;
  {
    int k;
    for (k = 0; k < 25; ++k) {
      c_abstract_http_error_t orc;
      g_mock_alloc_count = k;
      g_mock_alloc_fail = 1;
      orc = http_libsoup3_config_apply(ctx, &cfg);
      g_mock_alloc_fail = 0;
      ASSERT((int)orc >= -2000 && (int)orc <= 2000);

      res = NULL;
      g_mock_alloc_count = k;
      g_mock_alloc_fail = 1;
      orc = http_libsoup3_send(ctx, &r1, &res);
      g_mock_alloc_fail = 0;
      ASSERT((int)orc >= -2000 && (int)orc <= 2000);
      if (res) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
        free(res);
        res = NULL;
      }

      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      g_mock_alloc_count = k;
      g_mock_alloc_fail = 1;
      orc = http_libsoup3_send_multi(ctx, NULL, &multi, futs);
      g_mock_alloc_fail = 0;
      ASSERT((int)orc >= -2000 && (int)orc <= 2000);
      if (f1.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
        free(f1.response);
      }
      if (f2.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
        free(f2.response);
      }
    }
    g_mock_alloc_count = 0;
    {
      struct HttpTransportContext *c2 = NULL;
      cfg.connect_timeout_ms = 0;
      cfg.read_timeout_ms = 2400;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &cfg));
      cfg.read_timeout_ms = 0;
      cfg.write_timeout_ms = 3600;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &cfg));

      g_mock_alloc_count = 1;
      g_mock_alloc_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_libsoup3_context_init(&c2));
      g_mock_alloc_fail = 0;
      g_mock_alloc_count = 0;

      g_mock_headers_init_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_libsoup3_send(ctx, &r1, &res));
      g_mock_headers_init_fail = 0;

      g_mock_libsoup3_session_new_fail = 1;
      g_mock_config_free_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_libsoup3_context_init(&c2));
      g_mock_libsoup3_session_new_fail = 0;
      g_mock_config_free_fail = 0;

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_init(&c2));
      g_mock_config_free_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_libsoup3_context_free(c2));
      g_mock_config_free_fail = 0;
      c2 = NULL;

      {
        struct libsoup3_TestChunkState cst;
        memset(&cst, 0, sizeof(cst));
        cst.abort_on_call = -1;
        r1.on_chunk = libsoup3_mock_chunk_cb;
        r1.on_chunk_user_data = &cst;
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
                  http_libsoup3_send(ctx, &r1, &res));
        g_mock_response_free_fail = 1;
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_libsoup3_send(ctx, &r1, &res));
        g_mock_response_free_fail = 0;
        r1.on_chunk = NULL;
      }

      r1.url = (char *)"http://127.0.0.1:8080/defer-once";
      r2.url = (char *)"http://127.0.0.1:8080/defer-once";
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_libsoup3_send_multi(ctx, NULL, &multi, futs));
      if (f1.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
        free(f1.response);
      }
      if (f2.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
        free(f2.response);
      }
      r1.url = (char *)"http://127.0.0.1:8080/m1";
      r2.url = (char *)"http://127.0.0.1:8080/m2";

      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(1, 0));
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                http_libsoup3_send_multi(ctx, NULL, &multi, futs));
      if (f1.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
        free(f1.response);
      }
      if (f2.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
        free(f2.response);
      }

      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(2, 0));
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                http_libsoup3_send_multi(ctx, loop, &multi, futs));
      if (f1.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
        free(f1.response);
      }
      if (f2.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
        free(f2.response);
      }

      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(3, 1));
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                http_libsoup3_send_multi(ctx, loop, &multi, futs));
      if (f1.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
        free(f1.response);
      }
      if (f2.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
        free(f2.response);
      }

      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(4, 0));
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                http_libsoup3_send_multi(ctx, NULL, &multi, futs));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(0, 0));

      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(5, 0));
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                http_libsoup3_send_multi(ctx, NULL, &multi, futs));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(0, 0));
      /* Drain async_items queued on ctx->session */
      r1.url = (char *)"http://127.0.0.1:8080/m1";
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_libsoup3_send_multi(ctx, NULL, &multi, futs));
      if (f1.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
        free(f1.response);
      }
      if (f2.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
        free(f2.response);
      }
    }
  }
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  r1.url = NULL;
  r2.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&r1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&r2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_cleanup());
  PASS();
}

TEST test_libsoup3_spki_cookies_and_expected_len(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpConfig cfg;
  struct HttpCookieJar jar;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  const char *cval = NULL;
  struct libsoup3_TestUploadState up_st;
  unsigned char spki_hash[32];
  char *b64_pin = NULL;
  size_t b64_len = 0;
  char pin_hdr[96];
  static const unsigned char k_soup_spki[] = {0x30, 0x0d, 0x30, 0x05, 0x06,
                                              0x03, 0x2b, 0x65, 0x70, 0x03,
                                              0x04, 0x00, 0x01, 0x02, 0x03};

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_set(&jar, "soup_init", "v1"));

  /* Validation of mTLS/CA combinations */
  cfg.client_cert_path = (char *)"c.pem";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_libsoup3_config_apply(ctx, &cfg));
  cfg.client_cert_path = NULL;
  cfg.client_key_path = (char *)"k.pem";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_libsoup3_config_apply(ctx, &cfg));
  cfg.client_key_path = NULL;
  cfg.ca_buffer_len = 3;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_libsoup3_config_apply(ctx, &cfg));
  cfg.ca_buffer_len = 0;

  /* Valid SPKI pin calculation */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_sha256_oneshot(k_soup_spki, sizeof(k_soup_spki),
                                           spki_hash));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_base64_encode(spki_hash, 32, &b64_pin, &b64_len));
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(pin_hdr, sizeof(pin_hdr), "sha256//%s", b64_pin);
#else
  c89stringutils_snprintf(pin_hdr, sizeof(pin_hdr), "sha256//%s", b64_pin);
#endif
  free(b64_pin);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup(pin_hdr, &cfg.cert_pin_sha256));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("ca.pem", &cfg.ca_path));
  cfg.ca_buffer = (unsigned char *)malloc(4);
  memcpy(cfg.ca_buffer, "CERT", 4);
  cfg.ca_buffer_len = 4;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("cc.pem", &cfg.client_cert_path));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("ck.pem", &cfg.client_key_path));
  cfg.cookie_jar = &jar;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &cfg));

  /* HTTPS with matching SPKI pin + /set-cookie */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = (char *)"https://example.com:443/set-cookie";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_send(ctx, &req, &res));
  ASSERT_EQ(200, res->status_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

#if defined(C_ABSTRACT_HTTP_TEST_OOM) &&                                       \
    !defined(C_ABSTRACT_HTTP_HAVE_REAL_LIBSOUP3)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_get(&jar, "soup_sid", &cval));
  ASSERT_STR_EQ("s42", cval);
#else
  (void)cval;
#endif

  /* HTTPS hostname mismatch & SPKI pin mismatch */
  req.url = (char *)"https://example.com/bad-cn";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_libsoup3_send(ctx, &req, &res));
  req.url = (char *)"https://";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_libsoup3_send(ctx, &req, &res));
  req.url = (char *)"example.com/no-scheme";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  free(cfg.cert_pin_sha256);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup(
                "sha256//AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=",
                &cfg.cert_pin_sha256));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &cfg));
  req.url = (char *)"https://example.com/pin-fail";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_libsoup3_send(ctx, &req, &res));

  free(cfg.cert_pin_sha256);
  cfg.cert_pin_sha256 = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &cfg));

  /* Explicit Cookie + expected_body_len + explicit Content-Length */
  req.url = (char *)"http://127.0.0.1:8080/upload";
  req.method = HTTP_POST;
  memset(&up_st, 0, sizeof(up_st));
  up_st.data = "data";
  up_st.len = 4;
  req.read_chunk = libsoup3_mock_upload_cb;
  req.read_chunk_user_data = &up_st;
  req.expected_body_len = 4;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "Cookie", "override=1"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "Content-Length", "4"));
  up_st.pos = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  {
    int step;
    struct HttpRequest r_oom;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_strdup(pin_hdr, &cfg.cert_pin_sha256));
    for (step = 0; step < 24; ++step) {
      c_abstract_http_error_t arc;
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = step;
      arc = http_libsoup3_config_apply(ctx, &cfg);
      g_mock_alloc_fail = 0;
      g_mock_alloc_count = 0;
      if (arc == C_ABSTRACT_HTTP_SUCCESS) {
        break;
      }
    }
    free(cfg.cert_pin_sha256);
    cfg.cert_pin_sha256 = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_config_apply(ctx, &cfg));

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r_oom));
    r_oom.url = (char *)"http://127.0.0.1:8080/set-cookie";
    for (step = 0; step < 42; ++step) {
      c_abstract_http_error_t orc;
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = step;
      orc = http_libsoup3_send(ctx, &r_oom, &res);
      g_mock_alloc_fail = 0;
      g_mock_alloc_count = 0;
      if (orc == C_ABSTRACT_HTTP_SUCCESS) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
        free(res);
        res = NULL;
        break;
      }
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = step;
      g_mock_response_free_fail = 1;
      orc = http_libsoup3_send(ctx, &r_oom, &res);
      g_mock_response_free_fail = 0;
      g_mock_alloc_fail = 0;
      g_mock_alloc_count = 0;
      if (orc == C_ABSTRACT_HTTP_SUCCESS && res) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
        free(res);
        res = NULL;
      }
    }

    r_oom.url = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&r_oom));

    /* g_bytes_new / g_byte_array_new / g_byte_array_free_to_bytes NULL guards
     * + external caller_loop active_timer_id cancellation */
    {
      struct HttpRequest rb;
      struct ModalityEventLoop *eloop = NULL;
      struct HttpLoopHooks lhooks;
      struct HttpMultiRequest mm;
      struct HttpFuture mf;
      struct HttpFuture *mfuts[1];
      int cancel_fail = 0;

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&rb));
      rb.url = (char *)"http://127.0.0.1:8080/ok";
      rb.body = (void *)"xyz";
      rb.body_len = 3;
      g_mock_libsoup3_msg_new_fail = 3;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_libsoup3_send(ctx, &rb, &res));
      g_mock_libsoup3_msg_new_fail = 0;

      rb.body = NULL;
      rb.body_len = 0;
      up_st.pos = 0;
      rb.read_chunk = libsoup3_mock_upload_cb;
      rb.read_chunk_user_data = &up_st;
      g_mock_libsoup3_msg_new_fail = 4;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_libsoup3_send(ctx, &rb, &res));
      up_st.pos = 0;
      g_mock_libsoup3_msg_new_fail = 5;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_libsoup3_send(ctx, &rb, &res));
      g_mock_libsoup3_msg_new_fail = 0;
      rb.read_chunk = NULL;

      memset(&lhooks, 0, sizeof(lhooks));
      lhooks.external_context = &cancel_fail;
      lhooks.add_timer = soup_test_ext_add_timer;
      lhooks.cancel_timer = soup_test_ext_cancel_timer;
      lhooks.wakeup = soup_test_ext_wakeup_ok;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_loop_init_external(&eloop, &lhooks));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&mm));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&mm, &rb));
      mfuts[0] = &mf;

      memset(&mf, 0, sizeof(mf));
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP,
                http_libsoup3_send_multi(ctx, eloop, &mm, mfuts));
      cancel_fail = 1;
      memset(&mf, 0, sizeof(mf));
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                http_libsoup3_send_multi(ctx, eloop, &mm, mfuts));

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&mm));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(eloop));
      rb.url = NULL;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&rb));
    }
  }
#endif

  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_libsoup3_global_cleanup());
  PASS();
}

/** @brief Documented */
SUITE(http_libsoup3_suite) {
  RUN_TEST(test_libsoup3_global_lifecycle);
  RUN_TEST(test_libsoup3_context_lifecycle);
  RUN_TEST(test_libsoup3_config_application);
  RUN_TEST(test_libsoup3_send_invalid_arguments);
  RUN_TEST(test_libsoup3_send_connection_failure);
  RUN_TEST(test_libsoup3_send_success);
  RUN_TEST(test_libsoup3_send_chunked_and_upload);
  RUN_TEST(test_libsoup3_send_faults);
  RUN_TEST(test_libsoup3_methods);
  RUN_TEST(test_libsoup3_send_multi_and_proxy_tls);
  RUN_TEST(test_libsoup3_spki_cookies_and_expected_len);
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_LIBSOUP3_H */
