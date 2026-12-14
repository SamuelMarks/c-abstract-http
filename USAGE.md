# Usage

This guide covers CMake integration, client lifecycle, synchronous and concurrent HTTP requests, error percolation, OAuth 2.0 grants, streaming, WebSockets, Server-Sent Events (SSE), multipart uploads, custom event-loop hooks, and `c-fs` filesystem helpers in `c-abstract-http`.

All examples conform strictly to ISO C89 (ANSI C / C90) and percolate `c_abstract_http_error_t` without discarding `NO_DISCARD` return values.

---

## 1. Choosing a Backend & Compiling

By default, CMake selects the native OS transport (`WinHTTP` on modern Windows, `WinINet` on MSVC < 2010, `CFNetwork`/`NSURLSession` on macOS/iOS, Emscripten Fetch on WebAssembly, raw sockets on MS-DOS, and `libcurl` on Linux/BSD/POSIX):

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

You can override the transport backend or enable single-header amalgamation (`INTERFACE` library) at configure time:

```bash
# HTTP/3 via Microsoft msh3 (msquic)
cmake -S . -B build -DC_ABSTRACT_HTTP_USE_MSH3=ON

# Evented TCP via libuv
cmake -S . -B build -DC_ABSTRACT_HTTP_USE_LIBUV=ON

# STB-style single-header mode
cmake -S . -B build -DC_ABSTRACT_HTTP_HEADER_ONLY=ON
```

---

## 2. Initializing & Cleaning Up the Client

Initialize global transport state once at process startup (`transport_global_init`), initialize `struct HttpClient` (`http_client_init`), and bind the compiled transport backend (`transport_factory_init_client`). Tear down in reverse order:

```c
/* clang-format off */
#include <stdio.h>
#include <c_abstract_http/c_abstract_http.h>
/* clang-format on */

int main(void) {
  struct HttpClient client;
  c_abstract_http_error_t rc;
  c_abstract_http_error_t clean_rc;

  rc = transport_global_init();
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    fprintf(stderr, "transport_global_init failed: %d\n", (int)rc);
    return 1;
  }

  rc = http_client_init(&client);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    fprintf(stderr, "http_client_init failed: %d\n", (int)rc);
    clean_rc = transport_global_cleanup();
    return clean_rc != C_ABSTRACT_HTTP_SUCCESS ? (int)clean_rc : (int)rc;
  }

  rc = transport_factory_init_client(&client);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    fprintf(stderr, "transport_factory_init_client failed: %d\n", (int)rc);
    clean_rc = http_client_free(&client);
    if (clean_rc != C_ABSTRACT_HTTP_SUCCESS) {
      return (int)clean_rc;
    }
    clean_rc = transport_global_cleanup();
    return clean_rc != C_ABSTRACT_HTTP_SUCCESS ? (int)clean_rc : (int)rc;
  }

  client.config.timeout_ms = 5000;
  client.config.follow_redirects = 1;

  rc = transport_factory_cleanup_client(&client);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return (int)rc;
  }
  rc = http_client_free(&client);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return (int)rc;
  }
  rc = transport_global_cleanup();
  return (int)rc;
}
```

---

## 3. Sending Synchronous HTTP Requests

Use `http_client_send(client, &req, &res)` to dispatch requests through the unified client middleware pipeline (`client->base_url` prefix resolution, `HttpCookieJar` injection/parsing, automatic `req.parts` multipart flattening, and retry/backoff policies), or invoke `client->send(client->transport, &req, &res)` directly for raw transport dispatch. Note that `http_request_free()` frees `req.url` and `req.body` when non-`NULL` — always heap-allocate `req.url` (for example with `c_abstract_http_strdup`) or reset borrowed pointers to `NULL` before calling `http_request_free(&req)`:

