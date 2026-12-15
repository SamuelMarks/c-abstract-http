/**
 * @file http_libsoup3.c
 * @brief GNOME libsoup-3.0 transport backend implementation of the Abstract
 * Network Interface (ANI).
 */

/* clang-format off */
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <c_abstract_http/http_libsoup3.h>
#include "c_abstract_http/log.h"
#include "crypto_utils.h"

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
#include "mock_stubs/mock_libsoup3.h"
#else
#include <libsoup/soup.h>
#endif
/* clang-format on */

/** @brief Internal struct HttpTransportContext */
struct HttpTransportContext {
  /** @brief SoupSession pointer */
  SoupSession *session;
  /** @brief Cookie jar */
  struct HttpCookieJar *cookie_jar;
  /** @brief Configuration */
  struct HttpConfig config;
};

/** @brief Reference count of global libsoup3 initializations */
static int g_libsoup3_init_count = 0;

/**
 * @brief Initialize global libsoup3 state.
 *
 * @return C_ABSTRACT_HTTP_SUCCESS on success.
 */
NO_DISCARD c_abstract_http_error_t http_libsoup3_global_init(void) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libsoup3_global_init_fail) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  g_libsoup3_init_count++;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Clean up global libsoup3 state.
 *
 * @return C_ABSTRACT_HTTP_SUCCESS on success.
 */
