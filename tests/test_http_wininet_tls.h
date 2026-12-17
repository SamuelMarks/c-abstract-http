/**
 * @file test_http_wininet_tls.h
 * @brief Protocol version, multi-send, UTF-8, WinCrypt mTLS/CA, and SPKI pin
 * tests for WinINet.
 */

#ifndef TEST_HTTP_WININET_TLS_H
#define TEST_HTTP_WININET_TLS_H

/* clang-format off */
#include "test_http_wininet_common.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

TEST test_wininet_protocol_user_agent_and_send_multi(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpConfig cfg;
  struct HttpRequest r1, r2;
  struct HttpMultiRequest multi;
  struct HttpFuture f1, f2;
  struct HttpFuture *futs[2];
  struct ModalityEventLoop *loop = NULL;
  char *u1 = NULL;
  char *u2 = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));

  cfg.tls_version_mask = 0xFF00U;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_wininet_config_apply(ctx, &cfg));
  cfg.tls_version_mask = HTTP_TLS_VERSION_1_2 | HTTP_TLS_VERSION_1_3;

  cfg.version_mask = HTTP_VERSION_3;
  cfg.http3_fallback = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_wininet_config_apply(ctx, &cfg));
  cfg.version_mask = HTTP_VERSION_2 | HTTP_VERSION_3;
  cfg.http3_fallback = 1;
  free(cfg.user_agent);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("CustomWinInetUA/2.0", &cfg.user_agent));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_config_apply(ctx, &cfg));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_wininet_send_multi(NULL, NULL, NULL, NULL));

