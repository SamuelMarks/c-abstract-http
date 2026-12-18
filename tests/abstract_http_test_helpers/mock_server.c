#ifndef _DEFAULT_SOURCE
/** @brief Enable default BSD/POSIX definitions on glibc */
#define _DEFAULT_SOURCE 1
#endif
#ifdef __APPLE__
#ifndef _DARWIN_C_SOURCE
/** @brief Enable Darwin BSD socket/select extensions */
#define _DARWIN_C_SOURCE 1
#endif
#endif
#ifndef _XOPEN_SOURCE
/** @brief Enable X/Open 500 `usleep` and socket declarations */
#define _XOPEN_SOURCE 500
#endif

/**
 * @file mock_server.c
 * @brief Implementation of the Mock Server using platform-specific
 * threading/sockets.
 *
 * Bridges C89 limitations by using `pthread` on POSIX and `Windows Threads` on
 * Win32. Implements a simple accept-recv-send loop.
 *
 * @author Samuel Marks
 */

/* clang-format off */
#undef recv
#undef select

#include "mock_server.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../mock_alloc.h"

/** @brief Route getsockname through mock wrapper for fault-injection tests */
#define getsockname c_abstract_http_mock_getsockname

/** @brief Fault-injection flag forcing condition-variable wait failure */
int g_mock_server_cond_wait_fail = 0;

/* --- Platform Specifics --- */

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
/** @brief Exclude rarely-used Windows declarations */
#define WIN32_LEAN_AND_MEAN
#endif

#include <process.h>
/* winsock2.h must precede windef.h to prevent conflicts */
#include <winsock2.h>

#include <ws2tcpip.h>

/* windef.h must precede winbase.h */
#include <c_abstract_http/win_compat_sym.h>
#include <windef.h>

#include <winbase.h>
#else /* POSIX */

#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/select.h>
#include <sys/socket.h>
#if !defined(_MSC_VER)
#include <unistd.h>
#endif
#endif

#undef recv
#undef select
/* clang-format on */

#if defined(_WIN32)

/** @brief Platform socket descriptor type */
typedef SOCKET socket_t;
/** @brief Platform thread handle type */
typedef HANDLE thread_t;
/** @brief Platform mutex primitive type */
typedef CRITICAL_SECTION mutex_t;
#if (defined(_MSC_VER) && _MSC_VER < 1600) ||                                  \
    (defined(_WIN32_WINNT) && _WIN32_WINNT < 0x0600)
/** @brief Legacy Win32 event handle condition type */
typedef HANDLE cond_t;
#else
/** @brief Native Win32 condition variable type */
typedef CONDITION_VARIABLE cond_t;
#endif

/** @brief Invalid socket sentinel */
#define INVALID_SOCK INVALID_SOCKET
/** @brief Socket error sentinel */
#define SOCK_ERROR SOCKET_ERROR
/** @brief Platform thread start routine return convention */
#define THREAD_FUNC_RETURN unsigned __stdcall
/** @brief Platform thread start routine parameter type */
#define THREAD_FUNC_ARG void *
/** @brief Platform thread return value typedef */
typedef unsigned thread_ret_t;

/**
 * @brief Sleep for `ms` milliseconds.
 * @param ms Duration in milliseconds.
 */
static void sleep_ms(int ms) { Sleep((DWORD)ms); }

/**
 * @brief Initialize a mutex primitive.
 * @param m Mutex pointer.
 */
static void mutex_init(mutex_t *m) { InitializeCriticalSection(m); }
/**
 * @brief Destroy a mutex primitive.
 * @param m Mutex pointer.
 */
static void mutex_destroy(mutex_t *m) { DeleteCriticalSection(m); }
/**
 * @brief Acquire a mutex lock.
 * @param m Mutex pointer.
 */
static void mutex_lock(mutex_t *m) { EnterCriticalSection(m); }
/**
 * @brief Release a mutex lock.
 * @param m Mutex pointer.
 */
static void mutex_unlock(mutex_t *m) { LeaveCriticalSection(m); }

#if (defined(_MSC_VER) && _MSC_VER < 1600) ||                                  \
    (defined(_WIN32_WINNT) && _WIN32_WINNT < 0x0600)
/**
 * @brief Initialize a condition event handle.
 * @param c Condition handle pointer.
 */
static void cond_init(HANDLE *c) { *c = CreateEvent(NULL, FALSE, FALSE, NULL); }
/**
 * @brief Signal a condition event handle.
 * @param c Condition handle pointer.
 */
