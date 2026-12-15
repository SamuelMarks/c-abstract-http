
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE 1
#endif
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 500
#endif

#ifndef TEST_HTTP_TYPES_H
#define TEST_HTTP_TYPES_H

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

#ifndef C_ABSTRACT_HTTP_SINGLE_THREADED
TEST test_oauth2_localhost_intercept(void) {
#if defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
  SKIP();
#else
  struct AbstractHttpThreadPool *pool;
  struct ServerArgs args;
#if defined(_WIN32)
  SOCKET sock;
#else
  int sock;
#endif
  struct sockaddr_in saddr;
  const char *req = "GET "
                    "/?code=a%2B%3c%3C%3f+&state=s%20456&error=e%25&error_"
                    "description=bad HTTP/1.1\r\n\r\n";
  int connected = 0;
  int i;

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, server_task(NULL));

  memset(&args, 0, sizeof(args));
  args.port = 18080;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_init(&pool, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_push(pool, server_task, &args));

  for (i = 0; i < 50; i++) {
#if defined(_WIN32)
    Sleep(10);
#elif defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
    {
      clock_t start_t = clock();
      clock_t wait_t =
          (clock_t)((10UL * (unsigned long)CLOCKS_PER_SEC + 999UL) / 1000UL);
      while ((clock_t)(clock() - start_t) < wait_t) {
      }
    }
#else
    usleep(10000);
#endif
    sock = socket(AF_INET, SOCK_STREAM, 0);
    ASSERT(sock != TEST_INVALID_SOCKET);
    memset(&saddr, 0, sizeof(saddr));
    saddr.sin_family = AF_INET;
    saddr.sin_port = htons(i == 0 ? 1 : args.port);
    saddr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(sock, (struct sockaddr *)&saddr, sizeof(saddr)) == 0) {
      connected = 1;
#if defined(_WIN32)
      send(sock, req, (int)strlen(req), 0);
#else
      send(sock, req, strlen(req), 0);
#endif
      {
        char resp_buf[1024];
        recv(sock, resp_buf, sizeof(resp_buf), 0);
      }
      TEST_CLOSESOCKET(sock);
      break;
    }
    TEST_CLOSESOCKET(sock);
  }
  ASSERT_EQ(1, connected);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_free(pool));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, args.rc);
  ASSERT_STR_EQ("a+<<? ", args.code);
  ASSERT_STR_EQ("s 456", args.state);
  ASSERT_STR_EQ("e%", args.err);
  ASSERT_STR_EQ("bad", args.err_desc);

  if (args.code)
    free(args.code);
  if (args.state)
    free(args.state);
  if (args.err)
    free(args.err);
  if (args.err_desc)
    free(args.err_desc);

  /* Test POST to trigger C_ABSTRACT_HTTP_ERR_INVAL */
  memset(&args, 0, sizeof(args));
  args.port = 18081;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_init(&pool, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_push(pool, server_task, &args));
  connected = 0;
  for (i = 0; i < 50; i++) {
#if defined(_WIN32)
    Sleep(10);
#else
    usleep(10000);
#endif
    sock = socket(AF_INET, SOCK_STREAM, 0);
    ASSERT(sock != TEST_INVALID_SOCKET);
    saddr.sin_port = htons(i == 0 ? 1 : args.port);
    if (connect(sock, (struct sockaddr *)&saddr, sizeof(saddr)) == 0) {
      connected = 1;
      send(sock, "POST / HTTP/1.1\r\n\r\n", 19, 0);
      TEST_CLOSESOCKET(sock);
      break;
    }
    TEST_CLOSESOCKET(sock);
  }
  ASSERT_EQ(1, connected);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_free(pool));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, args.rc);

  free(args.code);
  free(args.state);
  free(args.err);
  free(args.err_desc);

  /* Test connect and close to trigger C_ABSTRACT_HTTP_ERR_IO on recv */
  memset(&args, 0, sizeof(args));
  args.port = 18082;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_init(&pool, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_push(pool, server_task, &args));
  connected = 0;
  for (i = 0; i < 50; i++) {
#if defined(_WIN32)
    Sleep(10);
#else
    usleep(10000);
#endif
    sock = socket(AF_INET, SOCK_STREAM, 0);
    ASSERT(sock != TEST_INVALID_SOCKET);
    saddr.sin_port = htons(i == 0 ? 1 : args.port);
    if (connect(sock, (struct sockaddr *)&saddr, sizeof(saddr)) == 0) {
      connected = 1;
      TEST_CLOSESOCKET(sock);
      break;
    }
    TEST_CLOSESOCKET(sock);
  }
  ASSERT_EQ(1, connected);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_free(pool));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, args.rc);

#endif

  PASS();
}
#endif

TEST test_multipart_lifecycle(void) {
  struct HttpRequest req;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));

  ASSERT_EQ(0, req.parts.count);

  /* Add text part */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&req, "field", NULL, NULL, "value", 5));
  ASSERT_EQ(1, req.parts.count);
  ASSERT_STR_EQ("field", req.parts.parts[0].name);
  ASSERT_EQ(NULL, req.parts.parts[0].filename);

  /* Add file part */
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_request_add_part(&req, "file", "pic.jpg", "image/jpeg", "DATA", 4));
  ASSERT_EQ(2, req.parts.count);
  ASSERT_STR_EQ("pic.jpg", req.parts.parts[1].filename);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_multipart_flatten(void) {
  struct HttpRequest req;
  char *content;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&req, "f1", NULL, NULL, "v1", 2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&req, "f2", "a.txt", "text/plain", "v2", 2));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_flatten_parts(&req));
  ASSERT(req.body != NULL);
  ASSERT(req.body_len > 0);

  content = (char *)req.body;
  /* Basic sanity check of content */
  ASSERT(strstr(content, "Content-Disposition: form-data; "
                         "name=\"f1\""));
  ASSERT(strstr(content, "Content-Disposition: form-data; name=\"f2\"; "
                         "filename=\"a.txt\""));
  ASSERT(strstr(content, "Content-Type: text/plain"));
  ASSERT(strstr(content, "v2"));
  /* Data */
  ASSERT(strstr(content, "--cddbound"));
  /* Boundary */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_multipart_part_headers(void) {
  struct HttpRequest req;
  char *content;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&req, "f1", NULL, NULL, "v1", 2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part_header_last(&req, "X-Trace", "abc"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part_header_last(&req, "X-Count", "2"));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_flatten_parts(&req));
  content = (char *)req.body;
  ASSERT(content != NULL);
  ASSERT(strstr(content, "X-Trace: abc"));
  ASSERT(strstr(content, "X-Count: 2"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_auth_basic_header(void) {
  c_abstract_http_error_t rc;
  struct HttpRequest req;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  rc = http_request_set_auth_basic(&req, "dXNlcjpwYXNz");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_EQ(1, req.headers.count);
  ASSERT_STR_EQ("Authorization", req.headers.headers[0].key);
  ASSERT_STR_EQ("Basic dXNlcjpwYXNz", req.headers.headers[0].value);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_auth_basic_userpwd(void) {
  c_abstract_http_error_t rc;
  struct HttpRequest req;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  /* "user:pass" base64 encodes to "dXNlcjpwYXNz" */
  rc = http_request_set_auth_basic_userpwd(&req, "user", "pass");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_EQ(1, req.headers.count);
  ASSERT_STR_EQ("Authorization", req.headers.headers[0].key);
  ASSERT_STR_EQ("Basic dXNlcjpwYXNz", req.headers.headers[0].value);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_http_config_init_redirects(void) {
  struct HttpConfig config;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&config));
  ASSERT_EQ(30000, config.timeout_ms);
  ASSERT_EQ(0, config.connect_timeout_ms);
  ASSERT_EQ(0, config.read_timeout_ms);
  ASSERT_EQ(0, config.write_timeout_ms);
  ASSERT_EQ(1, config.verify_peer);
  ASSERT_EQ(1, config.verify_host);
  ASSERT_EQ(1, config.follow_redirects);
  ASSERT_EQ(NULL, config.proxy_url);
  ASSERT_EQ(NULL, config.proxy_username);
  ASSERT_EQ(NULL, config.proxy_password);
  ASSERT_EQ(NULL, config.cookie_jar);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&config));
  PASS();
}

TEST test_http_request_init_defaults(void) {
  struct HttpRequest req;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(NULL, req.url);
  ASSERT_EQ(HTTP_GET, req.method);
  ASSERT_EQ(NULL, req.body);
  ASSERT_EQ(0, req.body_len);
  ASSERT_EQ(NULL, req.on_chunk);
  ASSERT_EQ(NULL, req.on_chunk_user_data);
  ASSERT_EQ(NULL, req.read_chunk);
  ASSERT_EQ(NULL, req.read_chunk_user_data);
  ASSERT_EQ(0, req.expected_body_len);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_http_headers_get_remove(void) {
  struct HttpHeaders headers;
  const char *out;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_init(&headers));

  /* Setup */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&headers, "Content-Type", "application/json"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&headers, "X-Custom", "123"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&headers, "Set-Cookie", "sid=abc"));

  /* Test Get (Case-insensitive) */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_get(&headers, "content-type", &out));
  ASSERT_STR_EQ("application/json", out);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_get(&headers, "Content-Type", &out));
  ASSERT_STR_EQ("application/json", out);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_get(&headers, "x-custom", &out));
  ASSERT_STR_EQ("123", out);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_headers_get(&headers, "Not-Found", &out));

  /* Test Remove (Middle element) */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_remove(&headers, "x-custom"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_headers_get(&headers, "x-custom", &out));
  ASSERT_EQ(2, headers.count);
  ASSERT_STR_EQ("Content-Type", headers.headers[0].key);
  ASSERT_STR_EQ("Set-Cookie", headers.headers[1].key);
  /* Shifted left */

  /* Test Remove (Not Found) */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_headers_remove(&headers, "Not-Found"));
  ASSERT_EQ(2, headers.count);

  /* Test Remove (First element) */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_remove(&headers, "content-type"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_headers_get(&headers, "content-type", &out));
  ASSERT_EQ(1, headers.count);
  ASSERT_STR_EQ("Set-Cookie", headers.headers[0].key);

  /* Test Remove (Last element) */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_remove(&headers, "set-cookie"));
  ASSERT_EQ(0, headers.count);

  /* Test Multiple Identical Keys (Remove all) */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_add(&headers, "X-Dup", "A"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_add(&headers, "X-Dup", "B"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_add(&headers, "Other", "C"));
  ASSERT_EQ(3, headers.count);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_remove(&headers, "x-dup"));
  ASSERT_EQ(1, headers.count);
  ASSERT_STR_EQ("Other", headers.headers[0].key);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_free(&headers));
  PASS();
}

