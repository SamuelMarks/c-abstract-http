/*
 * @file http_libuv_codec.c
 * @brief libuv HTTP/1.1 header and chunked body codecs, RFC 1928/1929 SOCKS5
 * handshake machine, URL/proxy parsers, and internal test helpers.
 */

/* clang-format off */
#include "http_libuv_codec.h"
#include "http_libuv_multi.h"
/* clang-format on */

/* Case-insensitive ASCII string comparison. */
int math_cah_uv_strcasecmp(const char *a, const char *b) {
  for (; *a && *b; ++a, ++b) {
    unsigned char ca = (unsigned char)*a;
    unsigned char cb = (unsigned char)*b;
    if (ca >= 'A' && ca <= 'Z') {
      ca = (unsigned char)(ca + ('a' - 'A'));
    }
    if (cb >= 'A' && cb <= 'Z') {
      cb = (unsigned char)(cb + ('a' - 'A'));
    }
    if (ca != cb) {
      return (int)ca - (int)cb;
    }
  }
  return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

/*
 * @brief Parse response headers from buffer.
 *
 * @param[in,out] state State pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code on failure.
 */
NO_DISCARD c_abstract_http_error_t
cah_uv_parse_headers(struct libuv_state *state) {
  struct HttpResponse *r;
  char *p;
  const char *end;
  c_abstract_http_error_t rc;

  if (!state) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  if (state->headers_parsed) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (!state->res_buf) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  p = strstr(state->res_buf, "\r\n\r\n");
  if (!p) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  state->headers_parsed = 1;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libuv_res_alloc_fail) {
    *state->res = NULL;
  } else
#endif
  {
    *state->res = (struct HttpResponse *)calloc(1, sizeof(struct HttpResponse));
  }
  if (!*state->res) {
    LOG_DEBUG("cah_uv_parse_headers: Error ENOMEM");
    return cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_NOMEM);
  }
  r = *state->res;

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libuv_res_init_fail) {
    free(*state->res);
    *state->res = NULL;
    return cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_NOMEM);
  }
#endif
  rc = http_response_init(r);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("cah_uv_parse_headers: Error http_response_init failed with %d",
              (int)rc);
    free(*state->res);
    *state->res = NULL;
    return cah_libuv_finish(state, rc);
  }

  /* Parse status line */
  {
    const char *space = strchr(state->res_buf, ' ');
    if (space) {
      r->status_code = atoi(space + 1);
    }
  }

  /* Parse headers */
  p = strchr(state->res_buf, '\n') + 1;

  end = strstr(state->res_buf, "\r\n\r\n");
  while (p < end) {
    char *line_end = strchr(p, '\r');
    char *colon;
    *line_end = '\0';
    colon = strchr(p, ':');
    if (colon) {
      char *val = colon + 1;
      c_abstract_http_error_t add_rc;
      *colon = '\0';
      while (*val == ' ' || *val == '\t') {
        val++;
      }
      if ((strcmp(p, "Transfer-Encoding") == 0 ||
           strcmp(p, "transfer-encoding") == 0) &&
          (strstr(val, "chunked") != NULL || strstr(val, "CHUNKED") != NULL)) {
        state->is_chunked = 1;
      } else if (math_cah_uv_strcasecmp(p, "Content-Length") == 0) {
        state->has_content_length = 1;
        state->content_length = (size_t)atol(val);
      } else if (math_cah_uv_strcasecmp(p, "Connection") == 0 &&
                 math_cah_uv_strcasecmp(val, "close") == 0) {
        state->peer_conn_close = 1;
      }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
      if (g_mock_libuv_headers_realloc_fail) {
        LOG_DEBUG("cah_uv_parse_headers: Mock http_headers_add failure");
      } else
#endif
      {
        add_rc = http_headers_add(&r->headers, p, val);
        if (add_rc != C_ABSTRACT_HTTP_SUCCESS) {
          LOG_DEBUG(
              "cah_uv_parse_headers: Error http_headers_add failed with %d",
              (int)add_rc);
          return cah_libuv_finish(state, add_rc);
        }
        if (state->ctx && state->ctx->config.cookie_jar &&
            (strcmp(p, "Set-Cookie") == 0 || strcmp(p, "set-cookie") == 0)) {
          add_rc = http_cookie_jar_parse_set_cookie(
              state->ctx->config.cookie_jar, val);
          if (add_rc != C_ABSTRACT_HTTP_SUCCESS) {
            return cah_libuv_finish(state, add_rc);
          }
        }
      }
    }
    p = line_end + 2;
  }

  {
    size_t hdr_len = (size_t)(end - state->res_buf) + 4;
    size_t body_len = state->res_len - hdr_len;
    state->hdr_len = hdr_len;

    if (state->is_chunked) {
      return C_ABSTRACT_HTTP_SUCCESS;
    }

    if (state->req->on_chunk) {
      if (body_len > 0) {
        c_abstract_http_error_t chunk_rc;
        chunk_rc = state->req->on_chunk(state->req->on_chunk_user_data,
                                        state->res_buf + hdr_len, body_len);
        if (chunk_rc != C_ABSTRACT_HTTP_SUCCESS) {
          LOG_DEBUG("cah_uv_parse_headers: Error on_chunk failed %d",
                    (int)chunk_rc);
          LIBUV_VOID_CB_DISPATCH(
              cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_CANCELED));
          return chunk_rc;
        }
        state->streamed_body_len += body_len;
      }
      state->res_len = hdr_len;
    } else {
      r->body_len = body_len;
      if (body_len > 0) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
        if (g_mock_libuv_body_alloc_fail) {
          r->body = NULL;
        } else
#endif
        {
          r->body = (char *)malloc(body_len + 1);
        }
        if (!r->body) {
          LOG_DEBUG("cah_uv_parse_headers: Error ENOMEM copying body");
          return cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_NOMEM);
        }
        memcpy(r->body, state->res_buf + hdr_len, body_len);
        ((char *)r->body)[body_len] = '\0';
      }
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)

