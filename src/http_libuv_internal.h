/**
 * @file http_libuv_internal.h
 * @brief Shared internal structures, TLS BIO guards, and libuv callback/pool
 * prototypes for the libuv TCP HTTP transport backend.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_LIBUV_INTERNAL_H
#define C_ABSTRACT_HTTP_HTTP_LIBUV_INTERNAL_H

/* clang-format off */
#if !defined(_WIN32)
#ifndef _DEFAULT_SOURCE
/** @brief Enable POSIX/BSD system extensions */
#define _DEFAULT_SOURCE 1
#endif
#ifndef _POSIX_C_SOURCE
/** @brief Target POSIX.1-2008 API level */
#define _POSIX_C_SOURCE 200809L
#endif
#endif
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <c_abstract_http/event_loop.h>
#include <c_abstract_http/http_libuv.h>
#include <c_abstract_http/http_types.h>
#include "c_abstract_http/log.h"
#include "crypto_utils.h"

#if !defined(C_ABSTRACT_HTTP_TEST_OOM)
#if defined(C_ABSTRACT_HTTP_USE_WOLFSSL)
#include <wolfssl/options.h>
#include <wolfssl/openssl/ssl.h>
#include <wolfssl/openssl/x509.h>
/** @brief Indicator that OpenSSL memory-BIO TLS framing is enabled for libuv */
#define CAH_UV_HAVE_OSSL_BIO 1
#elif defined(C_ABSTRACT_HTTP_USE_OPENSSL) || defined(C_ABSTRACT_HTTP_USE_LIBRESSL) || defined(C_ABSTRACT_HTTP_USE_BORINGSSL)
#include <openssl/bio.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
/** @brief Indicator that OpenSSL memory-BIO TLS framing is enabled for libuv */
#define CAH_UV_HAVE_OSSL_BIO 1
#elif defined(C_ABSTRACT_HTTP_USE_MBEDTLS)
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
/** @brief Indicator that mbedTLS custom-BIO TLS framing is enabled for libuv */
#define CAH_UV_HAVE_MBED_BIO 1
#endif
#endif

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
/** @brief Exclude rarely-used APIs from Win32 headers */
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#if defined(_MSC_VER)
#include <BaseTsd.h>
/** @brief Signed size type typedef for MSVC */
typedef SSIZE_T ssize_t;
#endif
#else
#include <netdb.h>
#include <sys/socket.h>
#include <sys/types.h>
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
#include "mock_stubs/mock_libuv.h"
#else
#include <uv.h>
#endif
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Fault-injection flag for pooled libuv connection teardown */
extern int g_cah_mock_uv_pool_close_fail;
#endif

/** @brief Pooled HTTP/1.1 keep-alive connection in `HttpTransportContext` */
struct UvIdleConn {
  int is_https;                    /**< 1 for https://, 0 for http:// */
  char *host;                      /**< Origin hostname */
  int port;                        /**< Origin TCP port */
  char *proxy_url;                 /**< Optional proxy URL or NULL */
  uv_loop_t loop;                  /**< Owning libuv event loop */
  uv_tcp_t socket;                 /**< Connected libuv TCP socket */
  abstract_http_int64_t stored_ms; /**< Timestamp (ms) when parked */
};

/** @brief Internal struct HttpTransportContext */
struct HttpTransportContext {
  /** @brief Configuration settings */
  struct HttpConfig config;
  /** @brief Dynamic array of pooled keep-alive connection pointers */
  struct UvIdleConn **idle_pool;
  /** @brief Number of active pooled connections */
  size_t idle_count;
  /** @brief Allocated capacity of `idle_pool` */
  size_t idle_cap;
};

/** @brief Internal struct libuv_state */
struct libuv_state {
  /** @brief Event loop */
  uv_loop_t loop;
  /** @brief Pointer to active loop (&loop or shared batch loop) */
  uv_loop_t *active_loop;
  /** @brief Non-zero when single-request owns loop stop */
  int stop_loop_on_done;
  /** @brief TCP socket */
  uv_tcp_t socket;
  /** @brief Pointer to active TCP socket (&socket or pooled handle) */
  uv_tcp_t *active_socket;
  /** @brief Connect request */
  uv_connect_t connect_req;
  /** @brief Resolver request */
  uv_getaddrinfo_t resolver;
  /** @brief Timer handle */
  uv_timer_t timer;
  /** @brief Write request */
  uv_write_t write_req;

  /** @brief Transport context */
  struct HttpTransportContext *ctx;
  /** @brief Request pointer */
  const struct HttpRequest *req;
  /** @brief Response double pointer */
  struct HttpResponse **res;

  /** @brief Request buffer */
  char *req_buf;
  /** @brief Request buffer length */
  size_t req_len;
  /** @brief Request write position */
  size_t req_pos;

  /** @brief Response buffer */
  char *res_buf;
  /** @brief Response buffer length */
  size_t res_len;
  /** @brief Response buffer capacity */
  size_t res_cap;
  /** @brief Byte length of parsed HTTP header block */
  size_t hdr_len;

