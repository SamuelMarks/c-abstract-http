/**
 * @file test_http_auth.h
 * @brief Exhaustive OOM and error-branch unit tests for HTTP types, multipart,
 * and OAuth 2.0.
 */

#ifndef TEST_HTTP_AUTH_H
#define TEST_HTTP_AUTH_H

/* clang-format off */
#include "test_http_types_common.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_http_cookie_jar_set_val_oom(void) {
  struct HttpCookieJar jar;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 2; /* fails allocation of value, the 3rd alloc */
  {
    int rc_test_tmp = http_cookie_jar_set(&jar, "name", "val");
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));
  PASS();
}
#endif

TEST test_http_client_errs(void) {
  struct HttpClient client = {0};

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_client_init(NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_free(NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_init(&client));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("url", &client.base_url));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_free(&client));
  PASS();
}

typedef NO_DISCARD_FN_PTR
    c_abstract_http_error_t (*cah_test_nodiscard_cb_t)(int val, int *out_val);

struct CahTestNoDiscardHooks {
  NO_DISCARD_FN_PTR c_abstract_http_error_t (*invoke)(int val, int *out_val);
};

static NO_DISCARD c_abstract_http_error_t
cah_test_nodiscard_impl(int val, int *out_val) {
  if (!out_val) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *out_val = val + 1;
  return C_ABSTRACT_HTTP_SUCCESS;
}

TEST test_no_discard_error_typedef_and_fn_ptrs(void) {
  cah_test_nodiscard_cb_t cb = cah_test_nodiscard_impl;
  struct CahTestNoDiscardHooks hooks;
  int out_val = 0;

  hooks.invoke = cah_test_nodiscard_impl;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, cah_test_nodiscard_impl(1, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, cb(10, &out_val));
  ASSERT_EQ(11, out_val);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, hooks.invoke(20, &out_val));
  ASSERT_EQ(21, out_val);
  PASS();
}