```c
/* clang-format off */
#include <stdio.h>
#include <stdlib.h>
#include <c_abstract_http/c_abstract_http.h>
#include <c_abstract_http/win_compat_sym.h>
/* clang-format on */

NO_DISCARD c_abstract_http_error_t fetch_json(struct HttpClient *client) {
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  const char *content_type = NULL;
  c_abstract_http_error_t rc;
  c_abstract_http_error_t free_rc;

  rc = http_request_init(&req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  req.method = HTTP_GET;
  rc = c_abstract_http_strdup("https://api.example.com/v1/status", &req.url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free_rc = http_request_free(&req);
    return free_rc != C_ABSTRACT_HTTP_SUCCESS ? free_rc : rc;
  }

  rc = http_headers_add(&req.headers, "Accept", "application/json");
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free_rc = http_request_free(&req);
    return free_rc != C_ABSTRACT_HTTP_SUCCESS ? free_rc : rc;
  }

  rc = http_client_send(client, &req, &res);
  if (rc == C_ABSTRACT_HTTP_SUCCESS && res != NULL) {
    printf("Status: %d (%" SIZE_T_FMT " bytes)\n", res->status_code,
           res->body_len);
    if (http_headers_get(&res->headers, "Content-Type", &content_type) ==
        C_ABSTRACT_HTTP_SUCCESS) {
      printf("Content-Type: %s\n", content_type);
    }
    free_rc = http_response_free(res);
    free(res);
    if (free_rc != C_ABSTRACT_HTTP_SUCCESS) {
      rc = free_rc;
    }
  }

  free_rc = http_request_free(&req);
  if (free_rc != C_ABSTRACT_HTTP_SUCCESS && rc == C_ABSTRACT_HTTP_SUCCESS) {
    rc = free_rc;
  }
  return rc;
}
```

---

## 4. Error Handling

Every API call returns `c_abstract_http_error_t` (`0` is `C_ABSTRACT_HTTP_SUCCESS`):

```c
/* clang-format off */
#include <stdio.h>
#include <c_abstract_http/c_abstract_http.h>
/* clang-format on */

NO_DISCARD c_abstract_http_error_t
log_transport_result(c_abstract_http_error_t rc) {
  switch (rc) {
  case C_ABSTRACT_HTTP_SUCCESS:
    return C_ABSTRACT_HTTP_SUCCESS;
  case C_ABSTRACT_HTTP_ERR_INVAL:
    fprintf(stderr, "Invalid argument (%d)\n", (int)rc);
    return rc;
  case C_ABSTRACT_HTTP_ERR_NOMEM:
    fprintf(stderr, "Out of memory (%d)\n", (int)rc);
    return rc;
  case C_ABSTRACT_HTTP_ERR_TIMEOUT:
    fprintf(stderr, "Operation timed out (%d)\n", (int)rc);
    return rc;
  case C_ABSTRACT_HTTP_ERR_ACCES:
    fprintf(stderr, "Permission or TLS verification denied (%d)\n", (int)rc);
    return rc;
  default:
    fprintf(stderr, "Transport error (%d)\n", (int)rc);
    return rc;
  }
}
```

---

## 5. OAuth 2.0 Helpers & Localhost Loopback Intercept

`http_types.h` provides RFC-compliant OAuth 2.0 request builders (Client Credentials, Password, Authorization Code + PKCE, Refresh Token, Device Code, JWT Bearer, Token Introspection, and Token Revocation) plus a synchronous loopback callback listener (`http_oauth2_localhost_intercept`).

### Client Credentials Grant

```c
/* clang-format off */
#include <stdlib.h>
#include <c_abstract_http/c_abstract_http.h>
/* clang-format on */

NO_DISCARD c_abstract_http_error_t
request_client_token(struct HttpClient *client) {
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  c_abstract_http_error_t rc;
  c_abstract_http_error_t free_rc;

  rc = http_request_init_oauth2_client_credentials_grant(
      &req, "https://auth.example.com/oauth/token", "my_client_id",
      "my_client_secret", "read:items");
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  rc = http_client_send(client, &req, &res);
  if (rc == C_ABSTRACT_HTTP_SUCCESS && res != NULL) {
    free_rc = http_response_free(res);
    free(res);
    if (free_rc != C_ABSTRACT_HTTP_SUCCESS) {
      rc = free_rc;
    }
  }

  free_rc = http_request_free(&req);
  return rc != C_ABSTRACT_HTTP_SUCCESS ? rc : free_rc;
}
```

