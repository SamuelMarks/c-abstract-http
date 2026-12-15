
#ifndef TEST_PROCESS_H
#define TEST_PROCESS_H

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* clang-format off */
#include <errno.h>
#include <greatest.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>

#include <c_abstract_http/http_types.h>
#include <c_abstract_http/process.h>
/* clang-format on */

TEST test_ipc_pipe_init_free(void) {
  struct AbstractHttpIpcPipe pipe = {0};
#if defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, abstract_http_ipc_pipe_init(&pipe));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_free(&pipe));
#else
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_init(&pipe));
  ASSERT(pipe.read_handle != NULL);
  ASSERT(pipe.write_handle != NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_free(&pipe));
  ASSERT(pipe.read_handle == NULL);
  ASSERT(pipe.write_handle == NULL);
#endif
  PASS();
}

TEST test_serialize_deserialize_request(void) {
  struct HttpRequest req_in, req_out;
  char *buf = NULL;
  size_t len = 0;
  char *_ast_strdup_0 = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req_in));
  req_in.method = HTTP_POST;
  req_in.url =
      (c_abstract_http_mock_strdup("http://example.com/api", &_ast_strdup_0) ==
               C_ABSTRACT_HTTP_SUCCESS
           ? _ast_strdup_0
           : NULL);
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_headers_add(&req_in.headers, "Content-Type", "application/json"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req_in.headers, "X-Custom", "test_val"));

  req_in.body_len = 13;
  req_in.body = malloc(req_in.body_len);
  memcpy(req_in.body, "Hello, World!", req_in.body_len);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_request(&req_in, &buf, &len));
  ASSERT(buf != NULL);
  ASSERT(len > 0);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_deserialize_request(buf, len, &req_out));

  ASSERT_EQ(req_in.method, req_out.method);
  ASSERT_STR_EQ(req_in.url, req_out.url);
  ASSERT_EQ(2, req_out.headers.count);
  ASSERT_STR_EQ("Content-Type", req_out.headers.headers[0].key);
  ASSERT_STR_EQ("application/json", req_out.headers.headers[0].value);
  ASSERT_STR_EQ("X-Custom", req_out.headers.headers[1].key);
  ASSERT_STR_EQ("test_val", req_out.headers.headers[1].value);

  ASSERT_EQ(req_in.body_len, req_out.body_len);
  ASSERT_EQ(0, memcmp(req_in.body, req_out.body, req_out.body_len));

  free(buf);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req_in));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req_out));
  PASS();
}

TEST test_serialize_deserialize_response(void) {
  struct HttpResponse res_in, res_out;
  char *buf = NULL;
  size_t len = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_init(&res_in));
  res_in.status_code = 404;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&res_in.headers, "Server", "mock"));

  res_in.body_len = 9;
  res_in.body = malloc(res_in.body_len);
  memcpy(res_in.body, "Not Found", res_in.body_len);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_response(&res_in, &buf, &len));
  ASSERT(buf != NULL);
  ASSERT(len > 0);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_deserialize_response(buf, len, &res_out));

  ASSERT_EQ(res_in.status_code, res_out.status_code);
  ASSERT_EQ(1, res_out.headers.count);
  ASSERT_STR_EQ("Server", res_out.headers.headers[0].key);
  ASSERT_STR_EQ("mock", res_out.headers.headers[0].value);

  ASSERT_EQ(res_in.body_len, res_out.body_len);
  ASSERT_EQ(0, memcmp(res_in.body, res_out.body, res_out.body_len));

  free(buf);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res_in));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res_out));
  PASS();
}

#if !defined(__EMSCRIPTEN__) && !defined(__MSDOS__) && !defined(__DOS__) &&    \
    !defined(DOS)
TEST test_process_spawn_wait(void) {
  struct AbstractHttpIpcPipe parent_to_child, child_to_parent;
  struct AbstractHttpProcess *proc = NULL;
  int exit_code = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_pipe_init(&parent_to_child));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_pipe_init(&child_to_parent));

  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      abstract_http_process_spawn(&proc, &parent_to_child, &child_to_parent));
  ASSERT(proc != NULL);

  /* Write something to unblock it if it waits on stdin,
     but our mock binary currently exits with code 1 immediately if not matching
     proper binary. */

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_process_wait_and_free(proc, &exit_code));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_pipe_free(&parent_to_child));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_pipe_free(&child_to_parent));

  PASS();
}
#endif

