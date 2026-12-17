/**
 * @file http_libuv_multi.h
 * @brief Internal libuv keep-alive connection pool, redirect resolution,
 * `http_libuv_send`, and `http_libuv_send_multi` interface.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_LIBUV_MULTI_H
#define C_ABSTRACT_HTTP_HTTP_LIBUV_MULTI_H

/* clang-format off */
#include "http_libuv_internal.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/**
 * @brief Resolve a 3xx redirect `Location` value against @p cur_url.
 * @param cur_url Current request URL.
 * @param loc Raw `Location` header value.
 * @param out_url Output newly allocated target URL.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_uv_resolve_redirect_url(
    const char *cur_url, const char *loc, char **out_url);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_LIBUV_MULTI_H */
