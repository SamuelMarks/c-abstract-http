/**
 * @file http_raw_wire.h
 * @brief Internal HTTP/1.1 wire request builder, chunked/wire response parser,
 * HTTP CONNECT proxy tunnel, and RFC 1928/1929 SOCKS5 handshake prototypes.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_RAW_WIRE_H
#define C_ABSTRACT_HTTP_HTTP_RAW_WIRE_H

/* clang-format off */
#include "http_raw_internal.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Non-empty translation unit marker typedef for http_raw_wire */
typedef int cah_http_raw_wire_module_t;

#if !defined(CAH_DOS_NO_WATT32)
/**
 * @brief Serialize an HTTP/1.1 request into a heap wire buffer.
 * @param c Raw transport context.
 * @param req Outgoing HTTP request.
 * @param host Target authority hostname.
 * @param path Target request path.
 * @param use_proxy_abs_uri Non-zero to emit absolute proxy request-target.
 * @param out_buf Receives allocated wire request bytes.
 * @param out_len Receives byte length of @p *out_buf.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_build_wire_request(
    const struct RawCtx *c, const struct HttpRequest *req, const char *host,
    const char *path, int use_proxy_abs_uri, char **out_buf, size_t *out_len);

/**
 * @brief Write an entire buffer over a raw socket or TLS session with timeout.
 * @param sock Socket handle.
 * @param tls_hooks Optional TLS hook table.
 * @param tls_sess Optional TLS session handle.
 * @param buf Bytes to send.
 * @param len Byte length to send.
 * @param timeout_ms Write timeout in milliseconds.
 * @return C_ABSTRACT_HTTP_SUCCESS or I/O error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_io_write_all(
    raw_socket_t sock, const struct HttpRawTlsHooks *tls_hooks, void *tls_sess,
    const char *buf, size_t len, long timeout_ms);

/**
 * @brief Check whether an accumulated HTTP/1.1 wire response buffer has
 * received its complete body (`Content-Length` or terminal `0` CRLF chunk).
 * @param buf Wire response buffer.
 * @param len Byte length accumulated in @p buf.
 * @param req_method Originating HTTP request method (e.g. `HTTP_HEAD`).
 * @return 1 if complete, 0 if more bytes are needed.
 */
int math_cah_raw_response_complete(const char *buf, size_t len,
                                   enum HttpMethod req_method);

/**
 * @brief Decode an HTTP/1.1 `Transfer-Encoding: chunked` body payload.
 * @param src Raw chunked payload bytes.
 * @param src_len Byte length of @p src.
 * @param req Originating HTTP request (for `on_chunk` streaming).
 * @param res Output HTTP response.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_decode_chunked_body(
    const char *src, size_t src_len, const struct HttpRequest *req,
    struct HttpResponse *res);

/**
 * @brief Parse raw HTTP/1.1 status line, headers, and body into @p res.
 * @param body Mutable wire response buffer.
 * @param body_len Byte length of @p body.
 * @param req Originating HTTP request.
 * @param res Output HTTP response.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_parse_wire_response(
    char *body, size_t body_len, const struct HttpRequest *req,
    struct HttpResponse *res);

/**
 * @brief Perform an HTTP `CONNECT` proxy tunnel handshake over @p sock.
 * @param c Raw transport context.
 * @param sock Connected proxy socket.
 * @param host Target origin hostname.
 * @param port Target origin TCP port.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_proxy_connect_tunnel(
    const struct RawCtx *c, raw_socket_t sock, const char *host, int port);

/**
 * @brief Parse an HTTP or SOCKS5/SOCKS5h proxy URL.
 * @param proxy_url Proxy URL string.
 * @param out_host Receives allocated proxy hostname.
 * @param out_port Receives proxy TCP port.
 * @param out_socks_mode Receives 0=HTTP, 1=socks5://, 2=socks5h://.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_parse_proxy_url(
    const char *proxy_url, char **out_host, int *out_port, int *out_socks_mode);

/**
 * @brief Execute RFC 1928 / RFC 1929 SOCKS5 greeting, auth, and CONNECT.
 * @param c Raw transport context.
 * @param sock Connected SOCKS5 proxy socket.
 * @param host Target origin hostname.
 * @param port Target origin TCP port.
 * @param remote_dns Non-zero for `socks5h://` ATYP_DOMAINNAME resolution.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_raw_socks5_handshake(const struct RawCtx *c, raw_socket_t sock,
                         const char *host, int port, int remote_dns);
#endif /* !defined(CAH_DOS_NO_WATT32) */

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_RAW_WIRE_H */
