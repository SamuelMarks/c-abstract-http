/**
 * @file test_http_raw_features.h
 * @brief TLS hooks, redirects, proxy CONNECT, chunked encoding, and branch
 * tests for raw sockets.
 */

#ifndef TEST_HTTP_RAW_FEATURES_H
#define TEST_HTTP_RAW_FEATURES_H

/* clang-format off */
#include "test_http_raw_common.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_http_raw_features_and_coverage(void) {
  struct HttpTransportContext *ctx = NULL;
  struct HttpConfig cfg;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  struct HttpRawTlsHooks hooks;
  struct raw_mock_tls_cfg tcfg;
  MockServerPtr srv = NULL;
  int port = 0;
  char url[128];
  char https_url[128];
  size_t chunk_total = 0;

  ASSERT_EQ(0, mock_server_init(&srv));
  ASSERT_EQ(0, mock_server_start(srv));
  port = math_mock_server_get_port(srv);
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(url, sizeof(url), "http://127.0.0.1:%d/feat", port);
  sprintf_s(https_url, sizeof(https_url), "https://127.0.0.1:%d/feat", port);
#else
  c89stringutils_snprintf(url, sizeof(url), "http://127.0.0.1:%d/feat", port);
  c89stringutils_snprintf(https_url, sizeof(https_url),
                          "https://127.0.0.1:%d/feat", port);
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_context_init(&ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));

  /* Config validation branches */
  cfg.version_mask = HTTP_VERSION_2;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_raw_config_apply(ctx, &cfg));
  cfg.version_mask = HTTP_VERSION_1_0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));

  cfg.proxy_url = (char *)"ftp://127.0.0.1:21";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_raw_config_apply(ctx, &cfg));
  cfg.proxy_url = (char *)"socks5://127.0.0.1:1080";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));
  cfg.proxy_url = (char *)"socks5h://127.0.0.1:1080";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));
  cfg.proxy_url = (char *)"badproxy";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_raw_config_apply(ctx, &cfg));
  cfg.proxy_url = NULL;

  cfg.client_cert_path = (char *)"cert.pem";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_raw_config_apply(ctx, &cfg));
  cfg.client_cert_path = NULL;
  cfg.client_key_path = (char *)"key.pem";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_raw_config_apply(ctx, &cfg));
  cfg.client_key_path = NULL;
  cfg.ca_buffer_len = 4;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_raw_config_apply(ctx, &cfg));
  cfg.ca_buffer_len = 0;

  cfg.ca_path = (char *)"ca.pem";
  cfg.client_cert_path = (char *)"cert.pem";
  cfg.client_key_path = (char *)"key.pem";
  cfg.cert_pin_sha256 =
      (char *)"sha256//ungWv48Bz+pBQUDeXa4iI7ADYaOWF3qctBD/YfIAFa0=";
  cfg.ca_buffer = (unsigned char *)"PEM";
  cfg.ca_buffer_len = 3;
  cfg.timeout_ms = 10000;
  cfg.connect_timeout_ms = 10000;
  cfg.read_timeout_ms = 10000;
  cfg.write_timeout_ms = 10000;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));
  /* Reset non-heap test pointers before http_config_free */
  cfg.ca_path = NULL;
  cfg.client_cert_path = NULL;
  cfg.client_key_path = NULL;
  cfg.cert_pin_sha256 = NULL;
  cfg.ca_buffer = NULL;
  cfg.ca_buffer_len = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));

  /* TLS hooks registration & validation */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_raw_set_tls_hooks(NULL, NULL));
  memset(&hooks, 0, sizeof(hooks));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_raw_set_tls_hooks(ctx, &hooks));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_set_tls_hooks(ctx, NULL));

  memset(&tcfg, 0, sizeof(tcfg));
  tcfg.cert_cn = "127.0.0.1";
  tcfg.spki_der = (const unsigned char *)"abc";
  tcfg.spki_len = 3;
  tcfg.hs_wants = 1;
  tcfg.write_wants = 1;
  tcfg.read_wants = 1;

  hooks.provider_data = &tcfg;
  hooks.open = raw_mock_tls_open;
  hooks.handshake = raw_mock_tls_handshake;
  hooks.write = raw_mock_tls_write;
  hooks.read = raw_mock_tls_read;
  hooks.close = raw_mock_tls_close;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_set_tls_hooks(ctx, &hooks));

  /* HTTPS with SPKI pin pass & mismatch */
  cfg.cert_pin_sha256 =
      (char *)"sha256//ungWv48Bz+pBQUDeXa4iI7ADYaOWF3qctBD/YfIAFa0=";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));
  cfg.cert_pin_sha256 = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = https_url;
  req.method = HTTP_TRACE;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_send(ctx, &req, &res));
  ASSERT_EQ(200, res->status_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  cfg.cert_pin_sha256 = (char *)"sha256//badpin=";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));
  cfg.cert_pin_sha256 = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_raw_send(ctx, &req, &res));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));
  cfg.tls_version_mask = 0xFF00U;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_raw_send(ctx, &req, &res));
  cfg.tls_version_mask = HTTP_TLS_VERSION_DEFAULT;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));

  /* TLS error paths */
  tcfg.open_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_raw_send(ctx, &req, &res));
  tcfg.open_fail = 0;
  tcfg.hs_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, http_raw_send(ctx, &req, &res));
  tcfg.hs_fail = 0;
  tcfg.write_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
  tcfg.write_fail = 0;
  tcfg.write_zero = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
  tcfg.write_zero = 0;
  tcfg.hs_wants = 1;
  g_mock_select_fail = 2;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
  g_mock_select_fail = 0;
  tcfg.hs_wants = 0;

  tcfg.read_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
  g_mock_response_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
  g_mock_response_free_fail = 0;
  tcfg.read_fail = 0;

  tcfg.read_wants = -1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
  g_mock_select_fail = 0;
  g_mock_response_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
  g_mock_response_free_fail = 0;
  g_mock_select_fail = 0;
  tcfg.read_wants = 0;
  tcfg.canned_resp = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nOK";
  tcfg.close_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
  tcfg.close_fail = 0;
  tcfg.canned_resp = NULL;

  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_set_tls_hooks(ctx, NULL));

  /* Transfer-Encoding: chunked decoding + on_chunk + error cases */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = url;
  {
    c_abstract_http_error_t mrc;
    g_mock_recv_data = "HTTP/1.1 200 OK\r\n"
                       "transfer-encoding: \t chunked\r\n\r\n"
                       "5;ext=1\r\nHello\r\n"
                       "7\r\n, World\r\n"
                       "A\r\n-012345678\r\n"
                       "a\r\n9abcdefghi\r\n"
                       "0\r\nX-Trail: 1\r\n\r\n";
    mrc = http_raw_send(ctx, &req, &res);
    g_mock_recv_data = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mrc);
  }
  ASSERT_EQ(200, res->status_code);
  ASSERT_STR_EQ("Hello, World-0123456789abcdefghi", res->body);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  /* Chunked with on_chunk streaming */
  chunk_total = 0;
  req.on_chunk = raw_chunk_cb_success;
  req.on_chunk_user_data = &chunk_total;
  {
    c_abstract_http_error_t mrc;
    g_mock_recv_data = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
                       "5\r\nHello\r\n0\r\n\r\n";
    mrc = http_raw_send(ctx, &req, &res);
    g_mock_recv_data = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mrc);
  }
  ASSERT_EQ(5U, chunk_total);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  req.on_chunk = raw_chunk_cb_fail;
  {
    c_abstract_http_error_t mrc;
    g_mock_recv_data = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
                       "5\r\nHello\r\n0\r\n\r\n";
    mrc = http_raw_send(ctx, &req, &res);
    g_mock_recv_data = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, mrc);
  }
  req.on_chunk = NULL;

  /* Malformed chunked responses (deterministic EOF via canned_resp) */
  tcfg.hs_wants = 0;
  tcfg.write_wants = 0;
  tcfg.read_wants = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_set_tls_hooks(ctx, &hooks));
  req.url = https_url;
  tcfg.canned_resp =
      "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nZZ\r\n";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
  tcfg.canned_resp =
      "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n;ext\r\n";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
  tcfg.canned_resp = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
  tcfg.canned_resp =
      "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nabc";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
  tcfg.canned_resp =
      "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nabcde\r\n";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
  tcfg.canned_resp = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_set_tls_hooks(ctx, NULL));
  g_mock_recv_data = NULL;
  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* Streaming read_chunk upload (chunked + fixed expected_body_len + abort) */
  {
    struct raw_upload_state up_st;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    req.url = url;
    req.method = HTTP_POST;
    req.read_chunk = raw_upload_read_cb;
    req.read_chunk_user_data = &up_st;

    memset(&up_st, 0, sizeof(up_st));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_send(ctx, &req, &res));
    ASSERT_EQ(200, res->status_code);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;

    memset(&up_st, 0, sizeof(up_st));
    req.expected_body_len = 12;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_send(ctx, &req, &res));
    ASSERT_EQ(200, res->status_code);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;

    memset(&up_st, 0, sizeof(up_st));
    up_st.fail_on = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_CANCELED, http_raw_send(ctx, &req, &res));
    req.url = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }

  /* Multipart req->parts flattening */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = url;
  req.parts.count = 1;
  req.parts.parts = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_raw_send(ctx, &req, &res));
  req.parts.count = 0;

  req.method = HTTP_POST;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "User-Agent", "CustomUA/1.0"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&req, "field", "f.txt", "text/plain",
                                  "multipart-payload", 17));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_send(ctx, &req, &res));
  ASSERT_EQ(200, res->status_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;
  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* HTTP Proxy + Proxy-Authorization + HTTPS CONNECT tunnel */
  {
    char proxy_str[128];
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
    sprintf_s(proxy_str, sizeof(proxy_str), "http://127.0.0.1:%d", port);
#else
    c89stringutils_snprintf(proxy_str, sizeof(proxy_str), "http://127.0.0.1:%d",
                            port);
#endif
    cfg.proxy_url = proxy_str;
    cfg.proxy_username = (char *)"puser";
    cfg.proxy_password = (char *)"ppass";
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));
    cfg.proxy_url = NULL;
    cfg.proxy_username = NULL;
    cfg.proxy_password = NULL;

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    req.url = url;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_send(ctx, &req, &res));
    ASSERT_EQ(200, res->status_code);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;

    /* HTTPS over HTTP proxy CONNECT (mock_server returns 200 OK!) */
    tcfg.hs_wants = 0;
    tcfg.write_wants = 0;
    tcfg.read_wants = 0;
    tcfg.canned_resp = "HTTP/1.1 200 OK\r\nContent-Length: 7\r\n\r\nProxied";
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_set_tls_hooks(ctx, &hooks));
    req.url = https_url;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_send(ctx, &req, &res));
    ASSERT_EQ(200, res->status_code);
    ASSERT_STR_EQ("Proxied", res->body);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;

    /* Proxy CONNECT 403 refusal */
    {
      c_abstract_http_error_t mrc;
      g_mock_recv_data = "HTTP/1.1 403 Forbidden\r\n\r\n";
      mrc = http_raw_send(ctx, &req, &res);
      g_mock_recv_data = NULL;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_ACCES, mrc);
    }
    tcfg.canned_resp = NULL;

    req.url = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));
  }

  /* Redirects: 1-hop 302 POST->GET success, loop -> ERR_LOOP, and 302 without
   * Location */
  cfg.follow_redirects = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_set_tls_hooks(ctx, &hooks));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.url = https_url;
  req.method = HTTP_POST;
  req.body = "post";
  req.body_len = 4;
  tcfg.calls = 0;
  tcfg.first_resp =
      "HTTP/1.1 302 Found\r\nLocation: /next\r\nContent-Length: 0\r\n\r\n";
  tcfg.canned_resp = "HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nGoal";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_send(ctx, &req, &res));
  ASSERT_EQ(200, res->status_code);
  ASSERT_STR_EQ("Goal", res->body);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;
  tcfg.first_resp = NULL;

  tcfg.canned_resp =
      "HTTP/1.1 302 Found\r\nLocation: /loop\r\nContent-Length: 0\r\n\r\n";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_LOOP, http_raw_send(ctx, &req, &res));
  g_mock_response_free_fail = 11;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
  g_mock_response_free_fail = 0;
  g_mock_response_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
  g_mock_response_free_fail = 0;

  tcfg.canned_resp =
      "HTTP/1.1 302 Found\r\nLocation: /rel-oom\r\nContent-Length: 0\r\n\r\n";
  {
    int rk;
    for (rk = 0; rk < 20; ++rk) {
      c_abstract_http_error_t rrc;
      res = NULL;
      g_mock_alloc_count = rk;
      g_mock_alloc_fail = 1;
      rrc = http_raw_send(ctx, &req, &res);
      g_mock_alloc_fail = 0;
      g_mock_alloc_count = 0;
      ASSERT((int)rrc >= -2000 && (int)rrc <= 2000);
      if (res) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
        free(res);
        res = NULL;
      }
      res = NULL;
      g_mock_alloc_count = rk;
      g_mock_alloc_fail = 1;
      g_mock_response_free_fail = 1;
      rrc = http_raw_send(ctx, &req, &res);
      g_mock_response_free_fail = 0;
      g_mock_alloc_fail = 0;
      g_mock_alloc_count = 0;
      ASSERT((int)rrc >= -2000 && (int)rrc <= 2000);
      if (res) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
        free(res);
        res = NULL;
      }
    }
  }

  tcfg.canned_resp = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_set_tls_hooks(ctx, NULL));

  req.url = url;
  g_mock_select_fail = 2;
  g_mock_response_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
  g_mock_response_free_fail = 0;
  g_mock_select_fail = 0;
  {
    c_abstract_http_error_t mrc;
    g_mock_recv_data = "HTTP/1.1 302 Found\r\nContent-Length: 0\r\n\r\n";
    mrc = http_raw_send(ctx, &req, &res);
    g_mock_recv_data = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mrc);
  }
  ASSERT_EQ(302, res->status_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;
  req.url = NULL;
  req.body = NULL;
  req.body_len = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  (void)g_redir_counter;

  /* ModalityEventLoop multiplexed send_multi: caller loop, empty batch, TLS,
   * read_chunk */
  {
    struct ModalityEventLoop *loop = NULL;
    struct HttpMultiRequest multi;
    struct HttpRequest r1, r2;
    struct HttpFuture f1, f2;
    struct HttpFuture *futs[2];
    struct raw_upload_state up_st;

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&loop));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
    futs[0] = &f1;
    futs[1] = &f2;

    /* Empty batch with loop and without loop */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_raw_send_multi(ctx, NULL, &multi, futs));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_raw_send_multi(ctx, loop, &multi, futs));

    tcfg.canned_resp = "HTTP/1.1 200 OK\r\nTransfer-Encoding: "
                       "chunked\r\n\r\n4\r\nDone\r\n0\r\n\r\n";
    tcfg.hs_wants = 1;
    tcfg.write_wants = 1;
    tcfg.read_wants = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_set_tls_hooks(ctx, &hooks));

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r2));
    r1.url = https_url;
    r2.url = url;
    r2.method = HTTP_POST;
    memset(&up_st, 0, sizeof(up_st));
    r2.read_chunk = raw_upload_read_cb;
    r2.read_chunk_user_data = &up_st;

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &r1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &r2));
    memset(&f1, 0, sizeof(f1));
    memset(&f2, 0, sizeof(f2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_raw_send_multi(ctx, loop, &multi, futs));
    ASSERT_EQ(1, f1.is_ready);
    ASSERT_EQ(1, f2.is_ready);
    ASSERT_STR_EQ("Done", f1.response->body);
    ASSERT_EQ(200, f2.response->status_code);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
    free(f1.response);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
    free(f2.response);

    r1.url = NULL;
    r2.url = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&r1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&r2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(loop));
  }

  /* OOM & edge sweeps across config_apply, send, and send_multi */
  {
    int step;
    char proxy_str[128];
    struct HttpConfig ocfg;

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&ocfg));
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
    sprintf_s(proxy_str, sizeof(proxy_str), "http://127.0.0.1:%d", port);
