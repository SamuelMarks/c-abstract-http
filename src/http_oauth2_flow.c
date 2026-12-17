/**
 * @file http_oauth2_flow.c
 * @brief OAuth 2.0 authorization URL builder, percent-decoding, and localhost
 * loopback callback intercept server.
 */

/* clang-format off */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <c_abstract_http/http_types.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
/** @brief Exclude rarely-used APIs from Win32 headers */
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#elif defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
#include <dos.h>
#if defined(C_ABSTRACT_HTTP_DOS_WATT32)
#include <tcp.h>
#endif
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#if !defined(_MSC_VER)
#include <unistd.h>
#endif
#endif

#include "http_auth_internal.h"
#include "http_types_internal.h"
/* clang-format on */

/** @brief Build an OAuth2 Authorization URL */
NO_DISCARD c_abstract_http_error_t http_oauth2_build_authorization_url(
    const char *auth_endpoint, const char *client_id, const char *response_type,
    const char *redirect_uri, const char *scope, const char *state,
    const char *code_challenge, const char *code_challenge_method,
    char **out_url) {
  c_abstract_http_error_t rc;
  size_t len = 0;
  char *url = NULL;
  char *p = NULL;
  int has_query = 0;

  if (!auth_endpoint || !client_id || !response_type || !out_url)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  *out_url = NULL;

  has_query = (strchr(auth_endpoint, '?') != NULL) ? 1 : 0;

  len = strlen(auth_endpoint);
  len +=
      1 + 14 + math_cah_urlencode_len(response_type); /* ?response_type=... */
  len += 11 + math_cah_urlencode_len(client_id);      /* &client_id=... */

  if (redirect_uri)
    len += 14 + math_cah_urlencode_len(redirect_uri); /* &redirect_uri=... */
  if (scope)
    len += 7 + math_cah_urlencode_len(scope); /* &scope=... */
  if (state)
    len += 7 + math_cah_urlencode_len(state); /* &state=... */
  if (code_challenge)
    len +=
        16 + math_cah_urlencode_len(code_challenge); /* &code_challenge=... */
  if (code_challenge_method)
    len += 23 + math_cah_urlencode_len(
                    code_challenge_method); /* &code_challenge_method=... */

  url = (char *)malloc(len + 1);
  if (!url)
    return C_ABSTRACT_HTTP_ERR_NOMEM;

  p = url;
  memcpy(p, auth_endpoint, strlen(auth_endpoint));
  p += strlen(auth_endpoint);

  *p++ = has_query ? '&' : '?';
  memcpy(p, "response_type=", 14);
  p += 14;
  rc = cah_urlencode_append(&p, response_type);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  memcpy(p, "&client_id=", 11);
  p += 11;
  rc = cah_urlencode_append(&p, client_id);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (redirect_uri) {
    memcpy(p, "&redirect_uri=", 14);
    p += 14;
    rc = cah_urlencode_append(&p, redirect_uri);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (scope) {
    memcpy(p, "&scope=", 7);
    p += 7;
    rc = cah_urlencode_append(&p, scope);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (state) {
    memcpy(p, "&state=", 7);
    p += 7;
    rc = cah_urlencode_append(&p, state);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (code_challenge) {
    memcpy(p, "&code_challenge=", 16);
    p += 16;
    rc = cah_urlencode_append(&p, code_challenge);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (code_challenge_method) {
    memcpy(p, "&code_challenge_method=", 23);
    p += 23;
    rc = cah_urlencode_append(&p, code_challenge_method);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  *p = '\0';
  *out_url = url;
  url = NULL;
  rc = C_ABSTRACT_HTTP_SUCCESS;

cleanup:
  free(url);
  return rc;
}

#if defined(_WIN32)
/** @brief Portable socket close function alias on Windows */
#define ABSTRACT_HTTP_CLOSESOCKET closesocket
/** @brief Portable socket handle type on Windows */
typedef SOCKET abstract_http_socket_t;
/** @brief Invalid socket sentinel value on Windows */
#define ABSTRACT_HTTP_INVALID_SOCKET_VAL INVALID_SOCKET
/** @brief Socket error sentinel value on Windows */
#define ABSTRACT_HTTP_SOCKET_ERROR_VAL SOCKET_ERROR
#else
/** @brief Portable socket close function alias on POSIX */
#define ABSTRACT_HTTP_CLOSESOCKET close
/** @brief Portable socket descriptor type on POSIX */
typedef int abstract_http_socket_t;
/** @brief Invalid socket sentinel value on POSIX */
#define ABSTRACT_HTTP_INVALID_SOCKET_VAL -1
/** @brief Socket error sentinel value on POSIX */
#define ABSTRACT_HTTP_SOCKET_ERROR_VAL -1
#endif

/**
 * @brief URL-decode a bounded substring into a newly allocated NUL-terminated
 * string.
 * @param src Input percent-encoded string.
 * @param src_len Number of bytes in src to decode.
 * @param out Output pointer receiving decoded string.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
urldecode_alloc(const char *src, size_t src_len, char **out);

/**
 * @brief Test wrapper exposing urldecode_alloc for unit testing.
 * @param src Input percent-encoded string.
 * @param src_len Number of bytes in src to decode.
 * @param out Output pointer receiving decoded string.
 * @return Result from urldecode_alloc.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
abstract_http_test_urldecode_alloc(const char *src, size_t src_len, char **out);
/**
 * @brief Test wrapper exposing urldecode_alloc for unit testing.
 * @param src Input percent-encoded string.
 * @param src_len Number of bytes in src to decode.
 * @param out Output pointer receiving decoded string.
 * @return Result from urldecode_alloc.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
abstract_http_test_urldecode_alloc(const char *src, size_t src_len,
                                   char **out) {
  return urldecode_alloc(src, src_len, out);
}

/**
 * @brief URL-decode a bounded substring into a newly allocated NUL-terminated
 * string.
 * @param src Input percent-encoded string.
 * @param src_len Number of bytes in src to decode.
 * @param out Output pointer receiving decoded string.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
urldecode_alloc(const char *src, size_t src_len, char **out) {
  char *dst = (char *)malloc(src_len + 1);
  size_t i, j = 0;

  if (!dst)
    return C_ABSTRACT_HTTP_ERR_NOMEM;

  for (i = 0; i < src_len; i++) {
    if (src[i] == '%') {
      if (i + 2 < src_len) {
        int a = (unsigned char)src[i + 1];
        int b = (unsigned char)src[i + 2];
        unsigned int ua;
        unsigned int ub;
        a = (a >= '0' && a <= '9') ? a - '0'

                                   : (tolower(a) - 'a' + 10);
        b = (b >= '0' && b <= '9') ? b - '0'

                                   : (tolower(b) - 'a' + 10);
        ua = (unsigned int)a & 0xFFU;
        ub = (unsigned int)b & 0xFFU;
        dst[j++] = (char)((ua << 4) | (ub & 0x0FU));
        i += 2;
      }
    } else if (src[i] == '+') {
      dst[j++] = ' ';
    } else {
      dst[j++] = src[i];
    }
  }
  dst[j] = '\0';
  *out = dst;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Parse an OAuth2 redirect HTTP request line, URL, or query string.
 * @param input Raw HTTP request (`GET /cb?... HTTP/1.1`), redirect URL, or
 * query string.
 * @param require_http_get Non-zero to require `"GET "` prefix (socket mode).
 * @param out_code Optional output pointer for `code`.
 * @param out_state Optional output pointer for `state`.
 * @param out_error Optional output pointer for `error`.
 * @param out_error_desc Optional output pointer for `error_description`.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
parse_oauth2_redirect_payload(const char *input, int require_http_get,
                              char **out_code, char **out_state,
                              char **out_error, char **out_error_desc) {
  const char *p = NULL;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  if (require_http_get || strncmp(input, "GET ", 4) == 0) {
    if (strncmp(input, "GET ", 4) != 0) {
      rc = C_ABSTRACT_HTTP_ERR_INVAL;
      goto cleanup;
    }
    p = input + 4;
    while (*p && *p != '?' && *p != ' ' && *p != '\r' && *p != '\n') {
      p++;
    }
    if (*p != '?') {
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    p++;
  } else {
    const char *q = strchr(input, '?');
    if (q) {
      p = q + 1;
    } else if (strchr(input, '=')) {
      p = input;
    } else {
      rc = C_ABSTRACT_HTTP_ERR_INVAL;
      goto cleanup;
    }
  }

  while (*p && *p != ' ' && *p != '\r' && *p != '\n' && *p != '#') {
    const char *key = p;
    const char *val = NULL;
    size_t key_len = 0;
    size_t val_len = 0;

    while (*p && *p != '=' && *p != '&' && *p != ' ' && *p != '\r' &&
           *p != '\n' && *p != '#') {
      p++;
    }
    key_len = (size_t)(p - key);

    if (*p == '=') {
      p++;
      val = p;
      while (*p && *p != '&' && *p != ' ' && *p != '\r' && *p != '\n' &&
             *p != '#') {
        p++;
      }
      val_len = (size_t)(p - val);
    }

    if (key_len == 4 && strncmp(key, "code", 4) == 0 && out_code && val) {
      free(*out_code);
      *out_code = NULL;
      rc = urldecode_alloc(val, val_len, out_code);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
    } else if (key_len == 5 && strncmp(key, "state", 5) == 0 && out_state &&
               val) {
      free(*out_state);
      *out_state = NULL;
      rc = urldecode_alloc(val, val_len, out_state);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
    } else if (key_len == 5 && strncmp(key, "error", 5) == 0 && out_error &&
               val) {
      free(*out_error);
      *out_error = NULL;
      rc = urldecode_alloc(val, val_len, out_error);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
    } else if (key_len == 17 && strncmp(key, "error_description", 17) == 0 &&
               out_error_desc && val) {
      free(*out_error_desc);
      *out_error_desc = NULL;
      rc = urldecode_alloc(val, val_len, out_error_desc);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
    }

    if (*p == '&') {
      p++;
    }
  }

cleanup:
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    if (out_code) {
      free(*out_code);
      *out_code = NULL;
    }
    if (out_state) {
      free(*out_state);
      *out_state = NULL;
    }
    if (out_error) {
      free(*out_error);
      *out_error = NULL;
    }
    if (out_error_desc) {
      free(*out_error_desc);
      *out_error_desc = NULL;
    }
  }
  return rc;
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Optional test-only override for `CAH_OAUTH2_REDIRECT` */
static const char *g_test_oauth2_redirect_override = NULL;

/**
 * @brief Configure test-only override value for `CAH_OAUTH2_REDIRECT`.
 * @param val Override string, or NULL to clear.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
c_abstract_http_test_set_oauth2_redirect_env(const char *val);

NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
c_abstract_http_test_set_oauth2_redirect_env(const char *val) {
  g_test_oauth2_redirect_override = val;
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

/**
 * @brief Read an environment variable into a heap-duplicated string safely.
 * @param name Environment variable name.
 * @param out_val Output pointer receiving heap string, or NULL if unset/empty.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t dup_env_var(const char *name,
                                                      char **out_val) {
  *out_val = NULL;
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_test_oauth2_redirect_override &&
      strcmp(name, "CAH_OAUTH2_REDIRECT") == 0) {
    if (g_test_oauth2_redirect_override[0] == '\0') {
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    return c_abstract_http_strdup(g_test_oauth2_redirect_override, out_val);
  }
#endif
  {
    char *buf = NULL;
    size_t len = 0;
    if (_dupenv_s(&buf, &len, name) == 0 && buf != NULL) {
      if (buf[0] == '\0') {
        free(buf);
        return C_ABSTRACT_HTTP_SUCCESS;
      }
      *out_val = buf;
    }
    return C_ABSTRACT_HTTP_SUCCESS;
  }
#else
  {
    const char *v = getenv(name);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_test_oauth2_redirect_override &&
        strcmp(name, "CAH_OAUTH2_REDIRECT") == 0) {
      v = g_test_oauth2_redirect_override;
    }
#endif
    if (!v || v[0] == '\0') {
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    return c_abstract_http_strdup(v, out_val);
  }
#endif
}

NO_DISCARD c_abstract_http_error_t http_oauth2_localhost_intercept(
    unsigned short port, const char *html_response, char **out_code,
    char **out_state, char **out_error, char **out_error_desc) {
  char *env_redir = NULL;
  c_abstract_http_error_t env_rc;

  if (out_code)
    *out_code = NULL;
  if (out_state)
    *out_state = NULL;
  if (out_error)
    *out_error = NULL;
  if (out_error_desc)
    *out_error_desc = NULL;

  env_rc = dup_env_var("CAH_OAUTH2_REDIRECT", &env_redir);
  if (env_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return env_rc;
  }
  if (env_redir) {
    c_abstract_http_error_t prc;
    prc = parse_oauth2_redirect_payload(env_redir, 0, out_code, out_state,
                                        out_error, out_error_desc);
    if (prc != C_ABSTRACT_HTTP_SUCCESS) {
      free(env_redir);
      return prc;
    }
    free(env_redir);
    return C_ABSTRACT_HTTP_SUCCESS;
  }

#if defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
#if defined(C_ABSTRACT_HTTP_DOS_WATT32)
  {
    tcp_Socket sock;
    char buf[2048];
    int status = 0;
    int n = 0;
    c_abstract_http_error_t rc;

    if (sock_init() != 0) {
      return C_ABSTRACT_HTTP_ERR_IO;
    }
    if (!tcp_listen(&sock, port, 0, 0, NULL, 0)) {
      return C_ABSTRACT_HTTP_ERR_IO;
    }
    sock_wait_established(&sock, sock_delay, NULL, &status);
    sock_tick(&sock, &status);
    while (!sock_dataready(&sock)) {
      sock_tick(&sock, &status);
    }
    n = sock_fastread(&sock, (unsigned char *)buf, (int)sizeof(buf) - 1);
    if (n <= 0) {
      sock_close(&sock);
      return C_ABSTRACT_HTTP_ERR_IO;
    }
    buf[n] = '\0';
    if (html_response) {
      sock_puts(&sock, (const unsigned char *)html_response);
    }
    sock_close(&sock);
    rc = parse_oauth2_redirect_payload(buf, 1, out_code, out_state, out_error,
                                       out_error_desc);
    return rc;
  }
#else
  {
    char *stdio_mode = NULL;
    c_abstract_http_error_t src;
    (void)port;
    (void)html_response;
    src = dup_env_var("CAH_OAUTH2_STDIO", &stdio_mode);
    if (src != C_ABSTRACT_HTTP_SUCCESS) {
      return src;
    }
    if (stdio_mode) {
      char line[1024];
      free(stdio_mode);
      if (!fgets(line, (int)sizeof(line), stdin)) {
        return C_ABSTRACT_HTTP_ERR_IO;
      }
      return parse_oauth2_redirect_payload(line, 0, out_code, out_state,
                                           out_error, out_error_desc);
    }
    return C_ABSTRACT_HTTP_ERR_NOTSUP;
  }
#endif
#else
  {
    abstract_http_socket_t srv_sock = ABSTRACT_HTTP_INVALID_SOCKET_VAL,
                           cli_sock = ABSTRACT_HTTP_INVALID_SOCKET_VAL;
    struct sockaddr_in saddr;
    char buf[4096];
    c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
    int n;
    int opt = 1;

#if defined(_WIN32)
    {
      WSADATA wsa;
      if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        return C_ABSTRACT_HTTP_ERR_IO;
    }
#endif

    srv_sock = socket(AF_INET, SOCK_STREAM, 0);
    if (srv_sock == ABSTRACT_HTTP_INVALID_SOCKET_VAL) {
      rc = C_ABSTRACT_HTTP_ERR_IO;
      goto cleanup;
    }

    setsockopt(srv_sock, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt,
               sizeof(opt));

    memset(&saddr, 0, sizeof(saddr));
    saddr.sin_family = AF_INET;
    saddr.sin_port = (unsigned short)((((unsigned short)(port) >> 8) & 0xff) |
                                      (((unsigned short)(port) & 0xff) << 8));
    saddr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (bind(srv_sock, (struct sockaddr *)&saddr, sizeof(saddr)) ==
        ABSTRACT_HTTP_SOCKET_ERROR_VAL) {
      rc = C_ABSTRACT_HTTP_ERR_IO;
      goto cleanup;
    }

    if (listen(srv_sock, 1) == ABSTRACT_HTTP_SOCKET_ERROR_VAL) {
      rc = C_ABSTRACT_HTTP_ERR_IO;
      goto cleanup;
    }

    cli_sock = accept(srv_sock, NULL, NULL);
    if (cli_sock == ABSTRACT_HTTP_INVALID_SOCKET_VAL) {
      rc = C_ABSTRACT_HTTP_ERR_IO;
      goto cleanup;
    }

    n = (int)recv(cli_sock, buf, sizeof(buf) - 1, 0);
    if (n <= 0) {
      rc = C_ABSTRACT_HTTP_ERR_IO;
      goto cleanup;
    }
    buf[n] = '\0';

    if (html_response) {
#if defined(_WIN32)
      send(cli_sock, html_response, (int)strlen(html_response), 0);
#elif defined(MSG_NOSIGNAL)
      send(cli_sock, html_response, (size_t)strlen(html_response),
           MSG_NOSIGNAL);
#else
      send(cli_sock, html_response, (size_t)strlen(html_response), 0);
#endif
    }

    rc = parse_oauth2_redirect_payload(buf, 1, out_code, out_state, out_error,
                                       out_error_desc);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }

  cleanup:
    if (cli_sock != ABSTRACT_HTTP_INVALID_SOCKET_VAL)
      ABSTRACT_HTTP_CLOSESOCKET(cli_sock);
    if (srv_sock != ABSTRACT_HTTP_INVALID_SOCKET_VAL)
      ABSTRACT_HTTP_CLOSESOCKET(srv_sock);
#if defined(_WIN32)
    WSACleanup();
#endif
    return rc;
  }
#endif
}
