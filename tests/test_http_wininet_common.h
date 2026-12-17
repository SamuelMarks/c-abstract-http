/**
 * @file test_http_wininet_common.h
 * @brief Shared chunk/read callbacks and fault-injection declarations for
 * WinINet backend tests.
 */

#ifndef TEST_HTTP_WININET_COMMON_H
#define TEST_HTTP_WININET_COMMON_H

/* clang-format off */
#include <errno.h>
#include <greatest.h>
#include <stdlib.h>
#include <string.h>

#include <c_abstract_http/http_types.h>
#include <c_abstract_http/http_wininet.h>
#include "mock_alloc.h"
#include "abstract_http_test_helpers/mock_server.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_wininet_slot_guard(int mode);
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_wininet_wincrypt_fault(int kind, int val);
#endif

/** @brief Helper structure for chunk testing */
struct wininet_TestChunkState {
  /** @brief Call count */
  int call_count;
  /** @brief Total bytes */
  size_t total_bytes;
  /** @brief Abort on call */
  int abort_on_call;
};

NO_DISCARD static c_abstract_http_error_t
wininet_chunk_cb(void *user_data, const void *data, size_t length) {
  struct wininet_TestChunkState *state =
      (struct wininet_TestChunkState *)user_data;
  (void)data;
  state->call_count++;
  state->total_bytes += length;
  if (state->abort_on_call > 0 && state->call_count >= state->abort_on_call) {
    return 1;
  }
  return 0;
}

NO_DISCARD static c_abstract_http_error_t wininet_read_cb(void *user_data,
                                                          void *buffer,
                                                          size_t max_len,
                                                          size_t *out_len) {
  struct wininet_TestChunkState *state =
      (struct wininet_TestChunkState *)user_data;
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

#endif /* TEST_HTTP_WININET_COMMON_H */