TEST test_http_modality_errs(void) {
  struct ModalityContext ctx = {0};
  (void)ctx;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_modality_context_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_modality_context_free(NULL));
  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_http_types_more_errs_2(void) {

  struct HttpRequest req;
  struct HttpFuture f;
  char *url = NULL;
  c_abstract_http_error_t rc;
  int i;
  memset(&f, 0, sizeof(f));
  (void)f;

  /* 341: flatten with body */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&req, "f", NULL, NULL, "d", 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_mock_strdup("body", (char **)&req.body));
  req.body_len = 4;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_request_flatten_parts(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  /* 742, 753: future */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_future_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(NULL));

  /* 908: basic_userpwd NULL */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_set_auth_basic_userpwd(NULL, "a", "b"));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_set_auth_basic(NULL, "token"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_request_set_auth_basic(&req, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_set_auth_bearer(NULL, "token"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_set_auth_bearer(&req, NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_parts_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_parts_free(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part(NULL, "f", NULL, NULL, "d", 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part_header_last(NULL, "k", "v"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_multi_request_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_multi_request_add(NULL, &req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_future_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(NULL));

  for (i = 0; i < 10; i++) {
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_init_oauth2_device_authorization_request(&req, "u",
                                                               "client", "s");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    if (rc == 0) {
      break;
    }
  }

  for (i = 0; i < 10; i++) {
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_init_oauth2_token_revocation(&req, "u", "t", "hint",
                                                   "client", "s");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    if (rc == 0) {
      break;
    }
  }

  for (i = 0; i < 10; i++) {
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_init_oauth2_token_introspection(&req, "u", "t", "hint",
                                                      "client", "s");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    if (rc == 0) {
      break;
    }
  }

  /* urldecode oom */
  {
    char *out_url = NULL;
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = 0;
    rc = abstract_http_test_urldecode_alloc("a%20b", 5, &out_url);
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc, "%d");
    free(out_url);
  }

  /* oauth2 url builders */
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  {
    int rc_test_tmp = http_oauth2_build_authorization_url(
        "url", "c", "r", "r", "s", "c", "code", "m", &url);
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }

  /* localhost intercept */
  /* We can mock the socket/bind/listen/accept using test macros?
     Actually, if we pass port=0, it might bind randomly.
     If we want to hit C_ABSTRACT_HTTP_ERR_IO, we can fail socket().
     Since I didn't mock socket() in c-abstract-http, I can't easily fail it.
     But I can pass an invalid port like 99999 or -1, but it's unsigned short.
     What if I mock pipe or socket?
  */

  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_http_types_end_errs(void) {
  struct HttpClient client = {0};
  struct HttpRequest req;
  struct HttpRequest *req_ptr = &req;
  struct HttpMultiRequest multi;
  struct HttpFuture *future = NULL;
  struct HttpResponse res = {0};
  char *c = NULL, *s = NULL, *e = NULL, *ed = NULL;
  int i;
  c_abstract_http_error_t rc;
  memset(&multi, 0, sizeof(multi));

  (void)multi;
  (void)c;
  (void)s;
  (void)e;
  (void)ed;

  /* 1931, 1943, 1949, 1955: save_to_file */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_response_save_to_file(NULL, "a"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_response_save_to_file(&res, NULL));

  /* try to write to an invalid directory to trigger C_ABSTRACT_HTTP_ERR_IO */
  rc = http_response_save_to_file(
      &res, "/invalid_dir_that_does_not_exist_123/out.txt");
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);

  /* 1971, 1979: send_multi */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_client_send_multi(NULL, NULL, 0, NULL, NULL, NULL, 0));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  {
    int rc_test_tmp =
        http_client_send_multi(&client, &req_ptr, 1, &future, NULL, NULL, 0);
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  for (i = 0; i < 5; i++) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_init_oauth2_device_authorization_request(&req, "u",
                                                               "client", "s");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  }

  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD static c_abstract_http_error_t

dummy_send_fail(struct HttpTransportContext *transport,
                const struct HttpRequest *req, struct HttpResponse **res) {
  (void)transport;
  (void)req;
  (void)res;
  return 1;
}

NO_DISCARD static c_abstract_http_error_t

dummy_send_multi_ok(struct HttpTransportContext *transport,
                    struct ModalityEventLoop *loop,
                    const struct HttpMultiRequest *multi,
                    struct HttpFuture **futures) {
  (void)transport;
  (void)loop;
  (void)multi;
  (void)futures;
  return 0;
}
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_http_types_final_errs(void) {

  struct HttpRequest req;
  struct HttpMultiRequest multi;
  struct HttpFuture f1;
  c_abstract_http_error_t rc;
  struct HttpFuture *futures[1];
  struct HttpResponse res = {0};
  char *c = NULL, *s = NULL, *e = NULL, *ed = NULL;
  char *url = NULL;
  int i;
  struct HttpClient client = {0};
  struct HttpRequest *req_ptr = &req;
  memset(&multi, 0, sizeof(multi));
  (void)multi;
  (void)c;
  (void)s;
  (void)e;
  (void)ed;
  (void)res;

  futures[0] = &f1;
  memset(&f1, 0, sizeof(f1));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_set_auth_basic_userpwd(&req, NULL, "b"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  for (i = 0; i < 5; i++) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_init_oauth2_device_access_token_request(&req, "u",
                                                              "client", "c");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  }

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  {
    int rc_test_tmp = http_oauth2_build_authorization_url(
        "url", "c", "r", "r", "s", "c", "code", "m", &url);
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1;
  {
    c_abstract_http_error_t rc_send =
        http_client_send_multi(&client, &req_ptr, 1, futures, NULL, NULL, 0);
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc_send);
  }
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_http_types_oom_bruteforce_all(void) {
  c_abstract_http_error_t rc;
  struct HttpRequest req;
  int i;

  for (i = 0; i < 5; i++) {
    memset(&req, 0, sizeof(req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_init_oauth2_jwt_bearer_grant(&req, "url", "assertion",
                                                   "scope");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  }
  for (i = 0; i < 5; i++) {
    memset(&req, 0, sizeof(req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_init_oauth2_client_credentials_grant(&req, "url", "c",
                                                           "s", "scope");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  }
  for (i = 0; i < 5; i++) {
    memset(&req, 0, sizeof(req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_init_oauth2_authorization_code_grant(&req, "url", "c",
                                                           "r", "c", "s", NULL);
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  }
  for (i = 0; i < 5; i++) {
    memset(&req, 0, sizeof(req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_init_oauth2_refresh_token_grant(&req, "url", "ref", "c",
                                                      "s", "scope");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  }
  for (i = 0; i < 5; i++) {
    memset(&req, 0, sizeof(req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_init_oauth2_password_grant(&req, "url", "u", "p", "c",
                                                 "s", "scope");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  }

  /* Additional tests */
  for (i = 0; i < 5; i++) {
    struct HttpCookieJar jar;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_cookie_jar_set(&jar, "name1", "val1"));
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_cookie_jar_set(&jar, "name2", "val2");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));
  }
  for (i = 0; i < 5; i++) {
    struct HttpCookieJar jar;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_cookie_jar_set(&jar, "name1", "val1"));
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_cookie_jar_set(&jar, "name1", "val2"); /* update */
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));
  }
  for (i = 0; i < 5; i++) {
    struct HttpMultiRequest m;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&m));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&m, &req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&m, &req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&m, &req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&m, &req));
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_multi_request_add(&m, &req); /* trigger realloc */
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&m));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }
  for (i = 0; i < 5; i++) {
    char *url = NULL;
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_oauth2_build_authorization_url("url", "c", "r", "r", "s", "c",
                                             "code", "m", &url);
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    if (url)
      free(url);
  }
  {
    struct HttpResponse res;
    memset(&res, 0, sizeof(res));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_init(&res));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_response_save_to_file(&res, "out.txt"));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  }
  for (i = 0; i < 5; i++) {
    struct HttpFuture f;
    struct HttpFuture *futures[1];
    struct HttpRequest req2;
    struct HttpRequest *reqs[1];
    struct HttpClient client = {0};
    memset(&f, 0, sizeof(f));
    futures[0] = &f;
    reqs[0] = &req2;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req2));
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0);
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req2));
  }

  /* Flatten part with filename but no content_type */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&req, "field", "file.txt", NULL, "data", 4));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_flatten_parts(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  for (i = 0; i < 10; i++) {
    memset(&req, 0, sizeof(req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_add_part(&req, "field", "file.txt", "text/plain", "data",
                               4);
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    memset(&req, 0, sizeof(req));
  }
  for (i = 0; i < 5; i++) {
    struct HttpConfig config;
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_config_init(&config);
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  }
  for (i = 0; i < 5; i++) {
    memset(&req, 0, sizeof(req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_set_auth_basic(&req, "Basic dXNlcjpwYXNz");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    memset(&req, 0, sizeof(req));
  }
  for (i = 0; i < 5; i++) {
    memset(&req, 0, sizeof(req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_set_auth_bearer(&req, "token123");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    memset(&req, 0, sizeof(req));
  }

  /* 320: add_part_header_last with 0 parts */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part_header_last(&req, "k", "v"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* 637, 643-653: config_free NULL and proxy fields */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(NULL));
  {
    struct HttpConfig config;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_mock_strdup("url", &config.proxy_url));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_mock_strdup("u", &config.proxy_username));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              c_abstract_http_mock_strdup("p", &config.proxy_password));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  }

  /* 954: http_response_init(NULL) */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_response_init(NULL));

  /* 1943-1944: fwrite fail */
  {
    /* extern int g_mock_fwrite_fail; */
    struct HttpResponse res2;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_init(&res2));
    res2.body = (unsigned char *)"test";
    res2.body_len = 4;
    g_mock_fwrite_fail = 1;
    rc = http_response_save_to_file(&res2, "out_fwrite.txt");
    remove("out_fwrite.txt");
    res2.body = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res2));
    g_mock_fwrite_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  }
  /* 1949: fclose fail */
  {
    /* extern int g_mock_fclose_fail; */
    struct HttpResponse res2;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_init(&res2));
    res2.body = (unsigned char *)"test";
    res2.body_len = 4;
    g_mock_fclose_fail = 1;
    rc = http_response_save_to_file(&res2, "out_fclose.txt");
    remove("out_fclose.txt");
    res2.body = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res2));
    g_mock_fclose_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  }

  /* 1786-1868: localhost_intercept mock failures */
  {
    /* extern int g_mock_socket_fail; */
    /* extern int g_mock_bind_fail; */
    /* extern int g_mock_listen_fail; */
    /* extern int g_mock_accept_fail; */
    /* extern int g_mock_recv_fail; */
    char *c = NULL, *s = NULL;

    g_mock_socket_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_oauth2_localhost_intercept(12345, "p", &c, &s, NULL, NULL));
    g_mock_socket_fail = 0;

    g_mock_bind_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_oauth2_localhost_intercept(12345, "p", &c, &s, NULL, NULL));
    g_mock_bind_fail = 0;

    g_mock_listen_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_oauth2_localhost_intercept(12345, "p", &c, &s, NULL, NULL));
    g_mock_listen_fail = 0;

    /* accept blocks, but if it returns -1 it won't block */
    g_mock_accept_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_oauth2_localhost_intercept(12345, "p", &c, &s, NULL, NULL));
    g_mock_accept_fail = 0;

    /* Manual / headless CAH_OAUTH2_REDIRECT fallback tests */
    {
      char *err_s = NULL;
      char *desc_s = NULL;

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_oauth2_redirect_env(""));
      g_mock_socket_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_oauth2_localhost_intercept(
                                            12345, "p", &c, &s, NULL, NULL));
      g_mock_socket_fail = 0;

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_oauth2_redirect_env(
                    "http://127.0.0.1:8080/cb?code=abc%201&state=st2#frag"));
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
                http_oauth2_localhost_intercept(12345, NULL, &c, &s, &err_s,
                                                &desc_s));
      g_mock_alloc_fail = 0;

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_oauth2_localhost_intercept(12345, NULL, &c, &s, &err_s,
                                                &desc_s));
      ASSERT_STR_EQ("abc 1", c);
      ASSERT_STR_EQ("st2", s);
      free(c);
      free(s);
      c = NULL;
      s = NULL;

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_oauth2_redirect_env(
                    "error=access_denied&error_description=User+cancelled"));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_oauth2_localhost_intercept(12345, NULL, &c, &s, &err_s,
                                                &desc_s));
      ASSERT_STR_EQ("access_denied", err_s);
      ASSERT_STR_EQ("User cancelled", desc_s);
      free(err_s);
      free(desc_s);
      err_s = NULL;
      desc_s = NULL;

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_oauth2_redirect_env(
                    "GET /callback HTTP/1.1\r\n"));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_oauth2_localhost_intercept(
                                             12345, NULL, &c, &s, NULL, NULL));
      ASSERT(c == NULL);

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_oauth2_redirect_env("not_a_redirect"));
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_INVAL,
          http_oauth2_localhost_intercept(12345, NULL, &c, &s, NULL, NULL));

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_test_set_oauth2_redirect_env(NULL));
    }

    /* recv fails */
    /* To not block on accept, we would need to mock accept to return a dummy
     * socket, then recv fails. */
    /* Wait, if accept returns a dummy socket, recv will be called with it! */
    /* But if g_mock_accept_fail is 0, accept calls real accept and blocks! */
    /* So we can't test recv failure synchronously here without writing a
     * thread. */
    /* Actually we don't need to test recv fail to get 100% since those lines
     * were covered by the threaded test! */
    /* Wait, earlier the threaded test did NOT cover them? Oh! The threaded test
     * COVERED the success path! */
    /* It just missed the FAILURE paths (socket fail, bind fail, listen fail).
     */
  }

  /* 1928: save_to_file NULL */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_response_save_to_file(NULL, "a"));

  /* 1976: send_multi NULL */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_client_send_multi(NULL, NULL, 0, NULL, NULL, NULL, 0));

  /* 1800: bind fail on invalid port or already bound port */
