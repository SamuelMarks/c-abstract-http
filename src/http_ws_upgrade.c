/**
 * @file http_ws_upgrade.c
 * @brief RFC 6455 HTTP/1.1 101 Upgrade handshake, wss:// TLS session binding,
 * and full-duplex ModalityEventLoop upgraded socket I/O pump.
 */

/* clang-format off */
#if defined(_WIN32) || defined(__WIN32__) || defined(__WINDOWS__)
#ifndef _WIN32_WINNT
/** @brief Target Windows Vista+ API level */
#define _WIN32_WINNT 0x0600
#endif
#ifndef WIN32_LEAN_AND_MEAN
/** @brief Exclude rarely-used APIs from Win32 headers */
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#elif !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <c89stringutils_string_extras.h>

#include "c_abstract_http/log.h"
#include "crypto_utils.h"
#include "http_ws_upgrade.h"
#include "ws_config.h"
/* clang-format on */

#if !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Fault-injection mode for upgraded WebSocket `send()` (1=EAGAIN, 2=IO)
 */
static int g_mock_ws_send_mode = 0;

/**
 * @brief Configure test-only upgraded WebSocket `send()` fault mode.
 * @param mode `0` normal, `1` `EWOULDBLOCK`, `2` fatal error.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
c_abstract_http_test_set_ws_send_mode(int mode);

NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
c_abstract_http_test_set_ws_send_mode(int mode) {
  g_mock_ws_send_mode = mode;
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

/**
 * @brief Send bytes over an upgraded raw WebSocket descriptor.
 * @param fd Socket descriptor.
 * @param buf Bytes to transmit.
 * @param len Byte length to transmit.
 * @param out_sent Output byte count written (`0` on `EWOULDBLOCK`).
 * @param out_would_block Output flag set to `1` on transient `EWOULDBLOCK`.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD static c_abstract_http_error_t ws_sock_send(int fd, const void *buf,
                                                       size_t len,
                                                       size_t *out_sent,
                                                       int *out_would_block) {
  int n;
  *out_sent = 0U;
  *out_would_block = 0;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_ws_send_mode == 1) {
#if defined(_WIN32)
    WSASetLastError(WSAEWOULDBLOCK);
#else
    errno = EAGAIN;
#endif
    n = -1;
  } else if (g_mock_ws_send_mode == 2) {
#if defined(_WIN32)
    WSASetLastError(WSAECONNRESET);
#else
    errno = EPIPE;
#endif
    n = -1;
  } else
#endif
  {
#if defined(_WIN32)
    n = send((SOCKET)fd, (const char *)buf, (int)len, 0);
#elif defined(MSG_NOSIGNAL)
    n = (int)send(fd, buf, len, MSG_NOSIGNAL);
#else
    n = (int)send(fd, buf, len, 0);
#endif
  }
  if (n > 0) {
    *out_sent = (size_t)n;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (n < 0) {
#if defined(_WIN32)
    if (WSAGetLastError() == WSAEWOULDBLOCK) {
      *out_would_block = 1;
      return C_ABSTRACT_HTTP_SUCCESS;
    }
#else
    if (errno == EAGAIN
#if defined(EWOULDBLOCK) && (!defined(EAGAIN) || (EWOULDBLOCK != EAGAIN))
        || errno == EWOULDBLOCK
#endif
    ) {
      *out_would_block = 1;
      return C_ABSTRACT_HTTP_SUCCESS;
    }
#endif
  }
  return C_ABSTRACT_HTTP_ERR_IO;
}

/**
 * @brief Resolve active TLS hook table for a `wss://` WebSocket connection.
 * @param sctx WebSocket stream context.
 * @param out_hooks Output pointer receiving resolved TLS hook table or NULL.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
ws_resolve_tls_hooks(const struct ws_stream_ctx *sctx,
                     const struct HttpRawTlsHooks **out_hooks) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_ws_send_mode == 3) {
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }
  if (g_mock_ws_send_mode == 4) {
    *out_hooks = NULL;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
#endif
  if (sctx->has_custom_tls) {
    *out_hooks = &sctx->tls_hooks;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  return c_abstract_http_get_default_tls_hooks(out_hooks);
}

/**
 * @brief Close a TLS session (ignoring secondary close error) and socket fd,
 * returning @p orig_rc.
 * @param hooks Active TLS hooks.
 * @param tls_sess Active TLS session or NULL.
 * @param fd Socket descriptor to close.
 * @param orig_rc Primary error enum to return.
 * @return @p orig_rc or TLS close error if @p orig_rc was success.
 */
NO_DISCARD static c_abstract_http_error_t
ws_close_tls_and_fd(const struct HttpRawTlsHooks *hooks, void *tls_sess, int fd,
                    c_abstract_http_error_t orig_rc) {
  if (tls_sess && hooks && hooks->close) {
    c_abstract_http_error_t trc = hooks->close(tls_sess);
    if (trc != C_ABSTRACT_HTTP_SUCCESS) {
      return cah_ws_close_fd_and_return(NULL, fd, trc);
    }
  }
  return cah_ws_close_fd_and_return(NULL, fd, orig_rc);
}

/**
 * @brief Parse a `ws://`, `wss://`, `http://`, or `https://` URL into host,
 * port, path, and TLS flag.
 * @param url Input URL string.
 * @param out_host Allocated hostname string.
 * @param out_port Parsed TCP port number.
 * @param out_path Allocated request path string.
 * @param out_is_tls Non-zero when TLS (`wss://` / `https://`) is required.
 * @return C_ABSTRACT_HTTP_SUCCESS, C_ABSTRACT_HTTP_ERR_INVAL, or
 * C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
ws_parse_connect_url(const char *url, char **out_host, int *out_port,
                     char **out_path, int *out_is_tls) {
  const char *p;
  const char *slash;
  const char *colon;
  size_t host_len;
  int default_port = 80;
  c_abstract_http_error_t rc;

  *out_is_tls = 0;
  if (strncmp(url, "ws://", 5) == 0) {
    p = url + 5;
  } else if (strncmp(url, "http://", 7) == 0) {
    p = url + 7;
  } else if (strncmp(url, "wss://", 6) == 0) {
    p = url + 6;
    *out_is_tls = 1;
    default_port = 443;
  } else if (strncmp(url, "https://", 8) == 0) {
    p = url + 8;
    *out_is_tls = 1;
    default_port = 443;
  } else {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  slash = strchr(p, '/');
  colon = strchr(p, ':');
  if (colon && (!slash || colon < slash)) {
    long parsed_port = strtol(colon + 1, NULL, 10);
    host_len = (size_t)(colon - p);
    if (parsed_port <= 0L || parsed_port > 65535L) {
      return C_ABSTRACT_HTTP_ERR_INVAL;
    }
    *out_port = (int)parsed_port;
  } else {
    host_len = slash ? (size_t)(slash - p) : strlen(p);
    *out_port = default_port;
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

  rc = c_abstract_http_strdup(slash ? slash : "/", out_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(*out_host);
    *out_host = NULL;
    return rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Flush queued outbound WebSocket bytes onto `sctx->upgraded_fd` (or
 * `sctx->tls_session` for `wss://`) while holding `sctx->mutex`, and update
 * `ModalityEventLoop` write interest.
 * @param sctx Active upgraded WebSocket stream context.
 * @return C_ABSTRACT_HTTP_SUCCESS or I/O / loop error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_ws_flush_upgraded_queue_locked(struct ws_stream_ctx *sctx) {
  while (sctx->queue_len > 0 && sctx->has_upgraded_fd) {
    if (sctx->tls_session) {
      size_t nw = 0;
      int twant = 0;
      c_abstract_http_error_t trc = sctx->tls_hooks.write(
          sctx->tls_session, sctx->queue, sctx->queue_len, &nw, &twant);
      if (trc != C_ABSTRACT_HTTP_SUCCESS) {
        sctx->tls_want = twant;
        return trc;
      }
      sctx->tls_want = twant;
      if (nw > 0) {
        memmove(sctx->queue, sctx->queue + nw, sctx->queue_len - nw);
        sctx->queue_len -= nw;
      } else if (twant != 0) {
        break;
      } else {
        return C_ABSTRACT_HTTP_ERR_IO;
      }
    } else {
      size_t un = 0U;
      int wb = 0;
      c_abstract_http_error_t src_rc = ws_sock_send(
          sctx->upgraded_fd, sctx->queue, sctx->queue_len, &un, &wb);
      if (src_rc != C_ABSTRACT_HTTP_SUCCESS) {
        return src_rc;
      }
      if (wb) {
        break;
      }
      memmove(sctx->queue, sctx->queue + un, sctx->queue_len - un);
      sctx->queue_len -= un;
    }
  }
  if (sctx->loop_registered && sctx->loop && sctx->has_upgraded_fd) {
    int want = HTTP_LOOP_READ | HTTP_LOOP_ERROR;
    if (sctx->queue_len > 0 || sctx->tls_want == 2) {
      want |= HTTP_LOOP_WRITE;
    }
    return http_loop_mod_fd(sctx->loop, sctx->upgraded_fd, want);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Internal parser message interceptor handling RFC 6455 PING->PONG
 * auto-reply on upgraded sockets and forwarding to `user_on_msg`.
 * @param ev Parsed WebSocket event.
 * @param user_data Pointer to `struct ws_stream_ctx`.
 * @return C_ABSTRACT_HTTP_SUCCESS or callback/send error enum.
 */
NO_DISCARD static c_abstract_http_error_t
ws_upgraded_on_msg_cb(const struct c_abstract_http_ws_event *ev,
                      void *user_data) {
  struct ws_stream_ctx *sctx = (struct ws_stream_ctx *)user_data;
  if (ev->opcode == C_ABSTRACT_HTTP_WS_OPCODE_PING && sctx->owner_req) {
    c_abstract_http_error_t prc;
    prc =
        c_abstract_http_ws_send(sctx->owner_req, C_ABSTRACT_HTTP_WS_OPCODE_PONG,
                                ev->payload, ev->payload_len);
    if (prc != C_ABSTRACT_HTTP_SUCCESS) {
      return prc;
    }
  }
  if (sctx->user_on_msg) {
    return sctx->user_on_msg(ev, sctx->user_cb_data);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Internal parser error interceptor forwarding to `user_on_err`.
 * @param error_code Framing error code.
 * @param user_data Pointer to `struct ws_stream_ctx`.
 * @return C_ABSTRACT_HTTP_SUCCESS or user callback error enum.
 */
NO_DISCARD static c_abstract_http_error_t
ws_upgraded_on_err_cb(int error_code, void *user_data) {
  struct ws_stream_ctx *sctx = (struct ws_stream_ctx *)user_data;
  if (sctx->user_on_err) {
    return sctx->user_on_err(error_code, sctx->user_cb_data);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Internal parser close interceptor marking peer closure and forwarding
 * to `user_on_close`.
 * @param status_code RFC 6455 close status code.
 * @param user_data Pointer to `struct ws_stream_ctx`.
 * @return C_ABSTRACT_HTTP_SUCCESS or user callback error enum.
 */
NO_DISCARD static c_abstract_http_error_t
ws_upgraded_on_close_cb(int status_code, void *user_data) {
  struct ws_stream_ctx *sctx = (struct ws_stream_ctx *)user_data;
  sctx->peer_closed = 1;
  if (sctx->user_on_close) {
    return sctx->user_on_close(status_code, sctx->user_cb_data);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Full-duplex `ModalityEventLoop` I/O callback driving an upgraded
 * WebSocket socket (plain `ws://` or TLS `wss://`).
 * @param loop Active event loop.
 * @param fd Upgraded socket descriptor.
 * @param revents Triggered `HttpLoopEvent` bitmask.
 * @param user_data Pointer to owning `struct HttpRequest`.
 * @return C_ABSTRACT_HTTP_SUCCESS or callback/protocol error enum.
 */
NO_DISCARD static c_abstract_http_error_t
ws_upgraded_loop_cb(struct ModalityEventLoop *loop, int fd, int revents,
                    void *user_data) {
  struct HttpRequest *req = (struct HttpRequest *)user_data;
  struct ws_stream_ctx *sctx = (struct ws_stream_ctx *)req->ws_ctx;
  c_abstract_http_error_t rc;

  (void)loop;
  if ((revents & HTTP_LOOP_WRITE) ||
      (sctx->tls_session && sctx->queue_len > 0 && sctx->tls_want == 1 &&
       (revents & HTTP_LOOP_READ))) {
    int should_close = 0;
    rc = abstract_http_mutex_lock(sctx->mutex);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    rc = cah_ws_flush_upgraded_queue_locked(sctx);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      c_abstract_http_error_t u_rc = abstract_http_mutex_unlock(sctx->mutex);
      if (u_rc != C_ABSTRACT_HTTP_SUCCESS) {
        return u_rc;
      }
      return cah_ws_fail_upgraded_socket(sctx, rc);
    }
    should_close = (sctx->close_requested && sctx->queue_len == 0) ? 1 : 0;
    rc = abstract_http_mutex_unlock(sctx->mutex);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    if (should_close) {
      return cah_ws_close_upgraded_socket(sctx);
    }
  }

  if ((revents & (HTTP_LOOP_READ | HTTP_LOOP_ERROR)) && sctx->has_upgraded_fd) {
    unsigned char rbuf[4096];
    if (sctx->tls_session) {
      size_t nr = 0;
      int twant = 0;
      rc = sctx->tls_hooks.read(sctx->tls_session, rbuf, sizeof(rbuf), &nr,
                                &twant);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        sctx->tls_want = twant;
        return cah_ws_fail_upgraded_socket(sctx, rc);
      }
      sctx->tls_want = twant;
      if (nr > 0) {
        rc = ws_parser_feed(&sctx->async_parser, rbuf, nr);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          return cah_ws_fail_upgraded_socket(sctx, rc);
        }
        if (sctx->peer_closed) {
          return cah_ws_close_upgraded_socket(sctx);
        }
      } else if (twant == 0) {
        rc = cah_ws_close_upgraded_socket(sctx);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          return rc;
        }
        if (!sctx->peer_closed && sctx->user_on_close) {
          sctx->peer_closed = 1;
          return sctx->user_on_close(1006, sctx->user_cb_data);
        }
      } else if (twant == 2 && sctx->loop_registered && sctx->loop) {
        return http_loop_mod_fd(
            sctx->loop, fd, HTTP_LOOP_READ | HTTP_LOOP_WRITE | HTTP_LOOP_ERROR);
      }
    } else {
      int is_wb = 0;
#if defined(_WIN32)
      int n = recv((SOCKET)fd, (char *)rbuf, (int)sizeof(rbuf), 0);
      if (n < 0 && WSAGetLastError() == WSAEWOULDBLOCK) {
        is_wb = 1;
      }
#else
      int n = (int)recv(fd, rbuf, sizeof(rbuf), 0);
      if (n < 0 && (errno == EAGAIN
#if defined(EWOULDBLOCK) && (!defined(EAGAIN) || (EWOULDBLOCK != EAGAIN))
                    || errno == EWOULDBLOCK
#endif
                    )) {
        is_wb = 1;
      }
#endif
      if (n > 0) {
        rc = ws_parser_feed(&sctx->async_parser, rbuf, (size_t)n);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          return cah_ws_fail_upgraded_socket(sctx, rc);
        }
        if (sctx->peer_closed) {
          return cah_ws_close_upgraded_socket(sctx);
        }
      } else if (!is_wb) {
        rc = cah_ws_close_upgraded_socket(sctx);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          return rc;
        }
        if (!sctx->peer_closed && sctx->user_on_close) {
          sctx->peer_closed = 1;
          return sctx->user_on_close(1006, sctx->user_cb_data);
        }
      }
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Connect TCP (and optional TLS `wss://`) socket and perform RFC 6455
 * HTTP/1.1 `101 Switching Protocols` handshake, returning the upgraded socket
 * and any pipelined frame bytes.
 * @param req Initialized WebSocket request containing `Sec-WebSocket-Key`.
 * @param sctx WebSocket stream context receiving optional TLS session.
 * @param config Active client HTTP/TLS configuration.
 * @param host Target hostname/IP.
 * @param port Target TCP port.
 * @param path Request path.
 * @param is_tls Non-zero to establish a TLS session via `sctx->tls_hooks`.
 * @param out_fd Output upgraded socket descriptor.
 * @param rem_buf Buffer receiving trailing bytes after header terminator.
 * @param out_rem_len Number of trailing bytes written into `rem_buf`.
 * @return C_ABSTRACT_HTTP_SUCCESS or handshake/TLS/I/O error enum.
 */
NO_DISCARD static c_abstract_http_error_t
ws_perform_101_handshake(const struct HttpRequest *req,
                         struct ws_stream_ctx *sctx,
                         const struct HttpConfig *config, const char *host,
                         int port, const char *path, int is_tls, int *out_fd,
                         unsigned char rem_buf[4096], size_t *out_rem_len) {
  struct sockaddr_in addr;
  char req_buf[2048];
  char rx_buf[4096];
  size_t rx_len = 0;
  char *hdr_end = NULL;
  const char *client_key = NULL;
  const char *accept_hdr = NULL;
  void *tls_sess = NULL;
  size_t i;
  int off = 0;
  int sock_fd = -1;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
#if defined(_WIN32)
  int wsa_started = 0;
#endif

#if defined(_WIN32)
  {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
      return C_ABSTRACT_HTTP_ERR_IO;
    }
    wsa_started = 1;
  }
#endif

  rc = http_headers_get(&req->headers, "Sec-WebSocket-Key", &client_key);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_port = math_ws_htons((uint16_t)port);
  if (strcmp(host, "127.0.0.1") == 0) {
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  } else {
#if defined(_MSC_VER) && _MSC_VER < 1400
    struct hostent *he = gethostbyname(host);
    char *first_addr = NULL;
    if (he && he->h_addr_list) {
      memcpy(&first_addr, (const void *)he->h_addr_list, sizeof(first_addr));
    }
    if (!first_addr) {
      rc = C_ABSTRACT_HTTP_ERR_IO;
      goto cleanup;
    }
    memcpy(&addr.sin_addr, first_addr, (size_t)he->h_length);
#else
    struct addrinfo hints;
    struct addrinfo *ai_res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, NULL, &hints, &ai_res) != 0 || !ai_res) {
      rc = C_ABSTRACT_HTTP_ERR_IO;
      goto cleanup;
    }
    memcpy(&addr, ai_res->ai_addr, sizeof(struct sockaddr_in));
    addr.sin_port = math_ws_htons((uint16_t)port);
    freeaddrinfo(ai_res);
#endif
  }

  sock_fd = (int)socket(AF_INET, SOCK_STREAM, 0);
  if (sock_fd < 0) {
    rc = C_ABSTRACT_HTTP_ERR_IO;
    goto cleanup;
  }
#if defined(SO_NOSIGPIPE)
  {
    int nosig = 1;
    setsockopt(sock_fd, SOL_SOCKET, SO_NOSIGPIPE, (const char *)&nosig,
               sizeof(nosig));
  }
#endif
#if defined(_WIN32)
  if (connect((SOCKET)sock_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
#else
  if (connect(sock_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
#endif
    rc = C_ABSTRACT_HTTP_ERR_CONNREFUSED;
    goto cleanup;
  }

  if (is_tls) {
    int hwant = 1;
    rc = sctx->tls_hooks.open(sctx->tls_hooks.provider_data, sock_fd, host,
                              config, &tls_sess);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    while (hwant != 0) {
      hwant = 0;
      rc = sctx->tls_hooks.handshake(tls_sess, &hwant);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
    }
  }

#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  off = sprintf_s(req_buf, sizeof(req_buf),
                  "GET %s HTTP/1.1\r\nHost: %s:%d\r\n", path, host, port);
#else
  off = c89stringutils_snprintf(req_buf, sizeof(req_buf),
                                "GET %s HTTP/1.1\r\nHost: %s:%d\r\n", path,
                                host, port);
#endif
  for (i = 0; i < req->headers.count; ++i) {
    size_t klen = strlen(req->headers.headers[i].key);
    size_t vlen = strlen(req->headers.headers[i].value);
    if ((size_t)off + klen + vlen + 6U < sizeof(req_buf)) {
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
      off +=
          sprintf_s(req_buf + off, sizeof(req_buf) - (size_t)off, "%s: %s\r\n",
                    req->headers.headers[i].key, req->headers.headers[i].value);
#else
      off += c89stringutils_snprintf(
          req_buf + off, sizeof(req_buf) - (size_t)off, "%s: %s\r\n",
          req->headers.headers[i].key, req->headers.headers[i].value);
#endif
    }
  }
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  strcat_s(req_buf, sizeof(req_buf), "\r\n");
#else
  strcat(req_buf, "\r\n");
#endif
  off += 2;

  if (is_tls) {
    size_t sent = 0;
    while (sent < (size_t)off) {
      size_t nw = 0;
      int twant = 0;
      rc = sctx->tls_hooks.write(tls_sess, req_buf + sent, (size_t)off - sent,
                                 &nw, &twant);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      if (nw == 0 && twant == 0) {
        rc = C_ABSTRACT_HTTP_ERR_IO;
        goto cleanup;
      }
      sent += nw;
    }
  } else {
    size_t hs_sent = 0U;
    int hs_wb = 0;
    rc = ws_sock_send(sock_fd, req_buf, (size_t)off, &hs_sent, &hs_wb);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    if (hs_sent == 0U) {
      rc = C_ABSTRACT_HTTP_ERR_IO;
      goto cleanup;
    }
  }

  while (rx_len + 1U < sizeof(rx_buf)) {
    if (is_tls) {
      size_t nr = 0;
      int twant = 0;
      rc = sctx->tls_hooks.read(tls_sess, rx_buf + rx_len,
                                sizeof(rx_buf) - 1U - rx_len, &nr, &twant);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      if (nr == 0 && twant == 0) {
        break;
      }
      rx_len += nr;
    } else {
#if defined(_WIN32)
      int n = (int)recv((SOCKET)sock_fd, rx_buf + rx_len,
                        (int)(sizeof(rx_buf) - 1U - rx_len), 0);
#else
      int n =
          (int)recv(sock_fd, rx_buf + rx_len, sizeof(rx_buf) - 1U - rx_len, 0);
#endif
      if (n <= 0) {
        break;
      }
      rx_len += (size_t)n;
    }
    rx_buf[rx_len] = '\0';
    hdr_end = strstr(rx_buf, "\r\n\r\n");
    if (hdr_end) {
      break;
    }
  }

  if (!hdr_end || strncmp(rx_buf, "HTTP/1.1 101", 12) != 0) {
    rc = C_ABSTRACT_HTTP_ERR_WS_HANDSHAKE;
    goto cleanup;
  }

  {
    size_t hdr_bytes = (size_t)((hdr_end + 4) - rx_buf);
    char *line = rx_buf;
    *out_rem_len = rx_len - hdr_bytes;
    if (*out_rem_len > 0) {
      memcpy(rem_buf, rx_buf + hdr_bytes, *out_rem_len);
    }
    *hdr_end = '\0';
    while (line && *line) {
      char *next = strstr(line, "\r\n");
      char *colon;
      if (next) {
        *next = '\0';
      }
      colon = strchr(line, ':');
      if (colon) {
        *colon = '\0';
        if (c89stringutils_strcasecmp(line, "Sec-WebSocket-Accept") == 0) {
          accept_hdr = colon + 1;
          while (*accept_hdr == ' ' || *accept_hdr == '\t') {
            accept_hdr++;
          }
        }
      }
      line = next ? (next + 2) : NULL;
    }
  }

  if (!accept_hdr) {
    rc = C_ABSTRACT_HTTP_ERR_WS_HANDSHAKE;
    goto cleanup;
  }

  rc = ws_verify_accept(client_key, accept_hdr);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

#if defined(_WIN32)
  {
    u_long mode = 1;
    ioctlsocket((SOCKET)sock_fd, (long)FIONBIO, &mode);
  }
#else
  {
    int fl = fcntl(sock_fd, F_GETFL, 0);
    if (fl >= 0) {
      fcntl(sock_fd, F_SETFL, fl | O_NONBLOCK);
    }
  }
#endif

  sctx->tls_session = tls_sess;
  sctx->tls_want = 0;
#if defined(_WIN32)
  sctx->wsa_started = wsa_started;
#endif
  *out_fd = sock_fd;
  return C_ABSTRACT_HTTP_SUCCESS;

cleanup:
  if (sock_fd >= 0) {
#if defined(_WIN32)
    c_abstract_http_error_t cl_rc =
        ws_close_tls_and_fd(&sctx->tls_hooks, tls_sess, sock_fd, rc);
    if (cl_rc != C_ABSTRACT_HTTP_SUCCESS) {
      if (wsa_started) {
        WSACleanup();
      }
      return cl_rc;
    }
    if (wsa_started) {
      WSACleanup();
    }
    return rc;
#else
    return ws_close_tls_and_fd(&sctx->tls_hooks, tls_sess, sock_fd, rc);
#endif
  }
#if defined(_WIN32)
  if (wsa_started) {
    WSACleanup();
  }
#endif
  return rc;
}
#endif

/** @brief Connect, upgrade, detach raw socket, and register on event loop */
NO_DISCARD c_abstract_http_error_t c_abstract_http_ws_async_connect(
    struct HttpClient *client, struct HttpRequest *req,
    c_abstract_http_ws_on_message on_msg, c_abstract_http_ws_on_error on_err,
    c_abstract_http_ws_on_close on_close, void *user_data) {
#if defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
  (void)client;
  (void)req;
  (void)on_msg;
  (void)on_err;
  (void)on_close;
  (void)user_data;
  return C_ABSTRACT_HTTP_ERR_NOTSUP;
#else
  char *host = NULL;
  char *path = NULL;
  int port = 80;
  int is_tls = 0;
  int sock_fd = -1;
  int created_ctx = 0;
  unsigned char rem_buf[4096];
  size_t rem_len = 0;
  struct ws_stream_ctx *sctx = NULL;
  int init_ev;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t cl_rc;

  if (!client || !req || !req->url || !client->loop) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  created_ctx = (req->ws_ctx == NULL) ? 1 : 0;
  if (!req->ws_ctx) {
    rc = c_abstract_http_ws_init(req, NULL);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }
  sctx = (struct ws_stream_ctx *)req->ws_ctx;
  sctx->owner_req = req;
  sctx->user_on_msg = on_msg;
  sctx->user_on_err = on_err;
  sctx->user_on_close = on_close;
  sctx->user_cb_data = user_data;
  sctx->peer_closed = 0;

  if (!sctx->has_async_parser) {
    rc = ws_parser_init(&sctx->async_parser, ws_upgraded_on_msg_cb,
                        ws_upgraded_on_err_cb, ws_upgraded_on_close_cb, sctx);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    sctx->has_async_parser = 1;
  }

  rc = ws_parse_connect_url(req->url, &host, &port, &path, &is_tls);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (is_tls) {
    const struct HttpRawTlsHooks *resolved_hooks = NULL;
    rc = ws_resolve_tls_hooks(sctx, &resolved_hooks);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    if (!resolved_hooks) {
      rc = C_ABSTRACT_HTTP_ERR_NOTSUP;
      goto cleanup;
    }
    sctx->tls_hooks = *resolved_hooks;
  }

  rc = ws_perform_101_handshake(req, sctx, &client->config, host, port, path,
                                is_tls, &sock_fd, rem_buf, &rem_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  free(host);
  host = NULL;
  free(path);
  path = NULL;

  sctx->loop = client->loop;
  sctx->upgraded_fd = sock_fd;
  sctx->has_upgraded_fd = 1;

  if (rem_len > 0) {
    rc = ws_parser_feed(&sctx->async_parser, rem_buf, rem_len);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (sctx->peer_closed) {
    sctx->loop = NULL;
    return cah_ws_close_upgraded_socket(sctx);
  }

  init_ev = HTTP_LOOP_READ | HTTP_LOOP_ERROR;
  if (sctx->queue_len > 0) {
    init_ev |= HTTP_LOOP_WRITE;
  }
  rc = http_loop_add_fd(client->loop, sock_fd, init_ev, ws_upgraded_loop_cb,
                        req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  sctx->loop_registered = 1;
  return C_ABSTRACT_HTTP_SUCCESS;

cleanup:;
  free(host);
  free(path);
  cl_rc = cah_ws_close_upgraded_socket(sctx);
  if (cl_rc != C_ABSTRACT_HTTP_SUCCESS) {
    sctx->loop = NULL;
    rc = cl_rc;
    goto ws_async_cleanup_ctx;
  }
  sctx->loop = NULL;
ws_async_cleanup_ctx:;
  if (created_ctx) {
    c_abstract_http_error_t fr_rc = c_abstract_http_ws_free(req);
    if (fr_rc != C_ABSTRACT_HTTP_SUCCESS) {
      return fr_rc;
    }
  } else {
    sctx->owner_req = NULL;
    sctx->user_on_msg = NULL;
    sctx->user_on_err = NULL;
    sctx->user_on_close = NULL;
    sctx->user_cb_data = NULL;
  }
  return (cl_rc != C_ABSTRACT_HTTP_SUCCESS) ? cl_rc : rc;
#endif
}

#if !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
/**
 * @brief Timer callback waking `cah_ws_sync_upgraded_socket_loop` to poll
 * cooperative `exit_flag`.
 * @param loop Active sync event loop.
 * @param timer_id Fired timer ID.
 * @param user_data Unused context.
 * @return C_ABSTRACT_HTTP_SUCCESS or `http_loop_stop` error enum.
 */
NO_DISCARD static c_abstract_http_error_t
ws_sync_exit_poll_timer_cb(struct ModalityEventLoop *loop, int timer_id,
                           void *user_data) {
  (void)timer_id;
  (void)user_data;
  return http_loop_stop(loop);
}
#endif

/*
 * @brief Synchronous RFC 6455 upgraded-socket (`ws://` / `wss://`) read/write
 * loop when `client->send` is NULL.
 * @param client HTTP client configuration holder.
 * @param req WebSocket request with `ws://` or `wss://` URL.
 * @param on_msg Message callback.
 * @param on_err Error callback.
 * @param on_close Close callback.
 * @param user_data Callback context.
 * @param exit_flag Optional cooperative termination flag.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_ws_sync_upgraded_socket_loop(
    struct HttpClient *client, struct HttpRequest *req,
    c_abstract_http_ws_on_message on_msg, c_abstract_http_ws_on_error on_err,
    c_abstract_http_ws_on_close on_close, void *user_data,
    volatile int *exit_flag) {
#if defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
  (void)client;
  (void)req;
  (void)on_msg;
  (void)on_err;
  (void)on_close;
  (void)user_data;
  (void)exit_flag;
  return C_ABSTRACT_HTTP_ERR_NOTSUP;
#else
  struct ModalityEventLoop *sync_loop = NULL;
  struct HttpClient tmp_cli;
  struct ws_stream_ctx *sctx = NULL;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t cl_rc = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t lp_rc = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t fr_rc = C_ABSTRACT_HTTP_SUCCESS;
  cah_cppcheck_mut_ptr(exit_flag);

  if (!req->url) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  rc = http_loop_init(&sync_loop);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    if (on_err) {
      c_abstract_http_error_t err_rc = on_err(rc, user_data);
      if (err_rc != C_ABSTRACT_HTTP_SUCCESS) {
        return err_rc;
      }
    }
    return rc;
  }

  tmp_cli = *client;
  tmp_cli.loop = sync_loop;
  rc = c_abstract_http_ws_async_connect(&tmp_cli, req, on_msg, on_err, on_close,
                                        user_data);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto notify_sync_connect_err;
  }

  sctx = (struct ws_stream_ctx *)req->ws_ctx;
  while (sctx && sctx->has_upgraded_fd) {
    int tid = 0;
    if (exit_flag && *exit_flag) {
      break;
    }
    if (exit_flag) {
      rc = http_loop_add_timer(sync_loop, 15, ws_sync_exit_poll_timer_cb, NULL,
                               &tid);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto finish_sync_ws;
      }
    }
    rc = http_loop_run(sync_loop);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto finish_sync_ws;
    }
  }
  goto finish_sync_ws;

notify_sync_connect_err:;
  if (on_err) {
    c_abstract_http_error_t saved_err = rc;
    rc = on_err(saved_err, user_data);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto finish_sync_ws;
    }
    rc = saved_err;
  }

finish_sync_ws:;
  sctx = (struct ws_stream_ctx *)req->ws_ctx;
  if (sctx) {
    cl_rc = cah_ws_close_upgraded_socket(sctx);
    if (cl_rc != C_ABSTRACT_HTTP_SUCCESS) {
      sctx->loop = NULL;
      goto finish_sync_loop_free;
    }
    sctx->loop = NULL;
  }
finish_sync_loop_free:;
  lp_rc = http_loop_free(sync_loop);
  if (lp_rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto finish_sync_ws_ctx_free;
  }
finish_sync_ws_ctx_free:;
  fr_rc = c_abstract_http_ws_free(req);
  if (fr_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return fr_rc;
  }
  if (lp_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return lp_rc;
  }
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  if (cl_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return cl_rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
#endif
}
