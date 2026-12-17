/**
 * @file crypto_tls_os.h
 * @brief Internal OS-native TLS socket providers (Apple SecureTransport and
 * Windows Schannel) and default TLS hook resolver.
 */

#ifndef C_ABSTRACT_HTTP_CRYPTO_TLS_OS_H
#define C_ABSTRACT_HTTP_CRYPTO_TLS_OS_H

/* clang-format off */
#include "crypto_internal.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Non-empty translation unit marker typedef for OS TLS providers */
typedef int cah_crypto_tls_os_module_t;

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_CRYPTO_TLS_OS_H */