### Localhost OAuth 2.0 Redirect Intercept

```c
/* clang-format off */
#include <stdio.h>
#include <stdlib.h>
#include <c_abstract_http/c_abstract_http.h>
/* clang-format on */

NO_DISCARD c_abstract_http_error_t intercept_oauth_callback(void) {
  char *code = NULL;
  char *state = NULL;
  char *err = NULL;
  char *err_desc = NULL;
  const char *reply =
      "HTTP/1.1 200 OK\r\n"
      "Content-Type: text/html\r\n"
      "Connection: close\r\n\r\n"
      "<html><body>Authentication complete. You may close this tab.</body></html>";
  c_abstract_http_error_t rc;

  rc = http_oauth2_localhost_intercept(8080, reply, &code, &state, &err,
                                       &err_desc);
  if (rc == C_ABSTRACT_HTTP_SUCCESS) {
    if (code != NULL) {
      printf("Authorization code received: %s\n", code);
    } else if (err != NULL) {
      fprintf(stderr, "OAuth error: %s (%s)\n", err,
              err_desc ? err_desc : "no description");
    }
  }

  free(code);
  free(state);
  free(err);
  free(err_desc);
  return rc;
}
```

---

## 6. Streaming Downloads & Concurrent Multi-Requests

Register `req.on_chunk` (`http_on_chunk_fn`) to stream large responses without buffering the entire payload in memory, `req.read_chunk` (`http_read_chunk_fn`) for streaming uploads, `req.on_progress` / `req.cancel_token` for transfer progress and cooperative cancellation, or dispatch batches via `http_client_send_multi`:

```c
/* clang-format off */
#include <stdio.h>
#include <c_abstract_http/c_abstract_http.h>
#include <c_abstract_http/win_compat_sym.h>
/* clang-format on */

NO_DISCARD static c_abstract_http_error_t
on_body_chunk(void *user_data, const void *chunk, size_t len) {
  size_t *total = (size_t *)user_data;
  if (chunk) {
    *total += len;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
on_multi_progress(size_t current_bytes, size_t total_bytes, void *user_data) {
  if (user_data) {
  }
  printf("Progress: %" SIZE_T_FMT " / %" SIZE_T_FMT "\n", current_bytes,
         total_bytes);
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t setup_streaming_callbacks(
    struct HttpRequest *req, size_t *counter, http_multi_progress_cb *out_cb) {
  if (!req || !counter || !out_cb) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  req->on_chunk = on_body_chunk;
  req->on_chunk_user_data = counter;
  *out_cb = on_multi_progress;
  return C_ABSTRACT_HTTP_SUCCESS;
}
```

---

## 7. Raw Sockets & Custom TLS Hooks (`http_raw.c`)

For minimal POSIX/Winsock environments or retro targets such as MS-DOS (OpenWatcom + optional Watt-32), `c-abstract-http` includes a direct BSD/Winsock HTTP/1.1 transport (`http_raw.c`). `https://` TLS negotiation (including custom CA bundles, mTLS client certificates, and SHA-256 SPKI certificate pinning) is supported automatically when compiled with `-DC_ABSTRACT_HTTP_USE_OPENSSL=ON` (`LIBRESSL` / `BORINGSSL` / `WOLFSSL`), `-DC_ABSTRACT_HTTP_USE_MBEDTLS=ON`, or `-DC_ABSTRACT_HTTP_USE_GNUTLS=ON`, or via custom `struct HttpRawTlsHooks` registered with `http_raw_set_tls_hooks()`:

```bash
# Raw sockets transport with OpenSSL TLS support
cmake -S . -B build -DC_ABSTRACT_HTTP_USE_RAW_SOCKETS=ON -DC_ABSTRACT_HTTP_USE_OPENSSL=ON

# MS-DOS cross-compilation (automatically selects http_raw.c; add -DC_ABSTRACT_HTTP_DOS_WATT32=ON for Watt-32)
cmake -S . -B build -DCMAKE_SYSTEM_NAME=DOS
```

---

## 8. WebSockets & Server-Sent Events (SSE)

