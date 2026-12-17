#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE 1
#endif
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 500
#endif

/**
 * @file test_http_types_common.h
 * @brief Shared test fixtures and loopback helpers for HTTP core types, auth,
 * and client suites.
 */

#ifndef TEST_HTTP_TYPES_COMMON_H
#define TEST_HTTP_TYPES_COMMON_H

/* clang-format off */
#include <c_abstract_http/log.h>
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
#include "mock_alloc.h"
#endif
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#elif defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
#include <dos.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#if !defined(_MSC_VER)
#include <unistd.h>
#endif
#endif
#include <errno.h>
#include <greatest.h>
#include <c_abstract_http/actor.h>
#include <c_abstract_http/coroutine.h>
#include <c_abstract_http/event_loop.h>
#include <c_abstract_http/http_types.h>
#include <c_abstract_http/process.h>
#include <c_abstract_http/thread_pool.h>
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

extern int g_mock_http_types_strdup_fail;

NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
abstract_http_test_urldecode_alloc(const char *src, size_t src_len, char **out);
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
abstract_http_test_real_strdup(const char *s, char **out_s);

#if defined(_WIN32)
__declspec(dllimport) void __stdcall Sleep(unsigned long dwMilliseconds);
#endif

#ifndef C_ABSTRACT_HTTP_SINGLE_THREADED
/** @brief Documented */
struct ServerArgs {
  /** @brief Documented */
  unsigned short port;
  /** @brief Documented */
  char *code;
  /** @brief Documented */
  char *state;
  /** @brief Documented */
  char *err;
  /** @brief Documented */
  char *err_desc;
  /** @brief Documented */
  c_abstract_http_error_t rc;
};

#if !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
NO_DISCARD static c_abstract_http_error_t server_task(void *arg) {
  struct ServerArgs *args = (struct ServerArgs *)arg;
  if (!args)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  args->rc =

      http_oauth2_localhost_intercept(args->port, "HTTP/1.1 200 OK\r\n\r\nOK",
                                      &args->code,

                                      &args->state, &args->err,

                                      &args->err_desc);
  return args->rc;
}
#endif
#endif

#if defined(_WIN32)
#define TEST_CLOSESOCKET closesocket
#define TEST_INVALID_SOCKET INVALID_SOCKET
#else
#define TEST_CLOSESOCKET close
#define TEST_INVALID_SOCKET -1
#endif

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_TYPES_COMMON_H */