TEST test_http_cookie_jar(void) {
  struct HttpCookieJar jar;
  const char *out;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));
  ASSERT_EQ(0, jar.count);
  ASSERT_EQ(NULL, jar.cookies);

  /* Set new cookie */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_set(&jar, "session", "abc"));
  ASSERT_EQ(1, jar.count);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_get(&jar, "session", &out));
  ASSERT_STR_EQ("abc", out);

  /* Update existing cookie */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_set(&jar, "session", "def"));
  ASSERT_EQ(1, jar.count);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_get(&jar, "session", &out));
  ASSERT_STR_EQ("def", out);

  /* Add another cookie */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_set(&jar, "theme", "dark"));
  ASSERT_EQ(2, jar.count);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_get(&jar, "theme", &out));
  ASSERT_STR_EQ("dark", out);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_get(&jar, "session", &out));
  ASSERT_STR_EQ("def", out);

  /* Unknown cookie */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_cookie_jar_get(&jar, "unknown", &out));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));
  ASSERT_EQ(0, jar.count);
  ASSERT_EQ(NULL, jar.cookies);

  PASS();
}

TEST test_modality_context(void) {
  struct ModalityContext ctx;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_modality_context_init(&ctx));
  ASSERT_EQ(MODALITY_SYNC, ctx.modality);
  ASSERT_EQ(NULL, ctx.internal_ctx);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_modality_context_free(&ctx));
  PASS();
}

TEST test_http_future(void) {
  struct HttpFuture future;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&future));
  ASSERT_EQ(0, future.is_ready);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, future.error_code);
  ASSERT_EQ(NULL, future.response);
  ASSERT_EQ(NULL, future.internal_state);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&future));
  PASS();
}

TEST test_http_multi_request(void) {
  struct HttpMultiRequest multi;
  struct HttpRequest req1, req2;
  memset(&multi, 0, sizeof(multi));
  (void)multi;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req2));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(0, multi.count);
  ASSERT_EQ(NULL, multi.requests);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req1));
  ASSERT_EQ(1, multi.count);
  ASSERT_EQ(&req1, multi.requests[0]);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_add(&multi, &req2));
  ASSERT_EQ(2, multi.count);
  ASSERT_EQ(&req2, multi.requests[1]);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req2));
  PASS();
}