/**
 * @brief Dummy streaming chunk callback returning success for libuv tests.
 * @param[in] user_data User context pointer.
 * @param[in] chunk Chunk payload bytes.
 * @param[in] chunk_len Chunk byte length.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t
test_helper_chunk_cb(void *user_data, const void *chunk, size_t chunk_len) {
  if (user_data || chunk || chunk_len) {
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Dummy streaming chunk callback returning error for libuv tests.
 * @param[in] user_data User context pointer.
 * @param[in] chunk Chunk payload bytes.
 * @param[in] chunk_len Chunk byte length.
 * @return Error enum simulating cancellation.
 */
NO_DISCARD static c_abstract_http_error_t
test_helper_chunk_cb_err(void *user_data, const void *chunk, size_t chunk_len) {
  if (user_data || chunk || chunk_len) {
  }
  return (c_abstract_http_error_t)ECANCELED;
}

/** @brief Step selector for `c_abstract_http_test_libuv_helpers` */
static int g_mock_libuv_helper_step = 0;

/**
 * @brief Set test helper step mode for `c_abstract_http_test_libuv_helpers`.
 * @param step Step selector (`0` = default suite, `1..10` = targeted checks).
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_set_libuv_helper_step(int step);

NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_set_libuv_helper_step(int step) {
  g_mock_libuv_helper_step = step;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Free optional response and scratch buffer at end of a helper case.
 * @param test_res Response pointer or NULL.
 * @param buf Heap buffer or NULL.
 * @param primary_rc Primary status to return when cleanup succeeds.
 * @return Cleanup error or `primary_rc`.
 */
NO_DISCARD static c_abstract_http_error_t
uv_helper_free_res_buf(struct HttpResponse *test_res, char *buf,
                       c_abstract_http_error_t primary_rc) {
  free(buf);
  if (test_res) {
    c_abstract_http_error_t frc = http_response_free(test_res);
    if (frc != C_ABSTRACT_HTTP_SUCCESS) {
      free(test_res);
      return frc;
    }
    free(test_res);
  }
  return primary_rc;
}

/**
 * @brief Free response via double pointer and percolate primary error.
 * @param res_ptr Address of response pointer to free and zero.
 * @param primary_rc Status to percolate.
 * @return Cleanup error or `primary_rc`.
 */
NO_DISCARD static c_abstract_http_error_t
uv_helper_free_res_ptr(struct HttpResponse **res_ptr,
                       c_abstract_http_error_t primary_rc) {
  struct HttpResponse *r = *res_ptr;
  *res_ptr = NULL;
  return uv_helper_free_res_buf(r, NULL, primary_rc);
}

/**
 * @brief Reset an integer fault-injection flag and return status.
 * @param flag Pointer to integer flag to zero.
 * @param rc Status to percolate.
 * @return `rc`.
 */
NO_DISCARD static c_abstract_http_error_t
uv_helper_reset_ret(int *flag, c_abstract_http_error_t rc) {
  *flag = 0;
  return rc;
}