TEST test_abstract_http_serialize_errors(void) {
  char *buf = NULL;
  size_t len = 0;
  struct HttpRequest req;
  struct HttpResponse res;
  memset(&req, 0, sizeof(req));
  memset(&res, 0, sizeof(res));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_serialize_request(NULL, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_serialize_request(&req, NULL, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_serialize_request(&req, &buf, NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_serialize_response(NULL, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_serialize_response(&res, NULL, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_serialize_response(&res, &buf, NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_deserialize_request(NULL, 10, &req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_deserialize_request("buf", 0, &req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_deserialize_request("buf", 10, NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_deserialize_response(NULL, 10, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_deserialize_response("buf", 0, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_deserialize_response("buf", 10, NULL));

  PASS();
}

TEST test_abstract_http_process_hooks(void) {
  struct AbstractHttpProcessHooks hooks;
  memset(&hooks, 0, sizeof(hooks));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_process_set_hooks(&hooks));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_process_set_hooks(NULL));
  /* Should do nothing */

  /* Reset hooks so it doesn't affect other tests */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_process_set_hooks(&hooks));
  PASS();
}

#if !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
TEST test_abstract_http_ipc_short_rw(void) {
  struct AbstractHttpIpcPipe pipe = {0};
  char buf[4] = {0};
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_init(&pipe));

  /* Write 2 bytes */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_write(pipe.write_handle, "ab", 2));

  /* Try to read 4 bytes. The pipe only has 2. It will either block or return 2!
     Wait, if it blocks, the test hangs!
     UNIX pipes block by default if less than requested is available and writer
     is still open. If we close the write handle before reading, it returns EOF
     (0) or 2! */
#if defined(_WIN32)
  CloseHandle((HANDLE)pipe.write_handle);
#else
  close((int)(size_t)pipe.write_handle);
#endif
  pipe.write_handle = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            abstract_http_ipc_read(pipe.read_handle, buf, 4));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_free(&pipe));
  PASS();
}

TEST test_abstract_http_ipc_rw(void) {
  struct AbstractHttpIpcPipe pipe = {0};
  char buf[5];

  memset(buf, 0, sizeof(buf));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_init(&pipe));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_write(pipe.write_handle, "test", 4));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_read(pipe.read_handle, buf, 4));
  ASSERT_STR_EQ("test", buf);

  /* Error cases */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            abstract_http_ipc_write(pipe.read_handle, "fail", 4));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_free(&pipe));
  PASS();
}
#endif

TEST test_abstract_http_process_spawn_errors(void) {
  struct AbstractHttpIpcPipe rw = {0};
  struct AbstractHttpProcess *proc = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_free(NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_process_spawn(NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_process_spawn(&proc, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_process_spawn(&proc, &rw, NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_process_wait_and_free(NULL, NULL));
  if (abstract_http_ipc_pipe_init(&rw) == 0)
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_free(&rw));
  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD extern c_abstract_http_error_t
abstract_http_process_test_waitpid_fail(void);
NO_DISCARD extern c_abstract_http_error_t
abstract_http_process_test_waitpid_exit(void);
#endif

NO_DISCARD static c_abstract_http_error_t
dummy_process_spawn(struct AbstractHttpProcess **proc,
                    struct AbstractHttpIpcPipe *p2c,
                    struct AbstractHttpIpcPipe *c2p) {
  (void)proc;
  (void)p2c;
  (void)c2p;
  return 0;
}
NO_DISCARD static c_abstract_http_error_t
dummy_process_wait_and_free(struct AbstractHttpProcess *proc, int *exit_code) {
  (void)proc;
  (void)exit_code;
  return 0;
}
NO_DISCARD static c_abstract_http_error_t
dummy_ipc_write(void *handle, const void *data, size_t len) {
  (void)handle;
  (void)data;
  (void)len;
  return 0;
}
NO_DISCARD static c_abstract_http_error_t
dummy_ipc_read(void *handle, void *data, size_t len) {
  (void)handle;
  (void)data;
  (void)len;
  return 0;
}

TEST test_process_hooks_coverage(void) {
  struct AbstractHttpProcessHooks hooks;
  struct AbstractHttpProcess *proc = NULL;
  struct AbstractHttpIpcPipe p2c = {0}, c2p = {0};
  hooks.spawn = dummy_process_spawn;
  hooks.wait_and_free = dummy_process_wait_and_free;
  hooks.ipc_write = dummy_ipc_write;
  hooks.ipc_read = dummy_ipc_read;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_process_set_hooks(&hooks));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_process_spawn(&proc, &p2c, &c2p));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_process_wait_and_free(proc, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_write(NULL, NULL, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_read(NULL, NULL, 0));

  memset(&hooks, 0, sizeof(hooks));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_process_set_hooks(&hooks));
  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_process_fallback_paths(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct AbstractHttpProcess *proc = NULL;
  struct AbstractHttpIpcPipe pipe = {0};
  struct AbstractHttpIpcPipe p2c = {0}, c2p = {0};

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, abstract_http_ipc_pipe_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_init(&pipe));

#if !defined(_WIN32)
  g_mock_pipe_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, abstract_http_ipc_pipe_init(&pipe));
  g_mock_pipe_fail = 0;
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_process_spawn(NULL, &p2c, &c2p));

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  rc = abstract_http_process_spawn(&proc, &p2c, &c2p);
  {
    int rc_test_tmp = rc;
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }

#if !defined(_WIN32)
  g_mock_fork_fail = 1;
  rc = abstract_http_process_spawn(&proc, &p2c, &c2p);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
  g_mock_fork_fail = 0;
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_process_wait_and_free(NULL, NULL));

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  rc = abstract_http_process_test_waitpid_fail();
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  rc = abstract_http_process_test_waitpid_fail();
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);

  rc = abstract_http_process_test_waitpid_exit();
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  rc = abstract_http_process_test_waitpid_exit();
  g_mock_alloc_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
#endif

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_free(&pipe));
  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_process_serialize_failures(void) {
  struct HttpRequest req;
  struct HttpResponse res;
  char *buf = NULL;
  size_t len = 0;

  memset(&req, 0, sizeof(req));
  memset(&res, 0, sizeof(res));

  /* test serialize C_ABSTRACT_HTTP_ERR_NOMEM */
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
            abstract_http_ipc_serialize_request(&req, &buf, &len));

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  {
    int rc_test_tmp = abstract_http_ipc_serialize_response(&res, &buf, &len);
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }

  /* test deserialize C_ABSTRACT_HTTP_ERR_INVAL */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_deserialize_request("", 0, &req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_deserialize_response("", 0, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));

  {
    char dummy[10] = {0};
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_ipc_deserialize_request(dummy, 1, &req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_ipc_deserialize_response(dummy, 1, &res));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_serialize_request(NULL, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_deserialize_request(NULL, 0, &req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_serialize_response(NULL, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_deserialize_response(NULL, 0, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));

  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_process_deserialization_edge_cases(void) {
  struct HttpRequest req;
  struct HttpResponse res;
  char *buf = NULL;
  size_t len = 0;

  memset(&req, 0, sizeof(req));
  memset(&res, 0, sizeof(res));

  req.method = HTTP_GET;
  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_request(&req, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_deserialize_request(buf, len, &req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  free(buf);

  res.status_code = 200;
  res.body = NULL;
  res.body_len = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_response(&res, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_deserialize_response(buf, len, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  free(buf);

  req.method = HTTP_GET;
  req.url = "/";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "Key", "Value"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_request(&req, &buf, &len));
  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  memset(&req, 0, sizeof(req));

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 2;
  {
    int rc_test_tmp = abstract_http_ipc_deserialize_request(buf, len, &req);
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }
  free(buf);

  res.status_code = 200;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&res.headers, "Key", "Value"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_response(&res, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  memset(&res, 0, sizeof(res));

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1;
  {
    int rc_test_tmp = abstract_http_ipc_deserialize_response(buf, len, &res);
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  }
  free(buf);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  memset(&req, 0, sizeof(req));
  req.method = HTTP_GET;
  req.url = "/";
  req.body = "data";
  req.body_len = 4;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_request(&req, &buf, &len));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1;
  /* 0:url, 1:body */
  {
    int rc_test_tmp = abstract_http_ipc_deserialize_request(buf, len, &req);
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  }
  free(buf);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  memset(&res, 0, sizeof(res));
  res.status_code = 200;
  res.body = "data";
  res.body_len = 4;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_response(&res, &buf, &len));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  /* 0:body */
  {
    int rc_test_tmp = abstract_http_ipc_deserialize_response(buf, len, &res);
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  }

  {
    size_t fake_len = 1000;
    memcpy(buf + len - 4 - sizeof(size_t), &fake_len, sizeof(size_t));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_ipc_deserialize_response(buf, len, &res));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  }
  free(buf);

  PASS();
}
#endif

TEST test_process_more_edge_cases(void) {
  struct HttpRequest req;
  char buf[100] = {0};

  memset(&req, 0, sizeof(req));

  /* 429: read_size > end */
  /* Try to read size from an empty buffer (0 bytes) */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_deserialize_request(buf, 0, &req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* 438: read_str -> read_size > end */
  /* Give it enough for method (4 bytes) but not enough for url size */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_deserialize_request(buf, sizeof(int) + 1, &req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* 444: p + len > end inside read_str */
  /* Give it valid method, size=100 for url, but buffer is small */
  {
    size_t fake_size = 100;
    memcpy(buf + sizeof(int), &fake_size, sizeof(size_t));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_ipc_deserialize_request(
                  buf, sizeof(int) + sizeof(size_t) + 1, &req));
  }

  /* 542: p + body_len > end */
  /* Give it valid request up to body_len */
  {
    char *req_buf = NULL;
    size_t req_len = 0;
    req.method = HTTP_GET;
    req.url = "/";
    req.body = "data";
    req.body_len = 4;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_ipc_serialize_request(&req, &req_buf, &req_len));

    /* corrupt the body_len to be large */
    {
      size_t fake_len = 1000;
      memcpy(req_buf + req_len - 4 - sizeof(size_t), &fake_len, sizeof(size_t));
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
                abstract_http_ipc_deserialize_request(req_buf, req_len, &req));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    }
    free(req_buf);
  }

  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_process_final_edge_cases(void) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  struct HttpRequest req;
  struct HttpResponse res;
  char *buf = NULL;
  size_t len = 0;

  memset(&req, 0, sizeof(req));
  memset(&res, 0, sizeof(res));

  /* 349: waitpid WIFEXITED == false */
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,

            abstract_http_process_test_waitpid_exit());
#endif

  /* 390: C_ABSTRACT_HTTP_ERR_IO from read */
  {
    char dummy_buf[10];
    /* read fails */
    g_mock_pipe_fail = 1;

    /* Wait, does my mock intercept read? */
    /* If not intercepted, reading from an invalid handle or a pipe closed early
     * returns C_ABSTRACT_HTTP_ERR_IO? */
    /* No, I didn't mock `read`. Let's mock it or skip it or use a closed pipe?
     */
    /* A closed pipe returns 0. An invalid fd returns -1. */
    /* I can just pass an invalid handle like (void*)9999 to avoid valgrind
     * warnings on -1 */
    rc = abstract_http_ipc_read((void *)(size_t)9999, dummy_buf, 10);
    g_mock_pipe_fail = 0;
#if defined(_WIN32)
    ASSERT(rc == C_ABSTRACT_HTTP_ERR_IO || rc == C_ABSTRACT_HTTP_ERR_INVAL);
#else
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc);
#endif
  }

  /* 514: http_request_init failure */
  {
    struct AbstractHttpProcess *my_proc = NULL;
    struct AbstractHttpIpcPipe p1, p2;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_init(&p1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_init(&p2));
    if (abstract_http_process_spawn(&my_proc, &p1, &p2) ==
        C_ABSTRACT_HTTP_SUCCESS) {
      if (my_proc)
        free(my_proc);
    }
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_free(&p1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_free(&p2));
  }
  {
    /* To fail http_request_init, maybe pass NULL? No, it handles NULL. But we
       already passed valid pointer. Does it allocate? `int
       http_request_init(struct HttpRequest *req)` -> `if (!req) return
       C_ABSTRACT_HTTP_ERR_INVAL; memset(req,0); return 0;` Wait, it CANNOT fail
       unless `req` is NULL! But `abstract_http_ipc_deserialize_request` already
       checks `if (!req) return C_ABSTRACT_HTTP_ERR_INVAL;` at line 510! So `if
       ((rc = http_request_init(req)) != 0)` is UNREACHABLE!
    */
  }

  /* 524: read_size(&hcount) failure */
  {
    req.method = HTTP_GET;
    req.url = "/";
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_ipc_serialize_request(&req, &buf, &len));
    req.url = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    memset(&req, 0, sizeof(req));

    /* Cut off right before hcount */
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_ipc_deserialize_request(
                  buf, sizeof(int) + sizeof(size_t) + 1, &req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    free(buf);
  }

  /* 538: read_size(&body_len) failure */
  {
    req.method = HTTP_GET;
    req.url = "/";
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_headers_add(&req.headers, "A", "B"));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_ipc_serialize_request(&req, &buf, &len));
    req.url = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    memset(&req, 0, sizeof(req));

    /* Cut off right before body_len */
    ASSERT_EQ(
        C_ABSTRACT_HTTP_ERR_INVAL,

        abstract_http_ipc_deserialize_request(buf, len - sizeof(size_t), &req));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    free(buf);
  }

  /* Responses too! */
  /* 611: read_int status_code -> already covered or unreachable */
  /* 617: read_size hcount */
  {
    res.status_code = 200;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_ipc_serialize_response(&res, &buf, &len));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_ipc_deserialize_response(
                  buf, sizeof(int) - 1, &res)); /* status code cutoff */
    ASSERT_EQ(
        C_ABSTRACT_HTTP_ERR_INVAL,
        abstract_http_ipc_deserialize_response(
            buf, sizeof(int) + sizeof(size_t) - 1, &res)); /* hcount cutoff */
    free(buf);
  }

  /* 631: read_size body_len */
  {
    res.status_code = 200;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_headers_add(&res.headers, "A", "B"));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_ipc_serialize_response(&res, &buf, &len));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
    memset(&res, 0, sizeof(res));

    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,

              abstract_http_ipc_deserialize_response(buf, len - sizeof(size_t),
                                                     &res));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
    free(buf);
  }

  PASS();
}
#endif