#if !defined(_WIN32) && !defined(__CYGWIN__)
  {
    char *c = NULL, *s = NULL;
    g_mock_bind_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_oauth2_localhost_intercept(80, "p", &c, &s, NULL, NULL));
    g_mock_bind_fail = 0;
  }
#endif

  /* 1925: body_len > 0 but no body */
  {
    struct HttpResponse res2;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_init(&res2));
    res2.body = NULL;
    res2.body_len = 10;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              http_response_save_to_file(&res2, "out.txt"));
  }

  /* send_multi with fail_fast */
  {
    struct HttpFuture f1, f2;
    struct HttpFuture *futures[2];
    struct HttpRequest req1, req2;
    struct HttpRequest *reqs[2];
    struct HttpClient c = {0};

    futures[0] = &f1;
    futures[1] = &f2;
    reqs[0] = &req1;
    reqs[1] = &req2;
    memset(&f1, 0, sizeof(f1));
    memset(&f2, 0, sizeof(f2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req2));
    c.send = dummy_send_fail; /* returning 1 */
    c.config.modality = MODALITY_SYNC;

    rc = http_client_send_multi(&c, reqs, 2, futures, NULL, NULL, 1);
    ASSERT_EQ(1, rc);

    c.config.modality = MODALITY_ASYNC;
    c.loop = (struct ModalityEventLoop *)(size_t)1;
    c.send_multi = dummy_send_multi_ok;
    rc = http_client_send_multi(&c, reqs, 2, futures, NULL, NULL, 1);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

    c.send_multi = NULL;
    rc = http_client_send_multi(&c, reqs, 2, futures, NULL, NULL, 1);
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, rc);

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req2));
  }

  /* trigger C_ABSTRACT_HTTP_ERR_NOMEM in multi_request_add during send_multi */
  {
    struct HttpFuture f1, f2, f3, f4, f5;
    struct HttpFuture *futures[5];
    struct HttpRequest r1, r2, r3, r4, r5;
    struct HttpRequest *reqs[5];
    struct HttpClient c = {0};
    int j;

    futures[0] = &f1;
    futures[1] = &f2;
    futures[2] = &f3;
    futures[3] = &f4;
    futures[4] = &f5;
    reqs[0] = &r1;
    reqs[1] = &r2;
    reqs[2] = &r3;
    reqs[3] = &r4;
    reqs[4] = &r5;
    c.send = dummy_send_fail;
    for (j = 0; j < 5; j++) {
      memset(futures[j], 0, sizeof(*futures[j]));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(reqs[j]));
    }
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = 1; /* 0 is multi_init, 1 is the realloc in add! wait,
                               add only reallocs at capacity 4 */
    /* wait, multi_request_add only allocates if capacity is reached. Default
       is 4. so adding 5 requests will trigger realloc. g_mock_alloc_count = 0
       will fail init. g_mock_alloc_count = 1 will fail the realloc in add!
    */
    /* But actually, my mock alloc counts total malloc/realloc calls! */
    /* I will just loop */
    for (j = 0; j < 5; j++) {
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = j;
      rc = http_client_send_multi(&c, reqs, 5, futures, NULL, NULL, 0);
      g_mock_alloc_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
      if (rc == C_ABSTRACT_HTTP_ERR_NOMEM)
        continue;
    }
    for (j = 0; j < 5; j++)
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(reqs[j]));
  }

  /* send_multi with fail_fast */
  {
    struct HttpFuture f1, f2;
    struct HttpFuture *futures[2];
    struct HttpRequest req1, req2;
    struct HttpRequest *reqs[2];
    struct HttpClient c = {0};
    memset(&f1, 0, sizeof(f1));
    memset(&f2, 0, sizeof(f2));
    futures[0] = &f1;
    futures[1] = &f2;
    reqs[0] = &req1;
    reqs[1] = &req2;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req2));
    c.send = dummy_send_fail; /* returning 1 */
    c.config.modality = MODALITY_SYNC;

    rc = http_client_send_multi(&c, reqs, 2, futures, NULL, NULL, 1);
    ASSERT_EQ(1, rc);

    c.config.modality = MODALITY_ASYNC;
    c.loop = (struct ModalityEventLoop *)(size_t)1;
    c.send_multi = dummy_send_multi_ok;
    rc = http_client_send_multi(&c, reqs, 2, futures, NULL, NULL, 1);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

    c.send_multi = NULL;
    rc = http_client_send_multi(&c, reqs, 2, futures, NULL, NULL, 1);
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, rc);

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req2));
  }
  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_http_types_extra_coverage(void) {
  struct HttpRequest req;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&req, "name", "filename", "text/plain",
                                  "value", 5));

  /* Mock C_ABSTRACT_HTTP_ERR_NOMEM for http_headers_add inside
   * http_request_flatten_parts */
  /* http_request_flatten_parts allocates buffer, then adds boundary string to
   * headers. */
  /* We can set g_mock_alloc_fail = 1, g_mock_alloc_count = 1 */
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1; /* 0 is the buffer, 1 is the header */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_request_flatten_parts(&req));
  g_mock_alloc_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