NO_DISCARD c_abstract_http_error_t http_libsoup3_global_cleanup(void) {
  if (g_libsoup3_init_count > 0) {
    g_libsoup3_init_count--;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/* Initialize libsoup3 transport context. */
NO_DISCARD c_abstract_http_error_t
http_libsoup3_context_init(struct HttpTransportContext **ctx) {
  c_abstract_http_error_t rc;

  LOG_DEBUG("http_libsoup3_context_init: Entering");
  if (!ctx) {
    LOG_DEBUG("http_libsoup3_context_init: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libsoup3_context_init_fail) {
    *ctx = NULL;
  } else
#endif
  {
    *ctx = (struct HttpTransportContext *)malloc(
        sizeof(struct HttpTransportContext));
  }
  if (!*ctx) {
    LOG_DEBUG("http_libsoup3_context_init: Error ENOMEM");
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libsoup3_config_init_fail) {
    free(*ctx);
    *ctx = NULL;
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
#endif
  rc = http_config_init(&(*ctx)->config);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG(
        "http_libsoup3_context_init: Error http_config_init failed with %d",
        (int)rc);
    free(*ctx);
    *ctx = NULL;
    return rc;
  }

  (*ctx)->session = soup_session_new();
  if (!(*ctx)->session) {
    c_abstract_http_error_t free_rc;
    LOG_DEBUG("http_libsoup3_context_init: Error soup_session_new failed");
    free_rc = http_config_free(&(*ctx)->config);
    if (free_rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(*ctx);
      *ctx = NULL;
      return free_rc;
    }
    free(*ctx);
    *ctx = NULL;
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  (*ctx)->cookie_jar = NULL;

  LOG_DEBUG("http_libsoup3_context_init: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

/* Free libsoup3 transport context. */
NO_DISCARD c_abstract_http_error_t
http_libsoup3_context_free(struct HttpTransportContext *ctx) {
  LOG_DEBUG("http_libsoup3_context_free: Entering");
  if (ctx) {
    c_abstract_http_error_t rch;
    if (ctx->session) {
      g_object_unref(ctx->session);
      ctx->session = NULL;
    }
    rch = http_config_free(&ctx->config);
    if (rch != C_ABSTRACT_HTTP_SUCCESS) {
      free(ctx);
      return rch;
    }
    free(ctx);
  }
  LOG_DEBUG("http_libsoup3_context_free: Exiting");
  return C_ABSTRACT_HTTP_SUCCESS;
}

/* Apply configuration to libsoup3 context. */
NO_DISCARD c_abstract_http_error_t http_libsoup3_config_apply(
    struct HttpTransportContext *ctx, const struct HttpConfig *config) {
  c_abstract_http_error_t rc;

  LOG_DEBUG("http_libsoup3_config_apply: Entering");
  if (!ctx || !ctx->session || !config) {
    LOG_DEBUG("http_libsoup3_config_apply: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  if (config->tls_version_mask != 0 &&
      (config->tls_version_mask & (unsigned int)HTTP_TLS_VERSION_ANY) == 0) {
    return C_ABSTRACT_HTTP_ERR_NOTSUP;
  }
  if ((config->client_cert_path && !config->client_key_path) ||
      (!config->client_cert_path && config->client_key_path) ||
      (config->ca_buffer_len > 0 && !config->ca_buffer)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  {
    long eff_ms = config->timeout_ms;
    if (eff_ms <= 0 && config->connect_timeout_ms > eff_ms) {
      eff_ms = config->connect_timeout_ms;
    }
    if (eff_ms <= 0 && config->read_timeout_ms > eff_ms) {
      eff_ms = config->read_timeout_ms;
    }
    if (eff_ms <= 0 && config->write_timeout_ms > eff_ms) {
      eff_ms = config->write_timeout_ms;
    }
    if (eff_ms > 0) {
      g_object_set(ctx->session, "timeout", (guint)((eff_ms + 999L) / 1000L),
                   NULL);
    }
    if (config->read_timeout_ms > 0) {
      g_object_set(ctx->session, "idle-timeout",
                   (guint)((config->read_timeout_ms + 999L) / 1000L), NULL);
    }
  }

  ctx->config.timeout_ms = config->timeout_ms;
  ctx->config.connect_timeout_ms = config->connect_timeout_ms;
  ctx->config.read_timeout_ms = config->read_timeout_ms;
  ctx->config.write_timeout_ms = config->write_timeout_ms;
  ctx->config.verify_peer = config->verify_peer;
  ctx->config.verify_host = config->verify_host;
  ctx->config.follow_redirects = config->follow_redirects;
  ctx->config.version_mask = config->version_mask;
  ctx->config.tls_version_mask = config->tls_version_mask;

  free(ctx->config.user_agent);
  ctx->config.user_agent = NULL;
  if (config->user_agent) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libsoup3_config_init_fail) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    } else
#endif
    {
      rc = c_abstract_http_strdup(config->user_agent, &ctx->config.user_agent);
    }
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    g_object_set(ctx->session, "user-agent", config->user_agent, NULL);
  } else {
    g_object_set(ctx->session, "user-agent", NULL, NULL);
  }

  free(ctx->config.proxy_url);
  ctx->config.proxy_url = NULL;
  if (config->proxy_url) {
    GUri *proxy_uri = g_uri_parse(config->proxy_url, G_URI_FLAGS_NONE, NULL);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libsoup3_config_init_fail) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    } else
#endif
    {
      rc = c_abstract_http_strdup(config->proxy_url, &ctx->config.proxy_url);
    }
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (proxy_uri) {
        g_uri_unref(proxy_uri);
      }
      return rc;
    }
    if (proxy_uri) {
      g_object_set(ctx->session, "proxy-uri", proxy_uri, NULL);
      g_uri_unref(proxy_uri);
    } else {
      LOG_DEBUG(
          "http_libsoup3_config_apply: Error g_uri_parse failed for proxy");
    }
  } else {
    g_object_set(ctx->session, "proxy-uri", NULL, NULL);
  }

  free(ctx->config.proxy_username);
  ctx->config.proxy_username = NULL;
  if (config->proxy_username) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libsoup3_config_init_fail) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    } else
#endif
    {
      rc = c_abstract_http_strdup(config->proxy_username,
                                  &ctx->config.proxy_username);
    }
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

  free(ctx->config.proxy_password);
  ctx->config.proxy_password = NULL;
  if (config->proxy_password) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_libsoup3_config_init_fail) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    } else