Both `C_ABSTRACT_HTTP_ENABLE_WEBSOCKETS` and `C_ABSTRACT_HTTP_ENABLE_SSE` default to `ON` in CMake.

### WebSockets (`http_ws.h`)

`http_ws.h` supports `ws://`, `wss://`, `http://`, and `https://` endpoints via blocking read loops (`c_abstract_http_ws_sync_read_loop`), full-duplex non-blocking upgraded sockets on `client->loop` (`c_abstract_http_ws_async_connect` / `c_abstract_http_ws_send_async`), chunk-stream registration (`c_abstract_http_ws_async_register`), and custom `wss://` TLS hooks (`c_abstract_http_ws_set_tls_hooks`):

```c
/* clang-format off */
#include <stdio.h>
#include <c_abstract_http/c_abstract_http.h>
#include <c_abstract_http/win_compat_sym.h>
/* clang-format on */

NO_DISCARD static c_abstract_http_error_t
on_ws_msg(const struct c_abstract_http_ws_event *ev, void *user_data) {
  if (user_data) {
  }
  printf("Received WS frame opcode=%d (%" SIZE_T_FMT " bytes)\n",
         (int)ev->opcode, ev->payload_len);
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t on_ws_err(int error_code,
                                                    void *user_data) {
  if (user_data) {
  }
  fprintf(stderr, "WS error: %d\n", error_code);
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t on_ws_closed(int status_code,
                                                       void *user_data) {
  if (user_data) {
  }
  printf("WS closed with status %d\n", status_code);
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t run_ws_session(struct HttpClient *client) {
  struct HttpRequest req;
  struct c_abstract_http_ws_config cfg;
  c_abstract_http_error_t rc;
  c_abstract_http_error_t free_rc;

  rc = http_request_init(&req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  rc = c_abstract_http_strdup("wss://echo.example.com/ws", &req.url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free_rc = http_request_free(&req);
    return free_rc != C_ABSTRACT_HTTP_SUCCESS ? free_rc : rc;
  }

  cfg.custom_headers = NULL;
  cfg.subprotocols = "chat";
  cfg.masking_preference = 1;

  rc = c_abstract_http_ws_init(&req, &cfg);
  if (rc == C_ABSTRACT_HTTP_SUCCESS) {
    rc = c_abstract_http_ws_sync_read_loop(client, &req, on_ws_msg, on_ws_err,
                                           on_ws_closed, NULL, NULL);
    free_rc = c_abstract_http_ws_free(&req);
    if (free_rc != C_ABSTRACT_HTTP_SUCCESS && rc == C_ABSTRACT_HTTP_SUCCESS) {
      rc = free_rc;
    }
  }

  free_rc = http_request_free(&req);
  return rc != C_ABSTRACT_HTTP_SUCCESS ? rc : free_rc;
}
```

### Server-Sent Events (`http_sse.h`)

```c
/* clang-format off */
#include <stdio.h>
#include <c_abstract_http/c_abstract_http.h>
/* clang-format on */

NO_DISCARD static c_abstract_http_error_t
on_sse_ev(const struct c_abstract_http_sse_event *ev, void *user_data) {
  if (user_data) {
  }
  printf("Event [%s]: %.*s\n", ev->event ? ev->event : "message",
         (int)ev->data_len, ev->data ? ev->data : "");
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t on_sse_err(int error_code,
                                                     void *user_data) {
  if (user_data) {
  }
  fprintf(stderr, "SSE error: %d\n", error_code);
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t on_sse_closed(void *user_data) {
  if (user_data) {
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t run_sse_stream(struct HttpClient *client) {
  struct HttpRequest req;
  struct c_abstract_http_sse_config cfg;
  c_abstract_http_error_t rc;
  c_abstract_http_error_t free_rc;

  rc = http_request_init(&req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  rc = c_abstract_http_strdup("https://sse.example.com/events", &req.url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free_rc = http_request_free(&req);
    return free_rc != C_ABSTRACT_HTTP_SUCCESS ? free_rc : rc;
  }

  cfg.last_event_id = NULL;
  cfg.retry_timeout_ms = 3000;

  rc = c_abstract_http_sse_init(&req, &cfg);
  if (rc == C_ABSTRACT_HTTP_SUCCESS) {
    rc = c_abstract_http_sse_sync_read_loop(client, &req, on_sse_ev, on_sse_err,
                                            on_sse_closed, NULL, NULL);
    free_rc = c_abstract_http_sse_free(&req);
    if (free_rc != C_ABSTRACT_HTTP_SUCCESS && rc == C_ABSTRACT_HTTP_SUCCESS) {
      rc = free_rc;
    }
  }

  free_rc = http_request_free(&req);
  return rc != C_ABSTRACT_HTTP_SUCCESS ? rc : free_rc;
}
```

