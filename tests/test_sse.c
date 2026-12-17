/**
 * @file test_sse.c
 * @brief Standalone test runner for Server-Sent Events (SSE) parser and
 * streaming client.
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
#include "test_sse_common.h"
#include "test_sse_parser.h"
#include "test_sse_stream.h"
/* clang-format on */

SUITE(sse_suite) {
  RUN_TEST(test_sse_cleanup_audit_regressions);
  RUN_TEST(test_sse_incremental_on_chunk_and_async_loop);
  RUN_TEST(test_sse_id_embedded_nul);
  RUN_TEST(test_sse_auto_reconnect);
  RUN_TEST(test_sse_free_helper);
  RUN_TEST(test_sse_callback_error_percolation);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_sse_mock_free_failures);
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_sse_oom_branches);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_sse_parser_feed_oom);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_sse_parser_feed_id_oom);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_sse_parser_feed_event_oom);
#endif
  RUN_TEST(test_sse_parser_feed_no_data);
  RUN_TEST(test_sse_parser_feed_data_capacity);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_sse_parser_feed_data_capacity_oom);
#endif
  RUN_TEST(test_sse_parser_feed_invalid_utf8);
  RUN_TEST(test_sse_parser_destroy_null);
  RUN_TEST(test_sse_parser_null_callbacks);
  RUN_TEST(test_sse_parser_empty_dispatch);
  RUN_TEST(test_sse_parser_no_space);
  RUN_TEST(test_sse_parser_no_colon);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_sse_parser_dispatch_oom);
#endif

  RUN_TEST(test_sse_sync_loop_null_res);
  RUN_TEST(test_sse_sync_loop_null_body);
  RUN_TEST(test_sse_sync_loop_errors);
  RUN_TEST(test_sse_async_register_success);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_sse_parser_feed_realloc_oom);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_sse_parser_feed_line_buffer_realloc_oom);
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_sse_parser_feed_current_data_oom);
#endif
  RUN_TEST(test_sse_parser_feed_current_data_capacity_limit);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_sse_sync_loop_oom_branches);
  RUN_TEST(test_sse_reconnect_time_fail);
#endif
  RUN_TEST(test_sse_parser_feed_data_capacity_limit_real);
  RUN_TEST(test_sse_parser_feed_current_data_limit_real);

  RUN_TEST(test_sse_async_task_null);
  RUN_TEST(test_sse_async_task_error);
  RUN_TEST(test_sse_parser_feed_huge_single_line);
  RUN_TEST(test_sse_parse_basic_data);
  RUN_TEST(test_sse_parse_multi_line_data);
  RUN_TEST(test_sse_parse_event_type);
  RUN_TEST(test_sse_parse_ignore_comments);
  RUN_TEST(test_sse_parse_id_and_retry);
  RUN_TEST(test_sse_chunked_delivery);
  RUN_TEST(test_sse_init_headers);
  RUN_TEST(test_sse_init_headers_null);
  RUN_TEST(test_sse_parser_init_null);
  RUN_TEST(test_sse_sync_loop_exit_flag);
  RUN_TEST(test_sse_sync_loop_null);
  RUN_TEST(test_sse_sync_loop_success);
  RUN_TEST(test_sse_sync_loop_fail);
  RUN_TEST(test_sse_max_line_size);
  RUN_TEST(test_sse_async_register);
  RUN_TEST(test_sse_async_register_thread_pool);
}
GREATEST_MAIN_DEFS();

int main(int argc, char **argv) {
#if defined(__linux__) || defined(__APPLE__)
  signal(SIGPIPE, SIG_IGN);
#endif
  GREATEST_MAIN_BEGIN();
  RUN_SUITE(sse_suite);
  GREATEST_MAIN_END();
}
