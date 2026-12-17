/**
 * @file http_types_internal.h
 * @brief Shared internal C89 string and formatting helpers for core ANI types.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_TYPES_INTERNAL_H
#define C_ABSTRACT_HTTP_HTTP_TYPES_INTERNAL_H

/* clang-format off */
#include <c_abstract_http/http_types.h>
#include <stddef.h>
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#undef c_abstract_http_strdup
/* Real strdup prototype after undefining test macro override. */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
c_abstract_http_strdup(const char *s, char **out_s);

/**
 * @brief Compare two ASCII strings case-insensitively.
 * @param s1 First NUL-terminated string.
 * @param s2 Second NUL-terminated string.
 * @param out_diff Output pointer receiving lexical difference (0 if equal).
 * @return C_ABSTRACT_HTTP_SUCCESS or simulated error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_strcasecmp_portable(const char *s1,
                                                           const char *s2,
                                                           int *out_diff);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_TYPES_INTERNAL_H */