---

## 9. Multipart Form-Data Uploads

Use `http_request_add_part` and optional `http_request_add_part_header_last` to attach RFC 7578 `multipart/form-data` parts. `http_client_send` automatically flattens `req.parts` into `req.body` and sets the boundary `Content-Type` header (or call `http_request_flatten_parts(&req)` manually when invoking low-level `client->send` directly):

```c
/* clang-format off */
#include <stdlib.h>
#include <string.h>
#include <c_abstract_http/c_abstract_http.h>
/* clang-format on */

NO_DISCARD c_abstract_http_error_t upload_multipart(struct HttpClient *client) {
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  const char *meta_json = "{\"title\":\"report\"}";
  const char *csv_bytes = "id,score\n1,99\n";
  c_abstract_http_error_t rc;
  c_abstract_http_error_t free_rc;

  rc = http_request_init(&req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  req.method = HTTP_POST;
  rc = c_abstract_http_strdup("https://api.example.com/upload", &req.url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free_rc = http_request_free(&req);
    return free_rc != C_ABSTRACT_HTTP_SUCCESS ? free_rc : rc;
  }

  rc = http_request_add_part(&req, "metadata", NULL, "application/json",
                             meta_json, strlen(meta_json));
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free_rc = http_request_free(&req);
    return free_rc != C_ABSTRACT_HTTP_SUCCESS ? free_rc : rc;
  }

  rc = http_request_add_part(&req, "attachment", "scores.csv", "text/csv",
                             csv_bytes, strlen(csv_bytes));
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free_rc = http_request_free(&req);
    return free_rc != C_ABSTRACT_HTTP_SUCCESS ? free_rc : rc;
  }

  rc = http_request_add_part_header_last(&req, "X-Part-Source", "cli");
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free_rc = http_request_free(&req);
    return free_rc != C_ABSTRACT_HTTP_SUCCESS ? free_rc : rc;
  }

  rc = http_client_send(client, &req, &res);
  if (rc == C_ABSTRACT_HTTP_SUCCESS && res != NULL) {
    free_rc = http_response_free(res);
    free(res);
    if (free_rc != C_ABSTRACT_HTTP_SUCCESS) {
      rc = free_rc;
    }
  }

  free_rc = http_request_free(&req);
  return rc != C_ABSTRACT_HTTP_SUCCESS ? rc : free_rc;
}
```

---

## 10. Advanced Concurrency (Thread Pool & External Event Loop)

### Cross-Platform Thread Pool (`thread_pool.h`)

Task callbacks match `abstract_http_thread_task_cb` and return `c_abstract_http_error_t`:

```c
/* clang-format off */
#include <stdio.h>
#include <c_abstract_http/c_abstract_http.h>
/* clang-format on */

NO_DISCARD static c_abstract_http_error_t worker_task(void *arg) {
  const char *job_name = (const char *)arg;
  printf("Executing job: %s\n", job_name);
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t run_pool_jobs(void) {
  struct AbstractHttpThreadPool *pool = NULL;
  char job1[] = "sync-catalog";
  char job2[] = "flush-metrics";
  c_abstract_http_error_t rc;
  c_abstract_http_error_t free_rc;

  rc = abstract_http_thread_pool_init(&pool, 4);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  rc = abstract_http_thread_pool_push(pool, worker_task, job1);
  if (rc == C_ABSTRACT_HTTP_SUCCESS) {
    rc = abstract_http_thread_pool_push(pool, worker_task, job2);
  }

  free_rc = abstract_http_thread_pool_free(pool);
  return rc != C_ABSTRACT_HTTP_SUCCESS ? rc : free_rc;
}
```