TEST test_oauth2_password_grant(void) {
  c_abstract_http_error_t rc;
  struct HttpRequest req;
  const char *out_header;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));

  /* Test invalid inputs */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_password_grant(NULL, "http://auth", "usr",
                                                    "pwd", NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_password_grant(&req, NULL, "usr", "pwd",
                                                    NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_password_grant(&req, "http://auth", NULL,
                                                    "pwd", NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_password_grant(&req, "http://auth", "usr",
                                                    NULL, NULL, NULL, NULL));

  /* Test basic password grant without optional params */
  rc = http_request_init_oauth2_password_grant(
      &req, "http://auth/token", "user@name", "p@ssword", NULL, NULL, NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("http://auth/token", req.url);
  ASSERT_EQ(HTTP_POST, req.method);

  rc = http_headers_get(&req.headers, "Content-Type", &out_header);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("application/x-www-form-urlencoded", out_header);

  ASSERT(req.body != NULL);
  ASSERT_STR_EQ("grant_type=password&username=user%40name&password=p%40ssword",
                (char *)req.body);
  ASSERT_EQ(strlen((char *)req.body), req.body_len);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  /* Test with optional params */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  rc = http_request_init_oauth2_password_grant(
      &req, "http://auth", "u", "p", "client1", "sec ret", "read write");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("grant_type=password&username=u&password=p&client_id=client1"
                "&client_secret=sec+ret&scope=read+write",
                (char *)req.body);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_oauth2_refresh_token_grant(void) {
  c_abstract_http_error_t rc;
  struct HttpRequest req;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));

  /* Test invalid inputs */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_refresh_token_grant(
                NULL, "http://auth/token", "ref123", NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_refresh_token_grant(&req, NULL, "ref123",
                                                         NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_refresh_token_grant(
                &req, "http://auth/token", NULL, NULL, NULL, NULL));

  /* Test basic refresh token grant without optional params */
  rc = http_request_init_oauth2_refresh_token_grant(&req, "http://auth/token",
                                                    "ref123", NULL, NULL, NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("http://auth/token", req.url);
  ASSERT_EQ(HTTP_POST, req.method);

  ASSERT(req.body != NULL);
  ASSERT_STR_EQ(

      "grant_type=refresh_token&refresh_token=ref123", (char *)req.body);
  ASSERT_EQ(strlen((char *)req.body), req.body_len);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  /* Test with optional params */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  rc = http_request_init_oauth2_refresh_token_grant(
      &req, "http://auth/token", "ref123", "client_id", "client_secret",
      "scope1 scope2");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("grant_type=refresh_token&refresh_token=ref123&client_id="
                "client_id&client_secret=client_secret&scope=scope1+scope2",
                (char *)req.body);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_oauth2_authorization_code_grant(void) {
  c_abstract_http_error_t rc;
  struct HttpRequest req;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));

  /* Test invalid inputs */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_authorization_code_grant(
                NULL, "http://auth/token", "code123", NULL, NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_authorization_code_grant(
                &req, NULL, "code123", NULL, NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_authorization_code_grant(
                &req, "http://auth/token", NULL, NULL, NULL, NULL, NULL));

  /* Test basic auth code grant */
  rc = http_request_init_oauth2_authorization_code_grant(
      &req, "http://auth/token", "code123", NULL, NULL, NULL, NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("http://auth/token", req.url);
  ASSERT_EQ(HTTP_POST, req.method);

  ASSERT(req.body != NULL);
  ASSERT_STR_EQ("grant_type=authorization_code&code=code123", (char *)req.body);
  ASSERT_EQ(strlen((char *)req.body), req.body_len);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  /* Test with optional params */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  rc = http_request_init_oauth2_authorization_code_grant(
      &req, "http://auth/token", "code 456", "http://app/cb", "client_id",
      "client_secret", "ver ifier");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("grant_type=authorization_code&code=code+456&redirect_uri=http%"
                "3A%2F%2Fapp%2Fcb&client_id="
                "client_id&client_secret=client_secret&code_verifier=ver+ifier",
                (char *)req.body);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_oauth2_device_authorization_request(void) {
  c_abstract_http_error_t rc;
  struct HttpRequest req;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_device_authorization_request(
                NULL, "http://auth/device", "client_id", NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_device_authorization_request(
                &req, NULL, "client_id", NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_device_authorization_request(
                &req, "http://auth/device", NULL, NULL));

  rc = http_request_init_oauth2_device_authorization_request(
      &req, "http://auth/device", "client_id", "scope1");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("http://auth/device", req.url);
  ASSERT_EQ(HTTP_POST, req.method);
  ASSERT_STR_EQ("client_id=client_id&scope=scope1", (char *)req.body);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_oauth2_device_access_token_request(void) {
  c_abstract_http_error_t rc;
  struct HttpRequest req;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_device_access_token_request(
                NULL, "http://auth/token", "client_id", "dev_code"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_device_access_token_request(
                &req, NULL, "client_id", "dev_code"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_device_access_token_request(
                &req, "http://auth/token", NULL, "dev_code"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_device_access_token_request(
                &req, "http://auth/token", "client_id", NULL));

  rc = http_request_init_oauth2_device_access_token_request(
      &req, "http://auth/token", "client_id", "dev_code");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("http://auth/token", req.url);
  ASSERT_EQ(HTTP_POST, req.method);
  ASSERT_STR_EQ("grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Adevice_"
                "code&client_id=client_id&device_code=dev_code",
                (char *)req.body);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_oauth2_token_revocation(void) {
  c_abstract_http_error_t rc;
  struct HttpRequest req;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_token_revocation(
                NULL, "http://auth/revoke", "token123", NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_token_revocation(&req, NULL, "token123",
                                                      NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_token_revocation(
                &req, "http://auth/revoke", NULL, NULL, NULL, NULL));

  rc = http_request_init_oauth2_token_revocation(
      &req, "http://auth/revoke", "token123", "access_token", "client1", "sec");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("http://auth/revoke", req.url);
  ASSERT_EQ(HTTP_POST, req.method);
  ASSERT_STR_EQ("token=token123&token_type_hint=access_token&client_id=client1&"
                "client_secret=sec",
                (char *)req.body);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_oauth2_token_introspection(void) {
  c_abstract_http_error_t rc;
  struct HttpRequest req;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_token_introspection(
                NULL, "http://auth/introspect", "token123", NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_token_introspection(&req, NULL, "token123",
                                                         NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_token_introspection(
                &req, "http://auth/introspect", NULL, NULL, NULL, NULL));

  rc = http_request_init_oauth2_token_introspection(
      &req, "http://auth/introspect", "token123", "access_token", "client1",
      "sec");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("http://auth/introspect", req.url);
  ASSERT_EQ(HTTP_POST, req.method);
  ASSERT_STR_EQ("token=token123&token_type_hint=access_token&client_id=client1&"
                "client_secret=sec",
                (char *)req.body);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_oauth2_client_credentials_grant(void) {
  c_abstract_http_error_t rc;
  struct HttpRequest req;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));

  /* Test invalid inputs */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_client_credentials_grant(
                NULL, "http://auth/token", NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_client_credentials_grant(&req, NULL, NULL,
                                                              NULL, NULL));

  /* Test basic client credentials grant */
  rc = http_request_init_oauth2_client_credentials_grant(
      &req, "http://auth/token", NULL, NULL, NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("http://auth/token", req.url);
  ASSERT_EQ(HTTP_POST, req.method);

  ASSERT(req.body != NULL);
  ASSERT_STR_EQ("grant_type=client_credentials", (char *)req.body);
  ASSERT_EQ(strlen((char *)req.body), req.body_len);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  /* Test with optional params */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  rc = http_request_init_oauth2_client_credentials_grant(
      &req, "http://auth/token", "client_id", "client_secret", "scope1 scope2");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ(

      "grant_type=client_credentials&client_id="
      "client_id&client_secret=client_secret&scope=scope1+scope2",
      (char *)req.body);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_oauth2_jwt_bearer_grant(void) {
  c_abstract_http_error_t rc;
  struct HttpRequest req;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));

  /* Test invalid inputs */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_jwt_bearer_grant(NULL, "http://auth/token",
                                                      "eyJhbGciOi...", NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_jwt_bearer_grant(&req, NULL,
                                                      "eyJhbGciOi...", NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_init_oauth2_jwt_bearer_grant(&req, "http://auth/token",
                                                      NULL, NULL));

  /* Test basic JWT bearer grant */
  rc = http_request_init_oauth2_jwt_bearer_grant(&req, "http://auth/token",
                                                 "eyJhbGciOi...", NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("http://auth/token", req.url);
  ASSERT_EQ(HTTP_POST, req.method);

  ASSERT(req.body != NULL);
  ASSERT_STR_EQ("grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Ajwt-"
                "bearer&assertion=eyJhbGciOi...",
                (char *)req.body);
  ASSERT_EQ(strlen((char *)req.body), req.body_len);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  /* Test with optional params */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  rc = http_request_init_oauth2_jwt_bearer_grant(
      &req, "http://auth/token", "eyJhbGciOi...", "scope1 scope2");
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Ajwt-"
                "bearer&assertion=eyJhbGciOi...&scope=scope1+scope2",
                (char *)req.body);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_oauth2_build_authorization_url(void) {
  c_abstract_http_error_t rc;
  char *url = NULL;

  /* Test invalid inputs */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_oauth2_build_authorization_url(NULL, "client_id", "code", NULL,
                                                NULL, NULL, NULL, NULL, &url));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,

            http_oauth2_build_authorization_url("http://auth", NULL, "code",
                                                NULL, NULL, NULL, NULL, NULL,
                                                &url));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,

            http_oauth2_build_authorization_url("http://auth", "client_id",
                                                NULL, NULL, NULL, NULL, NULL,
                                                NULL, &url));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,

            http_oauth2_build_authorization_url("http://auth", "client_id",
                                                "code", NULL, NULL, NULL, NULL,
                                                NULL, NULL));

  /* Test basic URL (no question mark in endpoint) */
  rc = http_oauth2_build_authorization_url("http://auth", "client_id", "code",
                                           NULL, NULL, NULL, NULL, NULL, &url);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("http://auth?response_type=code&client_id=client_id", url);
  free(url);

  /* Test basic URL (with existing question mark in endpoint) */
  rc = http_oauth2_build_authorization_url("http://auth?v=1", "client_id",
                                           "token", NULL, NULL, NULL, NULL,
                                           NULL, &url);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("http://auth?v=1&response_type=token&client_id=client_id", url);
  free(url);

  /* Test with all params */
  rc = http_oauth2_build_authorization_url("http://auth", "client123", "code",
                                           "http://app/cb", "read write",
                                           "state123", "chal123", "S256", &url);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, rc);
  ASSERT_STR_EQ("http://"
                "auth?response_type=code&client_id=client123&redirect_uri=http%"
                "3A%2F%2Fapp%2Fcb&scope=read+write&state=state123&code_"
                "challenge=chal123&code_challenge_method=S256",
                url);
  free(url);

  PASS();
}

TEST test_http_types_errors(void) {
  struct HttpHeaders h;
  struct HttpRequest req;
  struct HttpResponse res;
  memset(&res, 0, sizeof(res));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part(NULL, "n", "f", "ct", NULL, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part(&req, NULL, "f", "ct", NULL, 0));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part_header_last(NULL, "k", "v"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part_header_last(&req, NULL, "v"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part_header_last(&req, "k", NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_flatten_parts(NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_headers_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_free(NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_headers_add(NULL, "k", "v"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_headers_add(&h, NULL, "v"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_headers_add(&h, "k", NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_headers_get(NULL, "k", NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_headers_get(&h, NULL, NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_headers_remove(NULL, "k"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_headers_remove(&h, NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_request_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_response_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_cookie_jar_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_cookie_jar_set(NULL, "k", "v"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_cookie_jar_set(NULL, NULL, "v"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_cookie_jar_get(NULL, "k", NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_multi_request_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(NULL));

  PASS();
}

TEST test_http_client_init_free(void) {
  struct HttpClient client;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_init(&client));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_free(&client));
  PASS();
}

TEST test_http_request_set_auth_bearer(void) {
  struct HttpRequest req;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_set_auth_bearer(&req, "token123"));
  ASSERT_STR_EQ("Bearer token123", req.headers.headers[0].value);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  PASS();
}

TEST test_c_abstract_http_log_debug(void) {
  c_abstract_http_log_debug("test log %d", 123);
  PASS();
}

NO_DISCARD static c_abstract_http_error_t
test_multi_progress_ok(size_t current, size_t total, void *user_data) {
  size_t *counter = (size_t *)user_data;
  if (counter) {
    *counter = current + total;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
test_multi_progress_abort(size_t current, size_t total, void *user_data) {
  (void)current;
  (void)total;
  (void)user_data;
  return C_ABSTRACT_HTTP_ERR_TIMEOUT;
}

NO_DISCARD static c_abstract_http_error_t test_async_send_multi_ready_ok(
    struct HttpTransportContext *ctx, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *multi, struct HttpFuture **futures) {
  size_t i;
  (void)ctx;
  (void)loop;
  for (i = 0; i < multi->count; ++i) {
    futures[i]->is_ready = 1;
    futures[i]->error_code = (int)C_ABSTRACT_HTTP_SUCCESS;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t test_async_send_multi_ready_err(
    struct HttpTransportContext *ctx, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *multi, struct HttpFuture **futures) {
  size_t i;
  (void)ctx;
  (void)loop;
  for (i = 0; i < multi->count; ++i) {
    futures[i]->is_ready = 1;
    futures[i]->error_code = (int)C_ABSTRACT_HTTP_ERR_IO;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

TEST test_http_send_multi_progress(void) {
  struct HttpClient client;
  struct HttpRequest req1, req2;
  struct HttpRequest *reqs[2];
  struct HttpFuture f1, f2;
  struct HttpFuture *futures[2];
  size_t seen = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_init(&client));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req2));
  memset(&f1, 0, sizeof(f1));
  memset(&f2, 0, sizeof(f2));
  reqs[0] = &req1;
  reqs[1] = &req2;
  futures[0] = &f1;
  futures[1] = &f2;

  /* Sync progress_cb success and abort */
  client.config.modality = MODALITY_SYNC;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_client_send_multi(&client, reqs, 2, futures,
                                   test_multi_progress_ok, &seen, 0));
  ASSERT_EQ(4u, (unsigned int)seen);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_TIMEOUT,
            http_client_send_multi(&client, reqs, 2, futures,
                                   test_multi_progress_abort, NULL, 0));

  /* Async progress_cb success, abort, and fail_fast */
  client.config.modality = MODALITY_ASYNC;
  client.loop = (struct ModalityEventLoop *)(size_t)1;
  client.send_multi = test_async_send_multi_ready_ok;
  seen = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_client_send_multi(&client, reqs, 2, futures,
                                   test_multi_progress_ok, &seen, 1));
  ASSERT_EQ(4u, (unsigned int)seen);
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_TIMEOUT,
            http_client_send_multi(&client, reqs, 2, futures,
                                   test_multi_progress_abort, NULL, 0));

  client.send_multi = test_async_send_multi_ready_err;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_client_send_multi(&client, reqs, 2, futures,
                                   test_multi_progress_ok, &seen, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_client_send_multi(&client, reqs, 2, futures,
                                   test_multi_progress_ok, &seen, 0));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_free(&client));
  PASS();
}

TEST test_http_send_multi(void) {
  struct HttpClient client;
  struct HttpRequest reqs[2];
  struct HttpResponse *resps[2] = {0};
  struct HttpRequest *reqs_ptrs[2];
  struct HttpFuture f1, f2;
  struct HttpFuture *futures[2];
  int i;
  (void)resps;

  memset(&f1, 0, sizeof(f1));
  memset(&f2, 0, sizeof(f2));
  futures[0] = &f1;
  futures[1] = &f2;

  reqs_ptrs[0] = &reqs[0];
  reqs_ptrs[1] = &reqs[1];

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_init(&client));
  client.config.modality = MODALITY_SYNC;
  for (i = 0; i < 2; ++i) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&reqs[i]));
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_client_send_multi(&client,
                                   (struct HttpRequest *const *)reqs_ptrs, 2,
                                   futures, NULL, NULL, 0));

  for (i = 0; i < 2; ++i) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&reqs[i]));
    ASSERT_EQ(NULL, futures[i]->response);
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_free(&client));
  PASS();
}

TEST test_http_response_save_to_file(void) {
  struct HttpResponse res;
  memset(&res, 0, sizeof(res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_init(&res));
  res.body = "test";
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_response_save_to_file(&res, "test_out.txt"));

  /* invalid */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_response_save_to_file(NULL, "test_out.txt"));

  res.body = NULL;
  res.body_len = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));
  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_http_types_leftover_errs(void) {
  struct HttpMultiRequest multi;
  struct HttpRequest req;
  struct HttpCookieJar jar;
  struct HttpConfig config;
  struct HttpHeaders h;
  char *boundary = NULL;
  const char *out = NULL;
  struct HttpResponse res;
  c_abstract_http_error_t rc;
  int i;
  memset(&multi, 0, sizeof(multi));
  memset(&res, 0, sizeof(res));
  (void)multi;
  (void)boundary;

  /* flatten missing */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&req, "f", NULL, NULL, "d", 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&req, "f", "f", "t", "d", 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&req, "f", "f", NULL, "d", 1));

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0; /* buffer malloc */
  rc = http_request_flatten_parts(&req);
  {
    int rc_test_tmp = rc;
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  memset(&req, 0, sizeof(req));
  /* cookie jar errs */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));

  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  {
    int rc_test_tmp = http_cookie_jar_set(&jar, "n", "v");
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_set(&jar, "n", "v"));

  /* g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  {
    int rc_test_tmp = http_cookie_jar_to_header(&jar, &out);
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  } */

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));

  /* multi request */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_init(&multi));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_multi_request_add(NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_multi_request_add(&multi, NULL));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  {
    int rc_test_tmp = http_multi_request_add(&multi, &req);
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_multi_request_free(&multi));
  /* auth basic userpwd base64 padding coverage */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(
      0, http_request_set_auth_basic_userpwd(&req, "a", "b")); /* len=3, %3=0 */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,

            http_request_set_auth_basic_userpwd(&req, "a", "bc")); /* len=4,
                                                                      %3=1
                                                                    */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,

            http_request_set_auth_basic_userpwd(&req, "a", "bcd")); /* len=5,
                                                                       %3=2
                                                                     */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* OOM loop for userpwd */
  for (i = 0; i < 2; i++) {
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = i;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    rc = http_request_set_auth_basic_userpwd(&req, "u", "p");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  }

  /* auth bearer */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_request_set_auth_bearer(NULL, "a"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_set_auth_bearer(&req, NULL));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  {
    int rc_test_tmp;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    rc_test_tmp = http_request_set_auth_bearer(&req, "tok");
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }

  /* OAuth2 ooms */

  for (i = 0; i < 4; i++) {

    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_init_oauth2_password_grant(&req, "u", "client", "p", "s",
                                                 "u", "p");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  }

  for (i = 0; i < 4; i++) {

    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_init_oauth2_client_credentials_grant(&req, "u", "client",
                                                           "s", "p");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  }

  for (i = 0; i < 4; i++) {

    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_init_oauth2_refresh_token_grant(&req, "u", "client", "r",
                                                      "s", "p");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  }
  for (i = 0; i < 5; i++) {
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_init_oauth2_authorization_code_grant(&req, "u", "c", "r",
                                                           "id", "sec", "p");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  }
  for (i = 0; i < 5; i++) {
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_init_oauth2_device_access_token_request(&req, "u",
                                                              "client", "c");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  }
  for (i = 0; i < 5; i++) {
    g_mock_alloc_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
    g_mock_alloc_count = i;
    rc = http_request_init_oauth2_token_revocation(&req, "u", "t", "hint",
                                                   "client", "p");
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
  }

  /* NULL params coverage */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_init_oauth2_password_grant(&req, "u", "u", "p",
                                                    "client", NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  /* http_request_add_part_header_last, http_request_flatten_parts
   * C_ABSTRACT_HTTP_ERR_INVAL */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  /* ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
   * http_request_add_part_header_last(&req, "a", "b")); */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_flatten_parts(
                &req)); /* returns 0, not C_ABSTRACT_HTTP_ERR_INVAL */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  /* http_config_init C_ABSTRACT_HTTP_ERR_INVAL, C_ABSTRACT_HTTP_ERR_NOMEM */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_config_init(NULL));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  {
    int rc_test_tmp = http_config_init(&config);
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }

  /* http_headers_init, free */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_headers_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_free(NULL));

  /* http_headers_add C_ABSTRACT_HTTP_ERR_INVAL, C_ABSTRACT_HTTP_ERR_NOMEM */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_init(&h));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_headers_add(NULL, "a", "b"));
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  {
    int rc_test_tmp = http_headers_add(&h, "a", "b");
    g_mock_alloc_fail = 0;
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, rc_test_tmp, "%d");
  }

  /* http_headers_get */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_headers_get(NULL, "a", &out));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_free(&h));

  /* http_response_init, free */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_response_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(NULL));

  PASS();
}
#endif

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

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
TEST test_http_types_free_ooms(void) {
  struct HttpHeaders h;
  struct HttpParts p;
  struct HttpRequest req;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_init(&h));
  g_mock_headers_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_headers_free(&h));
  g_mock_headers_free_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_headers_free(&h));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_parts_init(&p));
  g_mock_parts_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_parts_free(&p));
  g_mock_parts_free_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_parts_free(&p));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  g_mock_http_types_strdup_fail = 1;
  g_mock_headers_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_request_add_part(&req, "name", "file", "text", "data", 4));
  g_mock_headers_free_fail = 0;
  g_mock_http_types_strdup_fail = 0;

  g_mock_http_types_strdup_fail = 2;
  g_mock_headers_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_request_add_part(&req, "name", "file", "text", "data", 4));
  g_mock_headers_free_fail = 0;
  g_mock_http_types_strdup_fail = 0;

  g_mock_http_types_strdup_fail = 3;
  g_mock_headers_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_request_add_part(&req, "name", "file", "text", "data", 4));
  g_mock_headers_free_fail = 0;
  g_mock_http_types_strdup_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  g_mock_http_types_strdup_fail = 1;
  {
    c_abstract_http_error_t r = abstract_http_test_real_strdup("test", NULL);
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_ERR_NOMEM, r, "%d");
  }
  g_mock_http_types_strdup_fail = 0;

  PASS();
}