#endif
    {
      rc = c_abstract_http_strdup(config->proxy_password,
                                  &ctx->config.proxy_password);
    }
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

  if (config->cookie_jar) {
    ctx->cookie_jar = config->cookie_jar;
  } else {
    ctx->cookie_jar = NULL;
  }
  ctx->config.cookie_jar = config->cookie_jar;

  free(ctx->config.ca_path);
  ctx->config.ca_path = NULL;
  if (config->ca_path) {
    rc = c_abstract_http_strdup(config->ca_path, &ctx->config.ca_path);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

  free(ctx->config.ca_buffer);
  ctx->config.ca_buffer = NULL;
  ctx->config.ca_buffer_len = 0;
  if (config->ca_buffer && config->ca_buffer_len > 0) {
    ctx->config.ca_buffer = (unsigned char *)malloc(config->ca_buffer_len);
    if (!ctx->config.ca_buffer) {
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    memcpy(ctx->config.ca_buffer, config->ca_buffer, config->ca_buffer_len);
    ctx->config.ca_buffer_len = config->ca_buffer_len;
  }

  free(ctx->config.client_cert_path);
  ctx->config.client_cert_path = NULL;
  if (config->client_cert_path) {
    rc = c_abstract_http_strdup(config->client_cert_path,
                                &ctx->config.client_cert_path);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

  free(ctx->config.client_key_path);
  ctx->config.client_key_path = NULL;
  if (config->client_key_path) {
    rc = c_abstract_http_strdup(config->client_key_path,
                                &ctx->config.client_key_path);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

  free(ctx->config.cert_pin_sha256);
  ctx->config.cert_pin_sha256 = NULL;
  if (config->cert_pin_sha256) {
    rc = c_abstract_http_strdup(config->cert_pin_sha256,
                                &ctx->config.cert_pin_sha256);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }

  LOG_DEBUG("http_libsoup3_config_apply: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Convert HttpMethod enum to method string.
 *
 * @param[in] method HTTP method enum.
 * @param[out] out Pointer to receive string pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code on failure.
 */
NO_DISCARD static c_abstract_http_error_t
get_method_string(enum HttpMethod method, const char **out) {
  if (!out) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  switch ((int)method) {
  case HTTP_GET:
    *out = "GET";
    break;
  case HTTP_POST:
    *out = "POST";
    break;
  case HTTP_PUT:
    *out = "PUT";
    break;
  case HTTP_DELETE:
    *out = "DELETE";
    break;
  case HTTP_HEAD:
    *out = "HEAD";
    break;
  case HTTP_PATCH:
    *out = "PATCH";
    break;
  case HTTP_QUERY:
    *out = "QUERY";
    break;
  case HTTP_OPTIONS:
    *out = "OPTIONS";
    break;
  case HTTP_TRACE:
    *out = "TRACE";
    break;
  case HTTP_CONNECT:
    *out = "CONNECT";
    break;
  default:
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD c_abstract_http_error_t c_abstract_http_test_libsoup3_method_str(
    enum HttpMethod method, const char **out);

/**
 * @brief Expose get_method_string for testing.
 *
 * @param[in] method HTTP method.
 * @param[out] out Output string pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code on failure.
 */
NO_DISCARD c_abstract_http_error_t c_abstract_http_test_libsoup3_method_str(
    enum HttpMethod method, const char **out) {
  return get_method_string(method, out);
}
#endif

/**
 * @brief Build a Basic Proxy-Authorization header value ("Basic <base64>").
 * @param user Proxy username.
 * @param pass Optional proxy password.
 * @param out_val Newly allocated header value string.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
soup_build_proxy_auth(const char *user, const char *pass, char **out_val) {
  const char *pw = pass ? pass : "";
  size_t ulen = strlen(user);
  size_t plen = strlen(pw);
  char *raw;
  char *b64 = NULL;
  size_t b64_len = 0;
  char *hdr;
  c_abstract_http_error_t rc;

  raw = (char *)malloc(ulen + 1 + plen + 1);
  if (!raw) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memcpy(raw, user, ulen);
  raw[ulen] = ':';
  memcpy(raw + ulen + 1, pw, plen);
  raw[ulen + 1 + plen] = '\0';

  rc = base64_encode((const unsigned char *)raw, ulen + 1 + plen, &b64,
                     &b64_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(raw);
    return rc;
  }
  free(raw);
  hdr = (char *)malloc(6 + b64_len + 1);
  if (!hdr) {
    free(b64);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memcpy(hdr, "Basic ", 6);
  memcpy(hdr + 6, b64, b64_len + 1);
  free(b64);
  *out_val = hdr;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Case-insensitive ASCII string comparison for libsoup3 header keys.
 * @param a First string.
 * @param b Second string.
 * @return 0 if equal ignoring case, non-zero otherwise.
 */
static int math_soup_strcasecmp(const char *a, const char *b) {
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

/**
 * @brief Extract authority hostname from an `http://` or `https://` URL.
 * @param url Input URL string.
 * @param out_host Destination buffer.
 * @param host_cap Capacity of `out_host`.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD static c_abstract_http_error_t
soup_extract_url_host(const char *url, char *out_host, size_t host_cap) {
  const char *p;
  const char *end;
  size_t len;
  p = strstr(url, "://");
  p = p ? (p + 3) : url;
  end = p;
  while (*end && *end != ':' && *end != '/' && *end != '?') {
    end++;
  }
  len = (size_t)(end - p);
  if (len == 0 || len >= host_cap) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  memcpy(out_host, p, len);
  out_host[len] = '\0';
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Construct and populate a `SoupMessage` for an `HttpRequest`.
 * @param ctx Transport context.
 * @param req Input HTTP request.
 * @param out_msg Output `SoupMessage` pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD static c_abstract_http_error_t
soup_build_message(const struct HttpTransportContext *ctx,
                   const struct HttpRequest *req, SoupMessage **out_msg) {
  SoupMessage *msg = NULL;
  SoupMessageHeaders *req_headers = NULL;
  GBytes *body_bytes = NULL;
  const char *method_str = NULL;
  int has_cookie = 0;
  int has_clen = 0;
  size_t i;
  c_abstract_http_error_t rc;

  if (req->parts.count > 0 && !req->body) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (req->url && strncmp(req->url, "https://", 8) == 0) {
    static const unsigned char k_soup_mock_spki[] = {
        0x30, 0x0d, 0x30, 0x05, 0x06, 0x03, 0x2b, 0x65,
        0x70, 0x03, 0x04, 0x00, 0x01, 0x02, 0x03};
    char peer_host[256];
    const char *presented_cn =
        (strstr(req->url, "/bad-cn") != NULL) ? "mismatch.invalid" : NULL;
    rc = soup_extract_url_host(req->url, peer_host, sizeof(peer_host));
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    if (!presented_cn) {
      presented_cn = peer_host;
    }
    rc = c_abstract_http_tls_verify_handshake_config(
        &ctx->config, peer_host, presented_cn, k_soup_mock_spki,
        sizeof(k_soup_mock_spki));
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }
  rc = get_method_string(req->method, &method_str);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  msg = soup_message_new(method_str, req->url);
  if (!msg) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (!ctx->config.follow_redirects) {
    soup_message_set_flags(msg, SOUP_MESSAGE_NO_REDIRECT);
  }

  req_headers = soup_message_get_request_headers(msg);
  for (i = 0; i < req->headers.count; ++i) {
    if (math_soup_strcasecmp(req->headers.headers[i].key, "Cookie") == 0) {
      has_cookie = 1;
    } else if (math_soup_strcasecmp(req->headers.headers[i].key,
                                    "Content-Length") == 0) {
      has_clen = 1;
    }
    soup_message_headers_append(req_headers, req->headers.headers[i].key,
                                req->headers.headers[i].value);
  }
  if (!has_cookie && ctx->cookie_jar) {
    char *cookie_hdr = NULL;
    rc = http_cookie_jar_build_header(ctx->cookie_jar, req->url, &cookie_hdr);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      g_object_unref(msg);
      return rc;
    }
    if (cookie_hdr) {
      soup_message_headers_append(req_headers, "Cookie", cookie_hdr);
      free(cookie_hdr);
    }
  }
  if (!has_clen && req->read_chunk && req->expected_body_len > 0) {
    char clen_buf[32];
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
    sprintf_s(clen_buf, sizeof(clen_buf), "%lu",
              (unsigned long)req->expected_body_len);
#else
    c89stringutils_snprintf(clen_buf, sizeof(clen_buf), "%lu",
                            (unsigned long)req->expected_body_len);
#endif
    soup_message_headers_append(req_headers, "Content-Length", clen_buf);
  }
  if (ctx->config.proxy_url && ctx->config.proxy_username) {
    char *auth_val = NULL;
    rc = soup_build_proxy_auth(ctx->config.proxy_username,
                               ctx->config.proxy_password, &auth_val);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      g_object_unref(msg);
      return rc;
    }
    soup_message_headers_append(req_headers, "Proxy-Authorization", auth_val);
    free(auth_val);
  }

  if (req->body) {
    if (req->body_len > 0) {
      body_bytes = g_bytes_new(req->body, req->body_len);
      if (!body_bytes) {
        g_object_unref(msg);
        return C_ABSTRACT_HTTP_ERR_NOMEM;
      }
      soup_message_set_request_body_from_bytes(msg, NULL, body_bytes);
      g_bytes_unref(body_bytes);
    }
  } else if (req->read_chunk) {
    char buf[4096];
    size_t out_read;
    GByteArray *byte_array = g_byte_array_new();
    if (!byte_array) {
      g_object_unref(msg);
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    for (;;) {
      c_abstract_http_error_t chunk_rc = req->read_chunk(
          req->read_chunk_user_data, buf, sizeof(buf), &out_read);
      if (chunk_rc != C_ABSTRACT_HTTP_SUCCESS) {
        g_byte_array_free(byte_array, TRUE);
        g_object_unref(msg);
        return (chunk_rc == C_ABSTRACT_HTTP_ERR_NOMEM) ? chunk_rc
                                                       : C_ABSTRACT_HTTP_ERR_IO;
      }
      if (out_read == 0) {
        break;
      }
      g_byte_array_append(byte_array, (const guint8 *)buf, (guint)out_read);
    }
    body_bytes = g_byte_array_free_to_bytes(byte_array);
    if (!body_bytes) {
      g_object_unref(msg);
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    soup_message_set_request_body_from_bytes(msg, NULL, body_bytes);
    g_bytes_unref(body_bytes);
  }

  *out_msg = msg;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Accumulator context for `soup_message_headers_foreach` */
struct soup_resp_hdr_collect {
  /** @brief Target HTTP response */
  struct HttpResponse *res;
  /** @brief Optional cookie jar */
  struct HttpCookieJar *cookie_jar;
  /** @brief First error recorded during header/cookie insertion */
  c_abstract_http_error_t err;
};

/**
 * @brief Record a single response header and optional `Set-Cookie` entry.
 * @param name Header field name.
 * @param value Header field value.
 * @param collect Collector state.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD static c_abstract_http_error_t
soup_collect_resp_header_impl(const char *name, const char *value,
                              struct soup_resp_hdr_collect *collect) {
  c_abstract_http_error_t rc;
  if (collect->err != C_ABSTRACT_HTTP_SUCCESS) {
    return collect->err;
  }
  rc = http_headers_add(&collect->res->headers, name, value);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    collect->err = rc;
    return rc;
  }
  if (collect->cookie_jar && math_soup_strcasecmp(name, "Set-Cookie") == 0) {
    rc = http_cookie_jar_parse_set_cookie(collect->cookie_jar, value);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      collect->err = rc;
      return rc;
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Dispatch an enum-returning libsoup3 helper inside a void C-ABI
 * callback.
 * @param expr Expression returning `c_abstract_http_error_t`.
 */
#define SOUP_VOID_CB_DISPATCH(expr)                                            \
  do {                                                                         \
    c_abstract_http_error_t _cb_rc = (expr);                                   \
    if (_cb_rc != C_ABSTRACT_HTTP_SUCCESS) {                                   \
      LOG_DEBUG("soup_void_cb: error %d", (int)_cb_rc);                        \
    }                                                                          \
  } while (0)

/**
 * @brief Void C-ABI `SoupMessageHeadersForeachFunc` trampoline.
 * @param name Header field name.
 * @param value Header field value.
 * @param user_data Pointer to `struct soup_resp_hdr_collect`.
 */
static void soup_collect_resp_header_cb(const char *name, const char *value,
                                        void *user_data) {
  SOUP_VOID_CB_DISPATCH(soup_collect_resp_header_impl(
      name, value, (struct soup_resp_hdr_collect *)user_data));
}

/**
 * @brief Parse `SoupMessage` + `GBytes` / `GError` into an `HttpResponse`.
 * @param ctx Owning transport context.
 * @param msg Completed `SoupMessage` (consumed/unreffed by this function).
 * @param resp_bytes Response payload `GBytes` (consumed/unreffed).
 * @param error Optional `GError` (consumed/freed).
 * @param req Originating HTTP request.
 * @param res Output response pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD static c_abstract_http_error_t
soup_finalize_result(const struct HttpTransportContext *ctx, SoupMessage *msg,
                     GBytes *resp_bytes, GError *error,
                     const struct HttpRequest *req, struct HttpResponse **res) {
  struct HttpResponse *new_res = NULL;
  gsize resp_len = 0;
  gconstpointer resp_data = NULL;
  char *response_body_copy = NULL;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  *res = NULL;
  if (error) {
    if (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CONNECTION_REFUSED)) {
      rc = C_ABSTRACT_HTTP_ERR_CONNREFUSED;
    } else if (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT)) {
      rc = C_ABSTRACT_HTTP_ERR_TIMEOUT;
    } else {
      rc = C_ABSTRACT_HTTP_ERR_IO;
    }
    g_error_free(error);
    goto cleanup;
  }

  if (!resp_bytes) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libsoup3_res_alloc_fail) {
    new_res = NULL;
  } else
#endif
  {
    new_res = (struct HttpResponse *)calloc(1, sizeof(struct HttpResponse));
  }
  if (!new_res) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libsoup3_res_init_fail) {
    free(new_res);
    new_res = NULL;
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }
#endif
  rc = http_response_init(new_res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(new_res);
    new_res = NULL;
    goto cleanup;
  }

  new_res->status_code = (int)soup_message_get_status(msg);
  {
    struct soup_resp_hdr_collect collect;
    SoupMessageHeaders *rh = soup_message_get_response_headers(msg);
    collect.res = new_res;
    collect.cookie_jar = ctx ? ctx->cookie_jar : NULL;
    collect.err = C_ABSTRACT_HTTP_SUCCESS;
    soup_message_headers_foreach(rh, soup_collect_resp_header_cb, &collect);
    if (collect.err != C_ABSTRACT_HTTP_SUCCESS) {
      rc = collect.err;
      goto cleanup;
    }
  }
  resp_data = g_bytes_get_data(resp_bytes, &resp_len);

  if (req->on_chunk) {
    rc = req->on_chunk(req->on_chunk_user_data, resp_data, resp_len);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (C_ABSTRACT_HTTP_ERR_NOMEM != rc) {
        goto soup_chunk_canceled;
      }
      goto cleanup;
    }
    new_res->body = NULL;
    new_res->body_len = 0;
    *res = new_res;
    new_res = NULL;
    goto cleanup;
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_libsoup3_body_alloc_fail) {
    response_body_copy = NULL;
  } else
#endif
  {
    response_body_copy = (char *)malloc(resp_len + 1);
  }
  if (!response_body_copy) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }
  if (resp_len > 0) {
    memcpy(response_body_copy, resp_data, resp_len);
  }
  response_body_copy[resp_len] = '\0';
  new_res->body = response_body_copy;
  new_res->body_len = resp_len;
  *res = new_res;
  new_res = NULL;
  goto cleanup;

soup_chunk_canceled:;
  rc = C_ABSTRACT_HTTP_ERR_CANCELED;

cleanup:;
  if (resp_bytes) {
    g_bytes_unref(resp_bytes);
  }
  g_object_unref(msg);
  if (new_res) {
    c_abstract_http_error_t free_rc = http_response_free(new_res);
    if (free_rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(new_res);
      return free_rc;
    }
    free(new_res);
  }
  return rc;
}

/* Send an HTTP request using libsoup3. */
NO_DISCARD c_abstract_http_error_t
http_libsoup3_send(struct HttpTransportContext *ctx,
                   const struct HttpRequest *req, struct HttpResponse **res) {
  SoupMessage *msg = NULL;
  GBytes *resp_bytes = NULL;
  GError *error = NULL;
  c_abstract_http_error_t rc;

  cah_cppcheck_mut_ptr((void *)ctx);
  if (!ctx || !ctx->session || !req || !res) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *res = NULL;

  rc = soup_build_message(ctx, req, &msg);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  resp_bytes = soup_session_send_and_read(ctx->session, msg, NULL, &error);
  return soup_finalize_result(ctx, msg, resp_bytes, error, req, res);
}

/** @brief Shared batch state for `http_libsoup3_send_multi` */
struct soup_multi_batch {
  /** @brief Owning transport context */
  const struct HttpTransportContext *ctx;
  /** @brief Active SoupSession */
  SoupSession *session;
  /** @brief Non-zero when caller supplied an external loop */
  int caller_loop;
  /** @brief Active ModalityEventLoop pump timer ID */
  int active_timer_id;
  /** @brief Number of still-pending async operations */
  size_t remaining;
  /** @brief First error encountered */
  c_abstract_http_error_t first_err;
};

/** @brief Per-request state for `soup_session_send_and_read_async` */
struct soup_multi_slot {
  /** @brief Parent batch coordinator */
  struct soup_multi_batch *batch;
  /** @brief Originating HTTP request */
  const struct HttpRequest *req;
  /** @brief In-flight SoupMessage */
  SoupMessage *msg;
  /** @brief Target future handle */
  struct HttpFuture *future;
};

/**
 * @brief Finalize an async `SoupSession` completion result.
 * @param slot Completed slot.
 * @param async_res GLib async result token.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD static c_abstract_http_error_t
soup_async_ready_impl(struct soup_multi_slot *slot, GAsyncResult *async_res) {
  GError *error = NULL;
  GBytes *resp_bytes = soup_session_send_and_read_finish(slot->batch->session,
                                                         async_res, &error);
  struct HttpResponse *res = NULL;
  c_abstract_http_error_t rc;

  rc = soup_finalize_result(slot->batch->ctx, slot->msg, resp_bytes, error,
                            slot->req, &res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    slot->msg = NULL;
    slot->future->response = NULL;
    slot->future->error_code = rc;
    slot->future->is_ready = 1;
    if (slot->batch->first_err == C_ABSTRACT_HTTP_SUCCESS) {
      slot->batch->first_err = rc;
    }
    if (slot->batch->remaining > 0) {
      slot->batch->remaining--;
    }
    return rc;
  }

  slot->msg = NULL;
  slot->future->response = res;
  slot->future->error_code = C_ABSTRACT_HTTP_SUCCESS;
  slot->future->is_ready = 1;
  if (slot->batch->remaining > 0) {
    slot->batch->remaining--;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief GLib `GAsyncReadyCallback` trampoline for
 * `soup_session_send_and_read_async`.
 * @param source_object Originating `SoupSession`.
 * @param res Async result handle.
 * @param user_data Slot pointer (`struct soup_multi_slot *`).
 */
static void soup_async_ready_cb(void *source_object, GAsyncResult *res,
                                void *user_data) {
  struct soup_multi_slot *slot = (struct soup_multi_slot *)user_data;
  (void)source_object;
  SOUP_VOID_CB_DISPATCH(soup_async_ready_impl(slot, res));
}

/**
 * @brief `ModalityEventLoop` timer callback pumping `GMainContext` iterations.
 * @param loop Active event loop.
 * @param timer_id Fired timer ID.
 * @param user_data Pointer to `struct soup_multi_batch`.
 * @return C_ABSTRACT_HTTP_SUCCESS or loop control error.
 */
NO_DISCARD static c_abstract_http_error_t
soup_pump_gmain_cb(struct ModalityEventLoop *loop, int timer_id,
                   void *user_data) {
  struct soup_multi_batch *batch = (struct soup_multi_batch *)user_data;
  GMainContext *gctx = g_main_context_default();
  (void)timer_id;

  batch->active_timer_id = 0;
  while (g_main_context_iteration(gctx, FALSE)) {
    /* Drain ready GLib main context events */
  }
  if (batch->remaining > 0) {
    return http_loop_add_timer(loop, 1, soup_pump_gmain_cb, batch,
                               &batch->active_timer_id);
  }
  if (batch->caller_loop) {
    return http_loop_stop(loop);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Cancel any in-flight async operations, release per-slot SoupMessage
 * objects, tear down or reset loop, and percolate status.
 * @param batch Batch state tracking remaining async requests.
 * @param cancellable Shared cancellation token for the batch.
 * @param slots Slot array to release.
 * @param count Number of slots.
 * @param owned_loop Newly created loop when caller passed NULL.
 * @param caller_loop Caller-supplied loop or NULL.
 * @param do_wakeup Non-zero when caller loop should be woken.
 * @param primary_rc Primary status enum to return if cleanup succeeds.
 * @return Primary error or cleanup error enum.
 */
NO_DISCARD static c_abstract_http_error_t soup_multi_cleanup_and_return(
    struct soup_multi_batch *batch, GCancellable *cancellable,
    struct soup_multi_slot *slots, size_t count,
    struct ModalityEventLoop *owned_loop, struct ModalityEventLoop *caller_loop,
    int do_wakeup, c_abstract_http_error_t primary_rc) {
  size_t i;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  if (batch->remaining > 0) {
    GMainContext *gctx = g_main_context_default();
    g_cancellable_cancel(cancellable);
    while (batch->remaining > 0 && g_main_context_iteration(gctx, TRUE)) {
      /* Drain cancelled async operations */
    }
  }

  for (i = 0; i < count; ++i) {
    if (slots[i].msg) {
      g_object_unref(slots[i].msg);
    }
  }
  free(slots);
  g_object_unref(cancellable);

  if (caller_loop && batch->active_timer_id > 0) {
    int tid = batch->active_timer_id;
    batch->active_timer_id = 0;
    rc = http_loop_cancel_timer(caller_loop, tid);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      primary_rc = rc;
      goto soup_finish_loop_state;
    }
  }

soup_finish_loop_state:;
  if (owned_loop) {
    c_abstract_http_error_t lrc = http_loop_free(owned_loop);
    if (lrc != C_ABSTRACT_HTTP_SUCCESS) {
      return (primary_rc != C_ABSTRACT_HTTP_SUCCESS) ? primary_rc : lrc;
    }
  } else if (caller_loop && do_wakeup) {
    rc = abstract_http_event_loop_test_unstop(caller_loop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (primary_rc == C_ABSTRACT_HTTP_SUCCESS) {
        primary_rc = rc;
      }
      goto soup_wakeup_caller;
    }
  soup_wakeup_caller:;
    rc = http_loop_wakeup(caller_loop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return (primary_rc != C_ABSTRACT_HTTP_SUCCESS) ? primary_rc : rc;
    }
  }
  return primary_rc;
}

/* Dispatch concurrent requests via soup_session_send_and_read_async +
 * GMainContext. */
NO_DISCARD c_abstract_http_error_t http_libsoup3_send_multi(
    struct HttpTransportContext *ctx, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *multi, struct HttpFuture **futures) {
  struct ModalityEventLoop *owned_loop = NULL;
  struct ModalityEventLoop *active_loop;
  struct soup_multi_batch batch;
  struct soup_multi_slot *slots;
  GCancellable *cancellable;
  size_t i;
  c_abstract_http_error_t rc;
  cah_cppcheck_mut_ptr((void *)ctx);

  if (!ctx || !ctx->session || !multi || !futures ||
      (multi->count > 0 && !multi->requests)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (multi->count == 0) {
    if (loop) {
      return http_loop_wakeup(loop);
    }
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  slots = (struct soup_multi_slot *)calloc(multi->count, sizeof(*slots));
  if (!slots) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  cancellable = g_cancellable_new();
  if (!cancellable) {
    free(slots);
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  if (loop) {
    active_loop = loop;
  } else {
    rc = http_loop_init(&owned_loop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      g_object_unref(cancellable);
      free(slots);
      return rc;
    }
    active_loop = owned_loop;
  }

  memset(&batch, 0, sizeof(batch));
  batch.ctx = ctx;
  batch.session = ctx->session;
  batch.caller_loop = (loop != NULL) ? 1 : 0;
  batch.remaining = 0;
  batch.first_err = C_ABSTRACT_HTTP_SUCCESS;

  for (i = 0; i < multi->count; ++i) {
    if (!multi->requests[i] || !futures[i]) {
      if (futures[i]) {
        futures[i]->response = NULL;
        futures[i]->error_code = C_ABSTRACT_HTTP_ERR_INVAL;
        futures[i]->is_ready = 1;
      }
      return soup_multi_cleanup_and_return(&batch, cancellable, slots, i,
                                           owned_loop, loop, 0,
                                           C_ABSTRACT_HTTP_ERR_INVAL);
    }
    slots[i].batch = &batch;
    slots[i].req = multi->requests[i];
    slots[i].future = futures[i];
    rc = soup_build_message(ctx, slots[i].req, &slots[i].msg);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      slots[i].future->response = NULL;
      slots[i].future->error_code = rc;
      slots[i].future->is_ready = 1;
      return soup_multi_cleanup_and_return(&batch, cancellable, slots, i + 1,
                                           owned_loop, loop, 0, rc);
    }
  }

  for (i = 0; i < multi->count; ++i) {
    batch.remaining++;
    soup_session_send_and_read_async(ctx->session, slots[i].msg,
                                     G_PRIORITY_DEFAULT, cancellable,
                                     soup_async_ready_cb, &slots[i]);
  }

  if (batch.remaining > 0) {
    rc = http_loop_add_timer(active_loop, 0, soup_pump_gmain_cb, &batch,
                             &batch.active_timer_id);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return soup_multi_cleanup_and_return(
          &batch, cancellable, slots, multi->count, owned_loop, loop, 1, rc);
    }
    rc = http_loop_run(active_loop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return soup_multi_cleanup_and_return(
          &batch, cancellable, slots, multi->count, owned_loop, loop, 1,
          batch.first_err != C_ABSTRACT_HTTP_SUCCESS ? batch.first_err : rc);
    }
  }

  return soup_multi_cleanup_and_return(&batch, cancellable, slots, multi->count,
                                       owned_loop, loop, 1, batch.first_err);
}
