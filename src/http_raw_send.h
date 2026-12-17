/**
 * @file http_raw_send.h
 * @brief Internal HTTP/1.1 keep-alive connection pool, synchronous dial,
 * single-hop send, and redirect helpers for raw sockets.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_RAW_SEND_H
#define C_ABSTRACT_HTTP_HTTP_RAW_SEND_H

/* clang-format off */
#include "http_raw_internal.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Non-empty translation unit marker typedef for http_raw_send */
typedef int cah_http_raw_send_module_t;

#if !defined(CAH_DOS_NO_WATT32)
/**
 * @brief Execute a single synchronous HTTP/1.1 hop (without redirect loop).
 * @param rctx Raw transport context.
 * @param req Effective HTTP request for this hop.
 * @param res Output allocated HTTP response.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_raw_send_single_hop(struct RawCtx *rctx, const struct HttpRequest *req,
                        struct HttpResponse **res);

/**
 * @brief Flatten multipart request parts if needed into @p flat_req.
 * @param req Caller HTTP request.
 * @param flat_req Scratch request struct receiving flattened body/headers.
 * @param out_flattened Set to 1 when @p flat_req owns allocated state.
 * @param out_eff Receives effective request pointer (`req` or `flat_req`).
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_prepare_effective_req(
    const struct HttpRequest *req, struct HttpRequest *flat_req,
    int *out_flattened, const struct HttpRequest **out_eff);

/**
 * @brief Release scratch flattened request resources if @p flattened is set.
 * @param flat_req Scratch flattened request.
 * @param flattened Non-zero when @p flat_req is active.
 * @return C_ABSTRACT_HTTP_SUCCESS or cleanup error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_raw_cleanup_effective_req(struct HttpRequest *flat_req, int flattened);

/**
 * @brief Resolve a 3xx redirect `Location` value against @p cur_url.
 * @param cur_url Current request URL.
 * @param location Raw `Location` header value.
 * @param out_url Receives newly allocated target URL.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_resolve_redirect_url(
    const char *cur_url, const char *location, char **out_url);

/**
 * @brief Determine whether @p res triggers an automatic 3xx redirect hop.
 * @param rctx Raw transport context.
 * @param res Completed HTTP response.
 * @param out_loc Output pointer receiving borrowed `Location` header value.
 * @return 1 if redirect should be followed, 0 otherwise.
 */
int math_cah_raw_should_redirect(const struct RawCtx *rctx,
                                 const struct HttpResponse *res,
                                 const char **out_loc);

/**
 * @brief Release redirect URL, flattened request, and failed response on exit.
 * @param redir_url Optional owned redirect URL string.
 * @param flat_req Scratch flattened request.
 * @param flattened Non-zero if @p flat_req owns memory.
 * @param res In/out response pointer (freed when @p primary_rc != SUCCESS).
 * @param primary_rc Primary status code to return.
 * @return First cleanup failure or @p primary_rc.
 */
NO_DISCARD c_abstract_http_error_t cah_raw_finish_send(
    char *redir_url, struct HttpRequest *flat_req, int flattened,
    struct HttpResponse **res, c_abstract_http_error_t primary_rc);
#endif /* !defined(CAH_DOS_NO_WATT32) */

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_RAW_SEND_H */