TEST test_process_misc_coverage(void) {
  struct HttpRequest req;
  struct HttpResponse res;
  char *buf = NULL;
  size_t len = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_headers_add(&req.headers, NULL, "value"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_request(&req, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  free(buf);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_init(&res));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_headers_add(&res.headers, NULL, "value"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_response(&res, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  free(buf);

  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_process_waitpid_fail_2(void) {
  void *proc = malloc(1024);
  int exit_code = 0;
  printf("I AM EXECUTING\n");

  g_mock_waitpid_fail = 2;
  ASSERT_EQ(0, abstract_http_process_wait_and_free(
                   (struct AbstractHttpProcess *)proc, &exit_code));
  ASSERT_EQ(-1, exit_code);
  g_mock_waitpid_fail = 0;
  PASS();
}
#endif

#if !defined(__EMSCRIPTEN__) && !defined(__MSDOS__) && !defined(__DOS__) &&    \
    !defined(DOS)
TEST test_process_wait_signal(void) {
#if !defined(_WIN32)
  struct AbstractHttpProcess *proc = NULL;
  struct AbstractHttpIpcPipe p2c = {0}, c2p = {0};
  int exit_code = 0;
  printf("I AM EXECUTING\n");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_init(&p2c));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_init(&c2p));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_process_spawn(&proc, &p2c, &c2p));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_free(&p2c));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_free(&c2p));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_process_wait_and_free(proc, &exit_code));
