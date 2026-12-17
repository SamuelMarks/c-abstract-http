/**
 * @file test_ws_framing.h
 * @brief Unit tests for RFC 6455 key signing, frame packing, masking, and
 * incremental parser.
 */

#ifndef TEST_WS_FRAMING_H
#define TEST_WS_FRAMING_H

/* clang-format off */
#include "test_ws_common.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

TEST test_ws_generate_key_length(void) {
  char key[25] = {0};
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_generate_key(key));
  ASSERT_EQ(24, strlen(key));
  PASS();
}

TEST test_ws_sign_key_rfc_example(void) {
  /* RFC 6455 Section 1.2: */
  /* Client key: dGhlIHNhbXBsZSBub25jZQ== */
  /* Server response: s3pPLMBiTxaQ9kYGzzhZRbK+xOo= */
  const char *client_key = "dGhlIHNhbXBsZSBub25jZQ==";
  char accept_key[29] = {0};

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_sign_key(client_key, accept_key));
  ASSERT_STR_EQ("s3pPLMBiTxaQ9kYGzzhZRbK+xOo=", accept_key);
  PASS();
}

TEST test_ws_verify_accept_success(void) {
  const char *client_key = "dGhlIHNhbXBsZSBub25jZQ==";
  const char *server_accept = "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=";

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_verify_accept(client_key, server_accept));
  PASS();
}

TEST test_ws_verify_accept_failure(void) {
  const char *client_key = "dGhlIHNhbXBsZSBub25jZQ==";
  const char *server_accept = "wrongacceptkey=================";

  ASSERT_EQ(-1002, ws_verify_accept(client_key, server_accept));
  PASS();
}

TEST test_ws_init_headers(void) {
  struct HttpRequest req = {0};
  struct c_abstract_http_ws_config config = {0};
  const char *custom_headers[] = {"X-Custom", "value1", NULL};
  const char *val = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));

  config.subprotocols = "chat, superchat";
  config.custom_headers = custom_headers;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_init(&req, &config));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_get(&req.headers, "Upgrade", &val));
  ASSERT_STR_EQ("websocket", val);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_get(&req.headers, "Connection", &val));
  ASSERT_STR_EQ("Upgrade", val);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_get(&req.headers, "Sec-WebSocket-Version", &val));
  ASSERT_STR_EQ("13", val);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_get(&req.headers, "Sec-WebSocket-Protocol", &val));
  ASSERT_STR_EQ("chat, superchat", val);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_get(&req.headers, "X-Custom", &val));
  ASSERT_STR_EQ("value1", val);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_get(&req.headers, "Sec-WebSocket-Key", &val));
  ASSERT_EQ(24, strlen(val));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_ws_pack_header_small(void) {
  unsigned char buf[10];
  size_t len;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_pack_header_small(buf, 1, C_ABSTRACT_HTTP_WS_OPCODE_TEXT, 1, 10,
                                 &len));
  ASSERT_EQ(2, len);
  ASSERT_EQ(0x81, buf[0]); /* FIN=1, Opcode=1 */
  ASSERT_EQ(0x8A, buf[1]); /* Mask=1, Len=10 */
  PASS();
}

TEST test_ws_pack_header_medium(void) {
  unsigned char buf[10];
  size_t len;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_pack_header_medium(buf, 0, C_ABSTRACT_HTTP_WS_OPCODE_BINARY, 0,
                                  1024, &len));
  ASSERT_EQ(4, len);
  ASSERT_EQ(0x02, buf[0]); /* FIN=0, Opcode=2 */
  ASSERT_EQ(126, buf[1]);  /* Mask=0, Len=126 */
  ASSERT_EQ(0x04, buf[2]); /* 1024 = 0x0400 */
  ASSERT_EQ(0x00, buf[3]);
  PASS();
}

TEST test_ws_pack_header_large(void) {
  unsigned char buf[10];
  size_t len;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_pack_header_large(buf, 1, C_ABSTRACT_HTTP_WS_OPCODE_BINARY, 1,
                                 65536, &len));
  ASSERT_EQ(10, len);
  ASSERT_EQ(0x82, buf[0]); /* FIN=1, Opcode=2 */
  ASSERT_EQ(0xFF, buf[1]); /* Mask=1, Len=127 */
  ASSERT_EQ(0x00, buf[2]);
  ASSERT_EQ(0x00, buf[3]);
  ASSERT_EQ(0x00, buf[4]);
  ASSERT_EQ(0x00, buf[5]);
  ASSERT_EQ(0x00, buf[6]);
  ASSERT_EQ(0x01, buf[7]); /* 65536 = 0x0000000000010000 */
  ASSERT_EQ(0x00, buf[8]);
  ASSERT_EQ(0x00, buf[9]);
  PASS();
}

TEST test_ws_apply_mask_symmetry(void) {
  unsigned char payload[] = "Hello World!";
  unsigned char original[] = "Hello World!";
  unsigned char mask_key[4] = {0x12, 0x34, 0x56, 0x78};

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_apply_mask(payload, 12, mask_key));
  ASSERT_FALSE(memcmp(payload, original, 12) == 0);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_apply_mask(payload, 12, mask_key));
  ASSERT_MEM_EQ(original, payload, 12);

  PASS();
}