#else
    c89stringutils_snprintf(proxy_str, sizeof(proxy_str), "http://127.0.0.1:%d",
                            port);
#endif
    free(ocfg.user_agent);
    ocfg.user_agent = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_strdup("OomAgent/1.0", &ocfg.user_agent));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_strdup(proxy_str, &ocfg.proxy_url));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_strdup("u", &ocfg.proxy_username));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_strdup("p", &ocfg.proxy_password));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_strdup("ca.pem", &ocfg.ca_path));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_strdup("cc.pem", &ocfg.client_cert_path));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_strdup("ck.pem", &ocfg.client_key_path));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_strdup("sha256//pin=", &ocfg.cert_pin_sha256));
    ocfg.ca_buffer = (unsigned char *)malloc(4);
    memcpy(ocfg.ca_buffer, "ABCD", 4);
    ocfg.ca_buffer_len = 4;

    for (step = 0; step < 15; ++step) {
      c_abstract_http_error_t arc;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = step;
      arc = http_raw_config_apply(ctx, &ocfg);
      g_mock_alloc_fail = 0;
      if (arc == C_ABSTRACT_HTTP_SUCCESS) {
        break;
      }
    }
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&ocfg));

    /* Long URL + proxy_auth + read_chunk + multipart + chunked OOM sweeps */
    {
      char long_url[1400];
      struct raw_upload_state up_st;
      size_t k;

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_set_tls_hooks(ctx, &hooks));
      tcfg.hs_wants = 0;
      tcfg.write_wants = 0;
      tcfg.read_wants = 0;
      tcfg.canned_resp =
          "HTTP/1.1 200 OK\r\nTransfer-Encoding: GZIP, CHUNKED\r\n\r\n"
          "4\r\nPart\r\n80\r\n"
          "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
          "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\r\n"
          "0\r\n\r\n";