abstract_http_test_urldecode_alloc(const char *src, size_t src_len, char **out);
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
abstract_http_test_real_strdup(const char *s, char **out_s);

NO_DISCARD static c_abstract_http_error_t
mock_send_sync_success(struct HttpTransportContext *transport,
                       const struct HttpRequest *req,
                       struct HttpResponse **out_res) {
  (void)transport;
  (void)req;
  if (out_res)
    *out_res = (struct HttpResponse *)(size_t)1;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t mock_send_multi_fail(
    struct HttpTransportContext *transport, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *multi, struct HttpFuture **futures) {
  (void)transport;
  (void)loop;
  (void)multi;
  (void)futures;
  return C_ABSTRACT_HTTP_ERR_IO;
}

NO_DISCARD static c_abstract_http_error_t mock_send_multi_success(
    struct HttpTransportContext *transport, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *multi, struct HttpFuture **futures) {
  (void)transport;
  (void)loop;
  (void)multi;
  (void)futures;
  return C_ABSTRACT_HTTP_SUCCESS;
}

TEST test_http_types_complete_coverage(void) {
  char *str_out = NULL;
  char *decoded = NULL;
  struct HttpHeaders headers;
  const char *val = NULL;
  struct HttpRequest req;
  struct HttpRequest part_req;
  struct HttpCookieJar jar;
  struct HttpRequest auth_req;
  struct HttpRequest oreq;
  struct HttpResponse empty_res;
  struct HttpClient client;
  struct HttpRequest mreq;
  struct HttpRequest *req_ptrs[1];
  struct HttpFuture *futures[1];
  struct HttpFuture fut;

  /* 1: c_abstract_http_strdup NULL arguments */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, c_abstract_http_strdup(NULL, &str_out));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, c_abstract_http_strdup("abc", NULL));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            c_abstract_http_strdup("test", &str_out));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, c_abstract_http_strdup("test", NULL));
  g_mock_alloc_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_test_real_strdup(NULL, &str_out));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_real_strdup("abc", NULL));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            abstract_http_test_real_strdup("test", &str_out));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            abstract_http_test_real_strdup("test", NULL));
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_real_strdup("test", &str_out));
  free(str_out);
  str_out = NULL;

  /* 2: strcasecmp_portable mock failure */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_init(&headers));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_add(&headers, "Key", "Val"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_headers_get(&headers, "Key", NULL));
  g_mock_strcasecmp_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_headers_get(&headers, "Key", &val));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_headers_remove(&headers, "Key"));
  g_mock_strcasecmp_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_free(&headers));

  /* 3: headers_init and parts_init mock failures */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  g_mock_headers_init_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_request_add_part(&req, "part1", NULL, NULL, "d", 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_request_init(&req));
  g_mock_headers_init_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  g_mock_parts_init_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_request_init(&req));
  g_mock_parts_init_fail = 0;

  /* 4: http_request_add_part corner cases */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&part_req));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 2; /* name, filename succeed, content_type fails */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            http_request_add_part(&part_req, "n", "f", "ct", "d", 1));
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&part_req, "n", NULL, NULL, NULL, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part(&part_req, "n", NULL, NULL, NULL, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part_header_last(NULL, "k", "v"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part_header_last(&part_req, NULL, "v"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part_header_last(&part_req, "k", NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&part_req, "p1", NULL, NULL, "d", 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&part_req, "p2", NULL, NULL, "d", 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&part_req, "p3", NULL, NULL, "d", 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&part_req, "p4", NULL, NULL, "d", 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&part_req, "p5", NULL, NULL, "d", 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_flatten_parts(&part_req));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count =
      1; /* name succeeds, content_type fails (filename NULL) */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            http_request_add_part(&part_req, "n", NULL, "ct", "d", 1));
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&part_req));

  /* 5: http_cookie_jar_set error paths */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_cookie_jar_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_cookie_jar_get(NULL, "c", &val));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_cookie_jar_get(&jar, NULL, &val));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_cookie_jar_get(&jar, "c", NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_cookie_jar_set(NULL, "c", "v"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_cookie_jar_set(&jar, NULL, "v"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_cookie_jar_set(&jar, "c", NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_set(&jar, "c1", "v1"));
  {
    struct HttpCookieJar empty_jar;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&empty_jar));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&empty_jar));
  }
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_cookie_jar_set(&jar, "c1", "v2"));
  g_mock_alloc_fail = 0;
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1; /* name succeeds, value fails */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, http_cookie_jar_set(&jar, "c2", "v2"));
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_set(&jar, "c2", "v2"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_set(&jar, "c3", "v3"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_set(&jar, "c4", "v4"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_set(&jar, "c5", "v5"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_cookie_jar_get(&jar, "nonexistent", &val));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));

  /* 6: http_request_set_auth_basic_userpwd header add fail and base64/urlencode
   */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&auth_req));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_set_auth_basic_userpwd(NULL, "u", "p"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_set_auth_basic_userpwd(&auth_req, NULL, "p"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_set_auth_basic_userpwd(&auth_req, "u", NULL));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 2; /* raw, base64 succeed, header add fails */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            http_request_set_auth_basic_userpwd(&auth_req, "user", "pass"));
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&auth_req));
  {
    struct HttpRequest b64_req;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&b64_req));
    /* "u:p" -> len 3 (% 3 == 0) */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_request_set_auth_basic_userpwd(&b64_req, "u", "p"));
    /* "u:pa" -> len 4 (% 3 == 1) */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_request_set_auth_basic_userpwd(&b64_req, "u", "pa"));
    /* "u:pas" -> len 5 (% 3 == 2) */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_request_set_auth_basic_userpwd(&b64_req, "u", "pas"));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&b64_req));
  }
  {
    struct HttpRequest space_req;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&space_req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_request_init_oauth2_password_grant(
                  &space_req, "http://auth", "user-name_1.2~3", "pass word",
                  "client id", "client secret", "scope one"));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&space_req));
  }

  /* 7: http_urldecode with hex letters A-F and a-f */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_urldecode_alloc("%4F%20%ab%AF+test-1_2.3~4", 25,
                                               &decoded));
  free(decoded);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_urldecode_alloc("%1a%A1", 6, &decoded));
  free(decoded);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_urldecode_alloc("%", 1, &decoded));
  free(decoded);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_urldecode_alloc("%1", 2, &decoded));
  free(decoded);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_test_urldecode_alloc("% !", 3, &decoded));
  free(decoded);

  /* 8: OAuth2 functions with NULL optional arguments */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&oreq));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_init_oauth2_device_authorization_request(
                &oreq, "http://auth", "cid", NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&oreq));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&oreq));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_init_oauth2_token_revocation(&oreq, "http://auth",
                                                      "tok", NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&oreq));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&oreq));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_init_oauth2_token_introspection(
                &oreq, "http://auth", "tok", NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&oreq));

  /* 9: http_response_save_to_file with empty body */
  memset(&empty_res, 0, sizeof(empty_res));
  empty_res.status_code = 200;
  empty_res.body = NULL;
  empty_res.body_len = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_response_save_to_file(&empty_res, "empty_tmp.txt"));
  remove("empty_tmp.txt");

  /* 10: http_client_send_multi failure paths */
  memset(&client, 0, sizeof(client));
  memset(&fut, 0, sizeof(fut));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&mreq));
  req_ptrs[0] = &mreq;
  futures[0] = &fut;

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_client_send_multi(NULL, req_ptrs, 1, futures, NULL, NULL, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_client_send_multi(&client, NULL, 1, futures, NULL, NULL, 0));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_ERR_INVAL,
      http_client_send_multi(&client, req_ptrs, 0, futures, NULL, NULL, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_client_send_multi(&client, req_ptrs, 1, NULL, NULL, NULL, 0));

  g_mock_multi_init_fail = 1;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_ERR_IO,
      http_client_send_multi(&client, req_ptrs, 1, futures, NULL, NULL, 0));
  g_mock_multi_init_fail = 0;

  client.send = NULL;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_ERR_NOTSUP,
      http_client_send_multi(&client, req_ptrs, 1, futures, NULL, NULL, 1));

  client.config.modality = MODALITY_SYNC;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_ERR_NOTSUP,
      http_client_send_multi(&client, req_ptrs, 1, futures, NULL, NULL, 1));

  client.config.modality = MODALITY_MULTIPROCESS;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_client_send_multi(&client, req_ptrs, 1, futures, NULL, NULL, 0));
  client.config.modality = MODALITY_GREENTHREAD;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_client_send_multi(&client, req_ptrs, 1, futures, NULL, NULL, 0));
  client.config.modality = MODALITY_MESSAGE_PASSING;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_client_send_multi(&client, req_ptrs, 1, futures, NULL, NULL, 0));
  client.config.modality = (enum ExecutionModality)99;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_client_send_multi(&client, req_ptrs, 1, futures, NULL, NULL, 0));

  client.config.modality = MODALITY_ASYNC;
  client.send_multi = NULL;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_ERR_NOTSUP,
      http_client_send_multi(&client, req_ptrs, 1, futures, NULL, NULL, 0));

  client.send_multi = mock_send_multi_fail;
  client.loop = NULL;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_ERR_NOTSUP,
      http_client_send_multi(&client, req_ptrs, 1, futures, NULL, NULL, 0));

  client.loop = (struct ModalityEventLoop *)(size_t)1;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_ERR_IO,
      http_client_send_multi(&client, req_ptrs, 1, futures, NULL, NULL, 0));

  client.send_multi = mock_send_multi_success;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_client_send_multi(&client, req_ptrs, 1, futures, NULL, NULL, 0));

  client.config.modality = MODALITY_SYNC;
  client.send = mock_send_sync_success;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_client_send_multi(&client, req_ptrs, 1, futures, NULL, NULL, 0));
  client.send = NULL;

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_ERR_NOMEM,
      http_client_send_multi(&client, req_ptrs, 1, futures, NULL, NULL, 0));
  g_mock_alloc_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&mreq));

  /* 11: http_oauth2_localhost_intercept error branches */
  g_mock_socket_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_oauth2_localhost_intercept(0, NULL, NULL, NULL, NULL, NULL));
  g_mock_socket_fail = 0;

  g_mock_bind_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_oauth2_localhost_intercept(0, NULL, NULL, NULL, NULL, NULL));
  g_mock_bind_fail = 0;

  g_mock_listen_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_oauth2_localhost_intercept(0, NULL, NULL, NULL, NULL, NULL));
  g_mock_listen_fail = 0;

  g_mock_accept_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_oauth2_localhost_intercept(0, NULL, NULL, NULL, NULL, NULL));
  g_mock_accept_fail = 0;

