/**
 * @file test_http_raw.h
 * @brief Integration and unit test suite orchestrator for the raw socket HTTP
 * backend.
 */

#ifndef TEST_HTTP_RAW_H
#define TEST_HTTP_RAW_H

/* clang-format off */
#include "test_http_raw_common.h"
#include "test_http_raw_core.h"
#include "test_http_raw_features.h"
#include "test_http_raw_pool.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

SUITE(http_raw_suite) {
  RUN_TEST(test_http_raw_lifecycle);
  RUN_TEST(test_http_raw_config);
  RUN_TEST(test_http_raw_url_validation);
  RUN_TEST(test_http_raw_send_requests);
  RUN_TEST(test_http_raw_send_network_errors);
  RUN_TEST(test_http_raw_multi_requests);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_raw_oom_and_mock_failures);
  RUN_TEST(test_http_raw_free_failures);
  RUN_TEST(test_http_raw_features_and_coverage);
  RUN_TEST(test_http_raw_socks5_proxy);
  RUN_TEST(test_http_raw_keep_alive_pool);
  RUN_TEST(test_http_raw_cleanup_regressions);
#endif
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_RAW_H */