#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
      sprintf_s(long_url, sizeof(long_url), "http://127.0.0.1:%d/", port);
#else
      c89stringutils_snprintf(long_url, sizeof(long_url),
                              "http://127.0.0.1:%d/", port);
#endif
      k = strlen(long_url);
      while (k + 2 < sizeof(long_url)) {
        long_url[k++] = 'x';
      }
      long_url[k] = '\0';

      cfg.proxy_url = proxy_str;
      cfg.proxy_username = (char *)"u";
      cfg.proxy_password = NULL;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));
      cfg.proxy_url = NULL;
      cfg.proxy_username = NULL;

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
      req.url = long_url;
      req.method = HTTP_POST;
      req.read_chunk = raw_upload_read_cb;
      req.read_chunk_user_data = &up_st;
      for (step = 0; step < 25; ++step) {
        c_abstract_http_error_t orc;
        memset(&up_st, 0, sizeof(up_st));
        g_mock_alloc_fail = 1;
        g_mock_alloc_count = step;
        orc = http_raw_send(ctx, &req, &res);
        g_mock_alloc_fail = 0;
        if (orc == C_ABSTRACT_HTTP_SUCCESS && res) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
          free(res);
          res = NULL;
          break;
        }
      }

      /* read_chunk with explicit Content-Length header */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_headers_add(&req.headers, "Content-Length", "12"));
      memset(&up_st, 0, sizeof(up_st));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_send(ctx, &req, &res));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
      free(res);
      res = NULL;
      req.url = NULL;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

      /* Proxy tunnel failure branches (OOM, send fail, select fail, recv fail,
       * oversized) */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
      req.url = https_url;
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = 3;
      ASSERT(http_raw_send(ctx, &req, &res) != C_ABSTRACT_HTTP_SUCCESS);
      g_mock_alloc_count = 4;
      ASSERT(http_raw_send(ctx, &req, &res) != C_ABSTRACT_HTTP_SUCCESS);
      g_mock_alloc_fail = 0;
      g_mock_raw_send_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
      g_mock_raw_send_fail = 0;
      g_mock_recv_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
      g_mock_recv_fail = 0;
      {
        char big_tun[1100];
        c_abstract_http_error_t mrc;
        memset(big_tun, 'Z', sizeof(big_tun) - 1);
        big_tun[sizeof(big_tun) - 1] = '\0';
        g_mock_recv_data = big_tun;
        mrc = http_raw_send(ctx, &req, &res);
        g_mock_recv_data = NULL;
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, mrc);
      }
      req.url = NULL;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

      /* Reset proxy_url and sweep OOM on chunked response + non-chunked
       * Transfer-Encoding */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
      req.url = https_url;
      for (step = 0; step < 25; ++step) {
        c_abstract_http_error_t orc;
        g_mock_alloc_fail = 1;
        g_mock_alloc_count = step;
        orc = http_raw_send(ctx, &req, &res);
        g_mock_alloc_fail = 0;
        if (orc == C_ABSTRACT_HTTP_SUCCESS && res) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
          free(res);
          res = NULL;
          break;
        }
      }
      tcfg.canned_resp =
          "HTTP/1.1 200 OK\r\nTransfer-Encoding: identity\r\n\r\nPlain";
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_send(ctx, &req, &res));
      ASSERT_STR_EQ("Plain", res->body);
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
      free(res);
      res = NULL;

      /* HTTP/0.9 headerless response with on_chunk */
      {
        size_t cbytes = 0;
        req.on_chunk = raw_chunk_cb_success;
        req.on_chunk_user_data = &cbytes;
        tcfg.canned_resp = "RAW09";
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_send(ctx, &req, &res));
        ASSERT_EQ(5U, cbytes);
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
        free(res);
        res = NULL;
        req.on_chunk = NULL;
      }

      /* Multipart OOM & headers_init/free failures */
      req.method = HTTP_POST;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_headers_add(&req.headers, "X-MP", "1"));
      ASSERT_EQ(
          C_ABSTRACT_HTTP_SUCCESS,
          http_request_add_part(&req, "f", "a.txt", "text/plain", "v", 1));
      tcfg.canned_resp = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nOK";
      for (step = 0; step < 12; ++step) {
        c_abstract_http_error_t orc;
        g_mock_alloc_fail = 1;
        g_mock_alloc_count = step;
        orc = http_raw_send(ctx, &req, &res);
        g_mock_alloc_fail = 0;
        if (orc == C_ABSTRACT_HTTP_SUCCESS && res) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
          free(res);
          res = NULL;
          break;
        }
      }
      g_mock_headers_init_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
      g_mock_headers_init_fail = 0;
      g_mock_headers_free_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_raw_send(ctx, &req, &res));
      g_mock_headers_free_fail = 0;
      tcfg.canned_resp = NULL;
      req.url = NULL;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    }

    /* Reset clean config with short timeout for send_multi timeout test */
    cfg.timeout_ms = 25;
    cfg.follow_redirects = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));

    /* URL validation edge cases: invalid port & empty host & CONNECT method */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    req.url = "http://127.0.0.1:0/badport";
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_raw_send(ctx, &req, &res));
    req.url = "http:///emptyhost";
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_raw_send(ctx, &req, &res));
    req.url = url;
    req.method = HTTP_CONNECT;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_headers_add(&req.headers, "Content-Length", "0"));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_send(NULL, &req, &res));
    ASSERT_EQ(200, res->status_code);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
    free(res);
    res = NULL;
    req.url = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

    /* send_multi: redirect, HTTPS without TLS, invalid URL, null slot, timeout
     */
    {
      struct HttpMultiRequest multi;
      struct HttpRequest r1, r2, r3;
      struct HttpFuture f1, f2, f3;
      struct HttpFuture *futs[3];

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r3));

      /* 1. Null request / future slots & HTTPS without TLS & invalid URL */
      r1.url = https_url;
      r2.url = "bad-url";
      r3.url = "http://nonexistent.invalid.domain.test:80/";
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_set_tls_hooks(ctx, NULL));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &r1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &r2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &r3));
      memset(&f1, 0, sizeof(f1));
      memset(&f2, 0, sizeof(f2));
      memset(&f3, 0, sizeof(f3));
      futs[0] = &f1;
      futs[1] = &f2;
      futs[2] = NULL;
      ASSERT(http_raw_send_multi(ctx, NULL, &multi, futs) !=
             C_ABSTRACT_HTTP_SUCCESS);
      multi.requests[0] = NULL;
      futs[2] = &f3;
      ASSERT(http_raw_send_multi(ctx, NULL, &multi, futs) !=
             C_ABSTRACT_HTTP_SUCCESS);
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));

      /* 2. send_multi redirect 302 -> 200 & redirect loop -> ERR_LOOP */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_set_tls_hooks(ctx, &hooks));
      tcfg.hs_wants = 0;
      tcfg.write_wants = 0;
      tcfg.read_wants = 0;
      tcfg.calls = 0;
      tcfg.first_resp =
          "HTTP/1.1 302 Found\r\nLocation: /next\r\nContent-Length: 0\r\n\r\n";
      tcfg.canned_resp = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nOK";
      r1.url = https_url;
      r1.method = HTTP_POST;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &r1));
      memset(&f1, 0, sizeof(f1));
      futs[0] = &f1;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_raw_send_multi(ctx, NULL, &multi, futs));
      ASSERT_EQ(200, f1.response->status_code);
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
      free(f1.response);
      tcfg.first_resp = NULL;

      tcfg.canned_resp = "HTTP/1.1 302 Found\r\nLocation: "
                         "https://127.0.0.1:1/x\r\nContent-Length: 0\r\n\r\n";
      memset(&f1, 0, sizeof(f1));
      ASSERT(http_raw_send_multi(ctx, NULL, &multi, futs) !=
             C_ABSTRACT_HTTP_SUCCESS);

      tcfg.canned_resp =
          "HTTP/1.1 302 Found\r\nLocation: /loop\r\nContent-Length: 0\r\n\r\n";
      memset(&f1, 0, sizeof(f1));
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_LOOP,
                http_raw_send_multi(ctx, NULL, &multi, futs));

      /* 3. send_multi timer timeout (read_wants = 999999 with want=1 on idle
       * socket) */
      tcfg.canned_resp = NULL;
      tcfg.read_wants = 999999;
      memset(&f1, 0, sizeof(f1));
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_TIMEOUT,
                http_raw_send_multi(ctx, NULL, &multi, futs));
      tcfg.read_wants = 0;

      /* 4. OOM sweep on send_multi */
      tcfg.canned_resp = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nOK";
      for (step = 0; step < 30; ++step) {
        c_abstract_http_error_t mrc;
        memset(&f1, 0, sizeof(f1));
        g_mock_alloc_fail = 1;
        g_mock_alloc_count = step;
        mrc = http_raw_send_multi(ctx, NULL, &multi, futs);
        g_mock_alloc_fail = 0;
        if (mrc == C_ABSTRACT_HTTP_SUCCESS && f1.response) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
          free(f1.response);
        }
      }
      tcfg.canned_resp = NULL;

      r1.url = NULL;
      r2.url = NULL;
      r3.url = NULL;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&r1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&r2));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&r3));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
    }

    /* OOM sweep across build_raw_request + proxy auth + multipart + chunked */
    {
      int k;
      struct HttpRequest mp_req;
      struct HttpMultiRequest mp_multi;
      struct HttpFuture mp_fut;
      struct HttpFuture *mp_futs[1];
      mp_futs[0] = &mp_fut;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_strdup("http://127.0.0.1:1", &cfg.proxy_url));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_strdup("u", &cfg.proxy_username));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_strdup("p", &cfg.proxy_password));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&mp_req));
      mp_req.url = (char *)"http://example.com/p";
      mp_req.method = HTTP_POST;
      mp_req.body = "hi";
      mp_req.body_len = 2;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_headers_add(&mp_req.headers, "X-Test", "val"));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&mp_multi));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_multi_request_add(&mp_multi, &mp_req));
      for (k = 0; k < 20; ++k) {
        c_abstract_http_error_t orc;
        memset(&mp_fut, 0, sizeof(mp_fut));
        g_mock_alloc_count = k;
        g_mock_alloc_fail = 1;
        orc = http_raw_send_multi(ctx, NULL, &mp_multi, mp_futs);
        g_mock_alloc_fail = 0;
        ASSERT((int)orc >= -2000 && (int)orc <= 2000);
        if (mp_fut.response) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                    http_response_free(mp_fut.response));
          free(mp_fut.response);
        }
      }
      g_mock_alloc_count = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&mp_multi));
      mp_req.url = NULL;
      mp_req.body = NULL;
      mp_req.body_len = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&mp_req));
    }

    {
      int st;
      int k;
      struct ModalityEventLoop *rloop = NULL;
      struct HttpRequest mr;
      struct HttpMultiRequest mm;
      struct HttpFuture mf;
      struct HttpFuture *mfs[1];

      cfg.ca_buffer = (unsigned char *)"CABUF";
      cfg.ca_buffer_len = 5;
      for (k = 0; k < 10; ++k) {
        c_abstract_http_error_t arc;
        g_mock_alloc_count = k;
        g_mock_alloc_fail = 1;
        arc = http_raw_config_apply(ctx, &cfg);
        g_mock_alloc_fail = 0;
        g_mock_alloc_count = 0;
        ASSERT((int)arc >= -2000 && (int)arc <= 2000);
      }
      cfg.ca_buffer = NULL;
      cfg.ca_buffer_len = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_config_apply(ctx, &cfg));

      for (st = 0; st <= 59; ++st) {
        c_abstract_http_error_t erc;
        if (st == 10) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                    c_abstract_http_test_set_loop_op_fail(6, 0));
        } else if (st == 11 || st == 12) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                    c_abstract_http_test_set_loop_op_fail(7, 0));
        } else if (st == 34 || st == 36) {
          g_mock_select_fail = 1;
        } else if (st == 39) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                    c_abstract_http_test_raw_edges(39));
          g_mock_headers_free_fail = 1;
        } else if (st == 55) {
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                    c_abstract_http_test_set_loop_op_fail(8, 0));
        } else if (st == 57) {
          g_mock_alloc_count = 0;
          g_mock_alloc_fail = 1;
        }
        erc = c_abstract_http_test_raw_edges(st);
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_loop_op_fail(0, 0));
        g_mock_alloc_fail = 0;
        g_mock_select_fail = 0;
        g_mock_headers_free_fail = 0;
        ASSERT((int)erc >= -2000 && (int)erc <= 2000);
      }

      /* Cover event_loop.c:952 (epoll/kqueue_sync_fd error in
       * http_loop_remove_fd) */