#if !defined(_WIN32)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
  futs[0] = &f1;
  futs[1] = &f2;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_wininet_send_multi(ctx, NULL, &multi, futs));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_wininet_send_multi(ctx, loop, &multi, futs));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("https://127.0.0.1:8443/w1", &u1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("http://127.0.0.1:8080/w2", &u2));
  r1.url = u1;
  r2.url = u2;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &r1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &r2));

  memset(&f1, 0, sizeof(f1));
  memset(&f2, 0, sizeof(f2));
  g_mock_wininet_read_chunks = 2;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_wininet_send_multi(ctx, loop, &multi, futs));
  ASSERT_EQ(1, f1.is_ready);
  ASSERT_EQ(1, f2.is_ready);
  ASSERT_EQ(200, f1.response->status_code);
  ASSERT_EQ(200, f2.response->status_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));
  g_mock_wininet_read_chunks = 0;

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
              http_wininet_send_multi(ctx, loop, &m1, bfs));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&m1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&bad_req));

    g_mock_wininet_open_fail = 1;
    memset(&f1, 0, sizeof(f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_wininet_send_multi(ctx, loop, &multi, futs));
    ASSERT_EQ(1, f1.is_ready);
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, f1.error_code);
    ASSERT(f1.response == NULL);
    g_mock_wininet_open_fail = 0;

    g_mock_wininet_crack_url_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              http_wininet_send_multi(ctx, loop, &multi, futs));
    g_mock_wininet_crack_url_fail = 0;

    g_mock_wininet_connect_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_wininet_send_multi(ctx, loop, &multi, futs));
    g_mock_wininet_connect_fail = 0;

    g_mock_wininet_open_request_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_wininet_send_multi(ctx, loop, &multi, futs));
    g_mock_wininet_open_request_fail = 0;

    g_mock_wininet_send_request_fail = 1;
    memset(&f1, 0, sizeof(f1));
    memset(&f2, 0, sizeof(f2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_wininet_send_multi(ctx, loop, &multi, futs));
    g_mock_wininet_send_request_fail = 0;

    g_mock_wininet_query_info_fail = 1;
    memset(&f1, 0, sizeof(f1));
    memset(&f2, 0, sizeof(f2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_wininet_send_multi(ctx, loop, &multi, futs));
    g_mock_wininet_query_info_fail = 0;

    g_mock_wininet_read_file_fail = 1;
    g_mock_wininet_read_chunks = 1;
    memset(&f1, 0, sizeof(f1));
    memset(&f2, 0, sizeof(f2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_wininet_send_multi(ctx, loop, &multi, futs));
    g_mock_wininet_read_file_fail = 0;
    g_mock_wininet_read_chunks = 0;

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_headers_add(&r1.headers, "X-Inet", "1"));
    r1.on_chunk = wininet_chunk_cb;
    {
      struct wininet_TestChunkState dst;
      memset(&dst, 0, sizeof(dst));
      r1.on_chunk_user_data = &dst;
      g_mock_wininet_read_chunks = 1;
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_wininet_send_multi(ctx, loop, &multi, futs));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));
      g_mock_wininet_read_chunks = 0;
    }
    r1.on_chunk = NULL;

    {
      struct HttpResponse *sres = NULL;
      struct HttpCookieJar jar;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));
      cfg.cookie_jar = &jar;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_config_apply(ctx, &cfg));
      g_mock_wininet_close_fail = 2;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_wininet_send(ctx, &r2, &sres));
      g_mock_wininet_close_fail = 0;
      if (sres) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(sres));
        free(sres);
        sres = NULL;
      }

      {
        c_abstract_http_error_t wrc;
        g_mock_wininet_cookie_count = 1;
        g_mock_alloc_count = 5;
        g_mock_alloc_fail = 1;
        wrc = http_wininet_send(ctx, &r2, &sres);
        g_mock_alloc_fail = 0;
        g_mock_alloc_count = 0;
        g_mock_wininet_cookie_count = 0;
        ASSERT((int)wrc >= -2000 && (int)wrc <= 2000);
      }
      if (sres) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(sres));
        free(sres);
      }
      cfg.cookie_jar = NULL;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_config_apply(ctx, &cfg));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));
    }

    for (k = 0; k < 20; ++k) {
      c_abstract_http_error_t orc;
      g_mock_wininet_read_chunks = 1;
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      g_mock_alloc_count = k;
      g_mock_alloc_fail = 1;
      orc = http_wininet_send_multi(ctx, loop, &multi, futs);
      g_mock_alloc_fail = 0;
      ASSERT((int)orc >= -2000 && (int)orc <= 2000);
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));
    }
    g_mock_alloc_count = 0;
    g_mock_wininet_read_chunks = 0;

    {
      struct HttpTransportContext *c2 = NULL;
      struct HttpResponse *sres = NULL;
      struct HttpCookieJar jar;
      struct wininet_TestChunkState cb_st;

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_wininet_slot_guard(0));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_wininet_slot_guard(1));

      g_mock_wininet_open_fail = 2;
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                http_wininet_send_multi(ctx, loop, &multi, futs));
      g_mock_wininet_open_fail = 0;

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_context_init(&c2));
      g_mock_config_free_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_wininet_context_free(c2));
      g_mock_config_free_fail = 0;
      c2 = NULL;

      for (k = 0; k < 8; ++k) {
        c_abstract_http_error_t arc;
        g_mock_alloc_count = k;
        g_mock_alloc_fail = 1;
        arc = http_wininet_config_apply(ctx, &cfg);
        g_mock_alloc_fail = 0;
        ASSERT((int)arc >= -2000 && (int)arc <= 2000);
      }
      g_mock_alloc_count = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_config_apply(ctx, &cfg));

      /* cookie malloc OOM + cookie_jar_set OOM */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));
      cfg.cookie_jar = &jar;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_config_apply(ctx, &cfg));
      for (k = 0; k < 15; ++k) {
        c_abstract_http_error_t wrc;
        sres = NULL;
        g_mock_wininet_cookie_count = 1;
        g_mock_alloc_count = k;
        g_mock_alloc_fail = 1;
        wrc = http_wininet_send(ctx, &r2, &sres);
        g_mock_alloc_fail = 0;
        g_mock_wininet_cookie_count = 0;
        ASSERT((int)wrc >= -2000 && (int)wrc <= 2000);
        if (sres) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(sres));
          free(sres);
        }
      }
      g_mock_alloc_count = 0;
      cfg.cookie_jar = NULL;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_config_apply(ctx, &cfg));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));

      /* sync response_init fail via g_mock_headers_init_fail */
      g_mock_headers_init_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_wininet_send(ctx, &r2, &sres));
      g_mock_headers_init_fail = 0;

      /* dual handle close failure */
      {
        c_abstract_http_error_t wrc;
        g_mock_wininet_close_fail = -1;
        wrc = http_wininet_send(ctx, &r2, &sres);
        g_mock_wininet_close_fail = 0;
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, wrc);
        if (sres) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(sres));
          free(sres);
          sres = NULL;
        }
        g_mock_wininet_close_fail = -1;
        g_mock_wininet_send_request_fail = 1;
        wrc = http_wininet_send(ctx, &r2, &sres);
        g_mock_wininet_send_request_fail = 0;
        g_mock_wininet_close_fail = 0;
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, wrc);
      }

      /* async wakeup fail + response_init fail + on_chunk fail */
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(3, 0));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_wininet_send_multi(ctx, loop, &multi, futs));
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
      g_mock_headers_init_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_wininet_send_multi(ctx, loop, &multi, futs));
      g_mock_headers_init_fail = 0;

      memset(&cb_st, 0, sizeof(cb_st));
      cb_st.abort_on_call = 1;
      r1.on_chunk = wininet_chunk_cb;
      r1.on_chunk_user_data = &cb_st;
      g_mock_wininet_read_chunks = 2;
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_wininet_send_multi(ctx, loop, &multi, futs));
      g_mock_wininet_read_chunks = 0;
      r1.on_chunk = NULL;
      if (f2.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
        free(f2.response);
      }

      /* async NULL url */
      r1.url = NULL;
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
                http_wininet_send_multi(ctx, loop, &multi, futs));
      r1.url = u1;

      /* async HttpSendRequestW sync return 1 (mode 2) & non-pending return 0
       * (mode 3) */
      g_mock_wininet_send_request_fail = 2;
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_wininet_send_multi(ctx, loop, &multi, futs));
      if (f1.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
        free(f1.response);
      }
      if (f2.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
        free(f2.response);
      }

      g_mock_wininet_send_request_fail = 3;
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                http_wininet_send_multi(ctx, loop, &multi, futs));
      g_mock_wininet_send_request_fail = 0;

      /* send_multi NULL future + active slots abort on mid-batch failure &
       * context_free */
      {
        struct HttpTransportContext *c3 = NULL;
        struct HttpMultiRequest m3;
        struct HttpRequest r_bad;
        struct HttpFuture f3;
        struct HttpFuture *futs3[3];
        struct HttpFuture *null_futs[2];

        null_futs[0] = &f1;
        null_futs[1] = NULL;
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
                  http_wininet_send_multi(ctx, loop, &multi, null_futs));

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
        g_mock_wininet_send_request_fail = 4;
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
                  http_wininet_send_multi(ctx, loop, &m3, futs3));
        ASSERT_EQ(1, f1.is_ready);
        ASSERT_EQ(1, f2.is_ready);
        ASSERT_EQ(1, f3.is_ready);

        memset(&f1, 0, sizeof(f1));
        memset(&f2, 0, sizeof(f2));
        memset(&f3, 0, sizeof(f3));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_loop_op_fail(3, 0));
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                  http_wininet_send_multi(ctx, loop, &m3, futs3));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_loop_op_fail(0, 0));

        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_context_init(&c3));
        memset(&f1, 0, sizeof(f1));
        memset(&f2, 0, sizeof(f2));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  http_wininet_send_multi(c3, loop, &multi, futs));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_loop_op_fail(3, 0));
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_wininet_context_free(c3));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_loop_op_fail(0, 0));
        g_mock_wininet_send_request_fail = 0;
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&m3));
      }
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
  (void)u1;
  (void)u2;
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_context_free(ctx));
  PASS();
}

