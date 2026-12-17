/**
 * @file test_http_winhttp_common.h
 * @brief Shared chunk/read callbacks and fault-injection declarations for
 * WinHTTP backend tests.
 */

#ifndef TEST_HTTP_WINHTTP_COMMON_H
#define TEST_HTTP_WINHTTP_COMMON_H

/* clang-format off */
#include <errno.h>
#include <greatest.h>
#include <stdlib.h>
#include <string.h>

#include <c_abstract_http/event_loop.h>
#include <c_abstract_http/http_types.h>
#include <c_abstract_http/http_winhttp.h>
#include "mock_alloc.h"
#include "abstract_http_test_helpers/mock_server.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if defined(_WIN32)
__declspec(dllimport) void __stdcall Sleep(unsigned long dwMilliseconds);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_winhttp_slot_guard(int mode);
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_winhttp_wincrypt_fault(int kind, int val);
#endif

/** @brief Helper structure for chunk testing */
struct winhttp_TestChunkState {
  /** @brief Call count */
  int call_count;
  /** @brief Total bytes */
  size_t total_bytes;
  /** @brief Abort on call */
  int abort_on_call;
};

NO_DISCARD static c_abstract_http_error_t
winhttp_chunk_cb(void *user_data, const void *data, size_t length) {
  struct winhttp_TestChunkState *state =
      (struct winhttp_TestChunkState *)user_data;
  (void)data;
  state->call_count++;
  state->total_bytes += length;
  if (state->abort_on_call > 0 && state->call_count >= state->abort_on_call) {
    return 1;
  }
  return 0;
}

NO_DISCARD static c_abstract_http_error_t winhttp_read_cb(void *user_data,
                                                          void *buffer,
                                                          size_t max_len,
                                                          size_t *out_len) {
  struct winhttp_TestChunkState *state =
      (struct winhttp_TestChunkState *)user_data;
  state->call_count++;
  if (state->abort_on_call > 0 && state->call_count >= state->abort_on_call) {
    return 1;
  }
  if (state->call_count == 1) {
    size_t to_copy = (max_len < 5) ? max_len : 5;
    memcpy(buffer, "CHUNK", to_copy);
    *out_len = to_copy;
    return 0;
  }
  *out_len = 0; /* EOF */
  return 0;
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_WINHTTP_COMMON_H */