#if defined(__linux__) || (defined(__APPLE__) && defined(__MACH__)) ||         \
    defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) ||     \
    defined(__DragonFly__)
      {
        struct ModalityEventLoop *kloop = NULL;
        int pfd[2] = {-1, -1};
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&kloop));
        if (pipe(pfd) == 0) {
          c_abstract_http_error_t rm_rc;
          ASSERT_EQ(
              C_ABSTRACT_HTTP_SUCCESS,
              http_loop_add_fd(kloop, pfd[0], HTTP_LOOP_READ, NULL, NULL));
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                    c_abstract_http_test_set_loop_op_fail(9, 0));
          rm_rc = http_loop_remove_fd(kloop, pfd[0]);
          ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                    c_abstract_http_test_set_loop_op_fail(0, 0));
          ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rm_rc);
          close(pfd[0]);
          close(pfd[1]);
        }
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(kloop));
      }
#endif

      for (k = 2; k <= 8; ++k) {
        c_abstract_http_error_t erc;
        g_mock_alloc_count = k;
        g_mock_alloc_fail = 1;
        erc = c_abstract_http_test_raw_edges(57);
        g_mock_alloc_fail = 0;
        g_mock_alloc_count = 0;
        ASSERT((int)erc >= -2000 && (int)erc <= 2000);
      }
      g_mock_headers_free_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, c_abstract_http_test_raw_edges(57));
      g_mock_headers_free_fail = 0;

      /* Negative g_mock_headers_free_fail (-1 and -2) on step 39 -> covers
       * 2255-2258 */
      g_mock_headers_free_fail = -1;
      {
        c_abstract_http_error_t erc = c_abstract_http_test_raw_edges(39);
        g_mock_headers_free_fail = 0;
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, erc);
      }
      g_mock_headers_free_fail = -2;
      {
        c_abstract_http_error_t erc = c_abstract_http_test_raw_edges(39);
        g_mock_headers_free_fail = 0;
        ASSERT((int)erc >= -2000 && (int)erc <= 2000);
      }

      /* Cover raw_ensure_req_cap countdowns 10..17 across steps 2..6 */
      for (st = 2; st <= 6; ++st) {
        for (k = 10; k <= 17; ++k) {
          c_abstract_http_error_t erc;
          g_mock_raw_realloc_fail = k;
          erc = c_abstract_http_test_raw_edges(st);
          g_mock_raw_realloc_fail = 0;
          ASSERT((int)erc >= -2000 && (int)erc <= 2000);
        }
        for (k = 0; k < 10; ++k) {
          c_abstract_http_error_t erc;
          g_mock_alloc_count = k;
          g_mock_alloc_fail = 1;
          erc = c_abstract_http_test_raw_edges(st);
          g_mock_alloc_fail = 0;
          g_mock_alloc_count = 0;
          ASSERT((int)erc >= -2000 && (int)erc <= 2000);
        }
      }

      /* Cover step 35 (resolve_redirect_url OOM), step 39 + response_free_fail,
       * step 40 + loop_op_fail(1,0), step 9 + loop_op_fail(5,0) & (1,0), step
       * 33 + response_free_fail */
      for (k = 0; k < 5; ++k) {
        c_abstract_http_error_t erc;
        g_mock_alloc_count = k;
        g_mock_alloc_fail = 1;
        erc = c_abstract_http_test_raw_edges(35);
        g_mock_alloc_fail = 0;
        g_mock_alloc_count = 0;
        ASSERT((int)erc >= -2000 && (int)erc <= 2000);
      }
      g_mock_headers_free_fail = 1;
      g_mock_response_free_fail = 1;
      {
        c_abstract_http_error_t erc = c_abstract_http_test_raw_edges(39);
        g_mock_response_free_fail = 0;
        g_mock_headers_free_fail = 0;
        ASSERT((int)erc >= -2000 && (int)erc <= 2000);
      }
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(1, 0));
      {
        c_abstract_http_error_t erc = c_abstract_http_test_raw_edges(40);
        ASSERT((int)erc >= -2000 && (int)erc <= 2000);
      }
      {
        int ac;
        for (ac = 0; ac <= 6; ++ac) {
          c_abstract_http_error_t orc;
          g_mock_alloc_fail = 1;
          g_mock_alloc_count = ac;
          orc = c_abstract_http_test_raw_edges(40);
          g_mock_alloc_fail = 0;
          ASSERT((int)orc >= -2000 && (int)orc <= 2000);
        }
      }
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(3, 0));
      {
        c_abstract_http_error_t erc = c_abstract_http_test_raw_edges(9);
        ASSERT((int)erc >= -2000 && (int)erc <= 2000);
      }
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(1, 0));
      {
        c_abstract_http_error_t erc = c_abstract_http_test_raw_edges(18);
        ASSERT((int)erc >= -2000 && (int)erc <= 2000);
      }
      g_mock_response_free_fail = 1;
      {
        c_abstract_http_error_t erc = c_abstract_http_test_raw_edges(33);
        g_mock_response_free_fail = 0;
        ASSERT((int)erc >= -2000 && (int)erc <= 2000);
      }
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(4, 0));
      {
        c_abstract_http_error_t erc = c_abstract_http_test_raw_edges(9);
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, erc);
      }