static void cond_signal(HANDLE *c) { SetEvent(*c); }
/**
 * @brief Wait on a condition event handle while releasing `m`.
 * @param c Condition handle pointer.
 * @param m Associated mutex pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS on wake, or error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t cond_wait(HANDLE *c, mutex_t *m) {
  if (g_mock_server_cond_wait_fail)
    return C_ABSTRACT_HTTP_ERR_IO;
  LeaveCriticalSection(m);
  WaitForSingleObject(*c, 5000);
  EnterCriticalSection(m);
  return C_ABSTRACT_HTTP_SUCCESS;
}
#else
/**
 * @brief Initialize a Win32 condition variable.
 * @param c Condition variable pointer.
 */
static void cond_init(cond_t *c) { InitializeConditionVariable(c); }
/**
 * @brief Wake one waiter on a Win32 condition variable.
 * @param c Condition variable pointer.
 */
static void cond_signal(cond_t *c) { WakeConditionVariable(c); }
/**
 * @brief Wait on a Win32 condition variable with `m` locked.
 * @param c Condition variable pointer.
 * @param m Associated critical section pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS on wake, or error enum on timeout/failure.
 */
NO_DISCARD static c_abstract_http_error_t cond_wait(cond_t *c, mutex_t *m) {
  if (g_mock_server_cond_wait_fail)
    return C_ABSTRACT_HTTP_ERR_IO;
  return SleepConditionVariableCS(c, m, 5000) ? C_ABSTRACT_HTTP_SUCCESS
                                              : C_ABSTRACT_HTTP_ERR_TIMEOUT;
}
#endif

/**
 * @brief Close a platform socket descriptor.
 * @param s Socket descriptor.
 */
static void close_socket(socket_t s) { closesocket(s); }

/**
 * @brief Initialize platform networking subsystem.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, or error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t platform_init(void) {
  WSADATA wsa;
  return WSAStartup(MAKEWORD(2, 2), &wsa) == 0 ? C_ABSTRACT_HTTP_SUCCESS
                                               : C_ABSTRACT_HTTP_ERR_IO;
}
/** @brief Tear down platform networking subsystem. */
static void platform_cleanup(void) { WSACleanup(); }

#else /* POSIX */

/** @brief Platform socket descriptor type */
typedef int socket_t;
/** @brief Platform thread handle type */
typedef pthread_t thread_t;
/** @brief Platform mutex primitive type */
typedef pthread_mutex_t mutex_t;
/** @brief Platform condition variable type */
typedef pthread_cond_t cond_t;

/** @brief Invalid socket sentinel */
#define INVALID_SOCK (-1)
/** @brief Socket error sentinel */
#define SOCK_ERROR (-1)
/** @brief Platform thread start routine return convention */
#define THREAD_FUNC_RETURN void *
/** @brief Platform thread start routine parameter type */
#define THREAD_FUNC_ARG void *
/** @brief Platform thread return value typedef */
typedef void *thread_ret_t;

/**
 * @brief Sleep for `ms` milliseconds.
 * @param ms Duration in milliseconds.
 */
static void sleep_ms(int ms) { usleep((unsigned int)(ms * 1000)); }

/**
 * @brief Initialize a POSIX mutex.
 * @param m Mutex pointer.
 */
static void mutex_init(mutex_t *m) { pthread_mutex_init(m, NULL); }
/**
 * @brief Destroy a POSIX mutex.
 * @param m Mutex pointer.
 */
static void mutex_destroy(mutex_t *m) { pthread_mutex_destroy(m); }
/**
 * @brief Acquire a POSIX mutex lock.
 * @param m Mutex pointer.
 */
static void mutex_lock(mutex_t *m) { pthread_mutex_lock(m); }
/**
 * @brief Release a POSIX mutex lock.
 * @param m Mutex pointer.
 */
static void mutex_unlock(mutex_t *m) { pthread_mutex_unlock(m); }

/**
 * @brief Initialize a POSIX condition variable.
 * @param c Condition variable pointer.
 */
static void cond_init(cond_t *c) { pthread_cond_init(c, NULL); }
/**
 * @brief Signal one waiter on a POSIX condition variable.
 * @param c Condition variable pointer.
 */
static void cond_signal(cond_t *c) { pthread_cond_signal(c); }