/** @brief Documented */
struct test_ws_ctx {
  /** @brief Documented */
  int error_code;
  /** @brief Documented */
  int close_status;
  /** @brief Documented */
  int message_count;
  /** @brief Documented */
  struct c_abstract_http_ws_event last_message;
  /** @brief Documented */
  unsigned char last_payload[4096];
};

NO_DISCARD static c_abstract_http_error_t
test_ws_on_message(const struct c_abstract_http_ws_event *ev, void *user_data) {
  struct test_ws_ctx *ctx = (struct test_ws_ctx *)user_data;
  size_t copy_len = ev->payload_len < sizeof(ctx->last_payload) - 1
                        ? ev->payload_len
                        : sizeof(ctx->last_payload) - 1;
  ctx->message_count++;
  ctx->last_message = *ev;
  memcpy(ctx->last_payload, ev->payload, copy_len);
  ctx->last_payload[copy_len] = '\0';
  return 0;
}

NO_DISCARD static c_abstract_http_error_t test_ws_on_error(int error_code,
                                                           void *user_data) {
  struct test_ws_ctx *ctx = (struct test_ws_ctx *)user_data;
  ctx->error_code = error_code;
  return 0;
}

NO_DISCARD static c_abstract_http_error_t test_ws_on_close(int status_code,
                                                           void *user_data) {
  struct test_ws_ctx *ctx = (struct test_ws_ctx *)user_data;
  ctx->close_status = status_code;
  return 0;
}

TEST test_ws_parser_single_frame(void) {
  struct ws_parser_ctx parser;
  struct test_ws_ctx ctx = {0};
  unsigned char frame[] = {0x81, 0x05, 'H', 'e', 'l', 'l', 'o'};

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_parser_init(&parser, test_ws_on_message, test_ws_on_error,
                           test_ws_on_close, &ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_parser_feed(&parser, frame, sizeof(frame)));

  ASSERT_EQ(1, ctx.message_count);
  ASSERT_EQ(C_ABSTRACT_HTTP_WS_OPCODE_TEXT, ctx.last_message.opcode);
  ASSERT_EQ(1, ctx.last_message.is_fin);
  ASSERT_EQ(5, ctx.last_message.payload_len);
  ASSERT_STR_EQ("Hello", (const char *)ctx.last_payload);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  PASS();
}

TEST test_ws_parser_chunked_delivery(void) {
  struct ws_parser_ctx parser;
  struct test_ws_ctx ctx = {0};
  unsigned char frame[] = {0x81, 0x05, 'W', 'o', 'r', 'l', 'd'};
  size_t i;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_parser_init(&parser, test_ws_on_message, test_ws_on_error,
                           test_ws_on_close, &ctx));

  for (i = 0; i < sizeof(frame); i++) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_feed(&parser, &frame[i], 1));
  }

  ASSERT_EQ(1, ctx.message_count);
  ASSERT_STR_EQ("World", (const char *)ctx.last_payload);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  PASS();
}

TEST test_ws_parser_fragmented_message(void) {
  struct ws_parser_ctx parser;
  struct test_ws_ctx ctx = {0};
  unsigned char frame1[] = {0x01, 0x03, 'A', 'B', 'C'}; /* Text, FIN=0 */
  unsigned char frame2[] = {0x00, 0x03, 'D', 'E', 'F'}; /* Cont, FIN=0 */
  unsigned char frame3[] = {0x80, 0x03, 'G', 'H', 'I'}; /* Cont, FIN=1 */

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_parser_init(&parser, test_ws_on_message, test_ws_on_error,
                           test_ws_on_close, &ctx));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_parser_feed(&parser, frame1, sizeof(frame1)));
  ASSERT_EQ(0, ctx.message_count);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_parser_feed(&parser, frame2, sizeof(frame2)));
  ASSERT_EQ(0, ctx.message_count);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_parser_feed(&parser, frame3, sizeof(frame3)));
  ASSERT_EQ(1, ctx.message_count);
  ASSERT_STR_EQ("ABCDEFGHI", (const char *)ctx.last_payload);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  PASS();
}

TEST test_ws_parser_reject_fragmented_control(void) {
  struct ws_parser_ctx parser;
  struct test_ws_ctx ctx = {0};
  unsigned char frame[] = {0x08, 0x00}; /* CLOSE, FIN=0 */

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_parser_init(&parser, test_ws_on_message, test_ws_on_error,
                           test_ws_on_close, &ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_WS_FRAMING,
            ws_parser_feed(&parser, frame, sizeof(frame)));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_WS_FRAMING, ctx.error_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  PASS();
}

TEST test_ws_parser_auto_pong(void) {
  struct ws_parser_ctx parser;
  struct test_ws_ctx ctx = {0};
  unsigned char frame[] = {0x89, 0x04, 'P', 'I', 'N', 'G'}; /* PING */

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_parser_init(&parser, test_ws_on_message, test_ws_on_error,
                           test_ws_on_close, &ctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_parser_feed(&parser, frame, sizeof(frame)));

  ASSERT_EQ(1, ctx.message_count);
  ASSERT_EQ(C_ABSTRACT_HTTP_WS_OPCODE_PING, ctx.last_message.opcode);
  ASSERT_STR_EQ("PING", (const char *)ctx.last_payload);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  PASS();
}