#endif
  PASS();
}
#endif

TEST test_process_null_header_keys(void) {
  struct HttpRequest req;
  struct HttpResponse res;
  char *buf = NULL;
  size_t len = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_headers_add(&req.headers, NULL, "value"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_request(&req, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  free(buf);

  memset(&res, 0, sizeof(res));
  res.status_code = 200;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_headers_add(&res.headers, NULL, "value"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_response(&res, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  free(buf);

  PASS();
}

TEST test_process_serialize_null_key_value(void) {
  struct HttpRequest req;
  struct HttpResponse res;
  char *buf = NULL;
  size_t len = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_add(&req.headers, "k", "v"));
  free((void *)req.headers.headers[0].value);
  req.headers.headers[0].value = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_request(&req, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  free(buf);

  memset(&res, 0, sizeof(res));
  res.status_code = 200;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_add(&res.headers, "k", "v"));
  free((void *)res.headers.headers[0].value);
  res.headers.headers[0].value = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_response(&res, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  free(buf);

  PASS();
}

TEST test_process_serialize_null_key(void) {
  struct HttpRequest req;
  struct HttpResponse res;
  char *buf = NULL;
  size_t len = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_add(&req.headers, "k", "v"));
  free((void *)req.headers.headers[0].key);
  req.headers.headers[0].key = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_request(&req, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  free(buf);

  memset(&res, 0, sizeof(res));
  res.status_code = 200;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_init(&res.headers));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_add(&res.headers, "k", "v"));
  free((void *)res.headers.headers[0].key);
  res.headers.headers[0].key = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_response(&res, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  free(buf);

  PASS();
}

TEST test_process_serialize_body_len_no_body(void) {
  struct HttpRequest req;
  struct HttpResponse res;
  char *buf = NULL;
  size_t len = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.body_len = 100;
  req.body = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_request(&req, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  free(buf);

  memset(&res, 0, sizeof(res));
  res.status_code = 200;
  res.body_len = 100;
  res.body = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_response(&res, &buf, &len));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  free(buf);

  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
extern int g_mock_write_partial;
TEST test_process_write_partial(void) {
  struct AbstractHttpIpcPipe my_pipe;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_init(&my_pipe));
#ifndef _WIN32
  g_mock_write_partial = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            abstract_http_ipc_write(my_pipe.write_handle, "test", 4));
  g_mock_write_partial = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            abstract_http_ipc_write(my_pipe.write_handle, "t", 1));
  {
    char rbuf[5];
    memset(rbuf, 0, sizeof(rbuf));
    g_mock_write_partial = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_ipc_write(my_pipe.write_handle, "test", 4));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_ipc_read(my_pipe.read_handle, rbuf, 4));
    ASSERT_STR_EQ("test", rbuf);
  }
  {
    int saved_stdin = dup(0);
    if (saved_stdin >= 0) {
      struct AbstractHttpIpcPipe fd0_pipe;
      char c = 'Z';
      char out_c = 0;
      close(0);
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                abstract_http_ipc_pipe_init(&fd0_pipe));
      ASSERT(fd0_pipe.read_handle != NULL);
      ASSERT(fd0_pipe.write_handle != NULL);
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                abstract_http_ipc_write(fd0_pipe.write_handle, &c, 1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                abstract_http_ipc_read(fd0_pipe.read_handle, &out_c, 1));
      ASSERT_EQ('Z', out_c);
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                abstract_http_ipc_pipe_free(&fd0_pipe));
      dup2(saved_stdin, 0);
      close(saved_stdin);
    }
  }