/**
 * @brief Wait on a POSIX condition variable with `m` locked.
 * @param c Condition variable pointer.
 * @param m Associated mutex pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS on wake, or error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t cond_wait(cond_t *c, mutex_t *m) {
  if (g_mock_server_cond_wait_fail)
    return C_ABSTRACT_HTTP_ERR_IO;
  return pthread_cond_wait(c, m) == 0 ? C_ABSTRACT_HTTP_SUCCESS
                                      : C_ABSTRACT_HTTP_ERR_IO;
}

/**
 * @brief Close a POSIX socket descriptor.
 * @param s Socket descriptor.
 */
static void close_socket(socket_t s) { close(s); }

/**
 * @brief Initialize platform networking subsystem (no-op on POSIX).
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t platform_init(void) {
  return C_ABSTRACT_HTTP_SUCCESS;
}
/** @brief Tear down platform networking subsystem (no-op on POSIX). */
static void platform_cleanup(void) {}

#endif

/* --- Internal Structure --- */

/** @brief Internal mock server state container */
struct MockServer_ {
  socket_t server_fd;   /**< Listening socket */
  int port;             /**< Bound port */
  volatile int running; /**< Loop flag */

  thread_t thread; /**< Thread handle */

  /* Request capture */
  char *captured_request; /**< Buffer for received data */
  size_t captured_len;    /**< Length */

  /* Sync */
  /** @brief Synchronization mutex protecting request capture */
  mutex_t lock;
  /** @brief Condition signaled when a request is captured */
  cond_t cond_req_ready;
  /** @brief Non-zero when `captured_request` holds an unconsumed request */
  int has_request;

  int init_success; /**< Flag for lazy winsock init tracking */
};

/* --- Thread Routine --- */

/**
 * @brief Warning-safe helper adding `fd` to an `fd_set`.
 * @param fd Socket descriptor to add.
 * @param set Destination `fd_set`.
 */
static void mock_server_fd_set(socket_t fd, fd_set *set) {
#if defined(_WIN32)
  u_int i;
  for (i = 0; i < set->fd_count; ++i) {
    if (set->fd_array[i] == fd) {
      return;
    }
  }
  if (set->fd_count < FD_SETSIZE) {
    set->fd_array[set->fd_count++] = fd;
  }
#else
  if (fd >= 0 && fd < (int)FD_SETSIZE) {
    FD_SET((size_t)fd, set);
  }
#endif
}

/**
 * @brief Wait up to `timeout_ms` for `fd` to become readable via `select()`.
 * @param fd Socket descriptor to poll.
 * @param timeout_ms Timeout in milliseconds.
 * @return Positive if readable, 0 on timeout, negative on error.
 */
static int math_mock_server_wait_readable(socket_t fd, long timeout_ms) {
  fd_set rfds;
  struct timeval tv;
  FD_ZERO(&rfds);
  mock_server_fd_set(fd, &rfds);
  tv.tv_sec = timeout_ms / 1000L;
  tv.tv_usec = (int)((timeout_ms % 1000L) * 1000L);
#if defined(_WIN32)
  return select(0, &rfds, NULL, NULL, &tv);
#else
  if (fd < 0 || fd >= (int)FD_SETSIZE) {
    return 1;
  }
  return select(fd + 1, &rfds, NULL, NULL, &tv);
#endif
}

/**
 * @brief Case-insensitive ASCII prefix match over a bounded buffer slice.
 * @param s Input buffer slice.
 * @param max_n Maximum readable bytes in `s`.
 * @param lit Null-terminated ASCII prefix literal.
 * @return Non-zero if `s` starts with `lit` case-insensitively, 0 otherwise.
 */
static int math_mock_server_ci_prefix(const char *s, size_t max_n,
                                      const char *lit) {
  size_t i;
  for (i = 0; lit[i] != '\0'; ++i) {
    unsigned char a;
    unsigned char b;
    if (i >= max_n) {
      return 0;
    }
    a = (unsigned char)s[i];
    b = (unsigned char)lit[i];
    if (a >= 'A' && a <= 'Z') {
      a = (unsigned char)(a + ('a' - 'A'));
    }
    if (b >= 'A' && b <= 'Z') {
      b = (unsigned char)(b + ('a' - 'A'));
    }
    if (a != b) {
      return 0;
    }
  }
  return 1;
}

/**
 * @brief Determine whether an accumulated HTTP/1.x request buffer is complete.
 * @param buf Null-terminated request buffer.
 * @param len Number of bytes in `buf`.
 * @return Non-zero when headers and any declared payload have arrived.
 */
