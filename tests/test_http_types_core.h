/**
 * @file test_http_types_core.h
 * @brief Unit tests for HTTP headers, multipart, cookies, OAuth 2.0 builders,
 * and save-to-file.
 */

#ifndef TEST_HTTP_TYPES_CORE_H
#define TEST_HTTP_TYPES_CORE_H

/* clang-format off */
#include "test_http_types_common.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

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

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_TYPES_CORE_H */