/**
 * @brief Test libuv helper functions and edge cases.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on failure.
 */
NO_DISCARD c_abstract_http_error_t c_abstract_http_test_libuv_helpers(void);
NO_DISCARD c_abstract_http_error_t c_abstract_http_test_libuv_helpers(void) {
  c_abstract_http_error_t rc;
  uv_timer_t timer;
  struct libuv_state state;
  struct HttpRequest req;
  struct HttpResponse *test_res = NULL;
  char *h = NULL;
  int p = 0;
  char *path = NULL;

  if (g_mock_libuv_helper_step == 1) {
    return cah_uv_parse_url(NULL, &h, &p, &path);
  }
  if (g_mock_libuv_helper_step == 2) {
    return cah_uv_parse_url("http://127.0.0.1", NULL, &p, &path);
  }
  if (g_mock_libuv_helper_step == 3) {
    return cah_uv_parse_url("http://127.0.0.1", &h, NULL, &path);
  }
  if (g_mock_libuv_helper_step == 4) {
    return cah_uv_parse_url("http://127.0.0.1", &h, &p, NULL);
  }
  if (g_mock_libuv_helper_step == 5) {
    return cah_uv_parse_headers(NULL);
  }
  if (g_mock_libuv_helper_step == 6) {
    g_mock_libuv_req_buf_alloc_fail = 3;
    return uv_helper_reset_ret(
        &g_mock_libuv_req_buf_alloc_fail,
        cah_uv_parse_url("http://127.0.0.1/path", &h, &p, &path));
  }
  if (g_mock_libuv_helper_step == 7) {
    g_mock_libuv_req_buf_alloc_fail = 4;
    return uv_helper_reset_ret(
        &g_mock_libuv_req_buf_alloc_fail,
        cah_uv_parse_url("http://127.0.0.1", &h, &p, &path));
  }
  if (g_mock_libuv_helper_step == 8) {
    return cah_uv_resolve_redirect_url(NULL, "/rel", &h);
  }
  if (g_mock_libuv_helper_step == 9) {
    char buf1[] = "HTTP/1.1 200 OK";
    memset(&state, 0, sizeof(state));
    memset(&req, 0, sizeof(req));
    state.req = &req;
    state.res_buf = buf1;
    state.res_len = strlen(buf1);
    state.res = &test_res;
    return cah_uv_parse_headers(&state);
  }
  if (g_mock_libuv_helper_step == 10) {
    memset(&state, 0, sizeof(state));
    state.headers_parsed = 1;
    return cah_uv_parse_headers(&state);
  }
  if (g_mock_libuv_helper_step == 11) {
    memset(&state, 0, sizeof(state));
    return cah_uv_parse_headers(&state);
  }
  if (g_mock_libuv_helper_step == 12) {
    memset(&state, 0, sizeof(state));
    return cah_libuv_finish(&state, C_ABSTRACT_HTTP_SUCCESS);
  }
  if (g_mock_libuv_helper_step == 13) {
    memset(&state, 0, sizeof(state));
    state.done = 1;
    return cah_libuv_finish(&state, C_ABSTRACT_HTTP_SUCCESS);
  }
  if (g_mock_libuv_helper_step == 14) {
    char buf4[] = "HTTP/1.1 200 OK\r\n\r\nCHUNK_DATA";
    memset(&state, 0, sizeof(state));
    memset(&req, 0, sizeof(req));
    req.on_chunk = test_helper_chunk_cb_err;
    state.req = &req;
    state.res_buf = buf4;
    state.res_len = strlen(buf4);
    test_res = NULL;
    state.res = &test_res;
    return uv_helper_free_res_ptr(&test_res, cah_uv_parse_headers(&state));
  }
  if (g_mock_libuv_helper_step == 15) {
    char buf5[] = "HTTP/1.1 200 OK\r\n\r\nBODY_DATA";
    memset(&state, 0, sizeof(state));
    memset(&req, 0, sizeof(req));
    state.req = &req;
    state.res_buf = buf5;
    state.res_len = strlen(buf5);
    test_res = NULL;
    state.res = &test_res;
    g_mock_libuv_body_alloc_fail = 1;
    return uv_helper_free_res_ptr(
        &test_res, uv_helper_reset_ret(&g_mock_libuv_body_alloc_fail,
                                       cah_uv_parse_headers(&state)));
  }
  if (g_mock_libuv_helper_step == 16) {
    char buf6[] = "HTTP/1.1 200 OK\r\nKey: Val\r\nKey2: Val2\r\n\r\n";
    memset(&state, 0, sizeof(state));
    memset(&req, 0, sizeof(req));
    state.req = &req;
    state.res_buf = buf6;
    state.res_len = strlen(buf6);
    test_res = NULL;
    state.res = &test_res;
    g_mock_libuv_headers_realloc_fail = 1;
    return uv_helper_free_res_ptr(
        &test_res, uv_helper_reset_ret(&g_mock_libuv_headers_realloc_fail,
                                       cah_uv_parse_headers(&state)));
  }

  memset(&timer, 0, sizeof(timer));
  memset(&state, 0, sizeof(state));
  rc = http_request_init(&req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  timer.data = &state;
  cah_libuv_on_timeout(&timer);
  cah_libuv_on_close(NULL);
  uv_loop_close(NULL);
  uv_run(NULL, 0);
  {
    uv_loop_t l;
    memset(&l, 0, sizeof(l));
    uv_run(&l, 0);
  }

  rc = cah_uv_parse_url("http://127.0.0.1/path:8080", &h, &p, &path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(h);
    free(path);
    goto cleanup_req;
  }
  free(h);
  h = NULL;
  free(path);
  path = NULL;

  {
    char buf2[] = "HTTP/1.1 200 OK\r\nKey: Value\r\nNoColon\r\n\r\nBODY";
    struct HttpResponse *tmp_r;
    c_abstract_http_error_t prc;
    state.done = 0;
    state.error_code = 0;
    state.headers_parsed = 0;
    state.req = &req;
    state.res_buf = buf2;
    state.res_len = strlen(buf2);
    test_res = NULL;
    state.res = &test_res;
    rc = cah_uv_parse_headers(&state);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto free_buf2;
    }
  free_buf2:;
    prc = rc;
    tmp_r = test_res;
    test_res = NULL;
    rc = uv_helper_free_res_buf(tmp_r, NULL, prc);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup_req;
    }
  }

  {
    char buf3[] = "HTTP/1.1\r\n\r\n";
    struct HttpResponse *tmp_r;
    c_abstract_http_error_t prc;
    state.done = 0;
    state.error_code = 0;
    state.headers_parsed = 0;
    state.res_buf = buf3;
    state.res_len = strlen(buf3);
    test_res = NULL;
    state.res = &test_res;
    rc = cah_uv_parse_headers(&state);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto free_buf3;
    }
  free_buf3:;
    prc = rc;
    tmp_r = test_res;
    test_res = NULL;
    rc = uv_helper_free_res_buf(tmp_r, NULL, prc);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup_req;
    }
  }

  {
    char buf4[] = "HTTP/1.1 200 OK\r\n\r\nCHUNK_DATA";
    struct HttpResponse *tmp_r;
    c_abstract_http_error_t prc;
    req.on_chunk = test_helper_chunk_cb;
    state.done = 0;
    state.error_code = 0;
    state.headers_parsed = 0;
    state.res_buf = buf4;
    state.res_len = strlen(buf4);
    test_res = NULL;
    state.res = &test_res;
    rc = cah_uv_parse_headers(&state);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto free_buf4;
    }
  free_buf4:;
    prc = rc;
    req.on_chunk = NULL;
    tmp_r = test_res;
    test_res = NULL;
    rc = uv_helper_free_res_buf(tmp_r, NULL, prc);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup_req;
    }
  }

  {
    uv_buf_t b;
    char eof_hdr[] = "HTTP/1.1 200 OK\r\n\r\n";
    memset(&b, 0, sizeof(b));
    state.socket.data = &state;
    state.done = 0;
    state.error_code = 0;
    state.headers_parsed = 0;
    state.res_buf = NULL;
    cah_libuv_on_read((uv_stream_t *)&state.socket, UV_EOF, &b);
    cah_libuv_on_read((uv_stream_t *)&state.socket, 4, &b);

    state.done = 0;
    state.res_buf = eof_hdr;
    test_res = NULL;
    state.res = &test_res;
    g_mock_libuv_res_alloc_fail = 1;
    cah_libuv_on_read((uv_stream_t *)&state.socket, UV_EOF, &b);
    g_mock_libuv_res_alloc_fail = 0;
    state.res = NULL;
    state.res_buf = NULL;

    state.done = 0;
    cah_libuv_on_read((uv_stream_t *)&state.socket, 10, &b);
  }

  {
    uv_buf_t ab;
    uv_buf_t ab3;
    state.res_cap = 0;
    state.res_len = 0;
    state.res_buf = NULL;
    cah_libuv_alloc_cb((uv_handle_t *)&state.socket, 0, &ab);
    state.res_len = 7000;
    cah_libuv_alloc_cb((uv_handle_t *)&state.socket, 0, &ab);
    free(state.res_buf);
    state.res_buf = NULL;
    state.res_cap = 0;
    state.res_len = 0;
    cah_libuv_alloc_cb((uv_handle_t *)&state.socket, 10000U, &ab);
    free(state.res_buf);
    state.res_buf = NULL;
    state.res_cap = 0;
    state.res_len = 0;
    g_mock_libuv_alloc_fail = 3;
    cah_libuv_alloc_cb((uv_handle_t *)&state.socket, 0, &ab3);
    g_mock_libuv_alloc_fail = 0;
  }

  {
    int run_mode;
    for (run_mode = 0; run_mode < 4; ++run_mode) {
      struct libuv_state st_alloc;
      struct HttpResponse *res_obj = NULL;
      memset(&st_alloc, 0, sizeof(st_alloc));
      uv_loop_init(&st_alloc.loop);
      st_alloc.loop.data = &st_alloc;
      uv_tcp_init(&st_alloc.loop, &st_alloc.socket);
      st_alloc.has_socket = 1;
      uv_read_start((uv_stream_t *)&st_alloc.socket, cah_libuv_alloc_cb,
                    cah_libuv_on_read);
      st_alloc.socket.data = &st_alloc;
      st_alloc.res = &res_obj;
      st_alloc.req = &req;
      req.on_chunk = (run_mode == 2)   ? test_helper_chunk_cb_err
                     : (run_mode == 1) ? NULL
                                       : test_helper_chunk_cb;
      if (run_mode == 0) {
        g_mock_libuv_alloc_fail = 1;
      } else if (run_mode == 1) {
        g_mock_libuv_alloc_fail = 2;
      } else if (run_mode == 3) {
        g_mock_libuv_res_alloc_fail = 1;
      }
      uv_run(&st_alloc.loop, 0);
      uv_loop_close(&st_alloc.loop);
      g_mock_libuv_alloc_fail = 0;
      g_mock_libuv_res_alloc_fail = 0;
      req.on_chunk = NULL;
      rc = uv_helper_free_res_buf(res_obj, st_alloc.res_buf,
                                  C_ABSTRACT_HTTP_SUCCESS);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup_req;
      }
    }
  }