#if !defined(_WIN32)
  {
    int sp[2];
    char *code = NULL;
    char *state = NULL;
    char *err = NULL;
    char *err_desc = NULL;

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_fail = 1;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
                http_oauth2_localhost_intercept(0, NULL, &code, &state, &err,
                                                &err_desc));
      g_mock_recv_fail = 0;
      close(sp[1]);
    }

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_data = "POST / HTTP/1.1\r\n\r\n";
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
                http_oauth2_localhost_intercept(0, NULL, &code, &state, &err,
                                                &err_desc));
      close(sp[1]);
    }

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_data = "GET / HTTP/1.1\r\n\r\n";
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_oauth2_localhost_intercept(0, NULL, &code, &state, &err,
                                                &err_desc));
      close(sp[1]);
    }

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_data = "GET /test\r\n";
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_oauth2_localhost_intercept(0, NULL, &code, &state, &err,
                                                &err_desc));
      close(sp[1]);
    }

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_data = "GET /?onlykey";
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_oauth2_localhost_intercept(0, NULL, &code, &state, &err,
                                                &err_desc));
      close(sp[1]);
    }

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_data = "GET /?test=1&seventeencharssss=2 HTTP/1.1\r\n";
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_oauth2_localhost_intercept(0, NULL, &code, &state, &err,
                                                &err_desc));
      close(sp[1]);
    }

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_data = "GET /test\n";
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_oauth2_localhost_intercept(0, NULL, &code, &state, &err,
                                                &err_desc));
      close(sp[1]);
    }

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_data = "GET /test";
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_oauth2_localhost_intercept(0, NULL, &code, &state, &err,
                                                &err_desc));
      close(sp[1]);
    }

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_data =
          "GET /?code&state&error&error_description HTTP/1.1\r\n";
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_oauth2_localhost_intercept(0, NULL, &code, &state, &err,
                                                &err_desc));
      close(sp[1]);
    }

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_data = "GET /?code=c&state=s&error=e&error_description=ed";
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_oauth2_localhost_intercept(
                                             0, NULL, NULL, NULL, NULL, NULL));
      close(sp[1]);
    }

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_data = "GET /?code=auth_123&state=xyz HTTP/1.1\r\n\r\n";
      ASSERT_EQ(
          C_ABSTRACT_HTTP_SUCCESS,
          http_oauth2_localhost_intercept(0, "OK", &code, &state, NULL, NULL));
      ASSERT_STR_EQ("auth_123", code);
      ASSERT_STR_EQ("xyz", state);
      free(code);
      free(state);
      code = NULL;
      state = NULL;
      close(sp[1]);
    }

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_data = "GET /?error=denied&error_description=Denied+by+user "
                         "HTTP/1.1\r\n\r\n";
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_oauth2_localhost_intercept(0, NULL, NULL, NULL, &err,
                                                &err_desc));
      ASSERT_STR_EQ("denied", err);
      ASSERT_STR_EQ("Denied by user", err_desc);
      free(err);
      free(err_desc);
      err = NULL;
      err_desc = NULL;
      close(sp[1]);
    }

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_data =
          "GET /?code=c&state=s&error=e&error_description=ed&noval&unknown=val "
          "HTTP/1.1\r\n\r\n";
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_oauth2_localhost_intercept(0, NULL, &code, &state, &err,
                                                &err_desc));
      free(code);
      free(state);
      free(err);
      free(err_desc);
      code = NULL;
      state = NULL;
      err = NULL;
      err_desc = NULL;
      close(sp[1]);
    }

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_data = "GET /?code=auth_123 HTTP/1.1\r\n\r\n";
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = 0;
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_NOMEM,
          http_oauth2_localhost_intercept(0, NULL, &code, NULL, NULL, NULL));
      g_mock_alloc_fail = 0;
      close(sp[1]);
    }

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_data = "GET /?state=xyz HTTP/1.1\r\n\r\n";
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = 0;
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_NOMEM,
          http_oauth2_localhost_intercept(0, NULL, NULL, &state, NULL, NULL));
      g_mock_alloc_fail = 0;
      close(sp[1]);
    }

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_data = "GET /?error=denied HTTP/1.1\r\n\r\n";
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = 0;
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_NOMEM,
          http_oauth2_localhost_intercept(0, NULL, NULL, NULL, &err, NULL));
      g_mock_alloc_fail = 0;
      close(sp[1]);
    }

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) == 0) {
      g_mock_accept_fd = sp[0];
      g_mock_recv_data = "GET /?error_description=Denied HTTP/1.1\r\n\r\n";
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
                http_oauth2_localhost_intercept(0, NULL, NULL, NULL, NULL,
                                                &err_desc));
      g_mock_alloc_fail = 0;
      close(sp[1]);
    }

    g_mock_accept_fd = -1;
    g_mock_recv_data = NULL;
  }
