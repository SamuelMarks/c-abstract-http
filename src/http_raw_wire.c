/**
 * @file http_raw_wire.c
 * @brief Raw HTTP/1.1 wire request builder, chunked/wire response parser,
 * HTTP CONNECT proxy tunnel, and RFC 1928/1929 SOCKS5 handshake.
 */

/* clang-format off */
#include "http_raw_wire.h"
/* clang-format on */

/** @brief Non-empty translation unit anchor typedef */
typedef int cah_http_raw_wire_tu_guard_t;

#if !defined(CAH_DOS_NO_WATT32)
/**
 * @brief Build Basic Proxy-Authorization header line ("Proxy-Authorization:
 * Basic ...").
 * @param user Proxy username.
 * @param pass Optional proxy password.
 * @param out_line Newly allocated header line.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
raw_build_proxy_auth_line(const char *user, const char *pass, char **out_line) {
  const char *pw = pass ? pass : "";
  size_t ulen = strlen(user);
  size_t plen = strlen(pw);
  char *creds;
  char *b64 = NULL;
  size_t b64_len = 0;
  char *line;
  size_t prefix_len = strlen("Proxy-Authorization: Basic ");
  c_abstract_http_error_t rc;

  creds = (char *)malloc(ulen + 1 + plen + 1);
  if (!creds) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memcpy(creds, user, ulen);
  creds[ulen] = ':';
  memcpy(creds + ulen + 1, pw, plen);
  creds[ulen + 1 + plen] = '\0';

  rc = base64_encode((const unsigned char *)creds, ulen + 1 + plen, &b64,
                     &b64_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(creds);
    return rc;
  }
  free(creds);

  line = (char *)malloc(prefix_len + b64_len + 3);
  if (!line) {
    free(b64);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memcpy(line, "Proxy-Authorization: Basic ", prefix_len);
  memcpy(line + prefix_len, b64, b64_len);
  memcpy(line + prefix_len + b64_len, "\r\n", 3);
  free(b64);
  *out_line = line;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Ensure growable char buffer has capacity for additional bytes.
 * @param buf In/out heap buffer pointer.
 * @param cap In/out capacity.
 * @param used Current used byte count.
 * @param add Additional bytes needed (excluding NUL).
 * @param fail_mode `g_mock_raw_realloc_fail` mode value to match (1 or 2).
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
raw_ensure_req_cap(char **buf, size_t *cap, size_t used, size_t add,
                   int fail_mode) {
  char *new_buf;
  size_t new_cap;
  (void)fail_mode;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_realloc_fail >= 10 && --g_mock_raw_realloc_fail == 9) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
#endif
  if (used + add < *cap) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  new_cap = *cap * 2;
  if (new_cap <= used + add) {
    new_cap = used + add + 1;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_realloc_fail == fail_mode)
    new_buf = NULL;
  else
#endif
    new_buf = (char *)realloc(*buf, new_cap);
  if (!new_buf) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  *buf = new_buf;
  *cap = new_cap;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Serialize HTTP/1.x request start-line, headers, and static body.
 * @param c Raw transport context (may be NULL).
 * @param req Effective HTTP request.
 * @param host Origin host string.
 * @param path Origin path string.
 * @param use_proxy_abs_uri Non-zero when sending HTTP over an explicit HTTP
 * proxy.
 * @param out_buf Newly allocated serialized wire buffer.
 * @param out_len Output byte length of @p out_buf.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_build_wire_request(
    const struct RawCtx *c, const struct HttpRequest *req, const char *host,
    const char *path, int use_proxy_abs_uri, char **out_buf, size_t *out_len) {
  size_t req_cap = 1024;
  size_t req_len = 0;
  char *request_buf = NULL;
  char *pauth = NULL;
  const char *method_str = NULL;
  const char *target = use_proxy_abs_uri ? req->url : path;
  const char *ver_str = "HTTP/1.1";
  const char *conn_hdr = "Connection: close\r\n";
  int has_ua = 0;
  int has_cl = 0;
  int has_conn = 0;
  size_t i = 0;
  size_t start_need = 0;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  *out_buf = NULL;
  *out_len = 0;

  rc = cah_raw_method_str(req->method, &method_str);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (c && (c->config.version_mask & (unsigned int)HTTP_VERSION_1_0) &&
      !(c->config.version_mask & (unsigned int)HTTP_VERSION_1_1)) {
    ver_str = "HTTP/1.0";
  } else if (c && c->config.keep_alive_enabled) {
    conn_hdr = "Connection: keep-alive\r\n";
  }

  for (i = 0; i < req->headers.count; ++i) {
    if (math_cah_raw_strcasecmp(req->headers.headers[i].key, "Connection") ==
        0) {
      has_conn = 1;
      break;
    }
  }
  if (has_conn) {
    conn_hdr = "";
  }

  start_need = strlen(method_str) + strlen(target) + strlen(host) + 80;
  if (start_need >= req_cap) {
    req_cap = start_need * 2;
  }
  request_buf = (char *)malloc(req_cap);
  if (!request_buf) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(request_buf, req_cap, "%s %s %s\r\nHost: %s\r\n%s", method_str,
            target, ver_str, host, conn_hdr);
#else
  c89stringutils_snprintf(request_buf, req_cap, "%s %s %s\r\nHost: %s\r\n%s",
                          method_str, target, ver_str, host, conn_hdr);
#endif
  req_len = strlen(request_buf);

  for (i = 0; i < req->headers.count; ++i) {
    size_t line_len = strlen(req->headers.headers[i].key) +
                      strlen(req->headers.headers[i].value) + 4;
    if (math_cah_raw_strcasecmp(req->headers.headers[i].key, "User-Agent") ==
        0) {
      has_ua = 1;
    }
    if (math_cah_raw_strcasecmp(req->headers.headers[i].key,
                                "Content-Length") == 0) {
      has_cl = 1;
    }
    rc = raw_ensure_req_cap(&request_buf, &req_cap, req_len, line_len, 1);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
    sprintf_s(request_buf + req_len, req_cap - req_len, "%s: %s\r\n",
              req->headers.headers[i].key, req->headers.headers[i].value);
#else
    c89stringutils_snprintf(request_buf + req_len, req_cap - req_len,
                            "%s: %s\r\n", req->headers.headers[i].key,
                            req->headers.headers[i].value);
#endif
    req_len += strlen(request_buf + req_len);
  }

  if (!has_ua && c && c->config.user_agent) {
    size_t ua_len = strlen(c->config.user_agent) + 14;
    rc = raw_ensure_req_cap(&request_buf, &req_cap, req_len, ua_len, 1);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
    sprintf_s(request_buf + req_len, req_cap - req_len, "User-Agent: %s\r\n",
              c->config.user_agent);
#else
    c89stringutils_snprintf(request_buf + req_len, req_cap - req_len,
                            "User-Agent: %s\r\n", c->config.user_agent);
#endif
    req_len += strlen(request_buf + req_len);
  }

  if (use_proxy_abs_uri && c && c->config.proxy_username) {
    size_t palen;
    rc = raw_build_proxy_auth_line(c->config.proxy_username,
                                   c->config.proxy_password, &pauth);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    palen = strlen(pauth);
    rc = raw_ensure_req_cap(&request_buf, &req_cap, req_len, palen, 1);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    memcpy(request_buf + req_len, pauth, palen + 1);
    req_len += palen;
    free(pauth);
    pauth = NULL;
  }

  if (req->read_chunk) {
    char shdr[80];
    int use_chunked = (req->expected_body_len == 0 && !has_cl);
    if (req->expected_body_len > 0 && !has_cl) {
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
      sprintf_s(shdr, sizeof(shdr), "Content-Length: %lu\r\n\r\n",
                (unsigned long)req->expected_body_len);
#else
      c89stringutils_snprintf(shdr, sizeof(shdr), "Content-Length: %lu\r\n\r\n",
                              (unsigned long)req->expected_body_len);
#endif
    } else if (use_chunked) {
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
      strcpy_s(shdr, sizeof(shdr), "Transfer-Encoding: chunked\r\n\r\n");
#else
      strcpy(shdr, "Transfer-Encoding: chunked\r\n\r\n");
#endif
    } else {
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
      strcpy_s(shdr, sizeof(shdr), "\r\n");
#else
      strcpy(shdr, "\r\n");
#endif
    }
    rc = raw_ensure_req_cap(&request_buf, &req_cap, req_len, strlen(shdr), 2);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    memcpy(request_buf + req_len, shdr, strlen(shdr));
    req_len += strlen(shdr);

    for (;;) {
      char chunk[4096];
      size_t nread = 0;
      rc = req->read_chunk(req->read_chunk_user_data, chunk, sizeof(chunk),
                           &nread);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      if (nread == 0) {
        if (use_chunked) {
          rc = raw_ensure_req_cap(&request_buf, &req_cap, req_len, 5, 2);
          if (rc != C_ABSTRACT_HTTP_SUCCESS) {
            goto cleanup;
          }
          memcpy(request_buf + req_len, "0\r\n\r\n", 5);
          req_len += 5;
        }
        break;
      }
      if (use_chunked) {
        char chdr[32];
        size_t chlen;
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
        sprintf_s(chdr, sizeof(chdr), "%lx\r\n", (unsigned long)nread);
#else
        c89stringutils_snprintf(chdr, sizeof(chdr), "%lx\r\n",
                                (unsigned long)nread);
#endif
        chlen = strlen(chdr);
        rc = raw_ensure_req_cap(&request_buf, &req_cap, req_len,
                                chlen + nread + 2, 2);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          goto cleanup;
        }
        memcpy(request_buf + req_len, chdr, chlen);
        req_len += chlen;
        memcpy(request_buf + req_len, chunk, nread);
        req_len += nread;
        memcpy(request_buf + req_len, "\r\n", 2);
        req_len += 2;
      } else {
        rc = raw_ensure_req_cap(&request_buf, &req_cap, req_len, nread, 2);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          goto cleanup;
        }
        memcpy(request_buf + req_len, chunk, nread);
        req_len += nread;
      }
    }
  } else if (req->body && req->body_len > 0) {
    char len_buf[64];
    if (!has_cl) {
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
      sprintf_s(len_buf, sizeof(len_buf), "Content-Length: %lu\r\n\r\n",
                (unsigned long)req->body_len);
#else
      c89stringutils_snprintf(len_buf, sizeof(len_buf),
                              "Content-Length: %lu\r\n\r\n",
                              (unsigned long)req->body_len);
#endif
    } else {
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
      strcpy_s(len_buf, sizeof(len_buf), "\r\n");
#else
      strcpy(len_buf, "\r\n");
#endif
    }
    rc = raw_ensure_req_cap(&request_buf, &req_cap, req_len,
                            strlen(len_buf) + req->body_len, 2);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    memcpy(request_buf + req_len, len_buf, strlen(len_buf));
    req_len += strlen(len_buf);
    memcpy(request_buf + req_len, req->body, req->body_len);
    req_len += req->body_len;
  } else {
    rc = raw_ensure_req_cap(&request_buf, &req_cap, req_len, 2, 2);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    memcpy(request_buf + req_len, "\r\n", 3);
    req_len += 2;
  }

  *out_buf = request_buf;
  *out_len = req_len;
  request_buf = NULL;
  rc = C_ABSTRACT_HTTP_SUCCESS;

cleanup:
  free(pauth);
  free(request_buf);
  return rc;
}

/*
 * @brief Write all bytes over either an active TLS session or raw TCP socket.
 * @param sock Connected socket descriptor.
 * @param tls_hooks Active TLS hooks (NULL for plaintext TCP).
 * @param tls_sess Active TLS session (NULL for plaintext TCP).
 * @param buf Source byte buffer.
 * @param len Byte count to write.
 * @param timeout_ms Write poll timeout in milliseconds.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_io_write_all(
    raw_socket_t sock, const struct HttpRawTlsHooks *tls_hooks, void *tls_sess,
    const char *buf, size_t len, long timeout_ms) {
  const char *p = buf;
  size_t rem = len;
  c_abstract_http_error_t rc;

  while (rem > 0) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_raw_send_fail == 1) {
      return C_ABSTRACT_HTTP_ERR_IO;
    }
    if (g_mock_raw_send_fail >= 10) {
      if (g_mock_raw_send_fail == 10) {
        g_mock_raw_send_fail = 0;
        return C_ABSTRACT_HTTP_ERR_IO;
      }
      g_mock_raw_send_fail--;
    }
#endif
    if (tls_hooks && tls_sess) {
      size_t nw = 0;
      int want = 0;
      rc = tls_hooks->write(tls_sess, p, rem, &nw, &want);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        return rc;
      }
      if (want != 0) {
        rc = cah_raw_wait_socket(sock, want, timeout_ms);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          return rc;
        }
        continue;
      }
      if (nw == 0) {
        return C_ABSTRACT_HTTP_ERR_IO;
      }
      p += nw;
      rem -= nw;
    } else {
      long s_rc;
#if defined(_WIN32)
      s_rc = (long)send(sock, p, (int)rem, 0);
#elif defined(MSG_NOSIGNAL)
      s_rc = (long)send(sock, p, rem, MSG_NOSIGNAL);
#else
      s_rc = (long)send(sock, p, rem, 0);
#endif
      if (s_rc <= 0) {
        return C_ABSTRACT_HTTP_ERR_IO;
      }
      p += (size_t)s_rc;
      rem -= (size_t)s_rc;
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Parse hexadecimal digit value or -1 if invalid.
 * @param c Input character.
 * @return 0..15 or -1.
 */
