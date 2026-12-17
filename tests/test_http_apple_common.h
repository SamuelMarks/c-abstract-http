/**
 * @file test_http_apple_common.h
 * @brief Shared headers, availability macros, and chunk callbacks for Apple
 * transport tests.
 */

#ifndef C_ABSTRACT_HTTP_TEST_HTTP_APPLE_COMMON_H
#define C_ABSTRACT_HTTP_TEST_HTTP_APPLE_COMMON_H

/* clang-format off */
#include <greatest.h>
#include <stdlib.h>
#include <string.h>

#if defined(__APPLE__)
#include <AvailabilityMacros.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <c_abstract_http/event_loop.h>
#include <c_abstract_http/http_apple.h>
#include <c_abstract_http/http_types.h>
#include "abstract_http_test_helpers/mock_server.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if defined(__APPLE__) && (!defined(MAC_OS_X_VERSION_MIN_REQUIRED) ||          \
                           MAC_OS_X_VERSION_MIN_REQUIRED < 101100)
#define TEST_APPLE_HAVE_CFSTREAM 1
#else
#define TEST_APPLE_HAVE_CFSTREAM 0
#endif

#if defined(__APPLE__) && defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_apple_tls_challenge(struct HttpTransportContext *ctx,
                                         int mode,
                                         const unsigned char *cert_der,
                                         size_t cert_der_len, long *out_disp,
                                         int *out_has_cred);
#endif

NO_DISCARD static c_abstract_http_error_t
mock_on_chunk_cb(void *user_data, const void *chunk, size_t len) {
  int *calls = (int *)user_data;
  (void)chunk;
  (void)len;
  (*calls)++;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
mock_on_chunk_abort_cb(void *user_data, const void *chunk, size_t len) {
  (void)user_data;
  (void)chunk;
  (void)len;
  return C_ABSTRACT_HTTP_ERR_CANCELED;
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_TEST_HTTP_APPLE_COMMON_H */