### External Event Loop Proxy (`event_loop.h`)

All hook callbacks in `struct HttpLoopHooks` return `c_abstract_http_error_t`:

```c
/* clang-format off */
#include <string.h>
#include <c_abstract_http/c_abstract_http.h>
/* clang-format on */

NO_DISCARD static c_abstract_http_error_t
custom_add_fd(void *ctx, int fd, int events, http_loop_cb cb, void *user_data) {
  if (ctx || fd || events || cb || user_data) {
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t custom_mod_fd(void *ctx, int fd,
                                                        int events) {
  if (ctx || fd || events) {
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t custom_remove_fd(void *ctx, int fd) {
  if (ctx || fd) {
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
custom_add_timer(void *ctx, long timeout_ms, http_timer_cb cb, void *user_data,
                 int *out_timer_id) {
  if (ctx || timeout_ms || cb || user_data) {
  }
  if (out_timer_id) {
    *out_timer_id = 1;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t custom_cancel_timer(void *ctx,
                                                              int timer_id) {
  if (ctx || timer_id) {
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t custom_wakeup(void *ctx) {
  if (ctx) {
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t attach_external_loop(void *host_reactor) {
  struct ModalityEventLoop *loop = NULL;
  struct HttpLoopHooks hooks;
  c_abstract_http_error_t rc;

  memset(&hooks, 0, sizeof(hooks));
  hooks.external_context = host_reactor;
  hooks.add_fd = custom_add_fd;
  hooks.mod_fd = custom_mod_fd;
  hooks.remove_fd = custom_remove_fd;
  hooks.add_timer = custom_add_timer;
  hooks.cancel_timer = custom_cancel_timer;
  hooks.wakeup = custom_wakeup;

  rc = http_loop_init_external(&loop, &hooks);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  return http_loop_free(loop);
}
```

---

## 11. `c-fs` Filesystem Helpers: Multipart File Uploads, Atomic Downloads & Cookie Persistence

`http_fs.h` (included automatically by `<c_abstract_http/c_abstract_http.h>`) provides cross-platform UTF-8 file helpers backed by `c-fs`, including disk-backed multipart attachments (`http_request_add_part_file`), parent-directory-creating atomic downloads (`http_response_save_to_file_ex`), Netscape cookie-jar persistence (`http_cookie_jar_save_file`, `http_cookie_jar_load_file`), and TLS certificate/key path validation (`http_config_validate_tls_paths`):

```c
/* clang-format off */
#include <stdlib.h>
#include <c_abstract_http/c_abstract_http.h>
/* clang-format on */

NO_DISCARD c_abstract_http_error_t
upload_and_persist_cookies(struct HttpClient *client,
                           struct HttpCookieJar *jar) {
  struct HttpRequest req;
  struct HttpResponse *res = NULL;
  c_abstract_http_error_t rc;
  c_abstract_http_error_t free_rc;

  rc = http_request_init(&req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  req.method = HTTP_POST;
  rc = c_abstract_http_strdup("https://example.com/upload", &req.url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  /* Automatically extracts basename ("report.json") and MIME ("application/json") */
  rc = http_request_add_part_file(&req, "document", "uploads/report.json",
                                  NULL, NULL);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  rc = http_client_send(client, &req, &res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  /* Atomically save response body, creating missing parent directories */
  rc = http_response_save_to_file_ex(res, "downloads/out/reply.json", 1, 1);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  /* Persist cookie jar atomically in Netscape cookie format */
  rc = http_cookie_jar_save_file(jar, "state/cookies.txt", 1, 1);

cleanup:
  if (res) {
    free_rc = http_response_free(res);
    free(res);
    if (rc == C_ABSTRACT_HTTP_SUCCESS && free_rc != C_ABSTRACT_HTTP_SUCCESS) {
      rc = free_rc;
    }
  }
  free_rc = http_request_free(&req);
  if (rc == C_ABSTRACT_HTTP_SUCCESS && free_rc != C_ABSTRACT_HTTP_SUCCESS) {
    rc = free_rc;
  }
  return rc;
}
```
