/**
 * @file test_http_types_oom.h
 * @brief Cleanup audit regression and fault-injection tests for HTTP client and
 * modalities.
 */

#ifndef TEST_HTTP_TYPES_OOM_H
#define TEST_HTTP_TYPES_OOM_H

/* clang-format off */
#include "test_http_types_common.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_set_actor_purge_fail(int v);

/** @brief Target future pointer used by audit_slot_lock_fail_send. */
static struct HttpFuture *g_audit_slot_fut = NULL;

/**
 * @brief Mock transport allocating a response then forcing slot mutex failure.
 * @param transport Transport context (unused).
 * @param req HTTP request (unused).
 * @param out_res Output response pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or allocation error.
 */
NO_DISCARD static c_abstract_http_error_t
audit_slot_lock_fail_send(struct HttpTransportContext *transport,
                          const struct HttpRequest *req,
                          struct HttpResponse **out_res) {
  struct HttpResponse *r = NULL;
  c_abstract_http_error_t rc;
  (void)transport;
  (void)req;
  r = (struct HttpResponse *)calloc(1, sizeof(*r));
  if (!r) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  rc = http_response_init(r);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(r);
    return rc;
  }
  r->status_code = 200;
  *out_res = r;
  if (g_audit_slot_fut) {
    rc = http_future_cancel(g_audit_slot_fut);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }
  g_mock_mutex_fail = 1;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Mock transport returning a simple 200 response for actor batch tests.
 * @param transport Transport context (unused).
 * @param req HTTP request (unused).
 * @param out_res Output response pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or allocation error.
 */
NO_DISCARD static c_abstract_http_error_t
audit_simple_ok_send(struct HttpTransportContext *transport,
                     const struct HttpRequest *req,
                     struct HttpResponse **out_res) {
  struct HttpResponse *r = NULL;
  c_abstract_http_error_t rc;
  (void)transport;
  (void)req;
  r = (struct HttpResponse *)calloc(1, sizeof(*r));
  if (!r) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  rc = http_response_init(r);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(r);
    return rc;
  }
  r->status_code = 200;
  *out_res = r;
  return C_ABSTRACT_HTTP_SUCCESS;
}

#if !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
/** @brief Recorded parent-to-child pipe pointer for teardown order check. */
static struct AbstractHttpIpcPipe *g_audit_p2c = NULL;
/** @brief Recorded child-to-parent pipe pointer for teardown order check. */
static struct AbstractHttpIpcPipe *g_audit_c2p = NULL;
/** @brief Flag set to 1 if both IPC pipes were closed before wait_and_free. */
static int g_audit_pipes_closed_before_wait = 0;

/**
 * @brief Mock process spawn recording IPC pipe pointers.
 * @param proc Output process pointer.
 * @param p2c Parent-to-child pipe.
 * @param c2p Child-to-parent pipe.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
audit_ipc_spawn(struct AbstractHttpProcess **proc,
                struct AbstractHttpIpcPipe *p2c,
                struct AbstractHttpIpcPipe *c2p) {
  g_audit_p2c = p2c;
  g_audit_c2p = c2p;
  *proc = (struct AbstractHttpProcess *)calloc(1, sizeof(void *));
  return *proc ? C_ABSTRACT_HTTP_SUCCESS : C_ABSTRACT_HTTP_ERR_NOMEM;
}

/**
 * @brief Mock IPC write returning C_ABSTRACT_HTTP_ERR_TIMEOUT.
 * @param handle Pipe handle (unused).
 * @param data Buffer (unused).
 * @param len Byte length (unused).
 * @return C_ABSTRACT_HTTP_ERR_TIMEOUT.
 */
NO_DISCARD static c_abstract_http_error_t
audit_ipc_write_timeout(void *handle, const void *data, size_t len) {
  (void)handle;
  (void)data;
  (void)len;
  return C_ABSTRACT_HTTP_ERR_TIMEOUT;
}

