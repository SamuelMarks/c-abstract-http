/**
 * @file http_nghttp3_internal.h
 * @brief Shared internal structures, TLS 1.3 crypto backend classification,
 * and callback/stream prototypes for the nghttp3 + ngtcp2 HTTP/3 backend.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_NGHTTP3_INTERNAL_H
#define C_ABSTRACT_HTTP_HTTP_NGHTTP3_INTERNAL_H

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
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

#include <c_abstract_http/event_loop.h>
#include <c_abstract_http/http_nghttp3.h>
#include <c_abstract_http/http_raw.h>
#include <c_abstract_http/http_types.h>
#include "c_abstract_http/log.h"
#include "crypto_utils.h"

#if defined(C_ABSTRACT_HTTP_TEST_OOM) && !defined(C_ABSTRACT_HTTP_HAVE_REAL_NGHTTP3)
#include "mock_stubs/mock_nghttp3.h"
#else
#include <nghttp3/nghttp3.h>
#include <ngtcp2/ngtcp2.h>
#if defined(__has_include)
#if (defined(C_ABSTRACT_HTTP_USE_OPENSSL) ||                                   \
     defined(C_ABSTRACT_HTTP_USE_BORINGSSL) ||                                 \
     defined(C_ABSTRACT_HTTP_USE_WOLFSSL)) &&                                  \
    __has_include(<ngtcp2/ngtcp2_crypto_ossl.h>)
#include <ngtcp2/ngtcp2_crypto.h>
#include <ngtcp2/ngtcp2_crypto_ossl.h>
#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
/** @brief Active ngtcp2 OpenSSL 3.5+ native QUIC TLS 1.3 backend indicator */
#define CAH_NGTCP2_HAVE_OSSL 1
#elif (defined(C_ABSTRACT_HTTP_USE_OPENSSL) ||                                 \
       defined(C_ABSTRACT_HTTP_USE_BORINGSSL) ||                               \
       defined(C_ABSTRACT_HTTP_USE_WOLFSSL)) &&                                \
    __has_include(<ngtcp2/ngtcp2_crypto_quictls.h>)
#include <ngtcp2/ngtcp2_crypto.h>
#include <ngtcp2/ngtcp2_crypto_quictls.h>
#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
/** @brief Active ngtcp2 QuicTLS/OpenSSL TLS 1.3 backend indicator */
#define CAH_NGTCP2_HAVE_QUICTLS 1
#elif defined(C_ABSTRACT_HTTP_USE_GNUTLS) &&                                   \
    __has_include(<ngtcp2/ngtcp2_crypto_gnutls.h>)
#include <gnutls/gnutls.h>
#include <gnutls/x509.h>
#include <ngtcp2/ngtcp2_crypto.h>
#include <ngtcp2/ngtcp2_crypto_gnutls.h>
/** @brief Active ngtcp2 GnuTLS TLS 1.3 backend indicator */
#define CAH_NGTCP2_HAVE_GNUTLS 1
#elif __has_include(<ngtcp2/ngtcp2_crypto_picotls.h>) &&                       \
    __has_include(<picotls.h>)
#include <ngtcp2/ngtcp2_crypto.h>
#include <ngtcp2/ngtcp2_crypto_picotls.h>
#include <picotls.h>
/** @brief Active ngtcp2 picotls TLS 1.3 backend indicator */
#define CAH_NGTCP2_HAVE_PICOTLS 1
#endif
#endif
#endif
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Internal struct HttpTransportContext */
struct HttpTransportContext {
  /** @brief nghttp3 settings template */
  nghttp3_settings h3_settings;
  /** @brief ngtcp2 settings template */
  ngtcp2_settings q_settings;
  /** @brief ngtcp2 transport parameters template */
  ngtcp2_transport_params q_params;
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
  /** @brief Active real UDP + TLS 1.3 QUIC session pointer */
  void *active_real_sess;
  /** @brief Active transport configuration */
  struct HttpConfig config;
};

/** @brief Per-stream HTTP/3 transaction state for nghttp3 callbacks */
struct ngh3_stream_state {
  /** @brief Parent transport context */
  struct HttpTransportContext *ctx;
  /** @brief Originating request */
  const struct HttpRequest *req;
  /** @brief Target response structure */
  struct HttpResponse *res;
  /** @brief Static body read cursor */
  size_t body_off;
  /** @brief Scratch chunk upload buffer */
  uint8_t chunk_buf[4096];
  /** @brief Completion flag */
  int done;
  /** @brief Callback error state */
  c_abstract_http_error_t err;
};

