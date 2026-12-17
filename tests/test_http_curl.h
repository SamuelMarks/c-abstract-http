/**
 * @file test_http_curl.h
 * @brief Integration and unit test suite orchestrator for the libcurl transport
 * backend.
 */

#ifndef TEST_HTTP_CURL_H
#define TEST_HTTP_CURL_H

/* clang-format off */
#include "test_http_curl_common.h"
#include "test_http_curl_single.h"
#include "test_http_curl_multi.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

SUITE(http_curl_suite) {
  RUN_TEST(test_curl_send_cookies);
  RUN_TEST(test_curl_send_upload_chunked_abort);
  RUN_TEST(test_curl_init_fails);
  RUN_TEST(test_curl_send_oom);
  RUN_TEST(test_curl_send_chunked_methods);
  RUN_TEST(test_curl_send_multi);
  RUN_TEST(test_curl_send_multi_oom);
  RUN_TEST(test_curl_send_multi_setopt_fail);
  RUN_TEST(test_curl_multi_callbacks_coverage);
  RUN_TEST(test_curl_send_setopt_fail_with_headers);
  RUN_TEST(test_curl_send_multi_cleanup_partial);
  RUN_TEST(test_curl_cleanup_and_multi_regressions);
  RUN_TEST(test_curl_send_setopt_fail);
  RUN_TEST(test_curl_send_perform_errors);
  RUN_TEST(test_curl_payload_methods);

  RUN_TEST(test_curl_unsupported_methods);

  RUN_TEST(test_curl_send_unsupported_protocol);
  RUN_TEST(test_curl_send_resolve_error);

  RUN_TEST(test_curl_send_write_oom);

  RUN_TEST(test_curl_edge_cases);

  RUN_TEST(test_curl_global_lifecycle);
  RUN_TEST(test_curl_context_lifecycle);
  RUN_TEST(test_curl_config_application);
  RUN_TEST(test_curl_http3_config);
  RUN_TEST(test_curl_send_connection_failure);
  RUN_TEST(test_curl_send_invalid_arguments);
  RUN_TEST(test_curl_send_chunked);
  RUN_TEST(test_curl_send_chunked_abort);
  RUN_TEST(test_curl_send_upload_chunked);
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_CURL_H */