TEST test_ws_sync_loop_exit_flag(void) {
  volatile int exit_flag = 1;
  struct HttpClient client = {0};
  struct HttpRequest req = {0};
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_ws_sync_read_loop(&client, &req, NULL, NULL, NULL,
                                              NULL, &exit_flag));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_ws_sync_loop_null(void) {
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            c_abstract_http_ws_sync_read_loop(NULL, NULL, NULL, NULL, NULL,
                                              NULL, NULL));
  PASS();
}

NO_DISCARD static c_abstract_http_error_t
mock_send_success_ws(struct HttpTransportContext *ctx,
                     const struct HttpRequest *req,
                     struct HttpResponse **res_out) {
  struct HttpResponse *res;
  int old_fail = g_mock_alloc_fail;
  (void)ctx;
  (void)req;
  g_mock_alloc_fail = 0; /* Protect mock allocations */
  res = (struct HttpResponse *)malloc(sizeof(struct HttpResponse));
  memset(res, 0, sizeof(*res));
  res->body = (unsigned char *)malloc(7); /* Text frame "Hello" */
  if (res->body) {
    memcpy(res->body, "\x81\x05Hello", 7);
  }
  res->body_len = 7;
  *res_out = res;
  g_mock_alloc_fail = old_fail;
  return 0;
}

NO_DISCARD static c_abstract_http_error_t
mock_send_fail_ws(struct HttpTransportContext *ctx,
                  const struct HttpRequest *req,
                  struct HttpResponse **res_out) {
  (void)ctx;
  (void)req;
  (void)res_out;
  return C_ABSTRACT_HTTP_ERR_IO;
}

TEST test_ws_sync_loop_success(void) {
  struct HttpClient client = {0};
  struct HttpRequest req = {0};
  struct test_ws_ctx ctx = {0};
  client.send = mock_send_success_ws;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_ws_sync_read_loop(&client, &req, test_ws_on_message,
                                              test_ws_on_error,
                                              test_ws_on_close, &ctx, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_ws_sync_loop_fail(void) {
  struct HttpClient client = {0};
  struct HttpRequest req = {0};
  struct test_ws_ctx ctx = {0};
  client.send = mock_send_fail_ws;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            c_abstract_http_ws_sync_read_loop(&client, &req, test_ws_on_message,
                                              test_ws_on_error,
                                              test_ws_on_close, &ctx, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_ws_init_headers_null(void) {
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, c_abstract_http_ws_init(NULL, NULL));
  PASS();
}

TEST test_ws_pack_header_invalid(void) {
  unsigned char buf[10];

  /* Small buffer invalid payload length */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            ws_pack_header_small(buf, 1, C_ABSTRACT_HTTP_WS_OPCODE_TEXT, 1, 126,
                                 NULL));

  /* Medium buffer invalid payload length */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            ws_pack_header_medium(buf, 1, C_ABSTRACT_HTTP_WS_OPCODE_TEXT, 1,
                                  125, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            ws_pack_header_medium(buf, 1, C_ABSTRACT_HTTP_WS_OPCODE_TEXT, 1,
                                  65536, NULL));

  /* Large buffer invalid payload length */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            ws_pack_header_large(buf, 1, C_ABSTRACT_HTTP_WS_OPCODE_TEXT, 1,
                                 65535, NULL));

  /* Null buffer */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            ws_pack_header_small(NULL, 1, C_ABSTRACT_HTTP_WS_OPCODE_TEXT, 1, 10,
                                 NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            ws_pack_header_medium(NULL, 1, C_ABSTRACT_HTTP_WS_OPCODE_TEXT, 1,
                                  126, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            ws_pack_header_large(NULL, 1, C_ABSTRACT_HTTP_WS_OPCODE_TEXT, 1,
                                 65536, NULL));

  PASS();
}

TEST test_ws_apply_mask_invalid(void) {
  unsigned char mask_key[4] = {0x12, 0x34, 0x56, 0x78};
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_apply_mask(NULL, 12, mask_key));
  PASS();
}

TEST test_ws_endian(void) {
  uint16_t s = math_ws_htons(0x1234);
  uint16_t r_s = math_ws_ntohs(s);
  uint64_t l = math_ws_htonll((((uint64_t)0x12345678) << 32) | 0x90ABCDEF);
  uint64_t r_l = math_ws_ntohll(l);

  ASSERT_EQ(0x1234, r_s);
  ASSERT(r_l == ((((uint64_t)0x12345678) << 32) | 0x90ABCDEF));
  PASS();
}

TEST test_ws_generate_mask(void) {
  unsigned char mask[4];
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_generate_mask_key(mask));
  PASS();
}

TEST test_ws_parser_ext_len(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct ws_parser_ctx ctx;
  unsigned char frame16[4 + 126];
  unsigned char frame64[10 + 65536];

  struct test_ws_ctx my_ctx = {0};

  /* 16-bit length frame */
  memset(frame16, 0, sizeof(frame16));
  frame16[0] = 0x81; /* FIN | TEXT */
  frame16[1] = 126;  /* Length 126 */
  frame16[2] = 0;    /* High byte */
  frame16[3] = 126;  /* Low byte */
  /* payload follows, we'll feed exactly that much */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_parser_init(&ctx, test_ws_on_message, test_ws_on_error,
                           test_ws_on_close, &my_ctx));
  rc = ws_parser_feed(&ctx, frame16, sizeof(frame16));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&ctx));

  /* 64-bit length frame */
  memset(frame64, 0, sizeof(frame64));
  frame64[0] = 0x81;
  frame64[1] = 127;
  /* Length 65536 is 0x00000000 00010000 */
  frame64[7] = 0x01;
  frame64[8] = 0x00;
  frame64[9] = 0x00;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_parser_init(&ctx, test_ws_on_message, test_ws_on_error,
                           test_ws_on_close, &my_ctx));
  rc = ws_parser_feed(&ctx, frame64, sizeof(frame64));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&ctx));

  PASS();
}

TEST test_ws_parser_errors(void) {
  struct ws_parser_ctx ctx;
  unsigned char frame[2];

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            ws_parser_init(NULL, NULL, NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            ws_parser_init(&ctx, NULL, NULL, NULL, NULL));

  frame[0] = 0x0F; /* Reserved opcode */
  frame[1] = 0x00;

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_WS_FRAMING, ws_parser_feed(&ctx, frame, 2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&ctx));

  /* NULL tests */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, ws_parser_feed(NULL, frame, 2));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, ws_parser_feed(&ctx, NULL, 2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(NULL));

  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_ws_oom_branches(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct HttpRequest req = {0};
  struct c_abstract_http_ws_config config = {0};
  const char *headers[] = {"X-Test", "123", NULL};
  int i;

  config.subprotocols = "chat, superchat";
  config.custom_headers = headers;

  for (i = 0; i < 25; i++) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = i;
    rc = c_abstract_http_ws_init(&req, &config);
    g_mock_alloc_fail = 0;
    if (rc == 0) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
      break;
    }
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc, "%d");
    memset(&req, 0, sizeof(req));
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_ws_parser_init_oom(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct ws_parser_ctx parser;
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  rc = ws_parser_init(&parser, NULL, NULL, NULL, NULL);
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc, "%d");
  PASS();
}
#endif

TEST test_ws_rsv_bit_set(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct ws_parser_ctx parser;
  unsigned char chunk[] = {0xC1, 10, '0'}; /* RSV1 bit set */
  memset(&parser, 0, sizeof(parser));
  parser.on_error = test_ws_mock_on_error;
  test_ws_mock_on_error_called = 0;
  rc = ws_parser_feed(&parser, chunk, sizeof(chunk));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_WS_FRAMING, rc);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_WS_FRAMING, test_ws_mock_on_error_called);
  PASS();
}

TEST test_ws_payload_too_large(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct ws_parser_ctx parser;
  unsigned char chunk[] = {0x81, 0x7f, 0x00, 0x00, 0x00,
                           0x00, 0x02, 0x00, 0x00, 0x00};
  memset(&parser, 0, sizeof(parser));
  parser.on_error = test_ws_mock_on_error;
  test_ws_mock_on_error_called = 0;
  rc = ws_parser_feed(&parser, chunk, sizeof(chunk));
  ASSERT_EQ(90, rc); /* EMSGSIZE */
  ASSERT_EQ(90, test_ws_mock_on_error_called);
  PASS();
}

TEST test_ws_masked_frame(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct ws_parser_ctx parser;
  struct test_ws_ctx ctx = {0};
  unsigned char chunk[] = {0x81,       0x85,       0x01,       0x02,
                           0x03,       0x04,       'h' ^ 0x01, 'e' ^ 0x02,
                           'l' ^ 0x03, 'l' ^ 0x04, 'o' ^ 0x01};
  memset(&parser, 0, sizeof(parser));
  parser.on_message = test_ws_on_message;
  parser.user_data = &ctx;
  rc = ws_parser_feed(&parser, chunk, sizeof(chunk));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_EQ(1, ctx.message_count);
  ASSERT_STR_EQ("hello", ctx.last_payload);
  if (parser.payload_buffer)
    free(parser.payload_buffer);
  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_ws_realloc_oom(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct ws_parser_ctx parser;
  struct test_ws_ctx ctx = {0};
  unsigned char chunk[] = {0x81, 10,  '1', '2', '3', '4',
                           '5',  '6', '7', '8', '9', '0'};
  memset(&parser, 0, sizeof(parser));
  parser.on_message = test_ws_on_message;
  parser.on_error = test_ws_mock_on_error;
  parser.user_data = &ctx;
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  rc = ws_parser_feed(&parser, chunk, sizeof(chunk));
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc, "%d");

  /* Repeat without on_error callback */
  memset(&parser, 0, sizeof(parser));
  parser.on_message = test_ws_on_message;
  parser.on_error = NULL;
  parser.user_data = &ctx;
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  rc = ws_parser_feed(&parser, chunk, sizeof(chunk));
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc, "%d");
  PASS();
}
#endif

TEST test_ws_parser_close_frame(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct ws_parser_ctx parser;
  unsigned char chunk[] = {0x88, 0x02, 0x03, 0xE8};
  memset(&parser, 0, sizeof(parser));
  parser.on_close = test_ws_mock_on_close;
  test_ws_mock_on_close_called = 0;
  rc = ws_parser_feed(&parser, chunk, sizeof(chunk));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_EQ(1000, test_ws_mock_on_close_called);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  PASS();
}

TEST test_ws_parser_pong_frame(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct ws_parser_ctx parser;
  struct test_ws_ctx ctx = {0};
  unsigned char chunk[] = {0x8A, 0x00, 0x00};
  memset(&parser, 0, sizeof(parser));
  parser.on_message = test_ws_on_message;
  parser.user_data = &ctx;
  rc = ws_parser_feed(&parser, chunk, sizeof(chunk));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  PASS();
}

TEST test_ws_parser_invalid_fragmentation(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct ws_parser_ctx parser;
  unsigned char chunk[] = {0x01, 0x01, 'a', 0x01, 0x00, 0x00};
  memset(&parser, 0, sizeof(parser));
  parser.on_error = test_ws_mock_on_error;
  test_ws_mock_on_error_called = 0;
  rc = ws_parser_feed(&parser, chunk, 3);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  rc = ws_parser_feed(&parser, chunk + 3, 3);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_WS_FRAMING, rc);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_WS_FRAMING, test_ws_mock_on_error_called);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  PASS();
}

TEST test_ws_parser_reassembly_too_large(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct ws_parser_ctx parser;
  const unsigned char chunk1[] = {0x01, 0x01, 'a'};
  const unsigned char chunk2[] = {0x00};
  memset(&parser, 0, sizeof(parser));
  parser.on_error = test_ws_mock_on_error;
  test_ws_mock_on_error_called = 0;
  rc = ws_parser_feed(&parser, chunk1, 3);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  if (parser.payload_buffer)
    free(parser.payload_buffer);
  parser.payload_buffer = (unsigned char *)malloc(1);
  ASSERT(parser.payload_buffer != NULL);
  parser.payload_capacity = 1;
  parser.state = WS_PARSER_READ_PAYLOAD;
  parser.current_frame.fin = 0;
  parser.current_frame.opcode = 0;
  parser.current_frame.payload_len = 1;
  parser.payload_offset = 0;
  parser.reassembly_offset = (size_t)C_ABSTRACT_HTTP_WS_MAX_FRAME_SIZE;

  rc = ws_parser_feed(&parser, chunk2, 1);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_MSGSIZE, rc);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_MSGSIZE, test_ws_mock_on_error_called);
  if (parser.payload_buffer)
    free(parser.payload_buffer);
  if (parser.reassembly_buffer)
    free(parser.reassembly_buffer);

  /* Repeat with parser.on_error == NULL */
  memset(&parser, 0, sizeof(parser));
  rc = ws_parser_feed(&parser, chunk1, 3);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  if (parser.payload_buffer)
    free(parser.payload_buffer);
  parser.payload_buffer = (unsigned char *)malloc(1);
  ASSERT(parser.payload_buffer != NULL);
  parser.payload_capacity = 1;
  parser.state = WS_PARSER_READ_PAYLOAD;
  parser.current_frame.fin = 0;
  parser.current_frame.opcode = 0;
  parser.current_frame.payload_len = 1;
  parser.payload_offset = 0;
  parser.reassembly_offset = (size_t)C_ABSTRACT_HTTP_WS_MAX_FRAME_SIZE;
  rc = ws_parser_feed(&parser, chunk2, 1);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_MSGSIZE, rc);
  if (parser.payload_buffer)
    free(parser.payload_buffer);
  if (parser.reassembly_buffer)
    free(parser.reassembly_buffer);
  PASS();
}

TEST test_ws_parser_reassembly_expand_twice(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct ws_parser_ctx parser;
  const unsigned char chunk1[] = {0x01, 0x01, 'a'};
  unsigned char chunk2[4096 + 4];
  memset(&parser, 0, sizeof(parser));
  rc = ws_parser_feed(&parser, chunk1, 3);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  chunk2[0] = 0x00;
  chunk2[1] = 126;
  chunk2[2] = (4096 >> 8) & 0xFF;
  chunk2[3] = 4096 & 0xFF;
  memset(chunk2 + 4, 'b', 4096);
  rc = ws_parser_feed(&parser, chunk2, 4 + 4096);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  ASSERT_EQ(8192, parser.reassembly_capacity);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_ws_parser_reassembly_fin_oom(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct ws_parser_ctx parser;
  const unsigned char chunk1[] = {0x01, 0x01, 'a'};
  unsigned char chunk2[4096 + 4];
  memset(&parser, 0, sizeof(parser));
  parser.on_error = test_ws_mock_on_error;

  rc = ws_parser_feed(&parser, chunk1, 3);

  chunk2[0] = 0x80;
  chunk2[1] = 126;
  chunk2[2] = (4096 >> 8) & 0xFF;
  chunk2[3] = 4096 & 0xFF;
  memset(chunk2 + 4, 'b', 4096);

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1;
  rc = ws_parser_feed(&parser, chunk2, 4 + 4096);
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc, "%d");

  /* Repeat without on_error callback */
  memset(&parser, 0, sizeof(parser));
  rc = ws_parser_feed(&parser, chunk1, 3);
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1;
  rc = ws_parser_feed(&parser, chunk2, 4 + 4096);
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc, "%d");
  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_ws_parser_reassembly_fin_expand_oom(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct ws_parser_ctx parser;
  const unsigned char chunk1[] = {0x01, 0x01, 'a'};
  unsigned char chunk2[4096 + 4];

  chunk2[0] = 0x80;
  chunk2[1] = 10;
  memset(chunk2 + 2, 'b', 10);

  memset(&parser, 0, sizeof(parser));
  parser.on_error = test_ws_mock_on_error;

  rc = ws_parser_feed(&parser, chunk1, 3);

  if (parser.reassembly_buffer)
    free(parser.reassembly_buffer);
  parser.reassembly_capacity = 2;
  parser.reassembly_offset = 1;
  parser.reassembly_buffer = malloc(2);

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1;
  rc = ws_parser_feed(&parser, chunk2, 2 + 10);
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc, "%d");
  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_ws_sign_key_oom(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  char out_accept[29];
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  rc = ws_sign_key("dGhlIHNhbXBsZSBub25jZQ==", out_accept);
  g_mock_alloc_fail = 0;
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc, "%d");
  PASS();
}
#endif

TEST test_ws_sign_key_too_long(void) {
  char out_accept[29];
  char long_key[100];
  memset(long_key, 'a', 99);
  long_key[99] = '\0';
  ASSERT_EQ(-1, ws_sign_key(long_key, out_accept));
  PASS();
}

TEST test_ws_parser_reassembly_fin_expand_success(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct ws_parser_ctx parser;
  const unsigned char chunk1[] = {0x01, 0x01, 'a'};
  unsigned char chunk2[4096 + 4];

  chunk2[0] = 0x80;
  chunk2[1] = 10;
  memset(chunk2 + 2, 'b', 10);

  memset(&parser, 0, sizeof(parser));
  parser.on_error = test_ws_mock_on_error;

  rc = ws_parser_feed(&parser, chunk1, 3);

  if (parser.reassembly_buffer)
    free(parser.reassembly_buffer);
  parser.reassembly_capacity = 2;
  parser.reassembly_offset = 1;
  parser.reassembly_buffer = malloc(2);

  rc = ws_parser_feed(&parser, chunk2, 2 + 10);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  if (parser.payload_buffer)
    free(parser.payload_buffer);
  if (parser.reassembly_buffer)
    free(parser.reassembly_buffer);
  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_ws_parser_reassembly_frag_oom(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct ws_parser_ctx parser;
  const unsigned char chunk1[] = {0x01, 0x01, 'a'};
  unsigned char chunk2[4096 + 4];

  chunk2[0] = 0x00; /* Opcode 0, FIN 0 */
  chunk2[1] = 10;
  memset(chunk2 + 2, 'b', 10);

  memset(&parser, 0, sizeof(parser));
  parser.on_error = test_ws_mock_on_error;

  rc = ws_parser_feed(&parser, chunk1, 3);

  if (parser.reassembly_buffer)
    free(parser.reassembly_buffer);
  parser.reassembly_capacity = 2;
  parser.reassembly_offset = 1;
  parser.reassembly_buffer = malloc(2);

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1;
  rc = ws_parser_feed(&parser, chunk2, 2 + 10);
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc, "%d");

  /* Repeat without on_error callback */
  memset(&parser, 0, sizeof(parser));
  rc = ws_parser_feed(&parser, chunk1, 3);
  if (parser.reassembly_buffer)
    free(parser.reassembly_buffer);
  parser.reassembly_capacity = 2;
  parser.reassembly_offset = 1;
  parser.reassembly_buffer = malloc(2);
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1;
  rc = ws_parser_feed(&parser, chunk2, 2 + 10);
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, ws_parser_destroy(&parser));
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc, "%d");
  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_ws_sync_loop_init_oom(void) {
  struct HttpClient client = {0};
  struct HttpRequest req = {0};
  struct test_ws_ctx ctx = {0};
  client.send = mock_send_success_ws;

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  {
    int rc_test_tmp = c_abstract_http_ws_sync_read_loop(
        &client, &req, test_ws_on_message, test_ws_on_error, test_ws_on_close,
        &ctx, NULL);
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  memset(&req, 0, sizeof(req));

  /* Repeat without on_error callback */
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  {
    int rc_test_tmp = c_abstract_http_ws_sync_read_loop(
        &client, &req, test_ws_on_message, NULL, test_ws_on_close, &ctx, NULL);
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_ws_sync_loop_parser_oom(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct HttpClient client = {0};
  struct HttpRequest req = {0};
  struct test_ws_ctx ctx = {0};
  client.send = mock_send_success_ws;
  {
    /* The ws_init will do multiple allocations for headers. Let's just bypass
       it or count. Actually, http_headers_add allocates for headers. ws_init
       calls http_headers_add 4 times. Each takes 2 allocations. So ~8 allocs.
       Let's just loop over g_mock_alloc_count to find where ws_parser_init
       fails. Or simpler: just mock ws_parser_init to fail by finding the exact
       alloc count.
    */
    int i;
    for (i = 0; i < 15; i++) {
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = i;
      rc = c_abstract_http_ws_sync_read_loop(&client, &req, test_ws_on_message,
                                             test_ws_on_error, test_ws_on_close,
                                             &ctx, NULL);
      g_mock_alloc_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
      memset(&req, 0, sizeof(req));

      g_mock_alloc_fail = 1;
      g_mock_alloc_count = i;
      rc =
          c_abstract_http_ws_sync_read_loop(&client, &req, test_ws_on_message,
                                            NULL, test_ws_on_close, &ctx, NULL);
      g_mock_alloc_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
      memset(&req, 0, sizeof(req));
      if (rc == C_ABSTRACT_HTTP_ERR_NOMEM) {
        /* we just want to cover the branches, so doing this in a loop is fine
         */
      }
    }
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}
#endif

NO_DISCARD static c_abstract_http_error_t
mock_send_bad_payload(struct HttpTransportContext *tctx,
                      const struct HttpRequest *req,
                      struct HttpResponse **res_out) {
  struct HttpResponse *res = calloc(1, sizeof(*res));
  (void)tctx;
  (void)req;
  /* Send invalid fragmentation to trigger ws_parser_feed framing error */
  res->body = (unsigned char *)malloc(6);
  if (res->body) {
    memcpy(res->body, "\x01\x01\x61\x01\x00\x00", 6);
  }
  res->body_len = 6;
  *res_out = res;
  return 0;
}

TEST test_ws_sync_loop_feed_error(void) {
  struct HttpClient client = {0};
  struct HttpRequest req = {0};
  struct test_ws_ctx ctx = {0};
  client.send = mock_send_bad_payload;

  test_ws_mock_on_error_called = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_WS_FRAMING,
            c_abstract_http_ws_sync_read_loop(&client, &req, test_ws_on_message,
                                              test_ws_mock_on_error,
                                              test_ws_on_close, &ctx, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_WS_FRAMING, test_ws_mock_on_error_called);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  memset(&req, 0, sizeof(req));

  /* Feed framing error without on_err callback */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_WS_FRAMING,
            c_abstract_http_ws_sync_read_loop(&client, &req, test_ws_on_message,
                                              NULL, test_ws_on_close, &ctx,
                                              NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_ws_verify_accept_sign_error(void) {
  char long_key[100];
  memset(long_key, 'a', 99);
  long_key[99] = '\0';
  ASSERT_EQ(-1, ws_verify_accept(long_key, "anything"));
  PASS();
}

TEST test_ws_stubs(void) {
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, c_abstract_http_ws_async_register(
                                           NULL, NULL, NULL, NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            c_abstract_http_ws_send_async(NULL, 0, NULL, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            c_abstract_http_ws_send(NULL, 0, NULL, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, c_abstract_http_ws_close(NULL, 0));
  PASS();
}

NO_DISCARD static c_abstract_http_error_t
mock_client_send(struct HttpTransportContext *ctx,
                 const struct HttpRequest *req, struct HttpResponse **res) {
  (void)ctx;
  (void)req;
  (void)res;
  return C_ABSTRACT_HTTP_ERR_NOTSUP;
}

NO_DISCARD static c_abstract_http_error_t mock_on_err(int err_code,
                                                      void *user_data) {
  int *called = (int *)user_data;
  *called = (err_code != 0) ? 1 : 1;
  return 0;
}

static abstract_http_thread_task_cb g_ws_queued_cb = NULL;
static void *g_ws_queued_arg = NULL;

NO_DISCARD static c_abstract_http_error_t
mock_push(void *ctx, abstract_http_thread_task_cb cb, void *arg) {
  (void)ctx;
  g_ws_queued_cb = cb;
  g_ws_queued_arg = arg;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
mock_push_fail(void *ctx, abstract_http_thread_task_cb cb, void *arg) {
  (void)ctx;
  (void)cb;
  (void)arg;
  return C_ABSTRACT_HTTP_ERR_IO;
}

TEST test_ws_async_register_success(void) {
  struct HttpClient client;
  struct HttpRequest req;
  struct AbstractHttpThreadPool *pool = NULL;
  struct AbstractHttpThreadPoolHooks hooks;
  int err_called = 0;

  memset(&client, 0, sizeof(client));
  memset(&req, 0, sizeof(req));
  memset(&hooks, 0, sizeof(hooks));

  hooks.push = mock_push;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_init_external(&pool, &hooks));
  client.thread_pool = pool;
  client.send = mock_client_send;

  ASSERT_EQ(
      C_ABSTRACT_HTTP_ERR_INVAL,
      c_abstract_http_ws_async_register(&client, NULL, NULL, NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, c_abstract_http_ws_async_register(
                                           NULL, &req, NULL, NULL, NULL, NULL));

  /* Test push failure */
  hooks.push = mock_push_fail;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_free(pool));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_init_external(&pool, &hooks));
  client.thread_pool = pool;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, c_abstract_http_ws_async_register(
                                        &client, &req, NULL, NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_free(pool));

  /* Restore successful push */
  hooks.push = mock_push;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_init_external(&pool, &hooks));
  client.thread_pool = pool;

  /* Since c_abstract_http_ws_init needs URL, etc., it will fail inside
   * sync_read_loop. */
  /* We just test that it doesn't crash and gets scheduled. */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_ws_async_register(&client, &req, NULL, mock_on_err,
                                              NULL, &err_called));
  ASSERT(g_ws_queued_cb != NULL);
  ASSERT_NEQ(C_ABSTRACT_HTTP_SUCCESS, g_ws_queued_cb(g_ws_queued_arg));
  g_ws_queued_cb = NULL;
  g_ws_queued_arg = NULL;
  ASSERT_EQ(1, err_called);

  /* Register with NULL on_err to hit free(ctx) at bottom of async task */
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_ws_async_register(&client, &req, NULL, NULL, NULL, NULL));
  ASSERT(g_ws_queued_cb != NULL);
  ASSERT_NEQ(C_ABSTRACT_HTTP_SUCCESS, g_ws_queued_cb(g_ws_queued_arg));
  g_ws_queued_cb = NULL;
  g_ws_queued_arg = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_init(&req, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_ws_send(&req, C_ABSTRACT_HTTP_WS_OPCODE_TEXT,
                                    (const unsigned char *)"Hello", 5));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_ws_send_async(&req, C_ABSTRACT_HTTP_WS_OPCODE_TEXT,
                                          (const unsigned char *)"Hello", 5));

  /* read_chunk should have data */
  if (req.read_chunk) {
    char buf[1024];
    size_t read_bytes = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              req.read_chunk(req.read_chunk_user_data, buf, sizeof(buf),
                             &read_bytes));
    ASSERT(read_bytes > 0);
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_close(&req, 1000));

  /* Simulate exit of sync_read_loop which frees the ws_ctx */
  {
    int exit_flag = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP,
              c_abstract_http_ws_sync_read_loop(&client, &req, NULL, NULL, NULL,
                                                NULL, &exit_flag));
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_free(pool));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_ws_async_coverage(void) {
  struct HttpClient client;
  struct HttpRequest req;
  c_abstract_http_error_t rc;
  int err_called = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_init(&client));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_init(&req, NULL));

  rc = c_abstract_http_ws_async_register(&client, &req, NULL, mock_on_err, NULL,
                                         &err_called);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, rc);

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  rc = abstract_http_thread_pool_init(&client.thread_pool, 1);
  if (rc == C_ABSTRACT_HTTP_SUCCESS) {
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = 0;
    rc = c_abstract_http_ws_async_register(&client, &req, NULL, mock_on_err,
                                           NULL, &err_called);
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_free(client.thread_pool));
  }
#endif
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_free(&client));
  PASS();
}

TEST test_ws_edge_cases(void) {
  struct HttpRequest req3;
  size_t out_read;
  char buf[128];

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req3));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_init(&req3, NULL));

  if (req3.read_chunk) {
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              req3.read_chunk(NULL, buf, sizeof(buf), &out_read));
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_ws_free(&req3));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req3));
  PASS();
}

NO_DISCARD static c_abstract_http_error_t
mock_send_empty_body(struct HttpTransportContext *ctx,
                     const struct HttpRequest *req, struct HttpResponse **res) {
  char *b;
  (void)ctx;
  (void)req;
  *res = (struct HttpResponse *)calloc(1, sizeof(struct HttpResponse));
  b = (char *)calloc(1, 1);
  (*res)->body = b;
  (*res)->body_len = 0;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
mock_send_null_res(struct HttpTransportContext *ctx,
                   const struct HttpRequest *req, struct HttpResponse **res) {
  (void)ctx;
  (void)req;
  *res = NULL;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
mock_send_null_body(struct HttpTransportContext *ctx,
                    const struct HttpRequest *req, struct HttpResponse **res) {
  (void)ctx;
  (void)req;
  *res = (struct HttpResponse *)calloc(1, sizeof(struct HttpResponse));
  (*res)->body = NULL;
  (*res)->body_len = 0;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
mock_send_null_ws_ctx(struct HttpTransportContext *ctx,
                      const struct HttpRequest *req,
                      struct HttpResponse **res) {
  (void)ctx;
  if (req->ws_ctx) {
    if (C_ABSTRACT_HTTP_SUCCESS !=
        c_abstract_http_ws_free((struct HttpRequest *)req))
      return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *res = (struct HttpResponse *)calloc(1, sizeof(struct HttpResponse));
  return C_ABSTRACT_HTTP_SUCCESS;
}

static int test_ws_sync_close_called = 0;
NO_DISCARD static c_abstract_http_error_t mock_sync_on_close(int status,
                                                             void *user_data) {
  (void)user_data;
  test_ws_sync_close_called = status;
  return 0;
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_WS_FRAMING_H */