/**
 * @brief Mock process wait verifying IPC pipes were closed beforehand.
 * @param proc Process handle to free.
 * @param exit_code Optional exit code output.
 * @return C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD static c_abstract_http_error_t
audit_ipc_wait_check_order(struct AbstractHttpProcess *proc, int *exit_code) {
  if (g_audit_p2c && g_audit_c2p && g_audit_p2c->read_handle == NULL &&
      g_audit_p2c->write_handle == NULL && g_audit_c2p->read_handle == NULL &&
      g_audit_c2p->write_handle == NULL) {
    g_audit_pipes_closed_before_wait = 1;
  }
  free(proc);
  if (exit_code) {
    *exit_code = 1;
  }
  return C_ABSTRACT_HTTP_ERR_IO;
}
#endif

/**
 * @brief Mock external thread-pool push that executes slot 0 synchronously and
 * fails slot 1 while arming `g_mock_mutex_fail = 2`.
 * @param pool_ctx External thread-pool context (integer call counter).
 * @param task Worker callback.
 * @param arg Worker argument.
 * @return C_ABSTRACT_HTTP_SUCCESS on call 0, C_ABSTRACT_HTTP_ERR_IO on call 1.
 */
NO_DISCARD static c_abstract_http_error_t audit_pool_push_fail_second(
    void *pool_ctx, c_abstract_http_error_t (*task)(void *), void *arg) {
  int *cnt = (int *)pool_ctx;
  if ((*cnt)++ == 0) {
    return task(arg);
  }
  g_mock_mutex_fail = 2;
  return C_ABSTRACT_HTTP_ERR_IO;
}

TEST test_http_types_audit_cleanup_regressions(void) {
  struct HttpClient client;
  struct HttpRequest req;
  struct HttpRequest r1;
  struct HttpRequest r2;
  struct HttpRequest *reqs[2];
  struct HttpFuture f1;
  struct HttpFuture f2;
  struct HttpFuture *futures[2];
  char *c = NULL;
  char *s = NULL;
  char *err_s = NULL;
  char *desc_s = NULL;
  int processed = 0;

  /* 1. http_client_free frees and nulls base_url before config_free fails */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_init(&client));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("https://example.com", &client.base_url));
  g_mock_config_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_client_free(&client));
  g_mock_config_free_fail = 0;
  ASSERT_EQ(NULL, client.base_url);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_free(&client));

  /* 2. http_request_free zeroes body_len and frees parts on headers_free err */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("body", (char **)&req.body));
  req.body_len = 4;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&req, "p1", "f.txt", "text/plain", "x", 1));
  g_mock_headers_free_fail = -1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_request_free(&req));
  g_mock_headers_free_fail = 0;
  ASSERT_EQ(NULL, req.body);
  ASSERT_EQ(0U, req.body_len);
  ASSERT_EQ(NULL, req.parts.parts);
  ASSERT_EQ(0U, req.parts.count);

  /* 3. OAuth2 init preserves pre-existing url/body on failure, replaces on ok
   */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("http://old", &req.url));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("oldb", (char **)&req.body));
  req.body_len = 4;

  g_mock_urlencode_append_fail = 2;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_request_init_oauth2_password_grant(
                &req, "http://new", "user", "pass", "cid", "sec", "scope"));
  g_mock_urlencode_append_fail = 0;
  ASSERT_STR_EQ("http://old", req.url);
  ASSERT_STR_EQ("oldb", (const char *)req.body);
  ASSERT_EQ(4U, req.body_len);
  ASSERT_EQ(0U, req.headers.count);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_init_oauth2_password_grant(
                &req, "http://new", "user", "pass", "cid", "sec", "scope"));
  ASSERT_STR_EQ("http://new", req.url);
  ASSERT_EQ(1U, req.headers.count);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* 4. parse_oauth2_redirect_payload frees earlier decoded params on OOM */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_set_oauth2_redirect_env(
                "http://127.0.0.1/"
                "cb?code=c1&state=s1&error=e1&error_description=d1"));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 4;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            http_oauth2_localhost_intercept(0, NULL, &c, &s, &err_s, &desc_s));
  g_mock_alloc_fail = 0;
  ASSERT_EQ(NULL, c);
  ASSERT_EQ(NULL, s);
  ASSERT_EQ(NULL, err_s);
  ASSERT_EQ(NULL, desc_s);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_set_oauth2_redirect_env(
                "http://127.0.0.1/cb?error_description=d1&code=c1"));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 2;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            http_oauth2_localhost_intercept(0, NULL, &c, &s, &err_s, &desc_s));
  g_mock_alloc_fail = 0;
  ASSERT_EQ(NULL, c);
  ASSERT_EQ(NULL, desc_s);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_set_oauth2_redirect_env(NULL));

  /* 5. http_future_complete_slot frees non-NULL res on mutex_lock failure */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_init(&client));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r2));
  reqs[0] = &r1;
  reqs[1] = &r2;
  futures[0] = &f1;
  futures[1] = &f2;

  client.config.modality = MODALITY_SYNC;
  client.send = audit_slot_lock_fail_send;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
  g_audit_slot_fut = &f1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
  g_mock_mutex_fail = 0;
  ASSERT_EQ(NULL, f1.response);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
  g_audit_slot_fut = &f1;
  g_mock_response_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
  g_mock_mutex_fail = 0;
  g_mock_response_free_fail = 0;
  g_audit_slot_fut = NULL;
  ASSERT_EQ(NULL, f1.response);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));

  /* 6. multi_run_message_passing external bus reuse & OOM message purging */
  client.config.modality = MODALITY_MESSAGE_PASSING;
  client.send = audit_simple_ok_send;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_message_bus_init(&client.message_bus));

  /* 6a. find_or_spawn OOM on empty external bus */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 2;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
  g_mock_alloc_fail = 0;

  /* 6b. Two consecutive batches reuse "cah_multi_worker" on external bus */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
  ASSERT(f1.response != NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
  ASSERT(f1.response != NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));

  /* 6c. 2nd actor_send OOM purges 1st queued MessageNode before free(items) */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f2));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 3;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            http_client_send_multi(&client, reqs, 2, futures, NULL, NULL, 0));
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_message_bus_process(client.message_bus, &processed));
  ASSERT_EQ(0, processed);

  /* 6d. Purge failure percolation in multi_run_message_passing cleanup */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_test_set_actor_purge_fail(1));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 3;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_client_send_multi(&client, reqs, 2, futures, NULL, NULL, 0));
  g_mock_alloc_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_message_bus_free(client.message_bus));
  client.message_bus = NULL;

  /* 7. multi_ipc_cleanup_and_complete closes pipes before wait_and_free */
#if !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
  {
    struct AbstractHttpProcessHooks ph;
    struct AbstractHttpProcessHooks empty_ph;
    memset(&ph, 0, sizeof(ph));
    memset(&empty_ph, 0, sizeof(empty_ph));
    ph.spawn = audit_ipc_spawn;
    ph.ipc_write = audit_ipc_write_timeout;
    ph.wait_and_free = audit_ipc_wait_check_order;
    g_audit_p2c = NULL;
    g_audit_c2p = NULL;
    g_audit_pipes_closed_before_wait = 0;

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_process_set_hooks(&ph));
    client.config.modality = MODALITY_MULTIPROCESS;
    client.use_multiprocess_ipc = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_TIMEOUT,
              http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 1));
    ASSERT_EQ(1, g_audit_pipes_closed_before_wait);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_process_set_hooks(&empty_ph));
    client.use_multiprocess_ipc = 0;
  }
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&r1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&r2));

  /* 8. http_client_send_multi NULL future validation + multi_run_thread_pool
   * pushed > 0 barrier wait on abort unlock failure */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r2));
  reqs[0] = &r1;
  reqs[1] = &r2;
  futures[0] = &f1;
  futures[1] = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_client_send_multi(&client, reqs, 2, futures, NULL, NULL, 0));

  {
    struct AbstractHttpThreadPoolHooks th;
    int push_cnt = 0;
    memset(&th, 0, sizeof(th));
    th.external_context = &push_cnt;
    th.push = audit_pool_push_fail_second;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_init_external(
                                           &client.thread_pool, &th));
    client.config.modality = MODALITY_THREAD_POOL;
    client.send = audit_simple_ok_send;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f2));
    futures[0] = &f1;
    futures[1] = &f2;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_client_send_multi(&client, reqs, 2, futures, NULL, NULL, 0));
    g_mock_mutex_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_free(client.thread_pool));
    client.thread_pool = NULL;
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&r1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&r2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_free(&client));
  PASS();
}
#endif

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_TYPES_OOM_H */