#endif
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_ipc_pipe_free(&my_pipe));
  PASS();
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_process_deserialize_oom(void) {
  struct HttpRequest req;
  struct HttpResponse res;
  c_abstract_http_error_t rc;
  char req_buf[100];
  char res_buf[100];
  char *p;
  int method = 0;
  int status = 200;
  size_t zero = 0;
  size_t one = 1;

  memset(&req, 0, sizeof(req));
  memset(&res, 0, sizeof(res));
  memset(req_buf, 0, sizeof(req_buf));
  memset(res_buf, 0, sizeof(res_buf));

  p = req_buf;
  memcpy(p, &method, sizeof(int));
  p += sizeof(int);
  memcpy(p, &zero, sizeof(size_t));
  p += sizeof(size_t);
  memcpy(p, &one, sizeof(size_t));
  p += sizeof(size_t);
  memcpy(p, &one, sizeof(size_t));
  p += sizeof(size_t);
  *p++ = 'A';
  memcpy(p, &zero, sizeof(size_t));
  p += sizeof(size_t);
  memcpy(p, &zero, sizeof(size_t));
  p += sizeof(size_t);

  p = res_buf;
  memcpy(p, &status, sizeof(int));
  p += sizeof(int);
  memcpy(p, &one, sizeof(size_t));
  p += sizeof(size_t);
  memcpy(p, &one, sizeof(size_t));
  p += sizeof(size_t);
  *p++ = 'A';
  memcpy(p, &zero, sizeof(size_t));
  p += sizeof(size_t);
  memcpy(p, &zero, sizeof(size_t));
  p += sizeof(size_t);
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;

  /* first parse_str alloc (key) fails */
  rc = abstract_http_ipc_deserialize_request(req_buf, 45, &req);
  g_mock_alloc_fail = 0;
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc, "%d");

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1;
  /* headers alloc fails */
  rc = abstract_http_ipc_deserialize_request(req_buf, 45, &req);
  g_mock_alloc_fail = 0;
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_INVAL, rc, "%d");

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  rc = abstract_http_ipc_deserialize_response(res_buf, 41, &res);
  g_mock_alloc_fail = 0;
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc, "%d");

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 1;
  rc = abstract_http_ipc_deserialize_response(res_buf, 41, &res);
  g_mock_alloc_fail = 0;
  ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_INVAL, rc, "%d");
  PASS();
}

NO_DISCARD extern c_abstract_http_error_t
abstract_http_process_test_write_helpers(int step);

TEST test_process_serialize_step_failures(void) {
  struct HttpRequest req;
  struct HttpResponse res;
  char *buf = NULL;
  size_t len = 0;
  int step;

  for (step = 0; step < 6; ++step) {
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
              abstract_http_process_test_write_helpers(step));
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_process_test_write_helpers(6));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.method = HTTP_GET;
  req.url = "http://example.com/";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "Header", "Val"));
  req.body = "body";
  req.body_len = 4;

  for (step = 1; step <= 6; ++step) {
    g_mock_serialize_fail = step;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_ipc_serialize_request(&req, &buf, &len));
    g_mock_serialize_fail = 0;
  }
  req.url = NULL;
  req.body = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  memset(&res, 0, sizeof(res));
  res.status_code = 200;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&res.headers, "Header", "Val"));
  res.body = "body";
  res.body_len = 4;

  for (step = 1; step <= 5; ++step) {
    g_mock_serialize_fail = step;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              abstract_http_ipc_serialize_response(&res, &buf, &len));
    g_mock_serialize_fail = 0;
  }
  res.body = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));

  PASS();
}

TEST test_process_deserialize_cleanup_and_overflow(void) {
  struct HttpRequest req;
  struct HttpResponse res;
  char *buf = NULL;
  size_t len = 0;
  size_t max_sz = (size_t)-1;
  void *dummy_proc = NULL;
  int exit_code = 42;

  memset(&req, 0, sizeof(req));
  memset(&res, 0, sizeof(res));

  /* 1. http_request_init / http_response_init failure at deserialize entry */
  g_mock_headers_init_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            abstract_http_ipc_deserialize_request("x", 1, &req));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            abstract_http_ipc_deserialize_response("x", 1, &res));
  g_mock_headers_init_fail = 0;

  /* 2. Free-error percolation inside deserialize cleanup: */
  g_mock_headers_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            abstract_http_ipc_deserialize_request("x", 1, &req));
  g_mock_headers_free_fail = 0;

  g_mock_response_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            abstract_http_ipc_deserialize_response("x", 1, &res));
  g_mock_response_free_fail = 0;

  /* 3. Overflow-safe (size_t)-1 string length & body_len + full cleanup */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.method = HTTP_POST;
  req.url = "http://127.0.0.1/test";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "X-Test", "1"));
  req.body = "abcd";
  req.body_len = 4;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_request(&req, &buf, &len));
  req.url = NULL;
  req.body = NULL;
  req.body_len = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* Corrupt body_len to (size_t)-1 after url + headers were parsed */
  memcpy(buf + len - 4 - sizeof(size_t), &max_sz, sizeof(size_t));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_deserialize_request(buf, len, &req));
  ASSERT_EQ(NULL, req.url);
  ASSERT_EQ(NULL, req.headers.headers);
  ASSERT_EQ(0U, req.body_len);

  /* Corrupt url string length to (size_t)-1 */
  memcpy(buf + sizeof(int), &max_sz, sizeof(size_t));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_deserialize_request(buf, len, &req));
  free(buf);
  buf = NULL;

  /* Same overflow-safe body_len test for response with allocated headers */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_init(&res));
  res.status_code = 201;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&res.headers, "X-Res", "ok"));
  res.body = "abcd";
  res.body_len = 4;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_response(&res, &buf, &len));
  res.body = NULL;
  res.body_len = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));

  memcpy(buf + len - 4 - sizeof(size_t), &max_sz, sizeof(size_t));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            abstract_http_ipc_deserialize_response(buf, len, &res));
  ASSERT_EQ(NULL, res.headers.headers);
  ASSERT_EQ(0U, res.body_len);
  free(buf);
  buf = NULL;

  /* 4. Round-trip serialize + deserialize when body == NULL & body_len > 0 */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  req.method = HTTP_POST;
  req.body = NULL;
  req.body_len = 100;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_request(&req, &buf, &len));
  req.body_len = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_deserialize_request(buf, len, &req));
  ASSERT_EQ(NULL, req.body);
  ASSERT_EQ(0U, req.body_len);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  free(buf);
  buf = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_init(&res));
  res.status_code = 204;
  res.body = NULL;
  res.body_len = 100;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_serialize_response(&res, &buf, &len));
  res.body_len = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_ipc_deserialize_response(buf, len, &res));
  ASSERT_EQ(NULL, res.body);
  ASSERT_EQ(0U, res.body_len);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  free(buf);
  buf = NULL;

  /* 5. waitpid < 0 with non-NULL exit_code sets *exit_code = -1 */
  dummy_proc = malloc(64);
  ASSERT(dummy_proc != NULL);
  memset(dummy_proc, 0, 64);
  g_mock_waitpid_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_process_wait_and_free(
                (struct AbstractHttpProcess *)dummy_proc, &exit_code));
  g_mock_waitpid_fail = 0;
  ASSERT_EQ(-1, exit_code);