TEST test_http_types_free_ooms_extended(void) {
  struct HttpClient client;
  struct HttpRequest req;
  struct HttpResponse res;
  struct HttpRequest *reqs[1];
  struct HttpFuture futs[1];
  struct HttpFuture *pfuts[1];
  pfuts[0] = &futs[0];

  {
    c_abstract_http_error_t r = http_client_init(&client);
    ASSERT_EQ_FMT(C_ABSTRACT_HTTP_SUCCESS, r, "%d");
  }
  g_mock_config_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_client_free(&client));
  g_mock_config_free_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_free(&client));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  g_mock_headers_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_request_free(&req));
  g_mock_headers_free_fail = 0;

  g_mock_parts_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_request_free(&req));
  g_mock_parts_free_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_init(&res));
  g_mock_headers_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_response_free(&res));
  g_mock_headers_free_fail = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_init(&client));
  reqs[0] = &req;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  client.config.modality = MODALITY_SYNC;

  g_mock_multi_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_client_send_multi(&client, reqs, 1, pfuts, NULL, NULL, 0));
  g_mock_multi_free_fail = 0;

  client.config.modality = MODALITY_ASYNC;
  client.send_multi = NULL;
  g_mock_multi_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_client_send_multi(&client, reqs, 1, pfuts, NULL, NULL, 0));
  g_mock_multi_free_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_free(&client));

  PASS();
}

NO_DISCARD static c_abstract_http_error_t mock_send_multi_err(
    struct HttpTransportContext *transport, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *multi, struct HttpFuture **futures) {
  (void)transport;
  (void)loop;
  (void)multi;
  (void)futures;
  return C_ABSTRACT_HTTP_ERR_IO;
}

TEST test_http_types_free_ooms_combo(void) {
  struct HttpRequest req;
  struct HttpClient client;
  struct HttpRequest *reqs[1];
  struct HttpFuture futs[1];
  struct HttpFuture *pfuts[1];
  pfuts[0] = &futs[0];

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part(&req, "name", "file", "text", "data", 4));
  g_mock_headers_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_parts_free(&req.parts));
  g_mock_headers_free_fail = 0;

  g_mock_parts_free_fail = 1;
  g_mock_headers_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_request_free(&req));
  g_mock_parts_free_fail = 0;
  g_mock_headers_free_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_init(&client));
  reqs[0] = &req;
  client.config.modality = MODALITY_ASYNC;
  client.send_multi = mock_send_multi_err;
  client.loop = (struct ModalityEventLoop *)1;
  g_mock_multi_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_client_send_multi(&client, reqs, 1, pfuts, NULL, NULL, 0));
  g_mock_multi_free_fail = 0;

  client.config.modality = MODALITY_SYNC;
  client.send = NULL;
  g_mock_multi_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_client_send_multi(&client, reqs, 1, pfuts, NULL, NULL, 1));
  g_mock_multi_free_fail = 0;

  g_mock_multi_free_fail = 1;
  g_mock_alloc_fail = 1;
  g_mock_alloc_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_client_send_multi(&client, reqs, 1, pfuts, NULL, NULL, 0));
  g_mock_alloc_fail = 0;
  g_mock_multi_free_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_free(&client));

  PASS();
}

TEST test_http_types_init_err(void) {
  struct HttpRequest req;
  g_mock_parts_init_fail = 1;
  g_mock_headers_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_request_init(&req));
  g_mock_parts_init_fail = 0;
  g_mock_headers_free_fail = 0;
  PASS();
}
#endif

static int g_pipeline_call_count = 0;
static int g_pipeline_mode = 0;
static char g_pipeline_last_url[256];
static char g_pipeline_last_cookie[256];

