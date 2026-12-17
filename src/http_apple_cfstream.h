/**
 * @file http_apple_cfstream.h
 * @brief Internal legacy CFNetwork CFHTTPMessage / CFReadStream HTTP client
 * interface.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_APPLE_CFSTREAM_H
#define C_ABSTRACT_HTTP_HTTP_APPLE_CFSTREAM_H

/* clang-format off */
#include "http_apple_internal.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Non-empty translation unit marker typedef for CFStream engine */
typedef int cah_http_apple_cfstream_module_t;

#if defined(__APPLE__) && C_ABSTRACT_HTTP_APPLE_HAVE_CFSTREAM
/**
 * @brief Execute a synchronous HTTP request via legacy `CFReadStream`.
 * @param ctx Apple transport context.
 * @param req Outgoing HTTP request.
 * @param res Output allocated HTTP response.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_http_apple_cfstream_send(
    struct HttpTransportContext *ctx, const struct HttpRequest *req,
    struct HttpResponse **res);

/**
 * @brief Execute a multi-request batch on a CFRunLoop worker thread.
 * @param wctx Worker batch context.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_apple_cfstream_multi_worker_impl(struct AppleMultiWorkerCtx *wctx);
#endif

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_APPLE_CFSTREAM_H */
