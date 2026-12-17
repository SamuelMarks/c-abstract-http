/**
 * @file http_raw.c
 * @brief Raw BSD/Winsock2 HTTP/1.1 transport context lifecycle, configuration,
 * URL parsing, and low-level socket/DNS utilities.
 */

/* clang-format off */
#include "http_raw_internal.h"
/* clang-format on */

/** @brief Initialize global raw socket state */
NO_DISCARD c_abstract_http_error_t http_raw_global_init(void) {
#if defined(_WIN32)
  WSADATA wsaData;
  if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#elif defined(C_ABSTRACT_HTTP_DOS_WATT32)
  if (sock_init() != 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Clean up global raw socket state */
NO_DISCARD c_abstract_http_error_t http_raw_global_cleanup(void) {
#if defined(_WIN32)
  WSACleanup();
#endif
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
http_raw_context_init(struct HttpTransportContext **ctx) {
  struct RawCtx *c;
  c_abstract_http_error_t rc;
  LOG_DEBUG("http_raw_context_init: Entering");
  if (!ctx) {
    LOG_DEBUG("http_raw_context_init: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  c = (struct RawCtx *)calloc(1, sizeof(struct RawCtx));
  if (!c) {
    LOG_DEBUG("http_raw_context_init: Error ENOMEM");
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  rc = http_config_init(&c->config);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("http_raw_context_init: Error http_config_init failed with %d",
              rc);
    free(c);
    return rc;
  }

  c->timeout_ms = 30000L;
  *ctx = (struct HttpTransportContext *)c;
  LOG_DEBUG("http_raw_context_init: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
http_raw_context_free(struct HttpTransportContext *ctx) {
  struct RawCtx *c = (struct RawCtx *)ctx;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t prc = C_ABSTRACT_HTTP_SUCCESS;
  LOG_DEBUG("http_raw_context_free: Entering");
  if (c) {
    rc = http_config_free(&c->config);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto raw_free_pool;
    }
  raw_free_pool:;
    prc = cah_raw_pool_clear(c);
    if (prc != C_ABSTRACT_HTTP_SUCCESS) {
      goto raw_free_ctx;
    }
  raw_free_ctx:;
    free(c);
    return (rc != C_ABSTRACT_HTTP_SUCCESS) ? rc : prc;
  }
  LOG_DEBUG("http_raw_context_free: Exiting");
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t http_raw_set_tls_hooks(
    struct HttpTransportContext *ctx, const struct HttpRawTlsHooks *hooks) {
  struct RawCtx *c = (struct RawCtx *)ctx;
  c_abstract_http_error_t rc;
  if (!c) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (!hooks) {
    rc = cah_raw_pool_clear(c);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      c->has_custom_tls = 0;
      memset(&c->tls_hooks, 0, sizeof(c->tls_hooks));
      return rc;
    }
    c->has_custom_tls = 0;
    memset(&c->tls_hooks, 0, sizeof(c->tls_hooks));
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (!hooks->open || !hooks->handshake || !hooks->read || !hooks->write ||
      !hooks->close) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  rc = cah_raw_pool_clear(c);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    c->tls_hooks = *hooks;
    c->has_custom_tls = 1;
    return rc;
  }
  c->tls_hooks = *hooks;
  c->has_custom_tls = 1;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Replace a heap-allocated string field only if changed.
 * @param dst In/out heap string pointer.
 * @param src Optional replacement string.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t raw_copy_opt_str(char **dst,
                                                           const char *src) {
  if (!src) {
    free(*dst);
    *dst = NULL;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (*dst && strcmp(*dst, src) == 0) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  free(*dst);
  *dst = NULL;
  return c_abstract_http_strdup(src, dst);
}

/*
 * @brief Compare two optional C strings for equality (NULL == NULL).
 * @param a First optional string.
 * @param b Second optional string.
 * @return 1 if equal, 0 otherwise.
 */
int math_cah_raw_opt_streq(const char *a, const char *b) {
  if (!a && !b) {
    return 1;
  }
  if (!a || !b) {
    return 0;
  }
  return strcmp(a, b) == 0 ? 1 : 0;
}

NO_DISCARD c_abstract_http_error_t http_raw_config_apply(
    struct HttpTransportContext *ctx, const struct HttpConfig *config) {
  struct RawCtx *c = (struct RawCtx *)ctx;
  c_abstract_http_error_t rc;

  if (!c || !config) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (config->version_mask != 0 &&
      (config->version_mask & ((unsigned int)HTTP_VERSION_1_0 |
                               (unsigned int)HTTP_VERSION_1_1)) == 0) {
    return C_ABSTRACT_HTTP_ERR_NOTSUP;
  }
  if (config->proxy_url) {
    if (strncmp(config->proxy_url, "http://", 7) != 0 &&
        strncmp(config->proxy_url, "socks5://", 9) != 0 &&
        strncmp(config->proxy_url, "socks5h://", 10) != 0) {
      if (strstr(config->proxy_url, "://") != NULL) {
        return C_ABSTRACT_HTTP_ERR_NOTSUP;
      }
      return C_ABSTRACT_HTTP_ERR_INVAL;
    }
  }
  if ((config->client_cert_path && !config->client_key_path) ||
      (!config->client_cert_path && config->client_key_path) ||
      (config->ca_buffer_len > 0 && !config->ca_buffer)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  if (!config->keep_alive_enabled ||
      c->config.verify_peer != (config->verify_peer ? 1 : 0) ||
      c->config.verify_host != (config->verify_host ? 1 : 0) ||
      c->config.tls_version_mask != config->tls_version_mask ||
      c->config.ca_buffer_len != config->ca_buffer_len ||
      !math_cah_raw_opt_streq(c->config.ca_path, config->ca_path) ||
      !math_cah_raw_opt_streq(c->config.client_cert_path,
                              config->client_cert_path) ||
      !math_cah_raw_opt_streq(c->config.cert_pin_sha256,
                              config->cert_pin_sha256)) {
    rc = cah_raw_pool_clear(c);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

  rc = raw_copy_opt_str(&c->config.user_agent, config->user_agent);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = raw_copy_opt_str(&c->config.proxy_url, config->proxy_url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = raw_copy_opt_str(&c->config.proxy_username, config->proxy_username);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = raw_copy_opt_str(&c->config.proxy_password, config->proxy_password);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = raw_copy_opt_str(&c->config.ca_path, config->ca_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = raw_copy_opt_str(&c->config.client_cert_path, config->client_cert_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = raw_copy_opt_str(&c->config.client_key_path, config->client_key_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = raw_copy_opt_str(&c->config.cert_pin_sha256, config->cert_pin_sha256);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  free(c->config.ca_buffer);
  c->config.ca_buffer = NULL;
  c->config.ca_buffer_len = 0;
  if (config->ca_buffer && config->ca_buffer_len > 0) {
    c->config.ca_buffer = (unsigned char *)malloc(config->ca_buffer_len);
    if (!c->config.ca_buffer) {
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    memcpy(c->config.ca_buffer, config->ca_buffer, config->ca_buffer_len);
    c->config.ca_buffer_len = config->ca_buffer_len;
  }

  if (config->timeout_ms > 0) {
    c->timeout_ms = config->timeout_ms;
  }
  c->config.timeout_ms = config->timeout_ms;
  c->config.connect_timeout_ms = config->connect_timeout_ms;
  c->config.read_timeout_ms = config->read_timeout_ms;
  c->config.write_timeout_ms = config->write_timeout_ms;
  c->config.verify_peer = config->verify_peer;
  c->config.verify_host = config->verify_host;
  c->config.follow_redirects = config->follow_redirects;
  c->config.cookie_jar = config->cookie_jar;
  c->config.version_mask = config->version_mask;
  c->config.tls_version_mask = config->tls_version_mask;
  c->config.http3_fallback = config->http3_fallback;
  c->config.keep_alive_enabled = config->keep_alive_enabled;
  c->config.keep_alive_idle_ms = config->keep_alive_idle_ms;
  c->config.max_idle_conns = config->max_idle_conns;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Parse URL into host, port, path, and HTTPS flag.
 * @param url Input URL string.
 * @param host Output pointer to allocated host string.
 * @param port Output pointer to port number.
 * @param path Output pointer to allocated path string.
 * @param out_https Output pointer set to 1 for https://, 0 for http://.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code otherwise.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_parse_url(const char *url,
                                                     char **host, int *port,
                                                     char **path,
                                                     int *out_https) {
  const char *p;
  const char *port_start;
  const char *path_start;
  size_t host_len;

  if (!url)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  if (strncmp(url, "http://", 7) == 0) {
    p = url + 7;
    *port = 80;
    *out_https = 0;
  } else if (strncmp(url, "https://", 8) == 0) {
    p = url + 8;
    *port = 443;
    *out_https = 1;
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
    *port = (int)parsed_port;
  } else if (path_start) {
    host_len = (size_t)(path_start - p);
  } else {
    host_len = strlen(p);
  }

  if (host_len == 0) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  *host = (char *)malloc(host_len + 1);
  if (!*host)
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  memcpy(*host, p, host_len);
  (*host)[host_len] = '\0';

  if (path_start) {
    size_t path_len = strlen(path_start);
    *path = (char *)malloc(path_len + 1);
    if (!*path) {
      free(*host);
      *host = NULL;
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    memcpy(*path, path_start, path_len + 1);
  } else {
    *path = (char *)malloc(2);
    if (!*path) {
      free(*host);
      *host = NULL;
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
    strcpy_s(*path, 2, "/");
#else
    strcpy(*path, "/");
#endif
  }

  return C_ABSTRACT_HTTP_SUCCESS;
}

#if defined(CAH_DOS_NO_WATT32)
/*
 * @brief Clear pooled connections in RawCtx on DOS without Watt-32.
 * @param c Raw transport context (may be NULL).
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_pool_clear(struct RawCtx *c) {
  if (c && c->idle_pool) {
    free(c->idle_pool);
    c->idle_pool = NULL;
    c->idle_count = 0;
    c->idle_cap = 0;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Send an HTTP request over raw sockets on DOS without Watt-32 */
NO_DISCARD c_abstract_http_error_t
http_raw_send(struct HttpTransportContext *ctx, const struct HttpRequest *req,
              struct HttpResponse **res) {
  char *host = NULL;
  int port = 80;
  char *path = NULL;
  int is_https = 0;
  c_abstract_http_error_t rc;
  (void)ctx;
  if (!req || !res) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *res = NULL;
  rc = cah_raw_parse_url(req->url, &host, &port, &path, &is_https);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  free(host);
  free(path);
  return C_ABSTRACT_HTTP_ERR_NOTSUP;
}

/** @brief Send multiple HTTP requests over raw sockets on DOS without Watt-32
 */
NO_DISCARD c_abstract_http_error_t http_raw_send_multi(
    struct HttpTransportContext *ctx, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *reqs, struct HttpFuture **future) {
  size_t i;
  (void)loop;
  if (!ctx || !reqs || !future || (reqs->count > 0 && !reqs->requests)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  for (i = 0; i < reqs->count; ++i) {
    struct HttpResponse *res = NULL;
    c_abstract_http_error_t rc = http_raw_send(ctx, reqs->requests[i], &res);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      future[i]->response = NULL;
      future[i]->error_code = rc;
      future[i]->is_ready = 1;
      return rc;
    }
    future[i]->response = res;
    future[i]->error_code = C_ABSTRACT_HTTP_SUCCESS;
    future[i]->is_ready = 1;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
#else /* !defined(CAH_DOS_NO_WATT32) */

/**
 * @brief Convert a 16-bit integer from host to network byte order.
 * @param hostshort Value in host byte order.
 * @return Value in network byte order.
 */
static unsigned short math_htons(unsigned short hostshort) {
  unsigned short out;
  unsigned char *p = (unsigned char *)&out;
  p[0] = (unsigned char)(hostshort >> 8);
  p[1] = (unsigned char)(hostshort & 0xFF);
  return out;
}

/*
 * @brief Case-insensitive ASCII string equality check.
 * @param a First string.
 * @param b Second string.
 * @return 0 when equal ignoring ASCII case, non-zero otherwise.
 */
int math_cah_raw_strcasecmp(const char *a, const char *b) {
  unsigned char ca;
  unsigned char cb;
  while (*a && *b) {
    ca = (unsigned char)*a++;
    cb = (unsigned char)*b++;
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
 * @brief Case-insensitive substring check for token presence in a header value.
 * @param haystack Header value string.
 * @param needle Lowercase ASCII token to locate.
 * @return 1 if @p needle occurs in @p haystack, 0 otherwise.
 */
int math_cah_raw_strcasestr_has(const char *haystack, const char *needle) {
  size_t nlen = strlen(needle);
  size_t i;
  for (; *haystack; ++haystack) {
    int ok = 1;
    for (i = 0; i < nlen; ++i) {
      unsigned char ch = (unsigned char)haystack[i];
      if (!ch) {
        return 0;
      }
      if (ch >= 'A' && ch <= 'Z') {
        ch = (unsigned char)(ch + ('a' - 'A'));
      }
      if (ch != (unsigned char)needle[i]) {
        ok = 0;
        break;
      }
    }
    if (ok) {
      return 1;
    }
  }
  return 0;
}

/*
 * @brief Configure socket to be non-blocking.
 * @param sock Socket descriptor.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code otherwise.
 */
NO_DISCARD c_abstract_http_error_t
cah_raw_make_socket_nonblocking(raw_socket_t sock) {
#if defined(_WIN32)
  u_long mode = 1;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_nonblocking_fail == 1 || g_mock_raw_nonblocking_fail == 2)
    return C_ABSTRACT_HTTP_ERR_IO;
#endif
  if (ioctlsocket(sock, (long)FIONBIO, &mode) != 0)
    return C_ABSTRACT_HTTP_ERR_IO;
  return C_ABSTRACT_HTTP_SUCCESS;
#elif defined(C_ABSTRACT_HTTP_DOS_WATT32)
  int mode = 1;
  if (ioctlsocket(sock, (long)FIONBIO, (char *)&mode) != 0)
    return C_ABSTRACT_HTTP_ERR_IO;
  return C_ABSTRACT_HTTP_SUCCESS;
#else
  int flags;
  int set_rc;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_nonblocking_fail == 1)
    flags = -1;
  else
#endif
    flags = fcntl(sock, F_GETFL, 0);
  if (flags == -1)
    return C_ABSTRACT_HTTP_ERR_IO;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_nonblocking_fail == 2)
    set_rc = -1;
  else
#endif
    set_rc = fcntl(sock, F_SETFL, flags | O_NONBLOCK);
  if (set_rc == -1)
    return C_ABSTRACT_HTTP_ERR_IO;
  return C_ABSTRACT_HTTP_SUCCESS;
#endif
}

/*
 * @brief Configure socket to be blocking.
 * @param sock Socket descriptor.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code otherwise.
 */
NO_DISCARD c_abstract_http_error_t
cah_raw_make_socket_blocking(raw_socket_t sock) {
#if defined(_WIN32)
  u_long mode = 0;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_blocking_fail == 1 || g_mock_raw_blocking_fail == 2)
    return C_ABSTRACT_HTTP_ERR_IO;
#endif
  if (ioctlsocket(sock, (long)FIONBIO, &mode) != 0)
    return C_ABSTRACT_HTTP_ERR_IO;
  return C_ABSTRACT_HTTP_SUCCESS;
#elif defined(C_ABSTRACT_HTTP_DOS_WATT32)
  int mode = 0;
  if (ioctlsocket(sock, (long)FIONBIO, (char *)&mode) != 0)
    return C_ABSTRACT_HTTP_ERR_IO;
  return C_ABSTRACT_HTTP_SUCCESS;
#else
  int flags;
  int set_rc;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_blocking_fail == 1)
    flags = -1;
  else
#endif
    flags = fcntl(sock, F_GETFL, 0);
  if (flags == -1)
    return C_ABSTRACT_HTTP_ERR_IO;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_blocking_fail == 2)
    set_rc = -1;
  else
#endif
    set_rc = fcntl(sock, F_SETFL, flags & ~O_NONBLOCK);
  if (set_rc == -1)
    return C_ABSTRACT_HTTP_ERR_IO;
  return C_ABSTRACT_HTTP_SUCCESS;
#endif
}

/*
 * @brief Initialize an HttpResponse with optional fault injection.
 * @param r Target response structure.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t
cah_raw_response_init_checked(struct HttpResponse *r) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_response_init_fail)
    return C_ABSTRACT_HTTP_ERR_NOMEM;
#endif
  return http_response_init(r);
}

/*
 * @brief Add a parsed response header with optional fault injection.
 * @param headers Target headers collection.
 * @param key Header name.
 * @param value Header value.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_headers_add_checked(
    struct HttpHeaders *headers, const char *key, const char *value) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_realloc_fail == 5)
    return C_ABSTRACT_HTTP_ERR_NOMEM;
#endif
  return http_headers_add(headers, key, value);
}

/*
 * @brief Select active TLS hook table for a context.
 * @param c Raw transport context (may be NULL).
 * @param out_hooks Output pointer receiving TLS hook table or NULL.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_resolve_tls_hooks(
    const struct RawCtx *c, const struct HttpRawTlsHooks **out_hooks) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_send_fail == 2) {
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }
  if (g_mock_raw_send_fail == 3) {
    *out_hooks = NULL;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
#endif
  if (c && c->has_custom_tls) {
    *out_hooks = &c->tls_hooks;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  return c_abstract_http_get_default_tls_hooks(out_hooks);
}

/*
 * @brief Compute effective timeout in milliseconds for connect/read/write.
 * @param c Raw context (may be NULL).
 * @param specific_ms Operation-specific timeout field.
 * @return Effective timeout in milliseconds (> 0).
 */
long math_cah_raw_timeout_ms(const struct RawCtx *c, long specific_ms) {
  if (specific_ms > 0) {
    return specific_ms;
  }
  if (c && c->timeout_ms > 0) {
    return c->timeout_ms;
  }
  return 30000L;
}

/*
 * @brief Poll a socket for readability or writability with a millisecond
 * timeout.
 * @param sock Socket handle.
 * @param want 1 for read readiness, 2 for write readiness.
 * @param timeout_ms Timeout in milliseconds.
 * @return C_ABSTRACT_HTTP_SUCCESS on readiness, C_ABSTRACT_HTTP_ERR_IO on
 * error.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_wait_socket(raw_socket_t sock,
                                                       int want,
                                                       long timeout_ms) {
  fd_set fdset;
  struct timeval tv;
  int res_sel;

  FD_ZERO(&fdset);
  RAW_FD_SET(sock, &fdset);
  tv.tv_sec = timeout_ms / 1000L;
  tv.tv_usec = (int)((timeout_ms % 1000L) * 1000L);

  if (want == 2) {
    res_sel = RAW_SELECT((int)(sock + 1), NULL, &fdset, NULL, &tv);
  } else {
    res_sel = RAW_SELECT((int)(sock + 1), &fdset, NULL, NULL, &tv);
  }
  if (res_sel <= 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Resolve IPv4 address for a target hostname and port.
 * @param host Target hostname or dotted-quad IPv4 string.
 * @param port Target TCP port.
 * @param out_addr Populated sockaddr_in output.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD c_abstract_http_error_t
cah_raw_resolve_addr(const char *host, int port, struct sockaddr_in *out_addr) {
#if defined(__MSDOS__) || defined(__DOS__) || defined(DOS) ||                  \
    (defined(_MSC_VER) && _MSC_VER < 1400)
  struct hostent *he;
  memset(out_addr, 0, sizeof(*out_addr));
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_gethostbyname_fail)
    he = NULL;
  else
#endif
    he = gethostbyname(host);
  if (!he) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  out_addr->sin_family = AF_INET;
  out_addr->sin_port = math_htons((unsigned short)port);
  memcpy(&out_addr->sin_addr, he->h_addr_list[0], (size_t)he->h_length);
  return C_ABSTRACT_HTTP_SUCCESS;
#else
  struct addrinfo hints;
  struct addrinfo *ai_res = NULL;
  int gai_rc;

  memset(out_addr, 0, sizeof(*out_addr));
  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_raw_gethostbyname_fail) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  if (strcmp(host, "127.0.0.1") == 0) {
    out_addr->sin_family = AF_INET;
    out_addr->sin_port = math_htons((unsigned short)port);
    out_addr->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  gai_rc = getaddrinfo(host, NULL, &hints, &ai_res);
  if (gai_rc != 0 || !ai_res) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  memcpy(out_addr, ai_res->ai_addr, sizeof(struct sockaddr_in));
  out_addr->sin_port = math_htons((unsigned short)port);
  freeaddrinfo(ai_res);
  return C_ABSTRACT_HTTP_SUCCESS;
#endif
}

/*
 * @brief Convert enum HttpMethod to wire token string.
 * @param m Method enum.
 * @param out_str Output pointer receiving static wire method string.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_method_str(enum HttpMethod m,
                                                      const char **out_str) {
  if ((int)m < 0) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  switch ((int)m) {
  case HTTP_POST:
    *out_str = "POST";
    break;
  case HTTP_PUT:
    *out_str = "PUT";
    break;
  case HTTP_DELETE:
    *out_str = "DELETE";
    break;
  case HTTP_PATCH:
    *out_str = "PATCH";
    break;
  case HTTP_HEAD:
    *out_str = "HEAD";
    break;
  case HTTP_OPTIONS:
    *out_str = "OPTIONS";
    break;
  case HTTP_TRACE:
    *out_str = "TRACE";
    break;
  case HTTP_CONNECT:
    *out_str = "CONNECT";
    break;
  default:
    *out_str = "GET";
    break;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

#endif /* !defined(CAH_DOS_NO_WATT32) */