#if !defined(_WIN32) && !defined(__MSDOS__) && !defined(__DOS__) &&            \
    !defined(DOS)
  /* 6. abstract_http_ipc_pipe_init dup() failure when fd == 0 closes pipes */
  {
    struct AbstractHttpIpcPipe p0;
    int saved_stdin = dup(0);
    ASSERT(saved_stdin >= 0);
    memset(&p0, 0, sizeof(p0));
    close(0);
    g_mock_write_partial = 3;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, abstract_http_ipc_pipe_init(&p0));
    g_mock_write_partial = 0;
    ASSERT(dup2(saved_stdin, 0) >= 0);
    close(saved_stdin);
  }
#endif

  PASS();
}
#endif

SUITE(process_suite) {

  RUN_TEST(test_process_serialize_null_key);
  RUN_TEST(test_process_serialize_null_key_value);
  RUN_TEST(test_process_serialize_body_len_no_body);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_process_serialize_step_failures);
  RUN_TEST(test_process_deserialize_cleanup_and_overflow);
  RUN_TEST(test_process_write_partial);
#endif
  RUN_TEST(test_process_null_header_keys);

#if !defined(__EMSCRIPTEN__) && !defined(__MSDOS__) && !defined(__DOS__) &&    \
    !defined(DOS)
  RUN_TEST(test_process_wait_signal);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_process_waitpid_fail_2);
#endif
  RUN_TEST(test_process_misc_coverage);
  RUN_TEST(test_abstract_http_process_hooks);
#if !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
  RUN_TEST(test_abstract_http_ipc_short_rw);
  RUN_TEST(test_abstract_http_ipc_rw);
#endif
  RUN_TEST(test_abstract_http_process_spawn_errors);
  RUN_TEST(test_abstract_http_serialize_errors);
  RUN_TEST(test_ipc_pipe_init_free);
  RUN_TEST(test_serialize_deserialize_request);
  RUN_TEST(test_serialize_deserialize_response);
#if !defined(__EMSCRIPTEN__) && !defined(__MSDOS__) && !defined(__DOS__) &&    \
    !defined(DOS)
  RUN_TEST(test_process_spawn_wait);
#endif
  RUN_TEST(test_process_hooks_coverage);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_process_fallback_paths);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_process_serialize_failures);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_process_deserialization_edge_cases);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_process_deserialize_oom);
#endif

#endif
  RUN_TEST(test_process_more_edge_cases);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_process_final_edge_cases);
#endif
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif
