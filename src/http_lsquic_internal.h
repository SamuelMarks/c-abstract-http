/**
 * @file http_lsquic_internal.h
 * @brief Shared internal structures and socket definitions for the LiteSpeed
 * QUIC (lsquic) HTTP/3 transport backend.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_LSQUIC_INTERNAL_H
#define C_ABSTRACT_HTTP_HTTP_LSQUIC_INTERNAL_H

/* clang-format off */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
/** @brief Exclude rarely-used APIs from Win32 headers */
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

#include <c_abstract_http/http_lsquic.h>
#include <c_abstract_http/http_raw.h>
#include <c_abstract_http/http_types.h>
#include "c_abstract_http/log.h"
#include "crypto_utils.h"

#if defined(C_ABSTRACT_HTTP_TEST_OOM) && !defined(C_ABSTRACT_HTTP_HAVE_REAL_LSQUIC)
#include "mock_stubs/mock_lsquic.h"
#else
#include <lsquic.h>
#endif
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_LSQUIC)
#if defined(_WIN32)
/** @brief Platform UDP socket descriptor type */
typedef SOCKET lsq_udp_sock_t;
/** @brief Invalid UDP socket sentinel */
#define LSQ_INVALID_SOCK INVALID_SOCKET
/** @brief Close UDP socket descriptor */
#define LSQ_CLOSE_SOCK(s) closesocket(s)
#else
/** @brief Platform UDP socket descriptor type */
typedef int lsq_udp_sock_t;
/** @brief Invalid UDP socket sentinel */
#define LSQ_INVALID_SOCK (-1)
/** @brief Close UDP socket descriptor */
#define LSQ_CLOSE_SOCK(s) close(s)
#endif
#endif

/** @brief Growable HTTP/3 byte buffer */
struct lsq_h3_buf {
  /** @brief Byte array */
  uint8_t *data;
  /** @brief Used length */
  size_t len;
  /** @brief Allocated capacity */
  size_t cap;
};

/** @brief Per-stream state for lsquic HTTP/3 transactions */
struct lsquic_stream_ctx {
  /** @brief Originating request descriptor for streaming uploads */
  const struct HttpRequest *req;
  /** @brief Serialized request HTTP/3 stream bytes */
  struct lsq_h3_buf tx;
  /** @brief Transmitted offset */
  size_t tx_off;
  /** @brief Accumulated response HTTP/3 stream bytes */
  struct lsq_h3_buf rx;
  /** @brief Non-zero once streaming read_chunk reaches EOF */
  int chunk_eof;
  /** @brief Stream completion flag */
  int done;
  /** @brief Stream error code */
  c_abstract_http_error_t err;
};

/** @brief Active batch queue bound to `ea_stream_if_ctx` during dispatch */
struct lsq_batch_state {
  /** @brief Array of stream contexts */
  struct lsquic_stream_ctx *streams;
  /** @brief Total stream count */
  size_t count;
  /** @brief Next unassigned stream index */
  size_t next_idx;
};

/** @brief Internal struct HttpTransportContext */
struct HttpTransportContext {
  /** @brief LiteSpeed QUIC engine handle */
  lsquic_engine_t *engine;
  /** @brief Engine settings */
  struct lsquic_engine_settings settings;
  /** @brief Active batch state for stream callbacks */
  struct lsq_batch_state active_batch;
  /** @brief Configuration applied flag */
  int is_configured;
  /** @brief Peer verification flag */
  int verify_peer;
  /** @brief Timeout in milliseconds */
  unsigned int timeout_ms;
  /** @brief Parsed MASQUE/HTTP3 proxy hostname */
  char *proxy_host;
  /** @brief Parsed MASQUE/HTTP3 proxy UDP port */
  unsigned short proxy_port;
#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_LSQUIC)
  /** @brief Active UDP socket descriptor during QUIC dispatch */
  lsq_udp_sock_t udp_fd;
  /** @brief Non-zero once lsq_cb_on_conn_closed fires for active connection */
  int active_conn_closed;
#endif
  /** @brief Configuration struct */
  struct HttpConfig config;
};

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_LSQUIC_INTERNAL_H */