static int math_raw_hex_val(char c) {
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
 * @brief Check whether a buffered HTTP/1.x response has reached complete
 * framing.
 * @param buf Accumulated raw wire response buffer (NUL-terminated).
 * @param len Byte length of @p buf.
 * @param req_method Originating HTTP request method.
 * @return 1 if message framing is complete, 0 if more bytes are needed.
 */
int math_cah_raw_response_complete(const char *buf, size_t len,
                                   enum HttpMethod req_method) {
  const char *hdr_end;
  size_t hdr_len;
  const char *line;
  int status_code = 200;
  int is_chunked = 0;
  long content_len = -1L;

  hdr_end = strstr(buf, "\r\n\r\n");
  if (!hdr_end) {
    return 0;
  }
  hdr_len = (size_t)(hdr_end - buf) + 4;
  if (strncmp(buf, "HTTP/1.", 7) == 0) {
    status_code = atoi(buf + 9);
  }
  if (req_method == HTTP_HEAD || status_code == 204 || status_code == 304) {
    return 1;
  }

  line = buf;
  while (line < hdr_end && !(line[0] == '\r' && line[1] == '\n')) {
    line++;
  }
  while (line < hdr_end) {
    const char *ls = line + 2;
    const char *le = ls;
    const char *colon;
    while (le < hdr_end + 2 && !(le[0] == '\r' && le[1] == '\n')) {
      le++;
    }
    colon = (const char *)memchr(ls, ':', (size_t)(le - ls));
    if (colon) {
      size_t klen = (size_t)(colon - ls);
      const char *vs = colon + 1;
      while (vs < le && (*vs == ' ' || *vs == '\t')) {
        vs++;
      }
      if (klen == 17 && strncmp(ls, "Transfer-Encoding", 17) == 0) {
        is_chunked = math_cah_raw_strcasestr_has(vs, "chunked");
      } else if (klen == 17) {
        char ktmp[18];
        memcpy(ktmp, ls, 17);
        ktmp[17] = '\0';
        if (math_cah_raw_strcasecmp(ktmp, "transfer-encoding") == 0) {
          is_chunked = math_cah_raw_strcasestr_has(vs, "chunked");
        }
      } else if (klen == 14) {
        char ktmp[15];
        memcpy(ktmp, ls, 14);
        ktmp[14] = '\0';
        if (math_cah_raw_strcasecmp(ktmp, "content-length") == 0) {
          content_len = atol(vs);
        }
      }
    }
    line = le;
  }

  if (is_chunked) {
    size_t off = hdr_len;
    while (off < len) {
      size_t csz = 0;
      int saw_hex = 0;
      while (off < len && buf[off] != '\r' && buf[off] != ';') {
        int hv = math_raw_hex_val(buf[off]);
        if (hv < 0) {
          return 1;
        }
        csz = (csz << 4) + (size_t)hv;
        saw_hex = 1;
        off++;
      }
      if (!saw_hex) {
        return 1;
      }
      while (off < len && buf[off] != '\r') {
        off++;
      }
      if (off + 2 > len || buf[off] != '\r' || buf[off + 1] != '\n') {
        return 0;
      }
      off += 2;
      if (csz == 0) {
        if (off + 2 <= len && buf[off] == '\r' && buf[off + 1] == '\n') {
          return 1;
        }
        if (strstr(buf + off, "\r\n\r\n") != NULL) {
          return 1;
        }
        return 0;
      }
      if (off + csz + 2 > len) {
        return 0;
      }
      off += csz + 2;
    }
    return 0;
  }

  if (content_len >= 0) {
    return (len - hdr_len) >= (size_t)content_len ? 1 : 0;
  }
  return 0;
}

/*
 * @brief Decode an RFC 9112 chunked HTTP response body into `res` or
 * `on_chunk`.
 * @param src Encoded chunked payload starting immediately after CRLFCRLF.
 * @param src_len Byte length of @p src.
 * @param req Originating request (for optional `on_chunk`).
 * @param res Output response structure.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_decode_chunked_body(
    const char *src, size_t src_len, const struct HttpRequest *req,
    struct HttpResponse *res) {
  size_t off = 0;
  char *out = NULL;
  size_t out_len = 0;
  size_t out_cap = 0;
  c_abstract_http_error_t rc;

  while (off < src_len) {
    size_t chunk_sz = 0;
    int saw_digit = 0;

    while (off < src_len && src[off] != '\r' && src[off] != ';') {
      int hv = math_raw_hex_val(src[off]);
      if (hv < 0) {
        free(out);
        return C_ABSTRACT_HTTP_ERR_IO;
      }
      chunk_sz = (chunk_sz << 4) + (size_t)hv;
      saw_digit = 1;
      off++;
    }
    if (!saw_digit) {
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

    if (chunk_sz == 0) {
      if (out) {
        out[out_len] = '\0';
        res->body = out;
        res->body_len = out_len;
      }
      return C_ABSTRACT_HTTP_SUCCESS;
    }

    if (off + chunk_sz + 2 > src_len || src[off + chunk_sz] != '\r' ||
        src[off + chunk_sz + 1] != '\n') {
      free(out);
      return C_ABSTRACT_HTTP_ERR_IO;
    }

    if (req->on_chunk) {
      rc = req->on_chunk(req->on_chunk_user_data, src + off, chunk_sz);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        free(out);
        return rc;
      }
    } else {
      if (out_len + chunk_sz + 1 > out_cap) {
        char *nb;
        size_t ncap = out_cap == 0 ? (chunk_sz + 64) : (out_cap * 2);
        if (ncap < out_len + chunk_sz + 1) {
          ncap = out_len + chunk_sz + 1;
        }
        nb = (char *)realloc(out, ncap);
        if (!nb) {
          free(out);
          return C_ABSTRACT_HTTP_ERR_NOMEM;
        }
        out = nb;
        out_cap = ncap;
      }
      memcpy(out + out_len, src + off, chunk_sz);
      out_len += chunk_sz;
    }
    off += chunk_sz + 2;
  }

  free(out);
  return C_ABSTRACT_HTTP_ERR_IO;
}

/*
 * @brief Parse raw wire HTTP/1.x response buffer into `struct HttpResponse`.
 * @param body Mutable raw wire buffer (`body[body_len] == 0`).
 * @param body_len Total received wire bytes.
 * @param req Originating request (for `on_chunk` delivery).
 * @param res Initialized target response structure.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_parse_wire_response(
    char *body, size_t body_len, const struct HttpRequest *req,
    struct HttpResponse *res) {
  char *header_end;
  c_abstract_http_error_t rc;

  if (body_len == 0) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  body[body_len] = '\0';
  header_end = strstr(body, "\r\n\r\n");
  if (header_end) {
    char *p_nl;
    size_t header_len = (size_t)(header_end - body) + 4;
    size_t actual_body_len = body_len - header_len;
    int is_chunked = 0;

    if (strncmp(body, "HTTP/1.", 7) == 0) {
      res->status_code = atoi(body + 9);
    } else {
      res->status_code = 200;
    }

    p_nl = strstr(body, "\r\n");
    if (p_nl < header_end) {
      p_nl += 2;
      while (p_nl < header_end) {
        char *colon;
        char *next_nl = strstr(p_nl, "\r\n");
        colon = strchr(p_nl, ':');
        if (colon && colon < next_nl) {
          char *vstart = colon + 1;
          *colon = '\0';
          *next_nl = '\0';
          while (*vstart == ' ' || *vstart == '\t') {
            vstart++;
          }
          if (math_cah_raw_strcasecmp(p_nl, "Transfer-Encoding") == 0 &&
              math_cah_raw_strcasestr_has(vstart, "chunked")) {
            is_chunked = 1;
          }
          rc = cah_raw_headers_add_checked(&res->headers, p_nl, vstart);
          if (rc != C_ABSTRACT_HTTP_SUCCESS) {
            return rc;
          }
        }
        p_nl = next_nl + 2;
      }
    }

    if (is_chunked) {
      return cah_raw_decode_chunked_body(body + header_len, actual_body_len,
                                         req, res);
    }
    if (actual_body_len > 0) {
      if (req->on_chunk) {
        return req->on_chunk(req->on_chunk_user_data, body + header_len,
                             actual_body_len);
      } else {
        char *real_body;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
        if (g_mock_raw_realloc_fail == 6)
          real_body = NULL;
        else
#endif
          real_body = (char *)malloc(actual_body_len + 1);
        if (real_body) {
          memcpy(real_body, body + header_len, actual_body_len);
          real_body[actual_body_len] = '\0';
          res->body = real_body;
          res->body_len = actual_body_len;
        }
      }
    }
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  res->status_code = 200;
  if (req->on_chunk) {
    return req->on_chunk(req->on_chunk_user_data, body, body_len);
  }
  {
    char *real_body;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_raw_realloc_fail == 7)
      real_body = NULL;
    else
#endif
      real_body = (char *)malloc(body_len + 1);
    if (real_body) {
      memcpy(real_body, body, body_len);
      real_body[body_len] = '\0';
      res->body = real_body;
      res->body_len = body_len;
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Perform HTTP CONNECT proxy tunnel handshake on a connected TCP socket.
 * @param c Raw transport context.
 * @param sock Connected proxy socket.
 * @param host Origin hostname.
 * @param port Origin TCP port.
 * @return C_ABSTRACT_HTTP_SUCCESS on HTTP 200 tunnel establishment, or error.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_proxy_connect_tunnel(
    const struct RawCtx *c, raw_socket_t sock, const char *host, int port) {
  char *pauth = NULL;
  char req_line[512];
  char resp_buf[1024];
  size_t rlen = 0;
  long w_to = math_cah_raw_timeout_ms(c, c ? c->config.write_timeout_ms : 0);
  long r_to = math_cah_raw_timeout_ms(c, c ? c->config.read_timeout_ms : 0);
  c_abstract_http_error_t rc;

  if (c && c->config.proxy_username) {
    rc = raw_build_proxy_auth_line(c->config.proxy_username,
                                   c->config.proxy_password, &pauth);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(req_line, sizeof(req_line),
            "CONNECT %s:%d HTTP/1.1\r\nHost: %s:%d\r\n%s\r\n", host, port, host,
            port, pauth ? pauth : "");
#else
  c89stringutils_snprintf(req_line, sizeof(req_line),
                          "CONNECT %s:%d HTTP/1.1\r\nHost: %s:%d\r\n%s\r\n",
                          host, port, host, port, pauth ? pauth : "");
#endif
  free(pauth);

  rc = cah_raw_io_write_all(sock, NULL, NULL, req_line, strlen(req_line), w_to);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  while (rlen + 1 < sizeof(resp_buf)) {
    int nr;
    rc = cah_raw_wait_socket(sock, 1, r_to);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
#if defined(_WIN32)
    nr =
        (int)recv(sock, resp_buf + rlen, (int)(sizeof(resp_buf) - 1 - rlen), 0);
#else
    nr = (int)recv(sock, resp_buf + rlen, sizeof(resp_buf) - 1 - rlen, 0);
#endif
    if (nr <= 0) {
      return C_ABSTRACT_HTTP_ERR_IO;
    }
    rlen += (size_t)nr;
    resp_buf[rlen] = '\0';
    if (strstr(resp_buf, "\r\n\r\n") != NULL) {
      if (strncmp(resp_buf, "HTTP/1.", 7) == 0 && atoi(resp_buf + 9) == 200) {
        return C_ABSTRACT_HTTP_SUCCESS;
      }
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
  }
  return C_ABSTRACT_HTTP_ERR_IO;
}

/*
 * @brief Parse `http://`, `socks5://`, or `socks5h://` proxy URL into host,
 * port, and SOCKS5 mode.
 * @param proxy_url Proxy URL string.
 * @param out_host Allocated proxy hostname string.
 * @param out_port Parsed proxy TCP port (`80` default for HTTP, `1080` for
 * SOCKS5).
 * @param out_socks_mode `0` for HTTP proxy, `1` for `socks5://` (local DNS),
 * `2` for `socks5h://` (remote SOCKS5 domain resolution).
 * @return C_ABSTRACT_HTTP_SUCCESS, C_ABSTRACT_HTTP_ERR_INVAL, or
 * C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD c_abstract_http_error_t
cah_raw_parse_proxy_url(const char *proxy_url, char **out_host, int *out_port,
                        int *out_socks_mode) {
  const char *p;
  const char *port_start;
  const char *path_start;
  size_t host_len;

  *out_socks_mode = 0;
  if (strncmp(proxy_url, "http://", 7) == 0) {
    p = proxy_url + 7;
    *out_port = 80;
  } else if (strncmp(proxy_url, "socks5://", 9) == 0) {
    p = proxy_url + 9;
    *out_port = 1080;
    *out_socks_mode = 1;
  } else if (strncmp(proxy_url, "socks5h://", 10) == 0) {
    p = proxy_url + 10;
    *out_port = 1080;
    *out_socks_mode = 2;
  } else {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  port_start = strchr(p, ':');
  path_start = strchr(p, '/');
  if (path_start && port_start && port_start > path_start) {
    port_start = NULL;
  }
  if (port_start) {
    long parsed_port;
    host_len = (size_t)(port_start - p);
    parsed_port = strtol(port_start + 1, NULL, 10);
    if (parsed_port <= 0L || parsed_port > 65535L) {
      return C_ABSTRACT_HTTP_ERR_INVAL;
    }
    *out_port = (int)parsed_port;
  } else if (path_start) {
    host_len = (size_t)(path_start - p);
  } else {
    host_len = strlen(p);
  }
  if (host_len == 0) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *out_host = (char *)malloc(host_len + 1);
  if (!*out_host) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memcpy(*out_host, p, host_len);
  (*out_host)[host_len] = '\0';
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Read an exact number of raw socket bytes with read timeout polling.
 * @param sock Connected socket handle.
 * @param buf Destination buffer.
 * @param len Exact byte count to read.
 * @param r_to Read timeout in milliseconds.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD static c_abstract_http_error_t raw_io_read_exact(raw_socket_t sock,
                                                            unsigned char *buf,
                                                            size_t len,
                                                            long r_to) {
  size_t off = 0;
  c_abstract_http_error_t rc;
  while (off < len) {
    int nr;
    rc = cah_raw_wait_socket(sock, 1, r_to);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
#if defined(_WIN32)
    nr = (int)recv(sock, (char *)(buf + off), (int)(len - off), 0);
#else
    nr = (int)recv(sock, (char *)(buf + off), len - off, 0);
#endif
    if (nr <= 0) {
      return C_ABSTRACT_HTTP_ERR_IO;
    }
    off += (size_t)nr;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Perform RFC 1928 SOCKS5 (and optional RFC 1929 username/password)
 * `CONNECT` tunnel handshake.
 * @param c Raw transport context (may be NULL).
 * @param sock Connected proxy socket.
 * @param host Target origin hostname.
 * @param port Target origin TCP port.
 * @param remote_dns Non-zero (`socks5h://`) to transmit domain `ATYP=0x03`,
 * zero (`socks5://`) to resolve locally to IPv4 `ATYP=0x01`.
 * @return C_ABSTRACT_HTTP_SUCCESS or mapped error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_raw_socks5_handshake(const struct RawCtx *c, raw_socket_t sock,
                         const char *host, int port, int remote_dns) {
  long w_to = math_cah_raw_timeout_ms(c, c ? c->config.write_timeout_ms : 0);
  long r_to = math_cah_raw_timeout_ms(c, c ? c->config.read_timeout_ms : 0);
  unsigned char greet[4];
  size_t greet_len;
  unsigned char method_rep[2];
  unsigned char req_pkt[264];
  size_t pkt_len;
  unsigned char rep_hdr[4];
  unsigned char drain_buf[260];
  size_t drain_len;
  c_abstract_http_error_t rc;

  if (c && c->config.proxy_username) {
    greet[0] = 0x05U;
    greet[1] = 0x02U;
    greet[2] = 0x00U;
    greet[3] = 0x02U;
    greet_len = 4U;
  } else {
    greet[0] = 0x05U;
    greet[1] = 0x01U;
    greet[2] = 0x00U;
    greet_len = 3U;
  }

  rc = cah_raw_io_write_all(sock, NULL, NULL, (const char *)greet, greet_len,
                            w_to);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = raw_io_read_exact(sock, method_rep, 2U, r_to);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  if (method_rep[0] != 0x05U) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  if (method_rep[1] == 0x02U) {
    const char *usr;
    const char *pwd;
    size_t ulen;
    size_t plen;
    unsigned char auth_pkt[516];
    unsigned char auth_rep[2];
    if (!c || !c->config.proxy_username) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    usr = c->config.proxy_username;
    pwd = c->config.proxy_password ? c->config.proxy_password : "";
    ulen = strlen(usr);
    plen = strlen(pwd);
    if (ulen == 0U || ulen > 255U || plen > 255U) {
      return C_ABSTRACT_HTTP_ERR_INVAL;
    }
    auth_pkt[0] = 0x01U;
    auth_pkt[1] = (unsigned char)ulen;
    memcpy(auth_pkt + 2, usr, ulen);
    auth_pkt[2 + ulen] = (unsigned char)plen;
    if (plen > 0U) {
      memcpy(auth_pkt + 3 + ulen, pwd, plen);
    }
    rc = cah_raw_io_write_all(sock, NULL, NULL, (const char *)auth_pkt,
                              3U + ulen + plen, w_to);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    rc = raw_io_read_exact(sock, auth_rep, 2U, r_to);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    if (auth_rep[0] != 0x01U || auth_rep[1] != 0x00U) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
  } else if (method_rep[1] != 0x00U) {
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }

  req_pkt[0] = 0x05U;
  req_pkt[1] = 0x01U;
  req_pkt[2] = 0x00U;
  if (remote_dns) {
    size_t hlen = strlen(host);
    if (hlen > 255U) {
      return C_ABSTRACT_HTTP_ERR_INVAL;
    }
    req_pkt[3] = 0x03U;
    req_pkt[4] = (unsigned char)hlen;
    memcpy(req_pkt + 5, host, hlen);
    req_pkt[5 + hlen] = (unsigned char)((port >> 8) & 0xFF);
    req_pkt[6 + hlen] = (unsigned char)(port & 0xFF);
    pkt_len = 7U + hlen;
  } else {
    struct sockaddr_in dst_addr;
    rc = cah_raw_resolve_addr(host, port, &dst_addr);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    req_pkt[3] = 0x01U;
    memcpy(req_pkt + 4, &dst_addr.sin_addr, 4U);
    req_pkt[8] = (unsigned char)((port >> 8) & 0xFF);
    req_pkt[9] = (unsigned char)(port & 0xFF);
    pkt_len = 10U;
  }

  rc = cah_raw_io_write_all(sock, NULL, NULL, (const char *)req_pkt, pkt_len,
                            w_to);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = raw_io_read_exact(sock, rep_hdr, 4U, r_to);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  if (rep_hdr[0] != 0x05U) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  if (rep_hdr[1] != 0x00U) {
    if (rep_hdr[1] == 0x02U) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    if (rep_hdr[1] == 0x03U || rep_hdr[1] == 0x04U) {
      return C_ABSTRACT_HTTP_ERR_HOSTUNREACH;
    }
    if (rep_hdr[1] == 0x05U) {
      return C_ABSTRACT_HTTP_ERR_CONNREFUSED;
    }
    return C_ABSTRACT_HTTP_ERR_IO;
  }

  if (rep_hdr[3] == 0x01U) {
    drain_len = 6U;
  } else if (rep_hdr[3] == 0x04U) {
    drain_len = 18U;
  } else if (rep_hdr[3] == 0x03U) {
    unsigned char dlen_b = 0;
    rc = raw_io_read_exact(sock, &dlen_b, 1U, r_to);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    drain_len = (size_t)dlen_b + 2U;
  } else {
    return C_ABSTRACT_HTTP_ERR_IO;
  }

  return raw_io_read_exact(sock, drain_buf, drain_len, r_to);
}

#endif /* !defined(CAH_DOS_NO_WATT32) */
