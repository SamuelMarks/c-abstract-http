/**
 * @file test_http_winhttp_tls.h
 * @brief Protocol version, async callback, UTF-8, WinCrypt mTLS/CA, and SPKI
 * pin tests for WinHTTP.
 */

#ifndef TEST_HTTP_WINHTTP_TLS_H
#define TEST_HTTP_WINHTTP_TLS_H

/* clang-format off */
#include "test_http_winhttp_common.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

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
    for (cd = 2; cd <= 13; ++cd) {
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

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_WINHTTP_TLS_H */
