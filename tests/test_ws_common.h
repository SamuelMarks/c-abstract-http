/**
 * @file test_ws_common.h
 * @brief Shared includes and mock callbacks for RFC 6455 WebSocket unit tests.
 */

#ifndef TEST_WS_COMMON_H
#define TEST_WS_COMMON_H

/* clang-format off */
#include "greatest.h"
#include "../include/c_abstract_http/http_ws.h"
#include "../include/c_abstract_http/thread_pool.h"
#include "../src/ws_internal.h"
#include "ws_config.h"
#include <string.h>
#include "mock_alloc.h"
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#elif !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#endif
#if defined(__linux__) || defined(__APPLE__)
#include <signal.h>
#endif
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_set_ws_send_mode(int mode);
#endif

static int test_ws_mock_on_error_called = 0;
NO_DISCARD static c_abstract_http_error_t
test_ws_mock_on_error(int error_code, void *user_data) {
  (void)user_data;
  test_ws_mock_on_error_called = error_code;
  return 0;
}

static int test_ws_mock_on_close_called = 0;
NO_DISCARD static c_abstract_http_error_t
test_ws_mock_on_close(int status_code, void *user_data) {
  (void)user_data;
  test_ws_mock_on_close_called = status_code;
  return 0;
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_WS_COMMON_H */
