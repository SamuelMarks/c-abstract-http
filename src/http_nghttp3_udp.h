/**
 * @file http_nghttp3_udp.h
 * @brief Internal real-network ngtcp2 UDP socket pump, TLS 1.3 handshake
 * binding, and HTTP/3 session opening prototypes.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_NGHTTP3_UDP_H
#define C_ABSTRACT_HTTP_HTTP_NGHTTP3_UDP_H

/* clang-format off */
#include "http_nghttp3_internal.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_NGHTTP3)

#if defined(_WIN32)
/** @brief Platform UDP socket descriptor type */
typedef SOCKET ngh3_udp_sock_t;
/** @brief Invalid UDP socket sentinel */
#define NGH3_INVALID_SOCK INVALID_SOCKET
/** @brief Close UDP socket descriptor */
#define NGH3_CLOSE_SOCK(s) closesocket(s)
#else
/** @brief Platform UDP socket descriptor type */
typedef int ngh3_udp_sock_t;
/** @brief Invalid UDP socket sentinel */
#define NGH3_INVALID_SOCK (-1)
/** @brief Close UDP socket descriptor */
#define NGH3_CLOSE_SOCK(s) close(s)
#endif

/** @brief Active real-network UDP + TLS 1.3 QUIC session state */
struct ngh3_real_udp_sess {
#if defined(CAH_NGTCP2_HAVE_OSSL) || defined(CAH_NGTCP2_HAVE_QUICTLS) ||       \
    defined(CAH_NGTCP2_HAVE_GNUTLS) || defined(CAH_NGTCP2_HAVE_PICOTLS)
  /** @brief ngtcp2_crypto connection reference (must be first for user_data) */
  ngtcp2_crypto_conn_ref conn_ref;
#endif
  /** @brief Non-blocking UDP socket */
  ngh3_udp_sock_t udp_fd;
  /** @brief Bound local socket address */
  struct sockaddr_storage local_addr;
  /** @brief Byte length of `local_addr` */
  ngtcp2_socklen local_len;
  /** @brief Target remote socket address */
  struct sockaddr_storage remote_addr;
  /** @brief Byte length of `remote_addr` */
  ngtcp2_socklen remote_len;
  /** @brief Active ngtcp2 connection */
  ngtcp2_conn *qconn;
  /** @brief Active nghttp3 connection */
  nghttp3_conn *h3conn;
  /** @brief Owning transport context */
  struct HttpTransportContext *ctx;
#if defined(CAH_NGTCP2_HAVE_OSSL)
  /** @brief OpenSSL context */
  SSL_CTX *ssl_ctx;
  /** @brief OpenSSL session */
  SSL *ssl;
  /** @brief ngtcp2 OpenSSL 3.5+ wrapper context */
  ngtcp2_crypto_ossl_ctx *ossl_ctx;
#elif defined(CAH_NGTCP2_HAVE_QUICTLS)
  /** @brief QuicTLS SSL_CTX */
  SSL_CTX *ssl_ctx;
  /** @brief QuicTLS SSL handle */
  SSL *ssl;
#elif defined(CAH_NGTCP2_HAVE_GNUTLS)
  /** @brief GnuTLS credentials */
  gnutls_certificate_credentials_t gtls_cred;
  /** @brief GnuTLS session */
  gnutls_session_t gtls_sess;
  /** @brief Non-zero once `gtls_cred` initialized */
  int has_gtls_cred;
  /** @brief Non-zero once `gtls_sess` initialized */
  int has_gtls_sess;
#elif defined(CAH_NGTCP2_HAVE_PICOTLS)
  /** @brief ngtcp2 picotls wrapper context */
  ngtcp2_crypto_picotls_ctx ptls_cctx;
  /** @brief picotls client context */
  ptls_context_t ptls_ctx;
  /** @brief Storage for ngtcp2 QUIC transport parameters TLS extension */
  ptls_raw_extension_t ptls_exts[2];
  /** @brief Non-zero once `ptls_cctx` initialized */
  int has_ptls;
  /** @brief Non-zero once `ngtcp2_crypto_picotls_configure_client_session` ran
   */
  int has_ptls_session;
#endif
};

/**
 * @brief Query current wall/monotonic clock in nanoseconds for `ngtcp2_tstamp`.
 * @param out_ns Output timestamp in nanoseconds.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_real_now_ns(ngtcp2_tstamp *out_ns);

/**
 * @brief Destroy real UDP/TLS/QUIC session resources attached to @p ctx.
 * @param ctx Transport context.
 * @param qconn Optional standalone ngtcp2 connection.
 * @param h3conn Optional standalone nghttp3 connection.
 * @return C_ABSTRACT_HTTP_SUCCESS or close error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_real_free_sess(
    struct HttpTransportContext *ctx, ngtcp2_conn *qconn, nghttp3_conn *h3conn);

/**
 * @brief Destroy real UDP/TLS/QUIC session resources and propagate @p
 * primary_rc.
 * @param ctx Transport context.
 * @param qconn Optional standalone ngtcp2 connection.
 * @param h3conn Optional standalone nghttp3 connection.
 * @param primary_rc Primary operation error enum.
 * @return Cleanup error or @p primary_rc.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_real_free_sess_with_err(
    struct HttpTransportContext *ctx, ngtcp2_conn *qconn, nghttp3_conn *h3conn,
    c_abstract_http_error_t primary_rc);

/**
 * @brief Perform non-blocking UDP receive/retransmit/HTTP3 TX burst on @p s.
 * @param s Active real UDP QUIC session.
 * @param h3_ready Non-zero once HTTP/3 control streams are bound.
 * @param deadline_ns Absolute timeout deadline in nanoseconds.
 * @return C_ABSTRACT_HTTP_SUCCESS or timeout/I/O error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_real_io_nonblock(
    struct ngh3_real_udp_sess *s, int h3_ready, ngtcp2_tstamp deadline_ns);

/**
 * @brief Step one bounded UDP poll + QUIC packet cycle on @p s.
 * @param s Active real UDP QUIC session.
 * @param h3_ready Non-zero once HTTP/3 control streams are bound.
 * @param deadline_ns Absolute timeout deadline in nanoseconds.
 * @return C_ABSTRACT_HTTP_SUCCESS or timeout/I/O error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_real_step_udp(
    struct ngh3_real_udp_sess *s, int h3_ready, ngtcp2_tstamp deadline_ns);

/**
 * @brief Compute absolute nanosecond deadline for an nghttp3 transaction.
 * @param ctx Transport context.
 * @param out_deadline Output deadline in nanoseconds.
 * @return C_ABSTRACT_HTTP_SUCCESS or clock error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_real_deadline_ns(
    const struct HttpTransportContext *ctx, ngtcp2_tstamp *out_deadline);

#endif /* !C_ABSTRACT_HTTP_TEST_OOM || C_ABSTRACT_HTTP_HAVE_REAL_NGHTTP3 */

/**
 * @brief Open and bind ngtcp2 + nghttp3 client connection & control streams.
 * @param ctx Transport context.
 * @param conn_host Target QUIC authority/proxy hostname.
 * @param conn_port Target QUIC UDP port.
 * @param out_qconn Output ngtcp2 connection handle.
 * @param out_h3conn Output nghttp3 connection handle.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_ngh3_open_h3_session(struct HttpTransportContext *ctx,
                         const char *conn_host, unsigned short conn_port,
                         ngtcp2_conn **out_qconn, nghttp3_conn **out_h3conn);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_NGHTTP3_UDP_H */