static int math_mock_server_req_complete(const char *buf, size_t len) {
  const char *hdr_end;
  const char *line;
  size_t i;
  size_t hdr_len;
  size_t body_got;
  long content_len = -1L;
  int is_chunked = 0;
  int has_method_sp = 0;

  if (len == 0 || buf[0] < 'A' || buf[0] > 'Z') {
    return 1;
  }
  for (i = 1; i < len && i < 16U; ++i) {
    if (buf[i] == ' ') {
      has_method_sp = 1;
      break;
    }
    if (buf[i] < 'A' || buf[i] > 'Z') {
      return 1;
    }
  }
  if (!has_method_sp) {
    return len >= 16U ? 1 : 0;
  }

  hdr_end = strstr(buf, "\r\n\r\n");
  if (!hdr_end) {
    return 0;
  }
  hdr_len = (size_t)(hdr_end - buf) + 4U;
  body_got = len - hdr_len;

  line = strstr(buf, "\r\n");
  while (line && line < hdr_end) {
    const char *ls = line + 2;
    const char *le = strstr(ls, "\r\n");
    size_t llen;
    if (!le || le > hdr_end) {
      le = hdr_end;
    }
    llen = (size_t)(le - ls);
    if (math_mock_server_ci_prefix(ls, llen, "content-length:")) {
      const char *v = ls + 15;
      while (v < le && (*v == ' ' || *v == '\t')) {
        ++v;
      }
      content_len = atol(v);
    } else if (math_mock_server_ci_prefix(ls, llen, "transfer-encoding:")) {
      const char *v = ls + 18;
      for (; v + 7 <= le; ++v) {
        if (math_mock_server_ci_prefix(v, (size_t)(le - v), "chunked")) {
          is_chunked = 1;
          break;
        }
      }
    }
    line = le;
  }

  if (is_chunked) {
    return strstr(buf + hdr_len, "0\r\n\r\n") != NULL ? 1 : 0;
  }
  if (content_len > 0L) {
    return body_got >= (size_t)content_len ? 1 : 0;
  }
  return 1;
}

/**
 * @brief Background accept/read/respond worker thread entry point.
 * @param arg Pointer to `struct MockServer_`.
 * @return Thread exit code (`0` / `NULL`).
 */
static THREAD_FUNC_RETURN math_server_thread_func(THREAD_FUNC_ARG arg) {
  struct MockServer_ *s = (struct MockServer_ *)arg;
  const char *response = "HTTP/1.1 200 OK\r\n"
                         "Content-Type: text/plain\r\n"
                         "Content-Length: 2\r\n"
                         "Connection: close\r\n"
                         "\r\n"
                         "OK";

  while (s->running) {
    socket_t client_fd;
    struct sockaddr_in client_addr;
    size_t total_read = 0U;
#if defined(_WIN32)
    int addr_len = sizeof(client_addr);
#else
    socklen_t addr_len = sizeof(client_addr);
#endif

    /* Blocking Accept */
    client_fd =
        accept(s->server_fd, (struct sockaddr *)&client_addr, &addr_len);

    if (client_fd == INVALID_SOCK) {
      /* If stopped, this failure is expected */
      if (!s->running)
        break;
      /* Temporary error or real error, just retry or sleep */
      sleep_ms(10);
      continue;
    }

    /* Read Request */
    {
      char buffer[4096];
      while (total_read < sizeof(buffer) - 1U) {
        int bytes_read;
        if (math_mock_server_wait_readable(client_fd, 250L) <= 0) {
          break;
        }
#if defined(_WIN32)
        bytes_read = (int)recv(client_fd, buffer + total_read,
                               (int)(sizeof(buffer) - 1U - total_read), 0);
#else
        bytes_read = (int)recv(client_fd, buffer + total_read,
                               sizeof(buffer) - 1U - total_read, 0);
#endif
        if (bytes_read <= 0) {
          break;
        }
        total_read += (size_t)bytes_read;
        buffer[total_read] = '\0';
        if (math_mock_server_req_complete(buffer, total_read)) {
          break;
        }
      }
      if (total_read > 0U) {
        buffer[total_read] = '\0';

        mutex_lock(&s->lock);
        if (s->captured_request)
          free(s->captured_request);
        s->captured_request = (char *)malloc(total_read + 1U);
        if (s->captured_request) {
          memcpy(s->captured_request, buffer, total_read + 1U);
          s->captured_len = total_read;
          s->has_request = 1;
          cond_signal(&s->cond_req_ready);
        }
        mutex_unlock(&s->lock);
      }
    }

    if (total_read == 0U) {
      close_socket(client_fd);
      continue;
    }

    /* Send Response */
#ifdef MSG_NOSIGNAL
    send(client_fd, response, (size_t)strlen(response), MSG_NOSIGNAL);
#else
#if defined(_WIN32)
    send(client_fd, response, (int)strlen(response), 0);
#else
    send(client_fd, response, (size_t)strlen(response), 0);
#endif
#endif

#if defined(_WIN32)
    shutdown(client_fd, SD_SEND);
#else
    shutdown(client_fd, SHUT_WR);
#endif
    {
      char drain_buf[512];
      while (s->running && math_mock_server_wait_readable(client_fd, 25L) > 0) {
        int dr;
#if defined(_WIN32)
        dr = (int)recv(client_fd, drain_buf, (int)sizeof(drain_buf), 0);
#else
        dr = (int)recv(client_fd, drain_buf, sizeof(drain_buf), 0);
#endif
        if (dr <= 0) {
          break;
        }
      }
    }
    close_socket(client_fd);
  }

  return 0;
}

