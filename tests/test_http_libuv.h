/**
 * @file test_http_libuv.h
 * @brief Integration test suite orchestrator for the libuv transport backend.
 */

#ifndef TEST_HTTP_LIBUV_H
#define TEST_HTTP_LIBUV_H

/* clang-format off */
#include "test_http_libuv_common.h"
#include "test_http_libuv_core.h"
#include "test_http_libuv_advanced.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Documented */
SUITE(http_libuv_suite) {
  RUN_TEST(test_libuv_global_lifecycle);
  RUN_TEST(test_libuv_context_lifecycle);
  RUN_TEST(test_libuv_config_application);
  RUN_TEST(test_libuv_send_invalid_arguments);
  RUN_TEST(test_libuv_send_connection_failure);
  RUN_TEST(test_libuv_send_chunked);
  RUN_TEST(test_libuv_send_chunked_abort);
  RUN_TEST(test_libuv_send_upload_chunked);
  RUN_TEST(test_libuv_send_direct_body_and_urls);
  RUN_TEST(test_libuv_send_fault_injections);
  RUN_TEST(test_libuv_send_large_payloads);
  RUN_TEST(test_libuv_methods);
  RUN_TEST(test_libuv_tls_spki_chunked_redirects_and_multi);
  RUN_TEST(test_libuv_cookies);
#if defined(C_ABSTRACT_HTTP_TEST_OOM) &&                                       \
    !defined(C_ABSTRACT_HTTP_HAVE_REAL_LIBUV)
  RUN_TEST(test_libuv_socks5_and_keep_alive);
#endif
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_LIBUV_H */
