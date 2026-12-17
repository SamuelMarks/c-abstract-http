/**
 * @file crypto_tls_providers.h
 * @brief Internal third-party C TLS socket provider hooks (OpenSSL, MbedTLS,
 * GnuTLS).
 */

#ifndef C_ABSTRACT_HTTP_CRYPTO_TLS_PROVIDERS_H
#define C_ABSTRACT_HTTP_CRYPTO_TLS_PROVIDERS_H

/* clang-format off */
#include "crypto_internal.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if defined(CAH_HAVE_THIRD_PARTY_TLS_HOOKS)
/** @brief Default third-party TLS socket provider hook table */
extern const struct HttpRawTlsHooks g_cah_third_party_tls_hooks;
#endif

/** @brief Non-empty translation unit marker typedef for third-party TLS */
typedef int cah_crypto_tls_providers_module_t;

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_CRYPTO_TLS_PROVIDERS_H */