#if !defined(_WIN32)
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(8, 0));
      {
        c_abstract_http_error_t erc = c_abstract_http_test_raw_edges(9);
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, erc);
      }
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(8, 0));
      {
        c_abstract_http_error_t erc = c_abstract_http_test_raw_edges(31);
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, erc);
      }
      g_mock_raw_nonblocking_fail = 1;
      {
        c_abstract_http_error_t erc = c_abstract_http_test_raw_edges(49);
        g_mock_raw_nonblocking_fail = 0;
        ASSERT((int)erc >= -2000 && (int)erc <= 2000);
      }
#endif

      for (st = 13; st <= 16; ++st) {
        c_abstract_http_error_t erc;
        g_mock_response_free_fail = 1;
        erc = c_abstract_http_test_raw_edges(st);
        g_mock_response_free_fail = 0;
        ASSERT((int)erc >= -2000 && (int)erc <= 2000);
        g_mock_raw_response_init_fail = 1;
        erc = c_abstract_http_test_raw_edges(st);
        g_mock_raw_response_init_fail = 0;
        ASSERT((int)erc >= -2000 && (int)erc <= 2000);
        for (k = 0; k < 8; ++k) {
          g_mock_alloc_count = k;
          g_mock_alloc_fail = 1;
          erc = c_abstract_http_test_raw_edges(st);
          g_mock_alloc_fail = 0;
          g_mock_alloc_count = 0;
          ASSERT((int)erc >= -2000 && (int)erc <= 2000);
        }
      }

      for (k = 0; k < 8; ++k) {
        c_abstract_http_error_t erc;
        g_mock_alloc_count = k;
        g_mock_alloc_fail = 1;
        erc = c_abstract_http_test_raw_edges(30);
        g_mock_alloc_fail = 0;
        g_mock_alloc_count = 0;
        ASSERT((int)erc >= -2000 && (int)erc <= 2000);
      }

      /* send_multi loop op failures + NULL future/req + headers_free_fail */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&rloop));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&mr));
      mr.url = (char *)"http://127.0.0.1:1/x";
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_request_add_part(&mr, "f", "f.txt", "text/plain", "a", 1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_headers_add(&mr.headers, "X-H", "1"));
      for (k = 0; k < 8; ++k) {
        c_abstract_http_error_t prc;
        struct HttpResponse *pres = NULL;
        g_mock_alloc_count = k;
        g_mock_alloc_fail = 1;
        g_mock_headers_free_fail = 1;
        prc = http_raw_send(ctx, &mr, &pres);
        g_mock_headers_free_fail = 0;
        g_mock_alloc_fail = 0;
        g_mock_alloc_count = 0;
        ASSERT((int)prc >= -2000 && (int)prc <= 2000);
      }
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&mm));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&mm, &mr));
      mfs[0] = NULL;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
                http_raw_send_multi(ctx, NULL, &mm, mfs));

      mfs[0] = &mf;
      for (k = 0; k < 5; ++k) {
        c_abstract_http_error_t mrc;
        memset(&mf, 0, sizeof(mf));
        g_mock_alloc_count = k;
        g_mock_alloc_fail = 1;
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_loop_op_fail(1, 0));
        mrc = http_raw_send_multi(ctx, NULL, &mm, mfs);
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_loop_op_fail(0, 0));
        g_mock_alloc_fail = 0;
        g_mock_alloc_count = 0;
        ASSERT((int)mrc >= -2000 && (int)mrc <= 2000);
      }

      mr.url = (char *)"://bad";
      memset(&mf, 0, sizeof(mf));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(3, 0));
      {
        c_abstract_http_error_t mrc = http_raw_send_multi(ctx, rloop, &mm, mfs);
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                  c_abstract_http_test_set_loop_op_fail(0, 0));
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, mrc);
      }
      mr.url = (char *)"http://127.0.0.1:1/x";
      memset(&mf, 0, sizeof(mf));
      g_mock_headers_free_fail = 1;
      {
        c_abstract_http_error_t mrc = http_raw_send_multi(ctx, NULL, &mm, mfs);
        g_mock_headers_free_fail = 0;
        ASSERT((int)mrc >= -2000 && (int)mrc <= 2000);
      }

      memset(&mf, 0, sizeof(mf));
      g_mock_headers_free_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(1, 0));
      {
        c_abstract_http_error_t mrc = http_raw_send_multi(ctx, NULL, &mm, mfs);
        g_mock_headers_free_fail = 0;
        ASSERT((int)mrc >= -2000 && (int)mrc <= 2000);
      }

      memset(&mf, 0, sizeof(mf));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(1, 0));
      {
        c_abstract_http_error_t mrc = http_raw_send_multi(ctx, NULL, &mm, mfs);
        ASSERT((int)mrc >= -2000 && (int)mrc <= 2000);
      }

      memset(&mf, 0, sizeof(mf));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(2, 0));
      {
        c_abstract_http_error_t mrc = http_raw_send_multi(ctx, rloop, &mm, mfs);
        ASSERT((int)mrc >= -2000 && (int)mrc <= 2000);
      }

      memset(&mf, 0, sizeof(mf));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(3, 1));
      {
        c_abstract_http_error_t mrc = http_raw_send_multi(ctx, rloop, &mm, mfs);
        ASSERT((int)mrc >= -2000 && (int)mrc <= 2000);
      }

      memset(&mf, 0, sizeof(mf));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(4, 0));
      {
        c_abstract_http_error_t mrc = http_raw_send_multi(ctx, NULL, &mm, mfs);
        ASSERT((int)mrc >= -2000 && (int)mrc <= 2000);
      }

      memset(&mf, 0, sizeof(mf));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_loop_op_fail(5, 0));
      {
        c_abstract_http_error_t mrc = http_raw_send_multi(ctx, NULL, &mm, mfs);
        ASSERT((int)mrc >= -2000 && (int)mrc <= 2000);
      }

      mr.url = NULL;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&mm));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&mr));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_free(rloop));
    }
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, mock_server_destroy(srv));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_raw_context_free(ctx));
  PASS();
}
#endif

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_RAW_FEATURES_H */