cleanup_req: {
  c_abstract_http_error_t req_frc = http_request_free(&req);
  if (req_frc != C_ABSTRACT_HTTP_SUCCESS) {
    return (rc != C_ABSTRACT_HTTP_SUCCESS) ? rc : req_frc;
  }
}
  return rc;
}
#endif

/**
 * @brief Parse hexadecimal digit value or -1 on invalid digit.
 * @param c ASCII character.
 * @return 0..15 or -1.
 */
static int math_uv_hex_val(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return 10 + (c - 'a');
  }
  if (c >= 'A' && c <= 'F') {
    return 10 + (c - 'A');
  }
  return -1;
}

/*
 * @brief Decode an RFC 9112 chunked response body into `res` or `on_chunk`.
 * @param src Chunked payload start.
 * @param src_len Byte length of @p src.
 * @param req Originating request.
 * @param res Target response structure.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t cah_uv_decode_chunked_body(
    const char *src, size_t src_len, const struct HttpRequest *req,
    struct HttpResponse *res) {
  size_t off = 0;
  char *out = NULL;
  size_t out_len = 0;
  size_t out_cap = 0;

  while (off < src_len) {
    size_t csz = 0;
    int saw = 0;
    while (off < src_len && src[off] != '\r' && src[off] != ';') {
      int hv = math_uv_hex_val(src[off]);
      if (hv < 0) {
        free(out);
        return C_ABSTRACT_HTTP_ERR_IO;
      }
      csz = (csz << 4) + (size_t)hv;
      saw = 1;
      off++;
    }
    if (!saw) {
      free(out);
      return C_ABSTRACT_HTTP_ERR_IO;
    }
    while (off < src_len && src[off] != '\r') {
      off++;
    }
    if (off + 2 > src_len || src[off] != '\r' || src[off + 1] != '\n') {
      free(out);
      return C_ABSTRACT_HTTP_ERR_IO;
    }
    off += 2;
    if (csz == 0) {
      if (out) {
        out[out_len] = '\0';
        res->body = out;
        res->body_len = out_len;
      }
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    if (off + csz + 2 > src_len || src[off + csz] != '\r' ||
        src[off + csz + 1] != '\n') {
      free(out);
      return C_ABSTRACT_HTTP_ERR_IO;
    }
    if (req->on_chunk) {
      c_abstract_http_error_t crc =
          req->on_chunk(req->on_chunk_user_data, src + off, csz);
      if (crc != C_ABSTRACT_HTTP_SUCCESS) {
        free(out);
        return (crc == C_ABSTRACT_HTTP_ERR_NOMEM)
                   ? crc
                   : C_ABSTRACT_HTTP_ERR_CANCELED;
      }
    } else {
      if (out_len + csz + 1 > out_cap) {
        size_t ncap = out_cap == 0 ? (csz + 64) : (out_cap * 2);
        char *nb;
        if (ncap < out_len + csz + 1) {
          ncap = out_len + csz + 1;
        }
        nb = (char *)realloc(out, ncap);
        if (!nb) {
          free(out);
          return C_ABSTRACT_HTTP_ERR_NOMEM;
        }
        out = nb;
        out_cap = ncap;
      }
      memcpy(out + out_len, src + off, csz);
      out_len += csz;
    }
    off += csz + 2;
  }
  free(out);
  return C_ABSTRACT_HTTP_ERR_IO;
}

/**
 * @brief Parse dotted-quad IPv4 literal into 4 network-order octets.
 * @param host Input hostname string.
 * @param out_ip Output 4-byte array.
 * @return 1 if @p host is a valid IPv4 literal, 0 otherwise.
 */
