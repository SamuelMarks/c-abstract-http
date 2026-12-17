/**
 * @file test_http_apple.h
 * @brief Unit test suite orchestrator for the Apple NSURLSession and CFNetwork
 * transport backend.
 */

#ifndef C_ABSTRACT_HTTP_TEST_HTTP_APPLE_H
#define C_ABSTRACT_HTTP_TEST_HTTP_APPLE_H

/* clang-format off */
#include "test_http_apple_common.h"
#include "test_http_apple_cfstream.h"
#include "test_http_apple_urlsession.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

SUITE(http_apple_suite) {
  RUN_TEST(test_apple_send_multi_branches);
  RUN_TEST(test_apple_send_multi);

  RUN_TEST(test_apple_send_mock_server);
  RUN_TEST(test_apple_read_chunk);
  RUN_TEST(test_apple_lifecycle);
  RUN_TEST(test_apple_config);
  RUN_TEST(test_apple_send_invalid);
  RUN_TEST(test_apple_send_all_methods);
#if defined(__APPLE__)
  RUN_TEST(test_apple_nsurlsession_bridge);
#endif
#if defined(__APPLE__) && defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_apple_tls_ca_mtls_and_spki_pinning);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM) && TEST_APPLE_HAVE_CFSTREAM
  RUN_TEST(test_apple_oom_branches);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_apple_oom);
#endif
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_TEST_HTTP_APPLE_H */