#if !defined(_WIN32)
TEST test_wininet_utf8_and_async_timeouts(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpConfig cfg;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpMultiRequest multi;
  struct HttpFuture fut;
  struct HttpFuture *futs[1];
  struct HttpCookieJar jar;
  const char utf8_hdr[] = "v-\xC3\xA9-\xE2\x82\xAC-\xF0\x9F\x98\x80-\xFF";

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));
  cfg.cookie_jar = &jar;
  cfg.connect_timeout_ms = 100;
  cfg.write_timeout_ms = 200;
  cfg.read_timeout_ms = 300;
  cfg.version_mask = HTTP_VERSION_2;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_config_apply(ctx, &cfg));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("http://127.0.0.1:8080/utf8", &req.url));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "X-Utf8", utf8_hdr));
  g_mock_wininet_cookie_count = 99;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_send(ctx, &req, &res));
  g_mock_wininet_cookie_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req));
  futs[0] = &fut;
  memset(&fut, 0, sizeof(fut));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_wininet_send_multi(ctx, NULL, &multi, futs));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&fut));

  cfg.connect_timeout_ms = 0;
  cfg.write_timeout_ms = 0;
  cfg.read_timeout_ms = 0;
  cfg.timeout_ms = 0;
  cfg.version_mask = HTTP_VERSION_DEFAULT;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_config_apply(ctx, &cfg));
  memset(&fut, 0, sizeof(fut));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_wininet_send_multi(ctx, NULL, &multi, futs));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&fut));

  {
    int cd;
    for (cd = 2; cd <= 13; ++cd) {
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
                c_abstract_http_test_wininet_slot_guard(cd));
    }
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_set(&jar, "ck", "cv"));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_headers_add(&req.headers, "X-K", "V"));
    for (cd = 1; cd <= 12; ++cd) {
      struct HttpResponse *r2 = NULL;
      c_abstract_http_error_t src;
      g_mock_wininet_cookie_count = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_wininet_slot_guard(-cd));
      src = http_wininet_send(ctx, &req, &r2);
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_wininet_slot_guard(-999));
      if (r2) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(r2));
        free(r2);
      }
      ASSERT((int)src >= -2000 && (int)src <= 2000);
    }
    g_mock_wininet_cookie_count = 0;

    for (cd = 1; cd <= 3; ++cd) {
      c_abstract_http_error_t mrc;
      memset(&fut, 0, sizeof(fut));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_wininet_slot_guard(-cd));
      mrc = http_wininet_send_multi(ctx, NULL, &multi, futs);
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_wininet_slot_guard(-999));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&fut));
      ASSERT((int)mrc >= -2000 && (int)mrc <= 2000);
    }
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_context_free(ctx));
  PASS();
}

