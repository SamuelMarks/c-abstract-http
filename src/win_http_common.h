/**
 * @file win_http_common.h
 * @brief Shared UTF-8/UTF-16 wide-character marshaling, CRLF header-block
 * builder, and CryptoAPI (`wincrypt`) CA/mTLS/SPKI verification helpers for
 * WinHTTP and WinINet transports.
 */

#ifndef C_ABSTRACT_HTTP_WIN_HTTP_COMMON_H
#define C_ABSTRACT_HTTP_WIN_HTTP_COMMON_H

/* clang-format off */
#include <c_abstract_http/http_types.h>
#include <stddef.h>
#include <wchar.h>
#if defined(_WIN32)
#include <c_abstract_http/win_compat_sym.h>
#ifndef WIN32_LEAN_AND_MEAN
/** @brief Exclude rarely-used APIs from Win32 headers */
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#endif
#include "wincrypt_compat.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/**
 * @brief Convert a UTF-8 string into a UTF-16 wide-character buffer.
 * @param s Source NUL-terminated UTF-8 string.
 * @param ws Destination wide-character buffer.
 * @param buf_cap Capacity of @p ws in `wchar_t` elements.
 * @param out_len Receives written wide-character count.
 * @param io_fail_countdown Optional fault-injection countdown pointer (may be
 * NULL).
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD c_abstract_http_error_t
cah_win_ascii_to_wide(const char *s, wchar_t *ws, size_t buf_cap,
                      size_t *out_len, int *io_fail_countdown);

/**
 * @brief Convert a UTF-16 wide-character string into a UTF-8 buffer.
 * @param ws Source NUL-terminated wide string.
 * @param s Destination char buffer.
 * @param buf_cap Capacity of @p s in bytes.
 * @param out_len Receives written byte count.
 * @param io_fail_countdown Optional fault-injection countdown pointer (may be
 * NULL).
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD c_abstract_http_error_t
cah_win_wide_to_ascii(const wchar_t *ws, char *s, size_t buf_cap,
                      size_t *out_len, int *io_fail_countdown);

/**
 * @brief Map an `HttpMethod` enum to a wide-character HTTP verb literal.
 * @param method Input HTTP method enum.
 * @param out Receives wide literal string pointer.
 * @param io_fail_countdown Optional fault-injection countdown pointer (may be
 * NULL).
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD c_abstract_http_error_t cah_win_method_to_wide(
    enum HttpMethod method, const wchar_t **out, int *io_fail_countdown);

/**
 * @brief Serialize `HttpHeaders` into a CRLF-delimited wide-character block.
 * @param headers Source headers collection.
 * @param out Receives newly allocated wide header block (or NULL if empty).
 * @param io_fail_countdown Optional fault-injection countdown pointer (may be
 * NULL).
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM / ERR_INVAL.
 */
NO_DISCARD c_abstract_http_error_t cah_win_headers_to_wide_block(
    const struct HttpHeaders *headers, wchar_t **out, int *io_fail_countdown);

/**
 * @brief Release CryptoAPI certificate stores and client certificate context.
 * @param io_ca_store In/out `HCERTSTORE` pointer for custom CA anchors.
 * @param io_client_store In/out `HCERTSTORE` pointer for PKCS#12 client store.
 * @param io_client_cert In/out mTLS `CAH_CERT_CONTEXT *` pointer.
 * @param io_release_fail Optional fault-injection counter pointer (may be
 * NULL).
 * @return C_ABSTRACT_HTTP_SUCCESS or fault-injected C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD c_abstract_http_error_t cah_win_release_tls_handles(
    void **io_ca_store, void **io_client_store,
    CAH_CERT_CONTEXT **io_client_cert, int *io_release_fail);

/**
 * @brief Validate and materialize CA store, mTLS client cert, and SPKI pin.
 * @param dst_cfg Destination `HttpConfig` owned by the transport context.
 * @param src_cfg Caller-supplied `HttpConfig`.
 * @param io_ca_store In/out `HCERTSTORE` pointer for custom CA anchors.
 * @param io_client_store In/out `HCERTSTORE` pointer for PKCS#12 client store.
 * @param io_client_cert In/out mTLS `CAH_CERT_CONTEXT *` pointer.
 * @param io_release_fail Optional fault-injection counter pointer (may be
 * NULL).
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_win_apply_tls_materials(
    struct HttpConfig *dst_cfg, const struct HttpConfig *src_cfg,
    void **io_ca_store, void **io_client_store,
    CAH_CERT_CONTEXT **io_client_cert, int *io_release_fail);

/**
 * @brief Verify a peer leaf `CAH_CERT_CONTEXT` against custom CA store and
 * SHA-256 SPKI certificate pin.
 * @param ca_store Optional custom CA `HCERTSTORE`.
 * @param verify_peer Non-zero when peer chain verification is enabled.
 * @param cert_pin_sha256 Optional expected SHA-256 SPKI pin string.
 * @param leaf_cert Presented peer leaf certificate context.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_ACCES.
 */
NO_DISCARD c_abstract_http_error_t cah_win_verify_peer_leaf_cert(
    void *ca_store, int verify_peer, const char *cert_pin_sha256,
    CAH_CERT_CONTEXT *leaf_cert);

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/**
 * @brief Exercise wide-conversion NULL argument guards (`mode` 2..10).
 * @param mode Guard selector (`2`..`10`).
 * @return Expected `C_ABSTRACT_HTTP_ERR_INVAL`.
 */
NO_DISCARD c_abstract_http_error_t cah_win_test_conv_null_guards(int mode);

/**
 * @brief Configure CryptoAPI mock fault-injection flags for unit tests.
 * @param kind Fault selector (`1`..`6`).
 * @param val Value to assign.
 * @param out_release_fail Per-backend release fault flag pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD c_abstract_http_error_t
cah_win_set_wincrypt_fault(int kind, int val, int *out_release_fail);
#endif

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_WIN_HTTP_COMMON_H */
