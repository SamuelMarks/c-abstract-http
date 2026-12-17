#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE 1
#endif
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 500
#endif

/**
 * @file test_http_types.h
 * @brief Master test suite orchestrator for core HTTP types, cookies,
 * authentication, and client.
 */

#ifndef TEST_HTTP_TYPES_H
#define TEST_HTTP_TYPES_H

/* clang-format off */
#include "test_http_types_common.h"
#include "test_http_types_core.h"
#include "test_http_auth.h"
#include "test_http_client.h"
#include "test_http_types_oom.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

SUITE(http_types_suite) {
  RUN_TEST(test_rfc6265_cookie_jar_and_pipeline);
  RUN_TEST(test_modalities_future_and_context_lifecycle);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_types_oauth_and_multipart_failures);
  RUN_TEST(test_http_types_audit_cleanup_regressions);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_types_complete_coverage);
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_types_free_ooms);
  RUN_TEST(test_http_types_free_ooms_extended);
  RUN_TEST(test_http_types_init_err);
  RUN_TEST(test_http_types_free_ooms_combo);
#endif

  RUN_TEST(test_http_types_extra_coverage);
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_types_oom_bruteforce_all);
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_types_leftover_errs);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_types_end_errs);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_types_final_errs);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_types_more_errs_2);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_cookie_jar_set_val_oom);
#endif
  RUN_TEST(test_http_client_errs);
  RUN_TEST(test_no_discard_error_typedef_and_fn_ptrs);
  RUN_TEST(test_http_modality_errs);
  RUN_TEST(test_http_response_save_to_file);
  RUN_TEST(test_http_send_multi);
  RUN_TEST(test_http_send_multi_progress);
  RUN_TEST(test_http_client_init_free);
  RUN_TEST(test_http_request_set_auth_bearer);
  RUN_TEST(test_c_abstract_http_log_debug);
  RUN_TEST(test_http_types_errors);
  RUN_TEST(test_multipart_lifecycle);
  RUN_TEST(test_multipart_flatten);
  RUN_TEST(test_multipart_part_headers);
  RUN_TEST(test_auth_basic_header);
  RUN_TEST(test_auth_basic_userpwd);
  RUN_TEST(test_oauth2_password_grant);
  RUN_TEST(test_oauth2_refresh_token_grant);
  RUN_TEST(test_oauth2_authorization_code_grant);
  RUN_TEST(test_oauth2_device_authorization_request);
  RUN_TEST(test_oauth2_device_access_token_request);
  RUN_TEST(test_oauth2_token_revocation);
  RUN_TEST(test_oauth2_token_introspection);
  RUN_TEST(test_oauth2_client_credentials_grant);
  RUN_TEST(test_oauth2_jwt_bearer_grant);
  RUN_TEST(test_oauth2_build_authorization_url);
#ifndef C_ABSTRACT_HTTP_SINGLE_THREADED
  RUN_TEST(test_oauth2_localhost_intercept);
#endif
  RUN_TEST(test_http_config_init_redirects);
  RUN_TEST(test_http_request_init_defaults);
  RUN_TEST(test_http_headers_get_remove);
  RUN_TEST(test_http_cookie_jar);
  RUN_TEST(test_modality_context);
  RUN_TEST(test_http_future);
  RUN_TEST(test_http_multi_request);
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_TYPES_H */