  /** @brief Flag indicating headers have been parsed */
  int headers_parsed;
  /** @brief Flag indicating Transfer-Encoding: chunked */
  int is_chunked;
  /** @brief Flag indicating HTTPS TLS BIO mode */
  int is_https;
  /** @brief Error code */
  int error_code;
  /** @brief Done flag */
  int done;
  /** @brief Flag indicating socket is initialized */
  int has_socket;
  /** @brief Flag indicating timer is initialized */
  int has_timer;
  /** @brief Active SOCKS5 handshake phase (0=none, 1=greet, 2=auth, 3=conn) */
  int socks_phase;
  /** @brief Non-zero for socks5h:// remote domain resolution */
  int socks_remote_dns;
  /** @brief Target origin hostname for SOCKS5 CONNECT */
  char *socks_host;
  /** @brief Target origin TCP port for SOCKS5 CONNECT */
  int socks_port;
  /** @brief Outbound SOCKS5 packet buffer */
  unsigned char socks_tx[300];
  /** @brief Non-zero when request is eligible for HTTP/1.1 keep-alive pool */
  int keep_alive_candidate;
  /** @brief Non-zero when socket should remain open for pool checkin */
  int keep_socket_open;
  /** @brief Non-zero when response contained Content-Length */
  int has_content_length;
  /** @brief Parsed Content-Length value */
  size_t content_length;
  /** @brief Total body bytes delivered via `req->on_chunk` */
  size_t streamed_body_len;
  /** @brief Non-zero when response included `Connection: close` */
  int peer_conn_close;
  /** @brief Non-zero while an async `uv_getaddrinfo` request is in flight */
  int resolving;
};

/**
 * @brief Convert an `HttpMethod` enum to wire HTTP verb string.
 * @param method Input HTTP method enum.
 * @param out_str Output static verb string pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD c_abstract_http_error_t cah_uv_get_method_str(enum HttpMethod method,
                                                         const char **out_str);

/**
 * @brief Compare two optional strings for equality (NULL == NULL).
 * @param a First optional string.
 * @param b Second optional string.
 * @return 1 if equal, 0 otherwise.
 */
int math_cah_uv_opt_streq(const char *a, const char *b);

/**
 * @brief Case-insensitive ASCII string comparison for libuv HTTP parsing.
 * @param a First string.
 * @param b Second string.
 * @return 0 if equal ignoring ASCII case, non-zero otherwise.
 */
int math_cah_uv_strcasecmp(const char *a, const char *b);

/**
 * @brief libuv handle close completion callback.
 * @param handle Closed handle.
 */
void cah_libuv_on_close(uv_handle_t *handle);

/**
 * @brief Complete or abort an active libuv request state and close owned
 * handles.
 * @param state Active libuv state.
 * @param error Resulting status enum.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_libuv_finish(struct libuv_state *state, c_abstract_http_error_t error);

/**
 * @brief libuv request timeout timer callback.
 * @param handle Fired `uv_timer_t` handle.
 */
void cah_libuv_on_timeout(uv_timer_t *handle);

/**
 * @brief libuv receive buffer allocation callback.
 * @param handle Stream handle.
 * @param suggested_size Suggested byte size.
 * @param buf Output buffer descriptor.
 */
void cah_libuv_alloc_cb(uv_handle_t *handle, size_t suggested_size,
                        uv_buf_t *buf);

/**
 * @brief libuv stream read completion callback.
 * @param stream Stream handle.
 * @param nread Bytes read or negative UV error code.
 * @param buf Buffer descriptor.
 */
void cah_libuv_on_read(uv_stream_t *stream, ssize_t nread, const uv_buf_t *buf);

/**
 * @brief libuv stream write completion callback.
 * @param req Write request handle.
 * @param status Write status (0 on success).
 */
void cah_libuv_on_write(uv_write_t *req, int status);

/**
 * @brief libuv async `uv_getaddrinfo` DNS resolution completion callback.
 * @param resolver DNS resolver request.
 * @param status Resolution status (0 on success).
 * @param res Resolved `addrinfo` list.
 */
void cah_libuv_on_resolved(uv_getaddrinfo_t *resolver, int status,
                           struct addrinfo *res);

/** @brief Maximum automatic HTTP 3xx redirect hops for libuv transport */
#define LIBUV_MAX_REDIRECTS 10

/**
 * @brief Execute an enum-returning helper inside a void libuv callback.
 * @param expr Expression returning c_abstract_http_error_t.
 */
#define LIBUV_VOID_CB_DISPATCH(expr)                                           \
  do {                                                                         \
    c_abstract_http_error_t _uv_rc = (expr);                                   \
    if (_uv_rc != C_ABSTRACT_HTTP_SUCCESS) {                                   \
      LOG_DEBUG("libuv_cb: impl returned %d", (int)_uv_rc);                    \
    }                                                                          \
  } while (0)

/**
 * @brief Clear and destroy all pooled keep-alive connections on @p ctx.
 * @param ctx Transport context.
 * @return C_ABSTRACT_HTTP_SUCCESS or close error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_uv_pool_clear(struct HttpTransportContext *ctx);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_LIBUV_INTERNAL_H */
