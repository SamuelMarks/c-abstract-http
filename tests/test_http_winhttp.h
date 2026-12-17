/**
 * @file test_http_winhttp.h
 * @brief Integration and unit test suite orchestrator for the WinHTTP transport
 * backend.
 */

#ifndef TEST_HTTP_WINHTTP_H
#define TEST_HTTP_WINHTTP_H

/* clang-format off */
#include "test_http_winhttp_common.h"
#include "test_http_winhttp_core.h"
#include "test_http_winhttp_tls.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief WinHTTP test suite */
SUITE(http_winhttp_suite) {
  RUN_TEST(test_winhttp_lifecycle);
  RUN_TEST(test_winhttp_config_usage);
  RUN_TEST(test_winhttp_send_null_checks);
  RUN_TEST(test_winhttp_send_fail);
  RUN_TEST(test_winhttp_send_methods_and_headers);
  RUN_TEST(test_winhttp_send_cookies);
  RUN_TEST(test_winhttp_send_chunked);
  RUN_TEST(test_winhttp_send_chunked_abort);
  RUN_TEST(test_winhttp_send_upload_chunked);
  RUN_TEST(test_winhttp_send_multi);
  RUN_TEST(test_winhttp_protocol_user_agent_and_async_callback);
#if !defined(_WIN32)
  RUN_TEST(test_winhttp_utf8_and_async_timeouts);
  RUN_TEST(test_winhttp_send_mock_failures);
  RUN_TEST(test_winhttp_coverage_branches);
  RUN_TEST(test_winhttp_tls_ca_mtls_and_spki_pinning);
#endif
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_WINHTTP_H */
