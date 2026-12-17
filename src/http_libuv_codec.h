/**
 * @file http_libuv_codec.h
 * @brief Internal libuv HTTP/1.1 header/chunked parser, URL/proxy parser,
 * and RFC 1928/1929 SOCKS5 step-machine prototypes.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_LIBUV_CODEC_H
#define C_ABSTRACT_HTTP_HTTP_LIBUV_CODEC_H

/* clang-format off */
#include "http_libuv_internal.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/**
 * @brief Parse HTTP/1.1 status line and response headers on @p state.
 * @param state Active libuv state.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_uv_parse_headers(struct libuv_state *state);

/**
 * @brief Decode an HTTP/1.1 `Transfer-Encoding: chunked` body buffer.
 * @param src Raw chunked payload bytes.
 * @param src_len Byte length of @p src.
 * @param req Originating HTTP request.
 * @param res Output HTTP response.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_uv_decode_chunked_body(
    const char *src, size_t src_len, const struct HttpRequest *req,
    struct HttpResponse *res);

/**
 * @brief Submit raw outbound bytes over `state->active_socket`.
 * @param state Active libuv state.
 * @param tx_ptr Bytes to write.
 * @param tx_len Byte length to write.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD c_abstract_http_error_t cah_uv_write_bytes(struct libuv_state *state,
                                                      char *tx_ptr,
                                                      size_t tx_len);

/**
 * @brief Advance the non-blocking RFC 1928/1929 SOCKS5 handshake on @p state.
 * @param state Active libuv state.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_uv_socks5_step(struct libuv_state *state);

/**
 * @brief Parse an HTTP/HTTPS URL into host, port, and path.
 * @param url Input URL string.
 * @param host Output allocated hostname.
 * @param port Output TCP port.
 * @param path Output allocated request path.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_uv_parse_url(const char *url,
                                                    char **host, int *port,
                                                    char **path);

/**
 * @brief Parse an HTTP or SOCKS5/SOCKS5h proxy URL.
 * @param proxy_url Proxy URL string.
 * @param out_host Output allocated proxy hostname.
 * @param out_port Output proxy TCP port.
 * @param out_socks_mode Output 0=HTTP, 1=socks5://, 2=socks5h://.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_uv_parse_proxy_url(const char *proxy_url,
                                                          char **out_host,
                                                          int *out_port,
                                                          int *out_socks_mode);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_LIBUV_CODEC_H */