NO_DISCARD static c_abstract_http_error_t
pipeline_mock_send(struct HttpTransportContext *ctx,
                   const struct HttpRequest *req, struct HttpResponse **res) {
  struct HttpResponse *r;
  const char *ck = NULL;
  c_abstract_http_error_t rc;
  (void)ctx;
  g_pipeline_call_count++;
  g_pipeline_last_url[0] = '\0';
  g_pipeline_last_cookie[0] = '\0';
  if (req && req->url && strlen(req->url) < sizeof(g_pipeline_last_url)) {
    memcpy(g_pipeline_last_url, req->url, strlen(req->url) + 1);
  }
  if (req &&
      http_headers_get(&req->headers, "Cookie", &ck) ==
          C_ABSTRACT_HTTP_SUCCESS &&
      ck && strlen(ck) < sizeof(g_pipeline_last_cookie)) {
    memcpy(g_pipeline_last_cookie, ck, strlen(ck) + 1);
  }

  if (g_pipeline_mode == 1 && g_pipeline_call_count == 1) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  if (g_pipeline_mode == 2 && g_pipeline_call_count == 1) {
    return C_ABSTRACT_HTTP_ERR_TIMEOUT;
  }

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

  if (g_pipeline_mode == 3 && g_pipeline_call_count <= 4) {
    static const int codes[4] = {429, 502, 503, 504};
    r->status_code = codes[g_pipeline_call_count - 1];
    if (g_pipeline_call_count == 1) {
      rc = http_headers_add(&r->headers, "Retry-After", "1");
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        c_abstract_http_error_t fr = http_response_free(r);
        free(r);
        return fr != C_ABSTRACT_HTTP_SUCCESS ? fr : rc;
      }
    } else if (g_pipeline_call_count == 2) {
      rc = http_headers_add(&r->headers, "Retry-After", "0");
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        c_abstract_http_error_t fr = http_response_free(r);
        free(r);
        return fr != C_ABSTRACT_HTTP_SUCCESS ? fr : rc;
      }
    }
  } else if (g_pipeline_mode == 4) {
    rc = http_headers_add(
        &r->headers, "Set-Cookie",
        "sid=tok99; Domain=.example.com; Path=/v1; Max-Age=3600; Secure; "
        "HttpOnly; SameSite=Lax");
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      c_abstract_http_error_t fr = http_response_free(r);
      free(r);
      return fr != C_ABSTRACT_HTTP_SUCCESS ? fr : rc;
    }
  } else if (g_pipeline_mode == 5) {
    r->status_code = 503;
  } else if (g_pipeline_mode == 6) {
    rc = http_headers_add(&r->headers, "Set-Cookie", "malformed_cookie_no_eq");
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      c_abstract_http_error_t fr = http_response_free(r);
      free(r);
      return fr != C_ABSTRACT_HTTP_SUCCESS ? fr : rc;
    }
  }

  *res = r;
  return C_ABSTRACT_HTTP_SUCCESS;
}

TEST test_rfc6265_cookie_jar_and_pipeline(void) {
  struct HttpCookieJar jar;
  char *hdr = NULL;
  const char *val = NULL;
  struct HttpClient client;
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  char rel_items[] = "/v1/items";
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  char rel_oom[] = "/v1/oom";
#endif
  int k = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_cookie_jar_parse_set_cookie(NULL, "a=b"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_cookie_jar_init(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_cookie_jar_parse_set_cookie(&jar, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_cookie_jar_parse_set_cookie(&jar, "no_equals"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_cookie_jar_parse_set_cookie(&jar, "   =empty_name"));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_cookie_jar_build_header(NULL, "https://example.com/", &hdr));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_cookie_jar_build_header(&jar, "https://example.com/", NULL));

  /* Empty jar build_header */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_build_header(&jar, "https://example.com/", &hdr));
  ASSERT(hdr == NULL);

  /* Parse comprehensive Set-Cookie attributes */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_parse_set_cookie(
                &jar,
                "  c1 = v1 ; Domain = old.example.com ; Domain = .Example.COM "
                "; Path = /api ; Expires = 1999999999 ; Secure ; HttpOnly ; "
                "SameSite = Strict ; UnknownFlag "));
  /* Update existing matching (c1, example.com, /api) with Max-Age overriding
   * Expires */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_parse_set_cookie(
                &jar, "c1=v1_updated; Domain=example.com; Path=/api; "
                      "Max-Age=7200; Expires=1999999999; SameSite=Lax"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_get(&jar, "c1", &val));
  ASSERT_STR_EQ("v1_updated", val);

  /* Distinct cookies to exercise capacity doubling (>4) and filtering */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_parse_set_cookie(&jar, "c2=v2"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_parse_set_cookie(
                &jar, "c3=expired; Max-Age=0; Expires=0"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_parse_set_cookie(
                &jar, "c4=sub; Domain=api.example.com; Path=/api"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_parse_set_cookie(
                                         &jar, "c5=other; Domain=other.io"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_parse_set_cookie(
                                         &jar, "c1=otherdom; Domain=other.io"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_parse_set_cookie(&jar, "c6=emptydom; Domain="));
  /* Re-update domainless/pathless cookie */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_parse_set_cookie(&jar, "c2=v2b"));

  /* Matching HTTPS subdomain + port + path */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_build_header(
                &jar, "https://api.example.com:8443/api/users", &hdr));
  ASSERT(hdr != NULL);
  ASSERT_STR_EQ("c1=v1_updated; c2=v2b; c4=sub", hdr);
  free(hdr);
  hdr = NULL;

  /* HTTP excludes Secure c1, non-matching suffix 'badexample.com' & short host
   * 'a.co' */
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_cookie_jar_build_header(&jar, "http://badexample.com/other", &hdr));
  ASSERT(hdr != NULL);
  ASSERT_STR_EQ("c2=v2b", hdr);
  free(hdr);
  hdr = NULL;

  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_cookie_jar_build_header(&jar, "https://sub.axample.com/api", &hdr));
  ASSERT(hdr != NULL);
  ASSERT_STR_EQ("c2=v2b", hdr);
  free(hdr);
  hdr = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_build_header(&jar, "https://a.co", &hdr));
  ASSERT(hdr != NULL);
  ASSERT_STR_EQ("c2=v2b", hdr);
  free(hdr);
  hdr = NULL;

  /* Relative path and NULL URL */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_build_header(&jar, "/local", &hdr));
  free(hdr);
  hdr = NULL;

  /* When only secure/domain cookies exist, HTTP returns NULL with SUCCESS */
  {
    struct HttpCookieJar jar2;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_cookie_jar_parse_set_cookie(&jar2, "s=1; Secure"));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_cookie_jar_build_header(&jar2, "http://example.com/", &hdr));
    ASSERT(hdr == NULL);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar2));
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  for (k = 0; k < 18; ++k) {
    struct HttpCookieJar oom_jar;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&oom_jar));
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = k;
    {
      c_abstract_http_error_t orc = http_cookie_jar_parse_set_cookie(
          &oom_jar,
          "k=v; HttpOnly; Domain=.example.com; Path=/p; SameSite=Lax; "
          "Expires=1999999999");
      if (orc == C_ABSTRACT_HTTP_SUCCESS) {
        char *oh = NULL;
        c_abstract_http_error_t brc = http_cookie_jar_build_header(
            &oom_jar, "https://example.com/p", &oh);
        if (brc == C_ABSTRACT_HTTP_SUCCESS) {
          free(oh);
        }
      }
    }
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&oom_jar));
  }
  /* Direct realloc failure on initial cookie array growth (alloc_count = 2) */
  {
    struct HttpCookieJar rjar;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&rjar));
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM,
              http_cookie_jar_parse_set_cookie(&rjar, "a=b"));
    g_mock_alloc_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&rjar));
  }
  for (k = 1; k <= 25; ++k) {
    g_mock_strcasecmp_fail = -k;
    {
      c_abstract_http_error_t src = http_cookie_jar_parse_set_cookie(
          &jar, "c1=v; Domain=example.com; Path=/api; Custom=1");
      ASSERT(src == C_ABSTRACT_HTTP_SUCCESS || src == C_ABSTRACT_HTTP_ERR_IO);
    }
    g_mock_strcasecmp_fail = 0;
  }
#else
  (void)k;
#endif

  /* Unified http_client_send pipeline tests */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_init(&client));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_client_send(NULL, &req, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_client_send(&client, NULL, &res));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_client_send(&client, &req, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_client_send(&client, &req, &res));
  req.url = rel_items;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP, http_client_send(&client, &req, &res));

  client.send = pipeline_mock_send;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_strdup("https://api.example.com/", &client.base_url));
  client.config.cookie_jar = &jar;

  /* 1. Base URL join + Set-Cookie extraction + multipart auto-flatten */
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_request_add_part(&req, "field", NULL, "text/plain", "hello", 5));
  g_pipeline_mode = 4;
  g_pipeline_call_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_send(&client, &req, &res));
  ASSERT(res != NULL);
  ASSERT_STR_EQ("https://api.example.com/v1/items", g_pipeline_last_url);
  ASSERT_STR_EQ("/v1/items", req.url);
  ASSERT(req.body != NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_get(&jar, "sid", &val));
  ASSERT_STR_EQ("tok99", val);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  /* 2. Next request automatically sends newly learned Set-Cookie `sid=tok99` */
  g_pipeline_mode = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_send(&client, &req, &res));
  ASSERT(strstr(g_pipeline_last_cookie, "sid=tok99") != NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  /* Explicit Cookie header on req is preserved */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_add(&req.headers, "Cookie", "manual=1"));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_send(&client, &req, &res));
  ASSERT_STR_EQ("manual=1", g_pipeline_last_cookie);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  /* 3. Retry policies: LINEAR (ERR_IO, ERR_TIMEOUT) & EXPONENTIAL (429..504) */
  client.config.retry_policy = HTTP_RETRY_LINEAR;
  client.config.retry_count = 2;
  g_pipeline_mode = 1;
  g_pipeline_call_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_send(&client, &req, &res));
  ASSERT_EQ(2, g_pipeline_call_count);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  g_pipeline_mode = 2;
  g_pipeline_call_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_send(&client, &req, &res));
  ASSERT_EQ(2, g_pipeline_call_count);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  client.config.retry_policy = HTTP_RETRY_EXPONENTIAL;
  client.config.retry_count = 5;
  g_pipeline_mode = 3;
  g_pipeline_call_count = 0;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  g_mock_time_jump = 5000;
  g_mock_time_jump_count = 1;
#endif
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_send(&client, &req, &res));
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  g_mock_time_jump = 0;
  g_mock_time_jump_count = 0;
#endif
  ASSERT_EQ(5, g_pipeline_call_count);
  ASSERT_EQ(200, res->status_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

  /* Exhausted 503 retries returns final 503 response */
  client.config.retry_policy = HTTP_RETRY_LINEAR;
  client.config.retry_count = 1;
  g_pipeline_mode = 5;
  g_pipeline_call_count = 0;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_send(&client, &req, &res));
  ASSERT_EQ(2, g_pipeline_call_count);
  ASSERT_EQ(503, res->status_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
  free(res);
  res = NULL;

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  /* OOM & fault injection across http_client_send */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_headers_remove(&req.headers, "Cookie"));
  for (k = 0; k < 10; ++k) {
    struct HttpRequest oreq;
    struct HttpResponse *ores = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&oreq));
    oreq.url = rel_oom;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_request_add_part(&oreq, "p", NULL, NULL, "x", 1));
    g_pipeline_mode = 4;
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = k;
    if (http_client_send(&client, &oreq, &ores) == C_ABSTRACT_HTTP_SUCCESS &&
        ores) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(ores));
      free(ores);
    }
    g_mock_alloc_fail = 0;
    oreq.url = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&oreq));
  }
  g_pipeline_mode = 5;
  g_mock_response_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_client_send(&client, &req, &res));
  g_mock_response_free_fail = 0;

  for (k = 1; k <= 6; ++k) {
    g_pipeline_mode = 4;
    g_mock_strcasecmp_fail = -k;
    if (http_client_send(&client, &req, &res) == C_ABSTRACT_HTTP_SUCCESS &&
        res) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(res));
      free(res);
      res = NULL;
    }
    g_mock_strcasecmp_fail = 0;
  }
  g_pipeline_mode = 6;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_client_send(&client, &req, &res));
  g_mock_response_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_client_send(&client, &req, &res));
  g_mock_response_free_fail = 0;