static int math_uv_parse_ipv4(const char *host, unsigned char out_ip[4]) {
  const char *p = host;
  int idx;
  for (idx = 0; idx < 4; ++idx) {
    unsigned int val = 0U;
    int digits = 0;
    while (*p >= '0' && *p <= '9') {
      val = val * 10U + (unsigned int)(*p - '0');
      if (val > 255U) {
        return 0;
      }
      ++p;
      ++digits;
    }
    if (digits == 0) {
      return 0;
    }
    if (idx < 3) {
      if (*p != '.') {
        return 0;
      }
      ++p;
    } else if (*p != '\0') {
      return 0;
    }
    out_ip[idx] = (unsigned char)val;
  }
  return 1;
}

/**
 * @brief Shift @p buf left by @p n bytes and return updated byte length.
 * @param buf Mutable byte buffer.
 * @param len Current buffer length.
 * @param n Leading bytes to discard.
 * @return Remaining buffer length (`len - n`).
 */
static size_t math_uv_socks5_consume(char *buf, size_t len, size_t n) {
  if (len > n) {
    memmove(buf, buf + n, len - n);
  }
  len -= n;
  buf[len] = '\0';
  return len;
}

/*
 * @brief Write `tx_len` bytes from `tx_ptr` onto active TCP socket.
 * @param state Active libuv state.
 * @param tx_ptr Outbound byte buffer.
 * @param tx_len Byte length to transmit.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD c_abstract_http_error_t cah_uv_write_bytes(struct libuv_state *state,
                                                      char *tx_ptr,
                                                      size_t tx_len) {
  uv_tcp_t *sock_ptr =
      state->active_socket ? state->active_socket : &state->socket;
  uv_buf_t buf = uv_buf_init(tx_ptr, (unsigned int)tx_len);
  state->write_req.data = state;
  if (uv_write(&state->write_req, (uv_stream_t *)sock_ptr, &buf, 1,
               cah_libuv_on_write) < 0) {
    return cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_IO);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Format RFC 1928 SOCKS5 `CONNECT` request packet into
 * `state->socks_tx`.
 * @param state Active libuv state.
 * @param out_len Output packet length in bytes.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD static c_abstract_http_error_t
uv_socks5_build_connect(struct libuv_state *state, size_t *out_len) {
  unsigned char ip4[4];
  size_t pos = 0;

  state->socks_tx[pos++] = 0x05U;
  state->socks_tx[pos++] = 0x01U;
  state->socks_tx[pos++] = 0x00U;
  if (!state->socks_remote_dns && math_uv_parse_ipv4(state->socks_host, ip4)) {
    state->socks_tx[pos++] = 0x01U;
    memcpy(state->socks_tx + pos, ip4, 4U);
    pos += 4U;
  } else {
    size_t hlen = strlen(state->socks_host);
    if (hlen == 0U || hlen > 255U) {
      return C_ABSTRACT_HTTP_ERR_INVAL;
    }
    state->socks_tx[pos++] = 0x03U;
    state->socks_tx[pos++] = (unsigned char)hlen;
    memcpy(state->socks_tx + pos, state->socks_host, hlen);
    pos += hlen;
  }
  state->socks_tx[pos++] = (unsigned char)((state->socks_port >> 8) & 0xFF);
  state->socks_tx[pos++] = (unsigned char)(state->socks_port & 0xFF);
  *out_len = pos;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Advance non-blocking SOCKS5 client state machine on incoming bytes.
 * @param state Active libuv state.
 * @return C_ABSTRACT_HTTP_SUCCESS or mapped SOCKS5 error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_uv_socks5_step(struct libuv_state *state) {
  const unsigned char *b = (const unsigned char *)state->res_buf;
  c_abstract_http_error_t rc;

  if (state->socks_phase == 1) {
    size_t pkt_len = 0;
    if (state->res_len < 2U) {
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    if (b[0] != 0x05U) {
      return cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_IO);
    }
    if (b[1] == 0x02U && state->ctx && state->ctx->config.proxy_username) {
      const char *u = state->ctx->config.proxy_username;
      const char *p = state->ctx->config.proxy_password
                          ? state->ctx->config.proxy_password
                          : "";
      size_t ulen = strlen(u);
      size_t plen = strlen(p);
      if (ulen == 0U || ulen > 255U || plen > 255U) {
        return cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_INVAL);
      }
      state->res_len =
          math_uv_socks5_consume(state->res_buf, state->res_len, 2U);
      state->socks_tx[0] = 0x01U;
      state->socks_tx[1] = (unsigned char)ulen;
      memcpy(state->socks_tx + 2U, u, ulen);
      state->socks_tx[2U + ulen] = (unsigned char)plen;
      if (plen > 0U) {
        memcpy(state->socks_tx + 3U + ulen, p, plen);
      }
      state->socks_phase = 2;
      return cah_uv_write_bytes(state, (char *)state->socks_tx,
                                3U + ulen + plen);
    }
    if (b[1] != 0x00U) {
      return cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_ACCES);
    }
    state->res_len = math_uv_socks5_consume(state->res_buf, state->res_len, 2U);
    rc = uv_socks5_build_connect(state, &pkt_len);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return cah_libuv_finish(state, rc);
    }
    state->socks_phase = 3;
    return cah_uv_write_bytes(state, (char *)state->socks_tx, pkt_len);
  }

  if (state->socks_phase == 2) {
    size_t pkt_len = 0;
    if (state->res_len < 2U) {
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    if (b[0] != 0x01U || b[1] != 0x00U) {
      return cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_ACCES);
    }
    state->res_len = math_uv_socks5_consume(state->res_buf, state->res_len, 2U);
    rc = uv_socks5_build_connect(state, &pkt_len);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return cah_libuv_finish(state, rc);
    }
    state->socks_phase = 3;
    return cah_uv_write_bytes(state, (char *)state->socks_tx, pkt_len);
  }

  if (state->res_len < 4U) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (b[0] != 0x05U) {
    return cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_IO);
  }
  if (b[1] != 0x00U) {
    c_abstract_http_error_t mrc = C_ABSTRACT_HTTP_ERR_IO;
    if (b[1] == 0x02U) {
      mrc = C_ABSTRACT_HTTP_ERR_ACCES;
    } else if (b[1] == 0x03U || b[1] == 0x04U) {
      mrc = C_ABSTRACT_HTTP_ERR_HOSTUNREACH;
    } else if (b[1] == 0x05U) {
      mrc = C_ABSTRACT_HTTP_ERR_CONNREFUSED;
    }
    return cah_libuv_finish(state, mrc);
  }
  {
    size_t need_len;
    if (b[3] == 0x01U) {
      need_len = 10U;
    } else if (b[3] == 0x04U) {
      need_len = 22U;
    } else if (b[3] == 0x03U) {
      if (state->res_len < 5U) {
        return C_ABSTRACT_HTTP_SUCCESS;
      }
      need_len = 7U + (size_t)b[4];
    } else {
      return cah_libuv_finish(state, C_ABSTRACT_HTTP_ERR_IO);
    }
    if (state->res_len < need_len) {
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    state->res_len =
        math_uv_socks5_consume(state->res_buf, state->res_len, need_len);
    state->socks_phase = 0;
    return cah_uv_write_bytes(state, state->req_buf, state->req_len);
  }
}

NO_DISCARD c_abstract_http_error_t cah_uv_parse_url(const char *url,
                                                    char **host, int *port,
                                                    char **path) {
  const char *p;
  const char *host_start;
  const char *port_start;
  const char *path_start;
  size_t host_len;
  char *_ast_strdup = NULL;

  if (!url || !host || !port || !path) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  if (strncmp(url, "http://", 7) == 0) {
    p = url + 7;
    *port = 80;
  } else if (strncmp(url, "https://", 8) == 0) {
    p = url + 8;
    *port = 443;
  } else {
    p = url;
    *port = 80;
  }

  host_start = p;
  path_start = strchr(p, '/');
  port_start = strchr(p, ':');

  if (path_start) {
    if (port_start) {
      if (port_start > path_start) {
        port_start = NULL;
      }
    }
  }

  if (port_start) {
    host_len = (size_t)(port_start - host_start);
    *port = atoi(port_start + 1);
  } else if (path_start) {
    host_len = (size_t)(path_start - host_start);
  } else {
    host_len = strlen(host_start);
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libuv_req_buf_alloc_fail == 2) {
    *host = NULL;
  } else
#endif
  {
    *host = (char *)malloc(host_len + 1);
  }
  if (!*host) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  strncpy_s(*host, host_len + 1, host_start, host_len);
#else
  strncpy(*host, host_start, host_len);
#endif
  (*host)[host_len] = '\0';

  if (path_start) {
    c_abstract_http_error_t dup_rc;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libuv_req_buf_alloc_fail == 3) {
      dup_rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    } else
#endif
    {
      dup_rc = c_abstract_http_strdup(path_start, &_ast_strdup);
    }
    if (dup_rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(*host);
      *host = NULL;
      return dup_rc;
    }
    *path = _ast_strdup;
  } else {
    c_abstract_http_error_t dup_rc;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libuv_req_buf_alloc_fail == 4) {
      dup_rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    } else
#endif
    {
      dup_rc = c_abstract_http_strdup("/", &_ast_strdup);
    }
    if (dup_rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(*host);
      *host = NULL;
      return dup_rc;
    }
    *path = _ast_strdup;
  }

  return C_ABSTRACT_HTTP_SUCCESS;
}

/* @brief Maximum automatic HTTP redirect hops in libuv backend */
/* Maximum automatic HTTP 3xx redirect hops (see LIBUV_MAX_REDIRECTS). */

