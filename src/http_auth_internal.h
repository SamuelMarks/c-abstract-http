/**
 * @file http_auth_internal.h
 * @brief Shared internal URL form-encoding helpers for HTTP auth and OAuth2.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_AUTH_INTERNAL_H
#define C_ABSTRACT_HTTP_HTTP_AUTH_INTERNAL_H

/* clang-format off */
#include <c_abstract_http/http_types.h>
#include <stddef.h>
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/**
 * @brief Compute encoded byte length for application/x-www-form-urlencoded
 * text.
 * @param src NUL-terminated input string.
 * @return Encoded length excluding NUL terminator.
 */
size_t math_cah_urlencode_len(const char *src);

/**
 * @brief Percent-encode a string into a cursor buffer and advance the cursor.
 * @param dest Pointer to destination cursor pointer.
 * @param src NUL-terminated input string.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on invalid input/failure.
 */
NO_DISCARD c_abstract_http_error_t cah_urlencode_append(char **dest,
                                                        const char *src);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_AUTH_INTERNAL_H */