#endif

  req.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));
  client.config.cookie_jar = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_free(&client));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));
  PASS();
}

static int g_ipc_fail_step = 0;

NO_DISCARD static c_abstract_http_error_t
mock_ipc_wait_ok(struct AbstractHttpProcess *proc, int *exit_code) {
  free(proc);
  if (exit_code)
    *exit_code = 0;
  if (g_ipc_fail_step == 6)
    return C_ABSTRACT_HTTP_ERR_IO;
  return C_ABSTRACT_HTTP_SUCCESS;
}

#if !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
static char *g_ipc_mock_resp_bytes = NULL;
static size_t g_ipc_mock_resp_len = 0;
static size_t g_ipc_mock_read_stage = 0;

NO_DISCARD static c_abstract_http_error_t
mock_ipc_spawn_ok(struct AbstractHttpProcess **proc,
                  struct AbstractHttpIpcPipe *p2c,
                  struct AbstractHttpIpcPipe *c2p) {
  (void)p2c;
  (void)c2p;
  if (g_ipc_fail_step == 1)
    return C_ABSTRACT_HTTP_ERR_IO;
  *proc = (struct AbstractHttpProcess *)calloc(1, sizeof(void *));
  return *proc ? C_ABSTRACT_HTTP_SUCCESS : C_ABSTRACT_HTTP_ERR_NOMEM;
}

NO_DISCARD static c_abstract_http_error_t
mock_ipc_write_ok(void *handle, const void *data, size_t len) {
  (void)handle;
  (void)data;
  if (g_ipc_fail_step == 2 && len == sizeof(size_t))
    return C_ABSTRACT_HTTP_ERR_IO;
  if (g_ipc_fail_step == 3 && len != sizeof(size_t))
    return C_ABSTRACT_HTTP_ERR_IO;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
mock_ipc_read_ok(void *handle, void *data, size_t len) {
  (void)handle;
  if (g_ipc_mock_read_stage == 0) {
    g_ipc_mock_read_stage = 1;
    if (g_ipc_fail_step == 4)
      return C_ABSTRACT_HTTP_ERR_IO;
    memcpy(data, &g_ipc_mock_resp_len, sizeof(size_t));
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  g_ipc_mock_read_stage = 0;
  if (g_ipc_fail_step == 5)
    return C_ABSTRACT_HTTP_ERR_IO;
  if (len <= g_ipc_mock_resp_len && g_ipc_mock_resp_bytes) {
    memcpy(data, g_ipc_mock_resp_bytes, len);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

NO_DISCARD static c_abstract_http_error_t dummy_coro_noop(void *arg) {
  (void)arg;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
fail_push_hook(void *ctx, abstract_http_thread_task_cb cb, void *arg) {
  (void)ctx;
  (void)cb;
  (void)arg;
  return C_ABSTRACT_HTTP_ERR_IO;
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD static c_abstract_http_error_t
sync_exec_push_hook(void *ctx, abstract_http_thread_task_cb cb, void *arg) {
  c_abstract_http_error_t trc;
  (void)ctx;
  trc = cb(arg);
  if (trc != C_ABSTRACT_HTTP_SUCCESS) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
noop_push_hook(void *ctx, abstract_http_thread_task_cb cb, void *arg) {
  (void)ctx;
  (void)cb;
  (void)arg;
  return C_ABSTRACT_HTTP_SUCCESS;
}

static int g_coro_hook_mode = 0;
static int g_coro_is_done_calls = 0;

NO_DISCARD static c_abstract_http_error_t
mock_co_init_hook(struct AbstractHttpCoroutine **co, size_t stack_size,
                  abstract_http_coroutine_cb cb, void *arg) {
  (void)stack_size;
  *co = (struct AbstractHttpCoroutine *)calloc(256, sizeof(void *));
  if (!*co)
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  ((void **)*co)[0] = (void *)(size_t)cb;
  ((void **)*co)[1] = arg;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
mock_co_free_hook(struct AbstractHttpCoroutine *co) {
  free(co);
  return g_coro_hook_mode == 5 ? C_ABSTRACT_HTTP_ERR_IO
                               : C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
mock_co_resume_hook(struct AbstractHttpCoroutine *co) {
  abstract_http_coroutine_cb cb =
      (abstract_http_coroutine_cb)(size_t)((void **)co)[0];
  void *arg = ((void **)co)[1];
  if (g_coro_hook_mode == 3)
    return C_ABSTRACT_HTTP_ERR_IO;
  return cb(arg);
}

NO_DISCARD static c_abstract_http_error_t mock_co_yield_hook(void) {
  return g_coro_hook_mode == 1 ? C_ABSTRACT_HTTP_ERR_IO
                               : C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
mock_co_is_done_hook(const struct AbstractHttpCoroutine *co, int *out_done) {
  (void)co;
  g_coro_is_done_calls++;
  if (g_coro_hook_mode == 2 && g_coro_is_done_calls == 1)
    return C_ABSTRACT_HTTP_ERR_IO;
  if (g_coro_hook_mode == 4 && g_coro_is_done_calls == 2)
    return C_ABSTRACT_HTTP_ERR_IO;
  if (g_coro_hook_mode == 6) {
    /* Return done=1 on 3rd call so loop sees already-done coroutine on pass 2
     */
    *out_done = (g_coro_is_done_calls >= 3) ? 1 : 0;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  *out_done = (g_coro_is_done_calls >= 2) ? 1 : 0;
  return C_ABSTRACT_HTTP_SUCCESS;
}

static int g_actor_hook_mode = 0;

NO_DISCARD static c_abstract_http_error_t
mock_bus_init_hook(struct AbstractHttpMessageBus **bus) {
  *bus = (struct AbstractHttpMessageBus *)calloc(32, sizeof(void *));
  return *bus ? C_ABSTRACT_HTTP_SUCCESS : C_ABSTRACT_HTTP_ERR_NOMEM;
}

NO_DISCARD static c_abstract_http_error_t
mock_bus_free_hook(struct AbstractHttpMessageBus *bus) {
  free(bus);
  return g_actor_hook_mode == 2 ? C_ABSTRACT_HTTP_ERR_IO
                                : C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
mock_bus_process_hook(struct AbstractHttpMessageBus *bus, int *out_proc) {
  (void)bus;
  if (out_proc)
    *out_proc = 0;
  return g_actor_hook_mode == 1 ? C_ABSTRACT_HTTP_ERR_IO
                                : C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
mock_actor_spawn_hook(struct AbstractHttpMessageBus *bus, const char *name,
                      abstract_http_actor_handler_cb handler, void *state,
                      struct AbstractHttpActor **actor) {
  (void)bus;
  (void)name;
  (void)handler;
  (void)state;
  *actor = (struct AbstractHttpActor *)(size_t)1;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
mock_actor_send_hook(struct AbstractHttpMessageBus *bus,
                     const struct AbstractHttpMessage *msg) {
  (void)bus;
  (void)msg;
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

#if !defined(C_ABSTRACT_HTTP_SINGLE_THREADED) && !defined(__EMSCRIPTEN__) &&   \
    !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
NO_DISCARD static c_abstract_http_error_t future_cancel_worker_cb(void *arg) {
  struct HttpFuture *f = (struct HttpFuture *)arg;
#if defined(_WIN32)
  Sleep(15);
#else
  usleep(15000);
#endif
  return http_future_cancel(f);
}
#endif

TEST test_modalities_future_and_context_lifecycle(void) {
  struct ModalityContext mctx;
  struct HttpFuture f1, f2;
  struct HttpFuture *futures[2];
  struct HttpRequest r1, r2;
  struct HttpRequest *reqs[2];
  struct HttpClient client;
  char m1_url[] = "/m1";
  char m2_url[] = "/m2";
  int k = 0;

  /* 1. ModalityContext cleanup across all 6 modalities */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_modality_context_free(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_modality_context_init(&mctx));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_modality_context_free(&mctx));

  mctx.modality = MODALITY_SYNC;
  mctx.internal_ctx = malloc(8);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_modality_context_free(&mctx));

  mctx.modality = MODALITY_ASYNC;
  {
    struct ModalityEventLoop *lp = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_loop_init(&lp));
    mctx.internal_ctx = lp;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_modality_context_free(&mctx));
  }
  mctx.modality = MODALITY_THREAD_POOL;
  {
    struct AbstractHttpThreadPool *tp = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_init(&tp, 1));
    mctx.internal_ctx = tp;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_modality_context_free(&mctx));
  }
  mctx.modality = MODALITY_GREENTHREAD;
  {
    struct AbstractHttpCoroutine *co = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_coroutine_init(&co, 0, dummy_coro_noop, NULL));
    mctx.internal_ctx = co;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_modality_context_free(&mctx));
  }
  mctx.modality = MODALITY_MESSAGE_PASSING;
  {
    struct AbstractHttpMessageBus *bus = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_message_bus_init(&bus));
    mctx.internal_ctx = bus;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_modality_context_free(&mctx));
  }
  mctx.modality = MODALITY_MULTIPROCESS;
  {
    struct AbstractHttpProcessHooks ph;
    struct AbstractHttpProcessHooks empty_ph;
    memset(&ph, 0, sizeof(ph));
    memset(&empty_ph, 0, sizeof(empty_ph));
    ph.wait_and_free = mock_ipc_wait_ok;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_process_set_hooks(&ph));
    mctx.internal_ctx = calloc(1, sizeof(void *));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_modality_context_free(&mctx));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_process_set_hooks(&empty_ph));
  }

  /* 2. HttpFuture await & cancel lifecycle */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_future_await(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_future_cancel(NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_future_await(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_cancel(&f1));
  /* Second cancel reuses existing internal_state */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_cancel(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_TIMEOUT, http_future_await(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));

#if !defined(C_ABSTRACT_HTTP_SINGLE_THREADED) && !defined(__EMSCRIPTEN__) &&   \
    !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
  {
    struct AbstractHttpThreadPool *wp = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
    /* Pre-create internal_state while leaving is_ready = 0 so await blocks */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_cancel(&f1));
    f1.is_ready = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_init(&wp, 1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_push(wp, future_cancel_worker_cb, &f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_TIMEOUT, http_future_await(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_free(wp));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
  }
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  for (k = 0; k < 4; ++k) {
    struct HttpFuture of;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&of));
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = k;
    if (http_future_cancel(&of) == C_ABSTRACT_HTTP_SUCCESS) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&of));
    }
    g_mock_alloc_fail = 0;
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_cancel(&f1));
  g_mock_cond_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_future_free(&f1));
  g_mock_cond_free_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_cancel(&f1));
  g_mock_cond_free_fail = 1;
  g_mock_mutex_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_future_free(&f1));
  g_mock_cond_free_fail = 0;
  g_mock_mutex_free_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_cancel(&f1));
  g_mock_mutex_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_future_free(&f1));
  g_mock_mutex_free_fail = 0;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
  f1.response = (struct HttpResponse *)calloc(1, sizeof(struct HttpResponse));
  ASSERT(f1.response != NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_init(f1.response));
  g_mock_response_free_fail = 1;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_future_free(&f1));
  g_mock_response_free_fail = 0;
#endif

  /* 3. Multi-modality http_client_send_multi execution */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_init(&client));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&r2));
  r1.url = m1_url;
  r2.url = m2_url;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      c_abstract_http_strdup("https://api.example.com", &client.base_url));
  client.send = pipeline_mock_send;
  g_pipeline_mode = 0;
  reqs[0] = &r1;
  reqs[1] = &r2;
  futures[0] = &f1;
  futures[1] = &f2;

  /* 3a. MODALITY_THREAD_POOL */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_cancel(&f2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_init(&client.thread_pool, 2));
  client.config.modality = MODALITY_THREAD_POOL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_client_send_multi(&client, reqs, 2, futures, NULL, NULL, 0));
  ASSERT_EQ(1, f1.is_ready);
  ASSERT(f1.response != NULL);
  ASSERT_EQ((int)C_ABSTRACT_HTTP_ERR_TIMEOUT, f2.error_code);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
  free(f1.response);
  f1.response = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_free(client.thread_pool));
  client.thread_pool = NULL;

  /* Thread pool external push failure path */
  {
    struct AbstractHttpThreadPoolHooks tph;
    tph.external_context = NULL;
    tph.push = fail_push_hook;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_thread_pool_init_external(
                                           &client.thread_pool, &tph));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f2));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_client_send_multi(&client, reqs, 2, futures, NULL, NULL, 0));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_thread_pool_free(client.thread_pool));
    client.thread_pool = NULL;
  }

  /* MODALITY_THREAD_POOL fallback when thread_pool == NULL + retry-only slot */
  {
    char full_url[] = "https://api.example.com/m1";
    free(client.base_url);
    client.base_url = NULL;
    client.config.retry_policy = HTTP_RETRY_LINEAR;
    client.config.retry_count = 1;
    r1.url = full_url;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
    if (f1.response) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
      free(f1.response);
    }
    client.config.retry_policy = HTTP_RETRY_NONE;
    client.config.retry_count = 0;
    r1.url = m1_url;
    ASSERT_EQ(
        C_ABSTRACT_HTTP_SUCCESS,
        c_abstract_http_strdup("https://api.example.com", &client.base_url));
  }

  /* 3b. MODALITY_GREENTHREAD */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f2));
  client.config.modality = MODALITY_GREENTHREAD;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_client_send_multi(&client, reqs, 2, futures, NULL, NULL, 1));
  ASSERT(f1.response != NULL && f2.response != NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
  free(f1.response);
  f1.response = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
  free(f2.response);
  f2.response = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));

  /* 3c. MODALITY_MESSAGE_PASSING (owned bus & attached bus) */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f2));
  client.config.modality = MODALITY_MESSAGE_PASSING;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_client_send_multi(&client, reqs, 2, futures, NULL, NULL, 1));
  ASSERT(f1.response != NULL && f2.response != NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
  free(f1.response);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
  free(f2.response);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_message_bus_init(&client.message_bus));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_client_send_multi(&client, reqs, 2, futures, NULL, NULL, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
  free(f1.response);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
  free(f2.response);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_message_bus_free(client.message_bus));
  client.message_bus = NULL;

  /* 3d. MODALITY_MULTIPROCESS with IPC roundtrip hooks */
#if !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
  {
    struct AbstractHttpProcessHooks ph;
    struct AbstractHttpProcessHooks empty_ph;
    struct HttpResponse sample_res;
    size_t progress_seen = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_init(&sample_res));
    sample_res.status_code = 201;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_ipc_serialize_response(
                  &sample_res, &g_ipc_mock_resp_bytes, &g_ipc_mock_resp_len));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&sample_res));

    memset(&ph, 0, sizeof(ph));
    memset(&empty_ph, 0, sizeof(empty_ph));
    ph.spawn = mock_ipc_spawn_ok;
    ph.wait_and_free = mock_ipc_wait_ok;
    ph.ipc_write = mock_ipc_write_ok;
    ph.ipc_read = mock_ipc_read_ok;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_process_set_hooks(&ph));

    client.config.modality = MODALITY_MULTIPROCESS;
    client.use_multiprocess_ipc = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f2));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_cancel(&f2));
    g_ipc_mock_read_stage = 0;
    g_ipc_fail_step = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_client_send_multi(&client, reqs, 2, futures,
                                     test_multi_progress_ok, &progress_seen,
                                     0));
    ASSERT(f1.response != NULL);
    ASSERT_EQ(201, f1.response->status_code);
    ASSERT_EQ((int)C_ABSTRACT_HTTP_ERR_TIMEOUT, f2.error_code);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
    free(f1.response);
    f1.response = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f2));

    /* Fail-fast & progress abort & IPC error steps */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f2));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_TIMEOUT,
              http_client_send_multi(&client, reqs, 2, futures,
                                     test_multi_progress_abort, NULL, 0));
    if (f1.response) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
      free(f1.response);
    }

    for (k = 1; k <= 6; ++k) {
      g_ipc_fail_step = k;
      g_ipc_mock_read_stage = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_IO,
          http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 1));
    }
    g_ipc_fail_step = 0;

    /* Invalid response bytes trigger deserialize failure */
    {
      size_t saved_len = g_ipc_mock_resp_len;
      g_ipc_mock_resp_len = 1;
      g_ipc_mock_read_stage = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_INVAL,
          http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 1));
      g_ipc_mock_resp_len = saved_len;
    }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    g_mock_pipe_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 1));
    g_mock_pipe_fail = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 1));
    g_mock_pipe_fail = -1;
    g_ipc_mock_read_stage = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 1));
    g_mock_pipe_fail = -2;
    g_ipc_mock_read_stage = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 1));
    g_mock_pipe_fail = -2;
    g_ipc_mock_read_stage = 0;
    g_mock_response_free_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 1));
    g_mock_response_free_fail = 0;
    g_mock_pipe_fail = 0;

    for (k = 0; k < 12; ++k) {
      g_ipc_mock_read_stage = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = k;
      if (http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0) ==
              C_ABSTRACT_HTTP_SUCCESS &&
          f1.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
        free(f1.response);
      }
      g_mock_alloc_fail = 0;
    }
#endif

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              abstract_http_process_set_hooks(&empty_ph));
    free(g_ipc_mock_resp_bytes);
    g_ipc_mock_resp_bytes = NULL;
    client.use_multiprocess_ipc = 0;
  }
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  /* OOM brute-force on thread_pool, greenthread, and message_passing */
  for (k = 0; k < 10; ++k) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
    client.config.modality = MODALITY_GREENTHREAD;
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = k;
    if (http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0) ==
            C_ABSTRACT_HTTP_SUCCESS &&
        f1.response) {
      g_mock_alloc_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
      free(f1.response);
    }
    g_mock_alloc_fail = 0;

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
    client.config.modality = MODALITY_MESSAGE_PASSING;
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = k;
    if (http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0) ==
            C_ABSTRACT_HTTP_SUCCESS &&
        f1.response) {
      g_mock_alloc_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
      free(f1.response);
    }
    g_mock_alloc_fail = 0;
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_init(&client.thread_pool, 1));
  for (k = 0; k < 6; ++k) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
    client.config.modality = MODALITY_THREAD_POOL;
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = k;
    if (http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0) ==
            C_ABSTRACT_HTTP_SUCCESS &&
        f1.response) {
      g_mock_alloc_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
      free(f1.response);
    }
    g_mock_alloc_fail = 0;
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            abstract_http_thread_pool_free(client.thread_pool));
  client.thread_pool = NULL;

  /* Synchronization, coroutine, actor, and cleanup error branches */
  {
    struct HttpFuture fa, fb;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&fa));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&fb));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_cancel(&fa));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_cancel(&fb));
    /* Freeing fa first traverses fb->next (`pp = &(*pp)->next`) */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&fa));

    /* sync_pair_init cond_init fail + mutex_free_fail */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&fa));
    g_mock_alloc_fail = 1;
    g_mock_alloc_count = 2;
    g_mock_mutex_free_fail = 1;
    ASSERT(http_future_cancel(&fa) != C_ABSTRACT_HTTP_SUCCESS);
    g_mock_alloc_fail = 0;
    g_mock_mutex_free_fail = 0;

    /* sync_broadcast_and_unlock & http_future_await mutex/cond failures */
    g_mock_mutex_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_future_cancel(&fb));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_future_await(&fb));
    g_mock_mutex_fail = 0;

    g_mock_cond_fail = 3;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_future_cancel(&fb));
    g_mock_cond_fail = 3;
    g_mock_mutex_fail = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_future_cancel(&fb));
    g_mock_cond_fail = 0;
    g_mock_mutex_fail = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_future_cancel(&fb));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_future_await(&fb));
    g_mock_mutex_fail = 0;

    fb.is_ready = 0;
    g_mock_cond_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_future_await(&fb));
    g_mock_cond_fail = 1;
    g_mock_mutex_fail = 2;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_future_await(&fb));
    g_mock_cond_fail = 0;
    g_mock_mutex_fail = 0;
    fb.is_ready = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&fb));

    /* http_future_complete_slot mutex lock failure across sync, ipc, & pool */
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_cancel(&f1));
    client.config.modality = MODALITY_SYNC;
    g_mock_mutex_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
    g_mock_mutex_fail = 0;

