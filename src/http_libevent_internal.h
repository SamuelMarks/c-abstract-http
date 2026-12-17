/**
 * @file http_libevent_internal.h
 * @brief Shared internal structures, TLS macro guards, and request submission
 * prototypes for the libevent2 evhttp transport backend.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_LIBEVENT_INTERNAL_H
#define C_ABSTRACT_HTTP_HTTP_LIBEVENT_INTERNAL_H

/* clang-format off */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <c_abstract_http/event_loop.h>
#include <c_abstract_http/http_libevent.h>
#include <c_abstract_http/http_types.h>
#include "c_abstract_http/log.h"
#include "crypto_utils.h"

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
#include "mock_stubs/mock_libevent.h"
#else
#include <event2/buffer.h>
#include <event2/bufferevent.h>
#include <event2/event.h>
#include <event2/http.h>
#include <event2/http_struct.h>
#include <event2/keyvalq_struct.h>
#if defined(C_ABSTRACT_HTTP_USE_OPENSSL) || defined(C_ABSTRACT_HTTP_USE_LIBRESSL) || defined(C_ABSTRACT_HTTP_USE_BORINGSSL)
#include <event2/bufferevent_ssl.h>
#include <openssl/ssl.h>
/** @brief Indicator that libevent OpenSSL bufferevent TLS support is enabled */
#define CAH_LIBEVENT_HAVE_OPENSSL 1
#elif defined(C_ABSTRACT_HTTP_USE_WOLFSSL)
#include <wolfssl/options.h>
#include <wolfssl/openssl/ssl.h>
#include <event2/bufferevent_ssl.h>
/** @brief Indicator that libevent wolfSSL OpenSSL-compat bufferevent TLS support is enabled */
#define CAH_LIBEVENT_HAVE_OPENSSL 1
#elif defined(C_ABSTRACT_HTTP_USE_MBEDTLS)
#include <event2/bufferevent_ssl.h>
#include <event2/event-config.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#if defined(EVENT__HAVE_MBEDTLS) && defined(LIBEVENT_VERSION_NUMBER) && LIBEVENT_VERSION_NUMBER >= 0x02020000
/** @brief Indicator that libevent 2.2+ native mbedTLS bufferevent support is enabled */
#define CAH_LIBEVENT_HAVE_MBEDTLS 1
#endif
#endif
#endif

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
/** @brief Exclude rarely-used APIs from Win32 headers */
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#endif
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Internal struct HttpTransportContext */
struct HttpTransportContext {
  /** @brief Configuration settings */
  struct HttpConfig config;
};

/** @brief Internal struct libevent_state */
struct libevent_state {
  /** @brief Owning transport context */
  const struct HttpTransportContext *ctx;
  /** @brief Event base */
  struct event_base *base;
  /** @brief evhttp connection */
  struct evhttp_connection *conn;
  /** @brief Request pointer */
  const struct HttpRequest *req;
  /** @brief Response double pointer */
  struct HttpResponse **res;
  /** @brief Error code captured during execution */
  int error_code;
  /** @brief Flag indicating completion */
  int done;
#if defined(CAH_LIBEVENT_HAVE_MBEDTLS)
  /** @brief mbedTLS SSL configuration owned by this request */
  mbedtls_ssl_config *mconf;
  /** @brief mbedTLS entropy context owned by this request */
  mbedtls_entropy_context *ment;
  /** @brief mbedTLS CTR-DRBG RNG context owned by this request */
  mbedtls_ctr_drbg_context *mdrbg;
  /** @brief Optional mbedTLS X.509 CA chain owned by this request */
  mbedtls_x509_crt *mca;
#endif
};

#if defined(CAH_LIBEVENT_HAVE_MBEDTLS)
/**
 * @brief Free mbedTLS per-connection contexts attached to a libevent state.
 * @param st Active libevent request state.
 */
void cah_ev_free_mbedtls_state(struct libevent_state *st);
#endif

/**
 * @brief Case-insensitive ASCII string comparison for libevent headers.
 * @param a First string.
 * @param b Second string.
 * @return 0 if equal ignoring ASCII case, non-zero otherwise.
 */
int math_cah_ev_strcasecmp(const char *a, const char *b);

/** @brief Maximum automatic HTTP 3xx redirect hops for libevent transport */
#define LIBEVENT_MAX_REDIRECTS 10

/**
 * @brief Parse an HTTP/HTTPS URL into host buffer, port, path slice, and TLS
 * flag.
 * @param url Input URL string.
 * @param host Destination hostname buffer.
 * @param host_cap Byte capacity of @p host.
 * @param out_port Output TCP port.
 * @param out_path Output pointer into @p url for request path.
 * @param out_https Output non-zero for `https://`.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_ev_parse_url_parts(const char *url, char *host, size_t host_cap,
                       int *out_port, const char **out_path, int *out_https);

/**
 * @brief Create and submit an `evhttp_request` on @p base.
 * @param ctx Transport context.
 * @param base Active `event_base`.
 * @param req Outgoing HTTP request.
 * @param state Per-request execution state.
 * @param out_req_ev Optional output pointer receiving created `evhttp_request
 * *`.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_ev_submit_request_on_base(
    const struct HttpTransportContext *ctx, struct event_base *base,
    const struct HttpRequest *req, struct libevent_state *state,
    struct evhttp_request **out_req_ev);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_LIBEVENT_INTERNAL_H */