/* --- Wrapper API --- */

NO_DISCARD c_abstract_http_error_t mock_server_init(MockServerPtr *out) {
  struct MockServer_ *s;
  c_abstract_http_error_t rc;

  rc = platform_init();
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    if (out)
      *out = NULL;
    return rc;
  }

  s = (struct MockServer_ *)calloc(1, sizeof(struct MockServer_));
  if (!s) {
    platform_cleanup();
    if (out)
      *out = NULL;
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  s->server_fd = INVALID_SOCK;
  s->running = 0;
  s->init_success = 1;

  mutex_init(&s->lock);
  cond_init(&s->cond_req_ready);

  if (out) {
    *out = s;
  } else {
    return mock_server_destroy((MockServerPtr)s);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Convert a 16-bit network-byte-order integer to host byte order.
 * @param netshort 16-bit network-order port integer.
 * @return Host-byte-order 16-bit integer.
 */
static unsigned short math_portable_ntohs(unsigned short netshort) {
  const unsigned char *b = (const unsigned char *)&netshort;
  return (unsigned short)(((unsigned short)b[0] << 8) | (unsigned short)b[1]);
}

NO_DISCARD c_abstract_http_error_t mock_server_destroy(MockServerPtr server) {
  if (!server)
    return C_ABSTRACT_HTTP_SUCCESS;

  /* Stop thread if running */
  if (server->running) {
    server->running = 0;
    /* Connect to loopback to unblock accept() */
    if (server->port > 0) {
      socket_t trigger_fd = socket(AF_INET, SOCK_STREAM, 0);
      if (trigger_fd != INVALID_SOCK) {
        struct sockaddr_in sa;
        memset(&sa, 0, sizeof(sa));
        sa.sin_family = AF_INET;
        sa.sin_port = math_portable_ntohs((unsigned short)server->port);
        sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        connect(trigger_fd, (struct sockaddr *)&sa, sizeof(sa));
        close_socket(trigger_fd);
      }
    }
    /* Force accept to unblock by shutting down and closing socket */
    if (server->server_fd != INVALID_SOCK) {
#if defined(_WIN32)
      shutdown(server->server_fd, SD_BOTH);
#else
      shutdown(server->server_fd, SHUT_RDWR);
#endif
      close_socket(server->server_fd);
      server->server_fd = INVALID_SOCK;
    }

#if defined(_WIN32)
    WaitForSingleObject(server->thread, 5000);
    CloseHandle(server->thread);
#else
    pthread_join(server->thread, NULL);
#endif
  }

  if (server->server_fd != INVALID_SOCK) {
    close_socket(server->server_fd);
  }

  mutex_destroy(&server->lock);
  /* cond_destroy not strictly needed in simple pthread wrapper or windows CV */

  if (server->captured_request) {
    free(server->captured_request);
    server->captured_request = NULL;
  }

  free(server);
  platform_cleanup();

  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t mock_server_start(MockServerPtr server) {
  struct sockaddr_in addr;
#if defined(_WIN32)
  int addr_len = sizeof(addr);
#else
  socklen_t addr_len = sizeof(addr);
#endif

  if (!server || server->running)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  server->server_fd = socket(AF_INET, SOCK_STREAM, 0);
  if (server->server_fd == INVALID_SOCK)
    return C_ABSTRACT_HTTP_ERR_IO;

  {
    int opt = 1;
    setsockopt(server->server_fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt,
               sizeof(opt));
  }

  /* Bind to loopback, port 0 (ephemeral) */
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = 0;

  if (bind(server->server_fd, (struct sockaddr *)&addr, sizeof(addr)) ==
      SOCK_ERROR) {
    goto cleanup;
  }

  /* Listen */
  if (listen(server->server_fd, SOMAXCONN) == SOCK_ERROR) {
    goto cleanup;
  }

  /* Retrieve assigned port */
  if (getsockname(server->server_fd, (struct sockaddr *)&addr, &addr_len) ==
      SOCK_ERROR) {
    goto cleanup;
  }
  server->port = math_portable_ntohs(addr.sin_port);

  /* Launch Thread */
  server->running = 1;

#if defined(_WIN32)
  {
    size_t th_handle = (size_t)_beginthreadex(NULL, 0, math_server_thread_func,
                                              server, 0, NULL);
    server->thread = (HANDLE)th_handle;
  }
  if (server->thread == 0) {
    goto cleanup;
  }
  sleep_ms(50);
#else
  if (pthread_create(&server->thread, NULL, math_server_thread_func, server) !=
      0) {
    goto cleanup;
  }
  sleep_ms(10);
#endif

  return C_ABSTRACT_HTTP_SUCCESS;

cleanup:
  server->running = 0;
  server->port = 0;
  if (server->server_fd != INVALID_SOCK) {
    close_socket(server->server_fd);
    server->server_fd = INVALID_SOCK;
  }
  return C_ABSTRACT_HTTP_ERR_IO;
}

int math_mock_server_get_port(MockServerPtr server) {
  return server ? server->port : 0;
}

NO_DISCARD c_abstract_http_error_t mock_server_wait_for_request(
    MockServerPtr server, struct MockServerRequest *out_req) {
  if (!server || !out_req)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  mutex_lock(&server->lock);
  while (!server->has_request && server->running) {
    c_abstract_http_error_t cw_rc;
    cw_rc = cond_wait(&server->cond_req_ready, &server->lock);
    if (cw_rc != C_ABSTRACT_HTTP_SUCCESS) {
      mutex_unlock(&server->lock);
      return C_ABSTRACT_HTTP_ERR_IO;
    }
  }

  if (server->has_request && server->captured_request) {
    /* Copy data out */
    {
      size_t len = strlen(server->captured_request);
      out_req->raw_header = (char *)malloc(len + 1);
      if (out_req->raw_header) {
        memcpy(out_req->raw_header, server->captured_request, len + 1);
      }
    }
    out_req->header_len = server->captured_len;

    /* Consume it */
    free(server->captured_request);
    server->captured_request = NULL;
    server->has_request = 0;

    mutex_unlock(&server->lock);
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  mutex_unlock(&server->lock);
  return C_ABSTRACT_HTTP_ERR_IO;
}

NO_DISCARD c_abstract_http_error_t
mock_server_request_cleanup(struct MockServerRequest *req) {
  if (req && req->raw_header) {
    free(req->raw_header);
    req->raw_header = NULL;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t abstract_http_mock_server_force_request(
    MockServerPtr server, const char *data) {
  if (server) {
    server->has_request = 1;
    if (server->captured_request) {
      free(server->captured_request);
      server->captured_request = NULL;
    }
    if (data) {
      server->captured_len = strlen(data);
      server->captured_request = (char *)malloc(server->captured_len + 1);
      if (server->captured_request) {
        memcpy(server->captured_request, data, server->captured_len + 1);
      }
    } else {
      server->captured_len = 0;
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
abstract_http_mock_server_has_request(MockServerPtr server, int *out_has) {
  if (out_has) {
    *out_has = server ? server->has_request : 0;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
abstract_http_mock_server_clear_request(MockServerPtr server) {
  if (server) {
    if (server->captured_request) {
      free(server->captured_request);
      server->captured_request = NULL;
    }
    server->has_request = 0;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
abstract_http_mock_server_force_fd(MockServerPtr server, int fd) {
  if (server) {
    server->server_fd = (socket_t)fd;
    server->running = 0;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
abstract_http_mock_server_signal_ready(MockServerPtr server) {
  if (server) {
    mutex_lock(&server->lock);
    cond_signal(&server->cond_req_ready);
    mutex_unlock(&server->lock);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
abstract_http_mock_server_run_thread_once(MockServerPtr server) {
  if (server) {
    server->running = 0;
    math_server_thread_func(server);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
abstract_http_mock_server_force_running(MockServerPtr server, int running) {
  if (server) {
    server->running = running;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
abstract_http_mock_server_force_port(MockServerPtr server, int port) {
  if (server) {
    server->port = port;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