/* Compare two optional C strings for exact equality (NULL == NULL). */
int math_cah_uv_opt_streq(const char *a, const char *b) {
  if (!a && !b) {
    return 1;
  }
  if (!a || !b) {
    return 0;
  }
  return strcmp(a, b) == 0 ? 1 : 0;
}

/*
 * @brief Parse `proxy_url` into dial host, port, and SOCKS5 mode.
 * @param proxy_url Configured proxy URL (`http://`, `socks5://`, `socks5h://`,
 * or bare `host[:port]`).
 * @param out_host Newly allocated proxy hostname.
 * @param out_port Output proxy TCP port.
 * @param out_socks_mode 0 for HTTP proxy, 1 for socks5://, 2 for socks5h://.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_uv_parse_proxy_url(const char *proxy_url,
                                                          char **out_host,
                                                          int *out_port,
                                                          int *out_socks_mode) {
  const char *p = proxy_url;
  const char *colon;
  const char *slash;
  size_t hlen;
  int def_port = 8080;
  char *h;

  *out_host = NULL;
  *out_socks_mode = 0;
  if (strncmp(p, "socks5://", 9) == 0) {
    *out_socks_mode = 1;
    def_port = 1080;
    p += 9;
  } else if (strncmp(p, "socks5h://", 10) == 0) {
    *out_socks_mode = 2;
    def_port = 1080;
    p += 10;
  } else if (strncmp(p, "http://", 7) == 0) {
    p += 7;
  }
  slash = strchr(p, '/');
  colon = strchr(p, ':');
  if (colon && (!slash || colon < slash)) {
    int prt = atoi(colon + 1);
    if (prt <= 0 || prt > 65535) {
      return C_ABSTRACT_HTTP_ERR_INVAL;
    }
    *out_port = prt;
    hlen = (size_t)(colon - p);
  } else {
    *out_port = def_port;
    hlen = slash ? (size_t)(slash - p) : strlen(p);
  }
  if (hlen == 0U) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  h = (char *)malloc(hlen + 1U);
  if (!h) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memcpy(h, p, hlen);
  h[hlen] = '\0';
  *out_host = h;
  return C_ABSTRACT_HTTP_SUCCESS;
}