/**
 * @brief Parse an HTTP/3 URL into scheme, host, port, and path.
 * @param url Input URL string.
 * @param out_scheme Output allocated scheme string.
 * @param out_host Output allocated host string.
 * @param out_port Output UDP port number.
 * @param out_path Output allocated path string.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_parse_url(const char *url,
                                                      char **out_scheme,
                                                      char **out_host,
                                                      unsigned short *out_port,
                                                      char **out_path);

/**
 * @brief nghttp3 C-API recv_header callback trampoline.
 * @param conn HTTP/3 connection handle.
 * @param stream_id QUIC stream identifier.
 * @param token QPACK token.
 * @param name Header name rcbuf.
 * @param value Header value rcbuf.
 * @param flags Header flags.
 * @param conn_user_data Connection user pointer.
 * @param stream_user_data Stream user pointer (`struct ngh3_stream_state *`).
 * @return 0 on success, NGHTTP3_ERR_CALLBACK_FAILURE on error.
 */
int cah_ngh3_cb_recv_header(nghttp3_conn *conn, int64_t stream_id,
                            int32_t token, nghttp3_rcbuf *name,
                            nghttp3_rcbuf *value, uint8_t flags,
                            void *conn_user_data, void *stream_user_data);

/**
 * @brief nghttp3 C-API recv_data callback trampoline.
 * @param conn HTTP/3 connection handle.
 * @param stream_id QUIC stream identifier.
 * @param data Payload slice.
 * @param datalen Payload length.
 * @param conn_user_data Connection user pointer.
 * @param stream_user_data Stream user pointer (`struct ngh3_stream_state *`).
 * @return 0 on success, NGHTTP3_ERR_CALLBACK_FAILURE on error.
 */
int cah_ngh3_cb_recv_data(nghttp3_conn *conn, int64_t stream_id,
                          const uint8_t *data, size_t datalen,
                          void *conn_user_data, void *stream_user_data);

/**
 * @brief nghttp3 C-API end_stream callback trampoline.
 * @param conn HTTP/3 connection handle.
 * @param stream_id QUIC stream identifier.
 * @param conn_user_data Connection user pointer.
 * @param stream_user_data Stream user pointer (`struct ngh3_stream_state *`).
 * @return 0 on success.
 */
int cah_ngh3_cb_end_stream(nghttp3_conn *conn, int64_t stream_id,
                           void *conn_user_data, void *stream_user_data);

/**
 * @brief Flatten multipart request parts if needed for nghttp3 send paths.
 * @param req Input HTTP request.
 * @param flat_req Scratch flattened request structure.
 * @param out_flattened Output flag set when @p flat_req owns memory.
 * @param out_eff Output pointer receiving effective request.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_prepare_effective_request(
    const struct HttpRequest *req, struct HttpRequest *flat_req,
    int *out_flattened, const struct HttpRequest **out_eff);

/**
 * @brief Release scratch flattened request resources if @p flattened is set.
 * @param flat_req Scratch flattened request.
 * @param flattened Non-zero when @p flat_req owns memory.
 * @return C_ABSTRACT_HTTP_SUCCESS or cleanup error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_ngh3_cleanup_effective_request(struct HttpRequest *flat_req, int flattened);

/**
 * @brief Free a partially populated HttpResponse and return @p orig_rc.
 * @param res In/out response pointer.
 * @param orig_rc Primary error enum.
 * @return Cleanup error or @p orig_rc.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_cleanup_failed_res(
    struct HttpResponse **res, c_abstract_http_error_t orig_rc);

/**
 * @brief Execute an HTTP/1.1 raw-socket TCP fallback request when
 * `http3_fallback` is enabled.
 * @param cfg Active transport configuration.
 * @param eff_req Effective HTTP request.
 * @param res Output allocated HTTP response.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_fallback_tcp(
    const struct HttpConfig *cfg, const struct HttpRequest *eff_req,
    struct HttpResponse **res);

/**
 * @brief Submit an outgoing HTTP/3 stream on an open ngtcp2 + nghttp3 session.
 * @param ctx Transport context.
 * @param qconn Active ngtcp2 connection.
 * @param h3conn Active nghttp3 connection.
 * @param st Per-stream state.
 * @param scheme URL scheme.
 * @param host Authority hostname.
 * @param path Request path.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_submit_stream(
    const struct HttpTransportContext *ctx, ngtcp2_conn *qconn,
    nghttp3_conn *h3conn, struct ngh3_stream_state *st, const char *scheme,
    const char *host, const char *path);

/**
 * @brief Execute a single QUIC HTTP/3 hop (without TCP fallback or redirects).
 * @param ctx Transport context.
 * @param req Effective HTTP request.
 * @param res Output allocated HTTP response.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_send_quic_once(
    struct HttpTransportContext *ctx, const struct HttpRequest *req,
    struct HttpResponse **res);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_NGHTTP3_INTERNAL_H */
