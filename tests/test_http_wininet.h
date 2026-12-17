/**
 * @file test_http_wininet.h
 * @brief Unit test suite orchestrator for the WinINet transport backend.
 */

#ifndef TEST_HTTP_WININET_H
#define TEST_HTTP_WININET_H

/* clang-format off */
#include "test_http_wininet_common.h"
#include "test_http_wininet_core.h"
#include "test_http_wininet_tls.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

SUITE(http_wininet_suite) {
  RUN_TEST(test_wininet_lifecycle);
  RUN_TEST(test_wininet_config_apply);
  RUN_TEST(test_wininet_send_validation);
  RUN_TEST(test_wininet_send_methods_and_headers);
  RUN_TEST(test_wininet_send_cookies);
  RUN_TEST(test_wininet_send_chunked);
  RUN_TEST(test_wininet_send_chunked_abort);
  RUN_TEST(test_wininet_send_upload_chunked);
  RUN_TEST(test_wininet_protocol_user_agent_and_send_multi);
#if !defined(_WIN32)
  RUN_TEST(test_wininet_utf8_and_async_timeouts);
  RUN_TEST(test_wininet_send_mock_failures);
  RUN_TEST(test_wininet_coverage_branches);
  RUN_TEST(test_wininet_tls_ca_mtls_and_spki_pinning);
#endif
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_WININET_H */
