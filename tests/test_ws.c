/**
 * @file test_ws.c
 * @brief Standalone test runner for RFC 6455 WebSocket framing, parser, and
 * upgraded transport.
 */

#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE 1
#endif
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 500
#endif

/* clang-format off */
#ifdef C_ABSTRACT_HTTP_HEADER_ONLY
#define C_ABSTRACT_HTTP_IMPLEMENTATION
#include <c_abstract_http/c_abstract_http.h>
#endif
#include "test_ws_common.h"
#include "test_ws_framing.h"
#include "test_ws_session.h"
#include "test_ws_parser_edge.h"
#include "test_ws_upgrade.h"
/* clang-format on */

SUITE(ws_suite) {
  RUN_TEST(test_ws_rfc6455_framing_edge_cases);
  RUN_TEST(test_ws_callback_error_percolation);
  RUN_TEST(test_ws_parser_branch_coverage);
  RUN_TEST(test_ws_async_coverage);
  /* RUN_TEST(test_ws_send_large); */
  RUN_TEST(test_ws_edge_cases);

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_ws_oom_branches);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_ws_parser_init_oom);
#endif
  RUN_TEST(test_ws_rsv_bit_set);
  RUN_TEST(test_ws_payload_too_large);
  RUN_TEST(test_ws_masked_frame);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_ws_realloc_oom);
#endif
  RUN_TEST(test_ws_parser_close_frame);
  RUN_TEST(test_ws_parser_pong_frame);
  RUN_TEST(test_ws_parser_invalid_fragmentation);
  RUN_TEST(test_ws_parser_reassembly_too_large);
  RUN_TEST(test_ws_parser_reassembly_expand_twice);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_ws_parser_reassembly_fin_oom);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_ws_parser_reassembly_frag_oom);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_ws_parser_reassembly_fin_expand_oom);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_ws_parser_reassembly_frag_oom);
#endif
  RUN_TEST(test_ws_parser_reassembly_fin_expand_success);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_ws_sign_key_oom);
#endif
  RUN_TEST(test_ws_sign_key_too_long);
  RUN_TEST(test_ws_parser_ext_len);
  RUN_TEST(test_ws_parser_errors);
  RUN_TEST(test_ws_endian);
  RUN_TEST(test_ws_generate_mask);
  RUN_TEST(test_ws_generate_key_length);
  RUN_TEST(test_ws_sign_key_rfc_example);
  RUN_TEST(test_ws_verify_accept_success);
  RUN_TEST(test_ws_verify_accept_failure);
  RUN_TEST(test_ws_verify_accept_sign_error);
  RUN_TEST(test_ws_init_headers);
  RUN_TEST(test_ws_init_headers_null);
  RUN_TEST(test_ws_pack_header_small);
  RUN_TEST(test_ws_pack_header_medium);
  RUN_TEST(test_ws_pack_header_large);
  RUN_TEST(test_ws_pack_header_invalid);
  RUN_TEST(test_ws_apply_mask_symmetry);
  RUN_TEST(test_ws_apply_mask_invalid);
  RUN_TEST(test_ws_parser_single_frame);
  RUN_TEST(test_ws_stubs);
  RUN_TEST(test_ws_async_register_success);
  RUN_TEST(test_ws_parser_chunked_delivery);
  RUN_TEST(test_ws_parser_fragmented_message);
  RUN_TEST(test_ws_parser_reject_fragmented_control);
  RUN_TEST(test_ws_parser_auto_pong);
  RUN_TEST(test_ws_sync_loop_exit_flag);
  RUN_TEST(test_ws_sync_loop_null);
  RUN_TEST(test_ws_sync_loop_success);
  RUN_TEST(test_ws_sync_loop_fail);

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_ws_sync_loop_init_oom);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_ws_sync_loop_parser_oom);
#endif
  RUN_TEST(test_ws_sync_loop_feed_error);
  RUN_TEST(test_ws_read_chunk_more);
  RUN_TEST(test_ws_send_branches);
  RUN_TEST(test_ws_close_branches);
  RUN_TEST(test_ws_header_and_mask_coverage);
  RUN_TEST(test_ws_parser_missing_callbacks);
  RUN_TEST(test_ws_init_config_branches);
  RUN_TEST(test_ws_sync_loop_branches);
  RUN_TEST(test_ws_free_partial);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_ws_sync_loop_cleanup_ooms);
  RUN_TEST(test_ws_parser_destroy_ooms);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_ws_free_ooms);
  RUN_TEST(test_ws_cleanup_audit_regressions);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_ws_async_task_null);
  RUN_TEST(test_ws_async_task_branches);
  RUN_TEST(test_ws_sha1_failures);
#endif
#if !defined(C_ABSTRACT_HTTP_SINGLE_THREADED) && !defined(__EMSCRIPTEN__) &&   \
    !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
  RUN_TEST(test_ws_read_chunk_cond_wait_success);
  RUN_TEST(test_ws_upgraded_socket_event_loop);
  RUN_TEST(test_ws_wss_tls_and_sync_upgraded_loop);
#endif
}
GREATEST_MAIN_DEFS();

int main(int argc, char **argv) {
#if defined(__linux__) || defined(__APPLE__)
  signal(SIGPIPE, SIG_IGN);
#endif
  GREATEST_MAIN_BEGIN();
  RUN_SUITE(ws_suite);
  GREATEST_MAIN_END();
}
