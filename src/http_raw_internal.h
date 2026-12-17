/**
 * @file http_raw_internal.h
 * @brief Shared internal structures, socket portability macros, and helper
 * prototypes for the raw BSD/Winsock HTTP/1.1 transport backend.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_RAW_INTERNAL_H
#define C_ABSTRACT_HTTP_HTTP_RAW_INTERNAL_H

/* clang-format off */
#include <c_abstract_http/http_raw.h>
#include "c_abstract_http/log.h"
#include "crypto_utils.h"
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
/**
 * @brief Close a raw socket handle on Windows.
 * @param s Socket handle.
 * @return 0 on success or SOCKET_ERROR.
 */
#define RAW_CLOSESOCKET(s) closesocket(s)
/** @brief Platform-native raw socket descriptor type */
typedef SOCKET raw_socket_t;
/** @brief Invalid raw socket sentinel value */
#define RAW_INVALID_SOCKET INVALID_SOCKET
/**
 * @brief Add raw socket to fd_set on Windows.
 * @param s Socket handle.
 * @param set Target fd_set pointer.
 */
#define RAW_FD_SET(s, set) FD_SET(s, set)
/**
 * @brief Poll raw socket readiness via Winsock select.
 * @param n Highest fd + 1 (ignored on Winsock).
 * @param r Read fd_set.
 * @param w Write fd_set.
 * @param e Error fd_set.
 * @param tv Timeout pointer.
 * @return Number of ready sockets or error.
 */
#define RAW_SELECT(n, r, w, e, tv) select((n), (r), (w), (e), (tv))
#elif defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
#if defined(C_ABSTRACT_HTTP_DOS_WATT32)
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <tcp.h>
/**
 * @brief Close a raw socket descriptor on DOS Watt-32.
 * @param s Socket descriptor.
 * @return 0 on success or -1 on error.
 */
#define RAW_CLOSESOCKET(s) closesocket(s)
/** @brief Platform-native raw socket descriptor type on DOS Watt-32 */
typedef int raw_socket_t;
/** @brief Invalid raw socket sentinel value on DOS Watt-32 */
#define RAW_INVALID_SOCKET (-1)
/**
 * @brief Add raw socket to fd_set on DOS Watt-32.
 * @param s Socket descriptor.
 * @param set Target fd_set pointer.
 */
#define RAW_FD_SET(s, set) FD_SET((s), (set))
/**
 * @brief Poll raw socket readiness via Watt-32 select_s.
 * @param n Highest fd + 1.
 * @param r Read fd_set.
 * @param w Write fd_set.
 * @param e Error fd_set.
 * @param tv Timeout pointer.
 * @return Number of ready sockets or -1 on error.
 */
#define RAW_SELECT(n, r, w, e, tv) select_s((n), (r), (w), (e), (tv))
#else
/** @brief Sentinel indicating DOS build without Watt-32 TCP/IP stack */
#define CAH_DOS_NO_WATT32 1
/** @brief Platform-native raw socket descriptor type on DOS */
typedef int raw_socket_t;
/** @brief Invalid raw socket sentinel value on DOS */
#define RAW_INVALID_SOCKET (-1)
#endif
#else
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
/**
 * @brief Close a raw socket descriptor on POSIX.
 * @param s Socket file descriptor.
 * @return 0 on success or -1 on error.
 */
#define RAW_CLOSESOCKET(s) close(s)
/** @brief Platform-native raw socket descriptor type */
typedef int raw_socket_t;
/** @brief Invalid raw socket sentinel value */
#define RAW_INVALID_SOCKET (-1)
/**
 * @brief Add raw socket to fd_set on POSIX.
 * @param s Socket file descriptor.
 * @param set Target fd_set pointer.
 */
#define RAW_FD_SET(s, set) FD_SET((size_t)(s), (set))
/**
 * @brief Poll raw socket readiness via POSIX select.
 * @param n Highest fd + 1.
 * @param r Read fd_set.
 * @param w Write fd_set.
 * @param e Error fd_set.
 * @param tv Timeout pointer.
 * @return Number of ready descriptors or -1 on error.
 */
#define RAW_SELECT(n, r, w, e, tv) select((n), (r), (w), (e), (tv))
#endif
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Fault-injection flag for raw socket send failure */
extern int g_mock_raw_send_fail;
/** @brief Fault-injection flag for raw socket connect failure */
extern int g_mock_raw_connect_fail;
/** @brief Fault-injection flag for raw socket DNS lookup failure */
extern int g_mock_raw_gethostbyname_fail;
/** @brief Fault-injection mode for non-blocking socket setup failure */
extern int g_mock_raw_nonblocking_fail;
/** @brief Fault-injection mode for blocking socket restore failure */
extern int g_mock_raw_blocking_fail;
/** @brief Fault-injection mode for raw socket buffer reallocation failure */
extern int g_mock_raw_realloc_fail;
/** @brief Fault-injection flag for raw socket response init failure */
extern int g_mock_raw_response_init_fail;
/** @brief Fault-injection flag for raw socket response allocation failure */
extern int g_mock_raw_res_alloc_fail;
#endif

/** @brief Maximum automatic HTTP redirect hops */
#define RAW_MAX_REDIRECTS 10

/** @brief Idle HTTP/1.1 keep-alive connection entry in `RawCtx` pool */
struct RawIdleConn {
  int is_https;                            /**< 1 for https://, 0 for http:// */
  char *host;                              /**< Origin hostname */
  int port;                                /**< Origin TCP port */
  char *proxy_url;                         /**< Optional proxy URL or NULL */
  raw_socket_t sock;                       /**< Connected socket descriptor */
  const struct HttpRawTlsHooks *tls_hooks; /**< Active TLS hook table or NULL */
  void *tls_sess;                          /**< Active TLS session or NULL */
  abstract_http_int64_t stored_ms;         /**< Timestamp (ms) when parked */
};

/** @brief Internal raw socket transport context */
struct RawCtx {
  long timeout_ms;                  /**< Default timeout in milliseconds */
  struct HttpConfig config;         /**< Active HTTP configuration */
  int has_custom_tls;               /**< Non-zero if tls_hooks is populated */
  struct HttpRawTlsHooks tls_hooks; /**< Custom TLS session hook table */
  struct RawIdleConn *idle_pool;    /**< Pooled idle keep-alive connections */
  size_t idle_count;                /**< Active count in `idle_pool` */
  size_t idle_cap;                  /**< Allocated capacity of `idle_pool` */
};

/**
 * @brief Compare two optional strings for equality (NULL == NULL).
 * @param a First optional string.
 * @param b Second optional string.
 * @return 1 if equal, 0 otherwise.
 */
int math_cah_raw_opt_streq(const char *a, const char *b);

/**
 * @brief Parse an HTTP/HTTPS URL into host, port, path, and HTTPS flag.
 * @param url Input URL string.
 * @param host Output allocated hostname.
 * @param port Output port number.
 * @param path Output allocated request path.
 * @param out_https Output non-zero when scheme is `https://`.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_parse_url(const char *url,
                                                     char **host, int *port,
                                                     char **path,
                                                     int *out_https);

/**
 * @brief Clear and close all idle keep-alive connections in @p c.
 * @param c Raw transport context.
 * @return C_ABSTRACT_HTTP_SUCCESS or close error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_pool_clear(struct RawCtx *c);

#if !defined(CAH_DOS_NO_WATT32)
/**
 * @brief Case-insensitive ASCII string comparison.
 * @param a First string.
 * @param b Second string.
 * @return 0 when equal ignoring ASCII case, non-zero otherwise.
 */
int math_cah_raw_strcasecmp(const char *a, const char *b);

/**
 * @brief Case-insensitive substring presence check.
 * @param haystack Haystack string.
 * @param needle Needle string.
 * @return 1 if @p needle is present in @p haystack, 0 otherwise.
 */
int math_cah_raw_strcasestr_has(const char *haystack, const char *needle);

/**
 * @brief Configure a raw socket for non-blocking I/O.
 * @param sock Socket handle.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD c_abstract_http_error_t
cah_raw_make_socket_nonblocking(raw_socket_t sock);

/**
 * @brief Configure a raw socket for blocking I/O.
 * @param sock Socket handle.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD c_abstract_http_error_t
cah_raw_make_socket_blocking(raw_socket_t sock);

/**
 * @brief Initialize an HttpResponse with optional OOM fault injection.
 * @param r Target response structure.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_raw_response_init_checked(struct HttpResponse *r);

/**
 * @brief Add a parsed response header with optional OOM fault injection.
 * @param headers Target headers collection.
 * @param key Header name.
 * @param value Header value.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_headers_add_checked(
    struct HttpHeaders *headers, const char *key, const char *value);

/**
 * @brief Select active TLS hook table for a context.
 * @param c Raw transport context (may be NULL).
 * @param out_hooks Output pointer receiving TLS hook table or NULL.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_resolve_tls_hooks(
    const struct RawCtx *c, const struct HttpRawTlsHooks **out_hooks);

/**
 * @brief Compute effective timeout in milliseconds for connect/read/write.
 * @param c Raw context (may be NULL).
 * @param specific_ms Operation-specific timeout field.
 * @return Effective timeout in milliseconds (> 0).
 */
long math_cah_raw_timeout_ms(const struct RawCtx *c, long specific_ms);

/**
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
                                                       long timeout_ms);

/**
 * @brief Resolve IPv4 address for a target hostname and port.
 * @param host Target hostname or dotted-quad IPv4 string.
 * @param port Target TCP port.
 * @param out_addr Populated sockaddr_in output.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD c_abstract_http_error_t
cah_raw_resolve_addr(const char *host, int port, struct sockaddr_in *out_addr);

/**
 * @brief Convert enum HttpMethod to wire token string.
 * @param m Method enum.
 * @param out_str Output pointer receiving static wire method string.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_method_str(enum HttpMethod m,
                                                      const char **out_str);
#endif /* !defined(CAH_DOS_NO_WATT32) */

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_RAW_INTERNAL_H */
