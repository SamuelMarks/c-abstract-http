/**
 * @file crypto_internal.h
 * @brief Internal compile-time TLS provider classification and character
 * helpers shared across cryptography translation units.
 */

#ifndef C_ABSTRACT_HTTP_CRYPTO_INTERNAL_H
#define C_ABSTRACT_HTTP_CRYPTO_INTERNAL_H

/* clang-format off */
#include "crypto_utils.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if !defined(C_ABSTRACT_HTTP_TEST_OOM)
#if defined(C_ABSTRACT_HTTP_USE_WOLFSSL)
/** @brief Active OpenSSL-compatible TLS provider indicator */
#define CAH_HAVE_OPENSSL_COMPAT_TLS 1
/** @brief Active third-party C TLS provider indicator */
#define CAH_HAVE_THIRD_PARTY_TLS_HOOKS 1
#elif defined(C_ABSTRACT_HTTP_USE_OPENSSL) ||                                  \
    defined(C_ABSTRACT_HTTP_USE_LIBRESSL) ||                                   \
    defined(C_ABSTRACT_HTTP_USE_BORINGSSL)
/** @brief Active OpenSSL-compatible TLS provider indicator */
#define CAH_HAVE_OPENSSL_COMPAT_TLS 1
/** @brief Active third-party C TLS provider indicator */
#define CAH_HAVE_THIRD_PARTY_TLS_HOOKS 1
#elif defined(C_ABSTRACT_HTTP_USE_MBEDTLS)
/** @brief Active mbedTLS provider indicator */
#define CAH_HAVE_MBEDTLS_TLS 1
/** @brief Active third-party C TLS provider indicator */
#define CAH_HAVE_THIRD_PARTY_TLS_HOOKS 1
#elif defined(C_ABSTRACT_HTTP_USE_GNUTLS)
/** @brief Active GnuTLS provider indicator */
#define CAH_HAVE_GNUTLS_TLS 1
/** @brief Active third-party C TLS provider indicator */
#define CAH_HAVE_THIRD_PARTY_TLS_HOOKS 1
#elif defined(__APPLE__)
/** @brief Active Apple SecureTransport TLS provider indicator */
#define CAH_HAVE_APPLE_ST_TLS 1
#elif defined(_WIN32)
/** @brief Active Windows Schannel SSPI TLS provider indicator */
#define CAH_HAVE_SCHANNEL_TLS 1
#endif
#endif

/**
 * @brief Convert an ASCII character to lowercase without locale dependency.
 * @param ch Input unsigned byte.
 * @return Lowercase ASCII byte.
 */
unsigned char math_cah_crypto_tolower(unsigned char ch);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_CRYPTO_INTERNAL_H */