#endif

  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_http_types_helpers(int step);

TEST test_http_types_oauth_and_multipart_failures(void) {
  int i;
  struct HttpRequest req;
  c_abstract_http_error_t rc;

  /* 1. Internal helpers */
  for (i = 0; i < 7; ++i) {
    ASSERT_EQ(i == 5 ? C_ABSTRACT_HTTP_SUCCESS : C_ABSTRACT_HTTP_ERR_INVAL,
              c_abstract_http_test_http_types_helpers(i));
  }

  /* 2. Multipart sprintf_s_wrapper failure branches */
  for (i = 1; i <= 16; ++i) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_request_add_part(&req, "field1", "file1.txt", "text/plain",
                                    "data1", 5));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_request_add_part_header_last(&req, "X-Custom", "val"));
    ASSERT_EQ(
        C_ABSTRACT_HTTP_SUCCESS,
        http_request_add_part(&req, "field2", "file2.bin", NULL, NULL, 0));
    g_mock_sprintf_s_wrapper_fail = i;
    rc = http_request_flatten_parts(&req);
    g_mock_sprintf_s_wrapper_fail = 0;
    ASSERT_NEQ(C_ABSTRACT_HTTP_SUCCESS, rc);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }

  /* 3. OAuth2 urlencode_append failure branches */
  /* password grant: 1..6 */
  for (i = 1; i <= 6; ++i) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_urlencode_append_fail = i;
    rc = http_request_init_oauth2_password_grant(
        &req, "http://endpoint", "user", "pass", "cid", "sec", "scope");
    g_mock_urlencode_append_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }

  /* refresh token grant: 1..5 */
  for (i = 1; i <= 5; ++i) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_urlencode_append_fail = i;
    rc = http_request_init_oauth2_refresh_token_grant(
        &req, "http://endpoint", "tok", "cid", "sec", "scope");
    g_mock_urlencode_append_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }

  /* authorization code grant: 1..6 */
  for (i = 1; i <= 6; ++i) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_urlencode_append_fail = i;
    rc = http_request_init_oauth2_authorization_code_grant(
        &req, "http://endpoint", "code", "http://redir", "cid", "sec",
        "verifier");
    g_mock_urlencode_append_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }

  /* client credentials grant: 1..4 */
  for (i = 1; i <= 4; ++i) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_urlencode_append_fail = i;
    rc = http_request_init_oauth2_client_credentials_grant(
        &req, "http://endpoint", "cid", "sec", "scope");
    g_mock_urlencode_append_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }

  /* jwt bearer grant: 1..3 */
  for (i = 1; i <= 3; ++i) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_urlencode_append_fail = i;
    rc = http_request_init_oauth2_jwt_bearer_grant(&req, "http://endpoint",
                                                   "assertion", "scope");
    g_mock_urlencode_append_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }

  /* device authorization request: 1..2 */
  for (i = 1; i <= 2; ++i) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_urlencode_append_fail = i;
    rc = http_request_init_oauth2_device_authorization_request(
        &req, "http://endpoint", "cid", "scope");
    g_mock_urlencode_append_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }

  /* device access token request: 1..3 */
  for (i = 1; i <= 3; ++i) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_urlencode_append_fail = i;
    rc = http_request_init_oauth2_device_access_token_request(
        &req, "http://endpoint", "cid", "devcode");
    g_mock_urlencode_append_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }

  /* token revocation: 1..4 */
  for (i = 1; i <= 4; ++i) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_urlencode_append_fail = i;
    rc = http_request_init_oauth2_token_revocation(&req, "http://endpoint",
                                                   "tok", "hint", "cid", "sec");
    g_mock_urlencode_append_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }

  /* token introspection: 1..4 */
  for (i = 1; i <= 4; ++i) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_urlencode_append_fail = i;
    rc = http_request_init_oauth2_token_introspection(
        &req, "http://endpoint", "tok", "hint", "cid", "sec");
    g_mock_urlencode_append_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }

  /* build authorization url: 1..7 */
  for (i = 1; i <= 7; ++i) {
    char *out_url = NULL;
    g_mock_urlencode_append_fail = i;
    rc = http_oauth2_build_authorization_url("http://endpoint", "cid", "code",
                                             "http://redir", "scope", "state",
                                             "challenge", "method", &out_url);
    g_mock_urlencode_append_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  }

  PASS();
}
#endif

#endif

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_AUTH_H */
