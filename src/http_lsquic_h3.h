/**
 * @file http_lsquic_h3.h
 * @brief Internal HTTP/3 varint, QPACK literal header block, URL parsing, and
 * stream frame encoder/decoder prototypes for LiteSpeed QUIC.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_LSQUIC_H3_H
#define C_ABSTRACT_HTTP_HTTP_LSQUIC_H3_H

/* clang-format off */
#include "http_lsquic_internal.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/**
 * @brief Append raw bytes to a growable HTTP/3 buffer.
 * @param b Target buffer.
 * @param src Source bytes.
 * @param n Byte count to append.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD c_abstract_http_error_t cah_lsq_buf_append(struct lsq_h3_buf *b,
                                                      const void *src,
                                                      size_t n);

/**
 * @brief Parse an HTTP/3 URL into scheme, host, port, and path.
 * @param url Input URL string.
 * @param out_scheme Output allocated scheme string.
 * @param out_host Output allocated host string.
 * @param out_port Output UDP port number.
 * @param out_path Output allocated path string.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_lsq_parse_url(const char *url,
                                                     char **out_scheme,
                                                     char **out_host,
                                                     unsigned short *out_port,
                                                     char **out_path);

/**
 * @brief Serialize an outgoing HTTP request into HTTP/3 HEADERS + DATA frames.
 * @param ctx LiteSpeed QUIC transport context.
 * @param req Outgoing HTTP request.
 * @param scheme Parsed URL scheme.
 * @param host Parsed authority host.
 * @param path Parsed request path.
 * @param out_stream Output HTTP/3 frame buffer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_lsq_serialize_request(
    const struct HttpTransportContext *ctx, const struct HttpRequest *req,
    const char *scheme, const char *host, const char *path,
    struct lsq_h3_buf *out_stream);

/**
 * @brief Decode HTTP/3 response HEADERS + DATA frames into @p res.
 * @param ctx LiteSpeed QUIC transport context.
 * @param req Originating HTTP request.
 * @param buf Raw HTTP/3 stream bytes.
 * @param len Byte length of @p buf.
 * @param res Output HTTP response.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_lsq_decode_response(
    struct HttpTransportContext *ctx, const struct HttpRequest *req,
    const uint8_t *buf, size_t len, struct HttpResponse *res);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_LSQUIC_H3_H */