/** @brief Verify WinINet custom CA, mTLS client certs, and SPKI SHA-256 pin */
TEST test_wininet_tls_ca_mtls_and_spki_pinning(void) {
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
  const char *ca_file = "cah_wininet_ca_tmp.der";
  const char *cert_file = "cah_wininet_cli_tmp.der";
  const char *key_file = "cah_wininet_key_tmp.der";
  const char *pfx_file = "cah_wininet_cli_tmp.pfx";
  const char *pfx_empty_file = "cah_wininet_empty_tmp.pfx";
  const char *bad_file = "cah_wininet_bad_tmp.bin";
  struct HttpTransportContext *ctx = NULL;
  struct HttpConfig cfg;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpMultiRequest multi;
  struct HttpFuture fut;
  struct HttpFuture *futs[1];
  FILE *fp = NULL;

#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
#define CAH_WININET_TEST_FOPEN_WB(out_fp, path) fopen_s(&(out_fp), (path), "wb")
#else
#define CAH_WININET_TEST_FOPEN_WB(out_fp, path) ((out_fp) = fopen((path), "wb"))
#endif

  CAH_WININET_TEST_FOPEN_WB(fp, ca_file);
  ASSERT(fp != NULL);
  ASSERT_EQ(sizeof(k_other_cert),
            fwrite(k_other_cert, 1, sizeof(k_other_cert), fp));
  fclose(fp);

  CAH_WININET_TEST_FOPEN_WB(fp, cert_file);
  ASSERT(fp != NULL);
  ASSERT_EQ(sizeof(k_srv_cert), fwrite(k_srv_cert, 1, sizeof(k_srv_cert), fp));
  fclose(fp);

  CAH_WININET_TEST_FOPEN_WB(fp, key_file);
  ASSERT(fp != NULL);
  ASSERT_EQ(sizeof(k_srv_cert), fwrite(k_srv_cert, 1, sizeof(k_srv_cert), fp));
  fclose(fp);

  CAH_WININET_TEST_FOPEN_WB(fp, pfx_file);
  ASSERT(fp != NULL);
  ASSERT_EQ(sizeof(k_pfx_valid),
            fwrite(k_pfx_valid, 1, sizeof(k_pfx_valid), fp));
  fclose(fp);

  CAH_WININET_TEST_FOPEN_WB(fp, pfx_empty_file);
  ASSERT(fp != NULL);
  ASSERT_EQ(sizeof(k_pfx_empty),
            fwrite(k_pfx_empty, 1, sizeof(k_pfx_empty), fp));
  fclose(fp);

  CAH_WININET_TEST_FOPEN_WB(fp, bad_file);
  ASSERT(fp != NULL);
  ASSERT_EQ(sizeof(k_bad_bytes),
            fwrite(k_bad_bytes, 1, sizeof(k_bad_bytes), fp));
  fclose(fp);

#undef CAH_WININET_TEST_FOPEN_WB

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = (char *)"https://127.0.0.1:8443/tls";

  /* 1. Validation errors in wininet_apply_tls_materials */
  cfg.client_cert_path = (char *)cert_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_wininet_config_apply(ctx, &cfg));
  cfg.client_cert_path = NULL;
  cfg.client_key_path = (char *)key_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_wininet_config_apply(ctx, &cfg));
  cfg.client_key_path = NULL;
  cfg.ca_buffer_len = 4;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_wininet_config_apply(ctx, &cfg));
  cfg.ca_buffer_len = 0;

  /* Missing/bad CA & mTLS files */
  cfg.ca_path = (char *)"nonexistent_wininet_ca.der";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_config_apply(ctx, &cfg));
  cfg.ca_path = (char *)bad_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_config_apply(ctx, &cfg));
  cfg.ca_path = NULL;
  cfg.ca_buffer = (unsigned char *)k_bad_bytes;
  cfg.ca_buffer_len = sizeof(k_bad_bytes);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_config_apply(ctx, &cfg));
  cfg.ca_buffer = NULL;
  cfg.ca_buffer_len = 0;

  cfg.client_cert_path = (char *)"nonexistent_cli.der";
  cfg.client_key_path = (char *)key_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_config_apply(ctx, &cfg));
  cfg.client_cert_path = (char *)cert_file;
  cfg.client_key_path = (char *)"nonexistent_key.der";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_config_apply(ctx, &cfg));
  cfg.client_cert_path = (char *)bad_file;
  cfg.client_key_path = (char *)key_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_config_apply(ctx, &cfg));
  cfg.client_cert_path = (char *)cert_file;
  cfg.client_key_path = (char *)bad_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_config_apply(ctx, &cfg));
  cfg.client_cert_path = (char *)pfx_empty_file;
  cfg.client_key_path = (char *)key_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_config_apply(ctx, &cfg));

  /* CryptoAPI fault injections during config_apply */
  cfg.client_cert_path = NULL;
  cfg.client_key_path = NULL;
  cfg.ca_buffer = (unsigned char *)k_srv_cert;
  cfg.ca_buffer_len = sizeof(k_srv_cert);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_wininet_wincrypt_fault(1, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_wininet_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_wininet_wincrypt_fault(1, 0));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_wininet_wincrypt_fault(2, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_wininet_wincrypt_fault(2, 0));

  cfg.ca_buffer = NULL;
  cfg.ca_buffer_len = 0;
  cfg.client_cert_path = (char *)cert_file;
  cfg.client_key_path = (char *)key_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_wininet_wincrypt_fault(3, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_wininet_wincrypt_fault(3, 0));

  /* 2. Untrusted custom CA (ca_file = k_other_cert != server's k_srv_cert) */
  cfg.client_cert_path = NULL;
  cfg.client_key_path = NULL;
  cfg.ca_path = (char *)ca_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_send(ctx, &req, &res));

  /* 3. Multi-anchor CA store + PFX mTLS + valid SPKI SHA-256 pin! */
  cfg.ca_buffer = (unsigned char *)k_srv_cert;
  cfg.ca_buffer_len = sizeof(k_srv_cert);
  cfg.client_cert_path = (char *)pfx_file;
  cfg.client_key_path = (char *)key_file;
  cfg.cert_pin_sha256 =
      (char *)"sha256//Ex7vOCsDJdr7kko0gFFm0sy5PMSgMpcBc1RY2ieing0=";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_send(ctx, &req, &res));
  ASSERT_EQ(200, res->status_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  /* Re-apply with PEM/DER client_cert_ctx */
  cfg.client_cert_path = (char *)cert_file;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  /* Client cert InternetSetOption failure in send and send_multi */
  g_mock_wininet_set_option_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_send(ctx, &req, &res));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req));
  futs[0] = &fut;
  memset(&fut, 0, sizeof(fut));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES,
            http_wininet_send_multi(ctx, NULL, &multi, futs));
  g_mock_wininet_set_option_fail = 0;

  /* Async send_multi success with CA + mTLS + SPKI pin */
  memset(&fut, 0, sizeof(fut));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_wininet_send_multi(ctx, NULL, &multi, futs));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, fut.error_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&fut));

  /* 4. SPKI pin mismatch & server cert query / chain fault modes */
  cfg.cert_pin_sha256 =
      (char *)"sha256//AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_send(ctx, &req, &res));
  memset(&fut, 0, sizeof(fut));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_wininet_send_multi(ctx, NULL, &multi, futs));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, fut.error_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&fut));

  cfg.cert_pin_sha256 =
      (char *)"sha256//Ex7vOCsDJdr7kko0gFFm0sy5PMSgMpcBc1RY2ieing0=";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_config_apply(ctx, &cfg));

  /* query_cert_mode = 1 (InternetQueryOption fail), 2 (malformed DER SPKI),
   * 3 (empty server chain) */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_wininet_wincrypt_fault(5, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_wininet_wincrypt_fault(5, 3));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_send(ctx, &req, &res));

  cfg.ca_path = NULL;
  cfg.ca_buffer = NULL;
  cfg.ca_buffer_len = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_wininet_wincrypt_fault(5, 2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_send(ctx, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_wininet_wincrypt_fault(5, 0));

  /* chain_mode = 1, 2, 3 */
  cfg.ca_buffer = (unsigned char *)k_srv_cert;
  cfg.ca_buffer_len = sizeof(k_srv_cert);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_config_apply(ctx, &cfg));
  {
    int cm;
    for (cm = 1; cm <= 3; ++cm) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_wininet_wincrypt_fault(4, cm));
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_wininet_send(ctx, &req, &res));
    }
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_test_wininet_wincrypt_fault(4, 0));
  }

  /* 5. OOM sweep across wininet_apply_tls_materials & release_tls_fail */
  {
    int step;
    cfg.ca_path = (char *)cert_file;
    for (step = 0; step < 16; ++step) {
      c_abstract_http_error_t orc;
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = step;
      orc = http_wininet_config_apply(ctx, &cfg);
      g_mock_alloc_fail = 0;
      g_mock_alloc_count = 0;
      ASSERT((int)orc >= -2000 && (int)orc <= 2000);
    }
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_wininet_wincrypt_fault(6, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_wininet_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_wininet_context_free(ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_wininet_wincrypt_fault(6, 0));

  /* Rollback partial CA store on mTLS failure + cleanup release error +
   * context_free with g_mock_config_free_fail and active TLS handles */
  {
    struct HttpTransportContext *ctx_tls = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_wininet_context_init(&ctx_tls));
    cfg.ca_path = (char *)ca_file;
    cfg.ca_buffer = NULL;
    cfg.ca_buffer_len = 0;
    cfg.client_cert_path = (char *)"nonexistent_wininet_cli.der";
    cfg.client_key_path = (char *)key_file;
    cfg.cert_pin_sha256 = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES,
              http_wininet_config_apply(ctx_tls, &cfg));

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_test_wininet_wincrypt_fault(6, -2));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_wininet_config_apply(ctx_tls, &cfg));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_test_wininet_wincrypt_fault(6, 0));

    cfg.client_cert_path = (char *)pfx_file;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_wininet_config_apply(ctx_tls, &cfg));
    g_mock_config_free_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_wininet_context_free(ctx_tls));
    g_mock_config_free_fail = 0;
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

/** @brief WinInet test suite */

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_WININET_TLS_H */