#if !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
    client.config.modality = MODALITY_MULTIPROCESS;
    client.use_multiprocess_ipc = 1;
    g_mock_mutex_fail = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
    g_mock_mutex_fail = 0;
    client.use_multiprocess_ipc = 0;

    /* Multiprocess fail_fast on non-SUCCESS future error_code */
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_TIMEOUT,
              http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 1));
    client.use_multiprocess_ipc = 1;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_TIMEOUT,
              http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 1));
    client.use_multiprocess_ipc = 0;
#endif

    /* Thread-pool barrier & worker mutex/cond fault injection */
    {
      struct AbstractHttpThreadPoolHooks sync_tph;
      struct AbstractHttpThreadPoolHooks fail_tph;
      struct AbstractHttpThreadPoolHooks noop_tph;
      sync_tph.external_context = NULL;
      sync_tph.push = sync_exec_push_hook;
      fail_tph.external_context = NULL;
      fail_tph.push = fail_push_hook;
      noop_tph.external_context = NULL;
      noop_tph.push = noop_push_hook;

      client.config.modality = MODALITY_THREAD_POOL;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                abstract_http_thread_pool_init_external(&client.thread_pool,
                                                        &sync_tph));

      /* Worker l_rc != SUCCESS (both worker lock and main wait lock fail) */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
      g_mock_mutex_fail = 1;
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_IO,
          http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
      if (f1.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
        free(f1.response);
        f1.response = NULL;
      }
      g_mock_mutex_fail = 0;

      g_mock_mutex_fail = 2;
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_IO,
          http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
      if (f1.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
        free(f1.response);
        f1.response = NULL;
      }
      g_mock_mutex_fail = 4;
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_IO,
          http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
      if (f1.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
        free(f1.response);
        f1.response = NULL;
      }
      g_mock_mutex_fail = 0;

      g_mock_cond_free_fail = 1;
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_IO,
          http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
      if (f1.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
        free(f1.response);
        f1.response = NULL;
      }
      g_mock_cond_free_fail = 0;

      /* Worker slot_rc error recorded into barrier.worker_err (both 1-item and
       * 2-item so b_rc == SUCCESS on item 0) */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_cancel(&f1));
      g_mock_cond_fail = 3;
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_IO,
          http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_IO,
          http_client_send_multi(&client, reqs, 2, futures, NULL, NULL, 0));
      if (f2.response) {
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
        free(f2.response);
        f2.response = NULL;
      }
      g_mock_cond_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                abstract_http_thread_pool_free(client.thread_pool));

      /* Push fail + barrier lock/unlock/wait_barrier failures */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                abstract_http_thread_pool_init_external(&client.thread_pool,
                                                        &fail_tph));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
      g_mock_mutex_fail = 1;
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_IO,
          http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
      g_mock_mutex_fail = 2;
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_IO,
          http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
      g_mock_mutex_fail = 3;
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_IO,
          http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
      g_mock_mutex_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                abstract_http_thread_pool_free(client.thread_pool));

      /* Cond wait failure when remaining > 0 (clean and failed unlock) */
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                abstract_http_thread_pool_init_external(&client.thread_pool,
                                                        &noop_tph));
      g_mock_cond_fail = 1;
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_IO,
          http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
      g_mock_cond_fail = 1;
      g_mock_mutex_fail = 2;
      ASSERT_EQ(
          C_ABSTRACT_HTTP_ERR_IO,
          http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
      g_mock_mutex_fail = 0;
      g_mock_cond_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                abstract_http_thread_pool_free(client.thread_pool));
      client.thread_pool = NULL;

      /* Sequential fail_fast with non-NULL progress_cb */
      {
        size_t progress_seen_ff = 0;
        client.config.modality = MODALITY_SYNC;
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_cancel(&f1));
        ASSERT_EQ(C_ABSTRACT_HTTP_ERR_TIMEOUT,
                  http_client_send_multi(&client, reqs, 2, futures,
                                         test_multi_progress_ok,
                                         &progress_seen_ff, 1));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_free(&f1));
      }
    }

    /* Coroutine hook error paths (yield, is_done 1/2, resume, free, 2-coro
     * done) */
    {
      struct AbstractHttpCoroutineHooks ch;
      struct AbstractHttpCoroutineHooks empty_ch;
      memset(&ch, 0, sizeof(ch));
      memset(&empty_ch, 0, sizeof(empty_ch));
      ch.init = mock_co_init_hook;
      ch.free = mock_co_free_hook;
      ch.resume = mock_co_resume_hook;
      ch.yield = mock_co_yield_hook;
      ch.is_done = mock_co_is_done_hook;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                abstract_http_coroutine_set_hooks(&ch));
      client.config.modality = MODALITY_GREENTHREAD;
      for (k = 1; k <= 6; ++k) {
        g_coro_hook_mode = k;
        g_coro_is_done_calls = 0;
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f2));
        if (http_client_send_multi(&client, reqs, k == 6 ? 2 : 1, futures, NULL,
                                   NULL, 0) == C_ABSTRACT_HTTP_SUCCESS) {
          if (f1.response) {
            ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
            free(f1.response);
          }
          if (f2.response) {
            ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f2.response));
            free(f2.response);
          }
        } else {
          if (f1.response) {
            ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(f1.response));
            free(f1.response);
          }
        }
      }
      g_coro_hook_mode = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                abstract_http_coroutine_set_hooks(&empty_ch));
    }

    /* Actor hook error paths (bus_process & bus_free) */
    {
      struct AbstractHttpActorHooks ah;
      struct AbstractHttpActorHooks empty_ah;
      memset(&ah, 0, sizeof(ah));
      memset(&empty_ah, 0, sizeof(empty_ah));
      ah.bus_init = mock_bus_init_hook;
      ah.bus_free = mock_bus_free_hook;
      ah.bus_process = mock_bus_process_hook;
      ah.actor_spawn = mock_actor_spawn_hook;
      ah.actor_send = mock_actor_send_hook;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, abstract_http_actor_set_hooks(&ah));
      client.config.modality = MODALITY_MESSAGE_PASSING;
      for (k = 1; k <= 2; ++k) {
        g_actor_hook_mode = k;
        ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_future_init(&f1));
        ASSERT_EQ(
            C_ABSTRACT_HTTP_ERR_IO,
            http_client_send_multi(&client, reqs, 1, futures, NULL, NULL, 0));
      }
      g_actor_hook_mode = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                abstract_http_actor_set_hooks(&empty_ah));
    }
  }
#else
  (void)k;
#endif

  r1.url = NULL;
  r2.url = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&r1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&r2));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_client_free(&client));
  PASS();
}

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

SUITE(http_types_suite) {
  RUN_TEST(test_rfc6265_cookie_jar_and_pipeline);
  RUN_TEST(test_modalities_future_and_context_lifecycle);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_types_oauth_and_multipart_failures);
  RUN_TEST(test_http_types_audit_cleanup_regressions);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_types_complete_coverage);
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_types_free_ooms);
  RUN_TEST(test_http_types_free_ooms_extended);
  RUN_TEST(test_http_types_init_err);
  RUN_TEST(test_http_types_free_ooms_combo);
#endif

  RUN_TEST(test_http_types_extra_coverage);
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_types_oom_bruteforce_all);
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_types_leftover_errs);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_types_end_errs);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_types_final_errs);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_types_more_errs_2);
#endif
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  RUN_TEST(test_http_cookie_jar_set_val_oom);
#endif
  RUN_TEST(test_http_client_errs);
  RUN_TEST(test_no_discard_error_typedef_and_fn_ptrs);
  RUN_TEST(test_http_modality_errs);
  RUN_TEST(test_http_response_save_to_file);
  RUN_TEST(test_http_send_multi);
  RUN_TEST(test_http_send_multi_progress);
  RUN_TEST(test_http_client_init_free);
  RUN_TEST(test_http_request_set_auth_bearer);
  RUN_TEST(test_c_abstract_http_log_debug);
  RUN_TEST(test_http_types_errors);
  RUN_TEST(test_multipart_lifecycle);
  RUN_TEST(test_multipart_flatten);
  RUN_TEST(test_multipart_part_headers);
  RUN_TEST(test_auth_basic_header);
  RUN_TEST(test_auth_basic_userpwd);
  RUN_TEST(test_oauth2_password_grant);
  RUN_TEST(test_oauth2_refresh_token_grant);
  RUN_TEST(test_oauth2_authorization_code_grant);
  RUN_TEST(test_oauth2_device_authorization_request);
  RUN_TEST(test_oauth2_device_access_token_request);
  RUN_TEST(test_oauth2_token_revocation);
  RUN_TEST(test_oauth2_token_introspection);
  RUN_TEST(test_oauth2_client_credentials_grant);
  RUN_TEST(test_oauth2_jwt_bearer_grant);
  RUN_TEST(test_oauth2_build_authorization_url);
#ifndef C_ABSTRACT_HTTP_SINGLE_THREADED
  RUN_TEST(test_oauth2_localhost_intercept);
#endif
  RUN_TEST(test_http_config_init_redirects);
  RUN_TEST(test_http_request_init_defaults);
  RUN_TEST(test_http_headers_get_remove);
  RUN_TEST(test_http_cookie_jar);
  RUN_TEST(test_modality_context);
  RUN_TEST(test_http_future);
  RUN_TEST(test_http_multi_request);
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif
