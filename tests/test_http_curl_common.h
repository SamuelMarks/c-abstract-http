/**
 * @file test_http_curl_common.h
 * @brief Shared libcurl test declarations and request setup helpers.
 */

#ifndef TEST_HTTP_CURL_COMMON_H
#define TEST_HTTP_CURL_COMMON_H

/* clang-format off */
#include <errno.h>
#include <greatest.h>
#include <stdio.h>
#include <string.h>

#include <c_abstract_http/http_curl.h>
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
#include <curl/curl.h>
#endif
#include <c_abstract_http/http_types.h>


/* Helper: Build a request to localhost on a port likely to be closed */
#include "abstract_http_test_helpers/mock_server.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
extern struct curl_slist *g_mock_curl_cookies;
extern int g_mock_curl_init_fail;
extern int g_mock_curl_check_multi_info_fail;
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_multi_timer_cb(struct ModalityEventLoop *loop, int timer_id,
                                  void *user_data);
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_multi_socket_cb(struct ModalityEventLoop *loop, int fd,
                                   int events, void *user_data);
extern int g_mock_curl_setopt_fail;
extern int g_mock_curl_setopt_count;
extern CURLcode g_mock_curl_perform_res;
extern int g_mock_http_response_init_fail;
extern int g_mock_http_loop_fail;
extern int g_mock_curl_multi_add_fail;
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_multi_timer_function(struct HttpTransportContext *ctx,
                                        long timeout_ms);
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_multi_socket_function(struct HttpTransportContext *ctx,
                                         curl_socket_t s, int what,
                                         void *socketp);
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_set_timer_id(struct HttpTransportContext *ctx, int timer_id);
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_get_timer_id(struct HttpTransportContext *ctx,
                                int *out_timer_id);
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_set_loop(struct HttpTransportContext *ctx,
                            struct ModalityEventLoop *loop);
NO_DISCARD extern c_abstract_http_error_t
abstract_http_test_inject_orphan_multi(struct HttpTransportContext *ctx,
                                       int with_dummy_private);
#endif

NO_DISCARD static c_abstract_http_error_t setup_request(struct HttpRequest *req,
                                                        int port) {
  c_abstract_http_error_t rc;
  char *_ast_strdup_0 = NULL;
  char url[64];

  rc = http_request_init(req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS)
    return rc;

#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(url, sizeof(url), "http://127.0.0.1:%d/test", port);
#else
  c89stringutils_snprintf(url, sizeof(url), "http://127.0.0.1:%d/test", port);
#endif

  req->url = (c_abstract_http_mock_strdup(url, &_ast_strdup_0) ==
                      C_ABSTRACT_HTTP_SUCCESS
                  ? _ast_strdup_0
                  : NULL);
  return C_ABSTRACT_HTTP_SUCCESS;
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_CURL_COMMON_H */
