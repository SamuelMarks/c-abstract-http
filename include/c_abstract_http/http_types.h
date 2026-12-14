/**
 * @file http_types.h
 * @brief Abstract Network Interface (ANI) definitions.
 *
 * Defines core structures for HTTP communication, configuration (retries),
 * and Multipart/Form-Data support.
 *
 * @author Samuel Marks
 */

#ifndef C_ABSTRACT_HTTP_HTTP_TYPES_H
#define C_ABSTRACT_HTTP_HTTP_TYPES_H

/* clang-format off */
#include <errno.h>
#include <stddef.h>
#include <stdio.h>

#if defined(_MSC_VER) && (_MSC_VER < 1600)
/** @brief 64-bit signed integer for legacy MSVC */
typedef __int64 abstract_http_int64_t;
/** @brief 64-bit unsigned integer for legacy MSVC */
typedef unsigned __int64 abstract_http_uint64_t;
/** @brief 8-bit signed integer for legacy MSVC */
typedef signed char int8_t;
/** @brief 8-bit unsigned integer for legacy MSVC */
typedef unsigned char uint8_t;
/** @brief 16-bit signed integer for legacy MSVC */
typedef short int16_t;
/** @brief 16-bit unsigned integer for legacy MSVC */
typedef unsigned short uint16_t;
/** @brief 32-bit signed integer for legacy MSVC */
typedef int int32_t;
/** @brief 32-bit unsigned integer for legacy MSVC */
typedef unsigned int uint32_t;
/** @brief 64-bit signed integer for legacy MSVC */
typedef __int64 int64_t;
/** @brief 64-bit unsigned integer for legacy MSVC */
typedef unsigned __int64 uint64_t;
#else
#include <stdint.h>
/** @brief 64-bit signed integer typedef */
typedef int64_t abstract_http_int64_t;
/** @brief 64-bit unsigned integer typedef */
typedef uint64_t abstract_http_uint64_t;
#endif

#include "c_abstract_http/no_discard.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#else
#if !defined(inline)
#if defined(_MSC_VER)
/** @brief C89 inline compatibility macro for MSVC */
#define inline __inline
#elif defined(__GNUC__) || defined(__clang__)
/** @brief C89 inline compatibility macro for GCC/Clang */
#define inline __inline__
#endif
#endif
#if defined(__GNUC__) || defined(__clang__)
#ifndef _Bool
/** @brief C89 boolean compatibility macro */
#define _Bool int
#endif
#ifndef __forceinline
/** @brief Force-inline compatibility macro */
#define __forceinline __inline__
#endif
#endif
#endif /* __cplusplus */

#ifndef ENOTSUP
/** @brief ENOTSUP fallback macro */
#define ENOTSUP EINVAL
#endif

#ifndef ENOSYS
/** @brief ENOSYS fallback macro */
#define ENOSYS EINVAL
#endif

#ifndef ECANCELED
/** @brief ECANCELED fallback macro */
#define ECANCELED EINVAL
#endif

#ifndef ELOOP
/** @brief ELOOP fallback macro */
#define ELOOP 40
#endif

#ifndef ECONNREFUSED
/** @brief ECONNREFUSED fallback macro */
#define ECONNREFUSED 111
#endif

#ifndef EHOSTUNREACH
/** @brief EHOSTUNREACH fallback macro */
#define EHOSTUNREACH 113
#endif

/**
 * @brief Macro to suppress cppcheck warnings about unused mutable pointers.
 * @param x Pointer expression.
 */
#define cah_cppcheck_mut_ptr(x) ((void)(x))

#ifndef C_ABSTRACT_HTTP_NUM_FORMAT
#if (defined(_MSC_VER) && !defined(__INTEL_COMPILER)) ||                       \
    (defined(_WIN32) &&                                                        \
     (!defined(__USE_MINGW_ANSI_STDIO) || !__USE_MINGW_ANSI_STDIO))
/** @brief Portable 64-bit signed integer printf format specifier */
#define C_ABSTRACT_HTTP_NUM_FORMAT "%I64d"
#elif defined(__LP64__) || defined(_LP64)
/** @brief Portable 64-bit signed integer printf format specifier */
#define C_ABSTRACT_HTTP_NUM_FORMAT "%ld"
#elif (defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 199901L)) ||          \
    defined(_WIN64)
/** @brief Portable 64-bit signed integer printf format specifier */
#define C_ABSTRACT_HTTP_NUM_FORMAT "%lld"
#else
/** @brief Portable C89 signed long printf format specifier */
#define C_ABSTRACT_HTTP_NUM_FORMAT "%ld"
#endif
#endif

/** @brief 64-bit signed integer printf format alias */
#define ABSTRACT_HTTP_INT64_FMT C_ABSTRACT_HTTP_NUM_FORMAT

#ifndef C_ABSTRACT_HTTP_API
#if defined(_WIN32) || defined(__CYGWIN__)
#if defined(C_ABSTRACT_HTTP_BUILD_SHARED)
#if defined(c_abstract_http_EXPORTS)
/** @brief Public symbol visibility export macro */
#define C_ABSTRACT_HTTP_API __declspec(dllexport)
#else
/** @brief Public symbol visibility import macro */
#define C_ABSTRACT_HTTP_API __declspec(dllimport)
#endif
#else
/** @brief Public symbol visibility static macro */
#define C_ABSTRACT_HTTP_API
#endif
#elif defined(__GNUC__) && (__GNUC__ >= 4)
/** @brief Public symbol visibility default attribute */
#define C_ABSTRACT_HTTP_API __attribute__((visibility("default")))
#else
/** @brief Public symbol visibility fallback macro */
#define C_ABSTRACT_HTTP_API
#endif
#endif

#if !defined(__DOXYGEN__) && defined(_MSC_VER) && _MSC_VER >= 1700 &&          \
    !defined(__clang__) && (!defined(__cplusplus) || __cplusplus < 201703L) && \
    (!defined(_MSVC_LANG) || _MSVC_LANG < 201703L) &&                          \
    (!defined(__STDC_VERSION__) || __STDC_VERSION__ < 202311L)
/**
 * @brief Error codes returned by abstract HTTP operations.
 */
NO_DISCARD typedef enum NO_DISCARD c_abstract_http_error {
#elif !defined(__DOXYGEN__) &&                                                 \
    (defined(__clang__) ||                                                     \
     (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 202311L) ||             \
     (defined(__cplusplus) && __cplusplus >= 201703L) ||                       \
     (defined(_MSVC_LANG) && _MSVC_LANG >= 201703L))
/**
 * @brief Error codes returned by abstract HTTP operations.
 */
typedef enum NO_DISCARD c_abstract_http_error {
#else
/**
 * @brief Error codes returned by abstract HTTP operations.
 */
typedef enum c_abstract_http_error {
#endif
  C_ABSTRACT_HTTP_SUCCESS = 0,              /**< Operation succeeded */
  C_ABSTRACT_HTTP_ERR_INVAL = -1,           /**< Invalid argument */
  C_ABSTRACT_HTTP_ERR_NOMEM = -2,           /**< Out of memory */
  C_ABSTRACT_HTTP_ERR_IO = -3,              /**< Network or I/O failure */
  C_ABSTRACT_HTTP_ERR_NOTSUP = -4,          /**< Operation not supported */
  C_ABSTRACT_HTTP_ERR_TIMEOUT = -5,         /**< Operation timed out */
  C_ABSTRACT_HTTP_ERR_SYSCALL = -6,         /**< Underlying syscall failed */
  C_ABSTRACT_HTTP_ERR_WS_FRAMING = -1001,   /**< WebSocket framing violation */
  C_ABSTRACT_HTTP_ERR_WS_HANDSHAKE = -1002, /**< WebSocket handshake failed */
  C_ABSTRACT_HTTP_ERR_SSE_PARSE = -1003,    /**< SSE stream parse error */
  C_ABSTRACT_HTTP_ERR_SSE_OOM = -1004,      /**< SSE stream buffer limit hit */
  C_ABSTRACT_HTTP_ERR_WS_CLOSED = -1005,    /**< WebSocket closed */
  C_ABSTRACT_HTTP_ERR_ACCES = EACCES,       /**< Permission/TLS verify denied */
  C_ABSTRACT_HTTP_ERR_EXIST = EEXIST,       /**< Resource already exists */
  C_ABSTRACT_HTTP_ERR_LOOP = ELOOP,         /**< Too many redirects */
  C_ABSTRACT_HTTP_ERR_MSGSIZE = 90,         /**< Message/frame too large */
  C_ABSTRACT_HTTP_ERR_CONNREFUSED = ECONNREFUSED, /**< Connection refused */
  C_ABSTRACT_HTTP_ERR_HOSTUNREACH = EHOSTUNREACH, /**< Host unreachable */
  C_ABSTRACT_HTTP_ERR_CANCELED = ECANCELED /**< Operation canceled by user */
#if !defined(__DOXYGEN__) && defined(__clang__) &&                             \
    (!defined(__cplusplus) || __cplusplus < 201703L) &&                        \
    (!defined(__STDC_VERSION__) || __STDC_VERSION__ < 202311L)
} c_abstract_http_error_t NO_DISCARD;
#elif !defined(__DOXYGEN__) && defined(__clang__)
} c_abstract_http_error_t C_ABSTRACT_HTTP_NO_DISCARD_TYPEDEF;
#else
} c_abstract_http_error_t;
#endif

/** @brief Portable long length modifier */
#define NUM_LONG_FMT "l"

#ifndef c_abstract_http_strdup
/** @brief Portable string duplication function alias */
#define c_abstract_http_strdup c_abstract_http_strdup
#endif
/**
 * @brief Duplicate a NUL-terminated string onto the heap.
 * @param[in] s Input NUL-terminated string.
 * @param[out] out_s Output pointer receiving newly allocated string.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
c_abstract_http_strdup(const char *s, char **out_s);
/**
 * @brief OOM-mockable string duplication helper used in test builds.
 * @param[in] s Input NUL-terminated string.
 * @param[out] out_s Output pointer receiving newly allocated string.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code on failure.
 */
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_mock_strdup(const char *s, char **out_s);

/**
 * @brief HTTP Method verbs.
 */
enum HttpMethod {
  HTTP_GET,     /**< HTTP GET */
  HTTP_POST,    /**< HTTP POST */
  HTTP_PUT,     /**< HTTP PUT */
  HTTP_DELETE,  /**< HTTP DELETE */
  HTTP_PATCH,   /**< HTTP PATCH */
  HTTP_HEAD,    /**< HTTP HEAD */
  HTTP_OPTIONS, /**< HTTP OPTIONS */
  HTTP_TRACE,   /**< HTTP TRACE */
  HTTP_QUERY,   /**< HTTP QUERY (Draft) */
  HTTP_CONNECT  /**< HTTP CONNECT */
};

/**
 * @brief Retry Policy Enum.
 */
enum HttpRetryPolicy {
  HTTP_RETRY_NONE,       /**< No retries (default) */
  HTTP_RETRY_LINEAR,     /**< Fixed delay between retries */
  HTTP_RETRY_EXPONENTIAL /**< Exponential backoff */
};

/**
 * @brief Represents a single HTTP header.
 */
struct HttpHeader {
  char *key;   /**< Header name (allocated) */
  char *value; /**< Header value (allocated) */
};

/**
 * @brief Container for HTTP headers.
 */
struct HttpHeaders {
  struct HttpHeader *headers; /**< Dynamic array of headers */
  size_t count;               /**< Number of headers used */
  size_t capacity;            /**< Current capacity */
};

/**
 * @brief Represents a single part in a Multipart request.
 */
struct HttpPart {
  char *name;         /**< Form field name */
  char *filename;     /**< Filename (optional, implies file upload) */
  char *content_type; /**< Content-Type of the part (e.g. "application/json"),
                         optional */
  struct HttpHeaders headers; /**< Optional per-part headers */
  void *data;                 /**< Pointer to data buffer */
  size_t data_len;            /**< Length of data buffer */
  int owns_data; /**< 1 if data buffer is heap-owned by part, 0 if borrowed */
};

/**
 * @brief Container for Multipart parts.
 */
struct HttpParts {
  struct HttpPart *parts; /**< Dynamic array of parts */
  size_t count;           /**< Number of parts used */
  size_t capacity;        /**< Current capacity */
};

/**
 * @brief Callback function signature for receiving response body chunks.
 * @param user_data User provided context pointer.
 * @param chunk Pointer to the received data chunk.
 * @param len Length of the received data chunk.
 * @return 0 to continue reading, non-zero to abort the request.
 */
typedef NO_DISCARD_FN_PTR
    c_abstract_http_error_t (*http_on_chunk_fn)(void *user_data,
                                                const void *chunk, size_t len);

/**
 * @brief Callback function signature for providing request body chunks
 * (Streaming Uploads).
 * @param user_data User provided context pointer.
 * @param buf Buffer to fill with data.
 * @param buf_len Maximum number of bytes to write to buf.
 * @param out_len Pointer to store the number of bytes actually written. Set to
 * 0 to indicate EOF.
 * @return 0 on success, non-zero to abort the request.
 */
typedef NO_DISCARD_FN_PTR c_abstract_http_error_t (*http_read_chunk_fn)(
    void *user_data, void *buf, size_t buf_len, size_t *out_len);

/**
 * @brief Callback function signature for transfer progress notifications.
 * @param current_bytes Bytes transferred so far.
 * @param total_bytes Total expected bytes (0 if unknown).
 * @param user_data User provided context pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS to continue, or non-zero error code to abort.
 */
typedef NO_DISCARD_FN_PTR c_abstract_http_error_t (*http_on_progress_fn)(
    size_t current_bytes, size_t total_bytes, void *user_data);

/**
 * @brief Represents an outgoing HTTP request.
 */
struct HttpRequest {
  char *url;                  /**< Full destination URL */
  enum HttpMethod method;     /**< HTTP Verb */
  struct HttpHeaders headers; /**< Request headers */
  void *body; /**< Raw body payload (mutually exclusive with parts generally,
                 but flattened parts end up here) */
  size_t body_len;        /**< Length of raw body */
  struct HttpParts parts; /**< Multipart segments (if any) */
  http_on_chunk_fn
      on_chunk; /**< Optional callback for streaming response bodies */
  void *on_chunk_user_data; /**< User data passed to the on_chunk callback */

  http_read_chunk_fn
      read_chunk; /**< Optional callback for streaming request bodies */
  void *read_chunk_user_data; /**< User data for the read_chunk callback */
  size_t expected_body_len;   /**< Expected total upload size (set to 0 for
                                 unknown/chunked) */
  http_on_progress_fn
      on_progress; /**< Optional upload/download progress callback */
  void *on_progress_user_data;      /**< User data passed to on_progress */
  const volatile int *cancel_token; /**< Optional cooperative cancellation flag
                                       (non-zero aborts) */
  void *ws_ctx;                     /**< Opaque WebSocket stream context */
  void *sse_ctx;                    /**< Opaque Server-Sent Events context */
};

/**
 * @brief Represents an incoming HTTP response.
 */
struct HttpResponse {
  int status_code;            /**< HTTP Status Code (e.g. 200, 404) */
  struct HttpHeaders headers; /**< Response Headers */
  void *body;                 /**< Response Body Payload */
  size_t body_len;            /**< Length of Response Body */
};

/**
 * @brief Represents a single HTTP Cookie.
 */
struct HttpCookie {
  char *name;      /**< Cookie name (allocated) */
  char *value;     /**< Cookie value (allocated) */
  char *domain;    /**< Domain attribute (allocated, optional) */
  char *path;      /**< Path attribute (allocated, optional) */
  char *same_site; /**< SameSite attribute (allocated, optional) */
  long expires;  /**< Expiration timestamp (unix epoch), 0 if session cookie */
  int secure;    /**< Secure flag (1 = true, 0 = false) */
  int http_only; /**< HttpOnly flag (1 = true, 0 = false) */
};

/**
 * @brief Container for HTTP Cookies (Cookie Jar).
 */
struct HttpCookieJar {
  struct HttpCookie *cookies; /**< Dynamic array of cookies */
  size_t count;               /**< Number of cookies stored */
  size_t capacity;            /**< Current array capacity */
};

/**
 * @brief Execution Modality Enum.
 */
enum ExecutionModality {
  MODALITY_SYNC,           /**< Synchronous blocking execution */
  MODALITY_ASYNC,          /**< Asynchronous non-blocking execution */
  MODALITY_THREAD_POOL,    /**< Thread pool execution */
  MODALITY_MULTIPROCESS,   /**< Multi-process execution */
  MODALITY_GREENTHREAD,    /**< Greenthread/Coroutine execution */
  MODALITY_MESSAGE_PASSING /**< Message passing actor execution */
};

/**
 * @brief Runtime context for the chosen execution modality.
 */
struct ModalityContext {
  enum ExecutionModality modality; /**< The specific modality selected */
  void *internal_ctx;              /**< Modality-specific internal context */
};

/**
 * @brief Represents a deferred HTTP response for non-sync modalities.
 */
struct HttpFuture {
  int is_ready;                  /**< 1 if completed, 0 otherwise */
  int error_code;                /**< Error code if request failed */
  struct HttpResponse *response; /**< The resulting response, if successful */
  void *internal_state;          /**< Modality-specific state */
};

/**
 * @brief Aggregate for multiple HttpRequest objects.
 */
struct HttpMultiRequest {
  struct HttpRequest **requests; /**< Array of pointers to requests */
  size_t count;                  /**< Number of requests */
  size_t capacity;               /**< Current capacity */
};

/**
 * @brief HTTP Protocol Version Bitmasks
 */
enum HttpVersion {
  HTTP_VERSION_DEFAULT =
      0, /**< Client default (typically HTTP/1.1 or HTTP/2) */
  HTTP_VERSION_1_0 = 1 << 0, /**< HTTP/1.0 */
  HTTP_VERSION_1_1 = 1 << 1, /**< HTTP/1.1 */
  HTTP_VERSION_2 = 1 << 2,   /**< HTTP/2 */
  HTTP_VERSION_3 = 1 << 3,   /**< HTTP/3 */
  HTTP_VERSION_ANY = (1 << 0) | (1 << 1) | (1 << 2) | (1 << 3)
};

/**
 * @brief TLS Protocol Version Bitmasks
 */
enum HttpTlsVersion {
  HTTP_TLS_VERSION_DEFAULT = 0,  /**< Client default */
  HTTP_TLS_VERSION_1_0 = 1 << 0, /**< TLS 1.0 */
  HTTP_TLS_VERSION_1_1 = 1 << 1, /**< TLS 1.1 */
  HTTP_TLS_VERSION_1_2 = 1 << 2, /**< TLS 1.2 */
  HTTP_TLS_VERSION_1_3 = 1 << 3, /**< TLS 1.3 */
  HTTP_TLS_VERSION_ANY = (1 << 0) | (1 << 1) | (1 << 2) | (1 << 3)
};

/**
 * @brief Configuration settings for the HTTP Client.
 */
struct HttpConfig {
  long timeout_ms;         /**< General timeout in milliseconds */
  long connect_timeout_ms; /**< Connect timeout in milliseconds (0 to use
                              timeout_ms) */
  long read_timeout_ms;    /**< Receive/Read timeout in milliseconds (0 to use
                              timeout_ms) */
  long write_timeout_ms;   /**< Send/Write timeout in milliseconds (0 to use
                              timeout_ms) */
  int verify_peer;         /**< 1 to verify SSL peer, 0 to ignore */
  int verify_host;         /**< 1 to verify SSL host, 0 to ignore */
  int follow_redirects;    /**< 1 to automatically follow 3xx redirects, 0 to
                              disable */
  char *user_agent;        /**< Custom User-Agent string */
  char *proxy_url;         /**< Proxy URL (e.g. "http://10.0.0.1:8080") */
  char *proxy_username;    /**< Proxy basic auth username (optional) */
  char *proxy_password;    /**< Proxy basic auth password (optional) */
  int retry_count;         /**< Max retries on failure (default 0) */
  enum HttpRetryPolicy retry_policy; /**< Backoff strategy */
  struct HttpCookieJar *cookie_jar;  /**< Optional shared cookie jar for
                                        persistence across requests */
  enum ExecutionModality modality;   /**< Execution paradigm */
  size_t min_threads;            /**< Min threads for thread pool modality */
  size_t max_threads;            /**< Max threads for thread pool modality */
  unsigned int version_mask;     /**< Preferred HTTP version(s) (bitmask of enum
                                    HttpVersion) */
  unsigned int tls_version_mask; /**< Allowed TLS version(s) (bitmask of enum
                                    HttpTlsVersion) */
  int http3_fallback;       /**< 1 to fallback to HTTP/1.1/2 if HTTP/3 fails, 0
                               otherwise */
  char *ca_path;            /**< Optional PEM/DER CA bundle file path */
  unsigned char *ca_buffer; /**< Optional in-memory PEM/DER CA certificate */
  size_t ca_buffer_len;     /**< Byte length of ca_buffer */
  char *client_cert_path;   /**< Optional mTLS client certificate path */
  char *client_key_path;    /**< Optional mTLS client private key path */
  char *cert_pin_sha256;  /**< Optional SHA-256 SPKI pin (sha256//b64 or hex) */
  int keep_alive_enabled; /**< 1 to enable HTTP/1.1 keep-alive connection
                             pooling, 0 to close per request */
  long keep_alive_idle_ms; /**< Max idle lifetime in ms for pooled connections
                              (0 for backend default) */
  size_t max_idle_conns;   /**< Max idle pooled connections per context (0 for
                              backend default) */
};

/**
 * @brief Opaque structure representing the transport backend context.
 */
struct HttpTransportContext;

/**
 * @brief Opaque structure representing the asynchronous event loop.
 */
struct ModalityEventLoop;

/**
 * @brief Opaque structure representing the thread pool.
 */
struct AbstractHttpThreadPool;

/**
 * @brief Opaque structure representing the actor message bus.
 */
struct AbstractHttpMessageBus;

/**
 * @brief Function pointer signature for the transport send method.
 */
typedef NO_DISCARD_FN_PTR
    c_abstract_http_error_t (*http_send_fn)(struct HttpTransportContext *ctx,
                                            const struct HttpRequest *req,
                                            struct HttpResponse **res);

/**
 * @brief Function pointer signature for the transport asynchronous multi-send
 * method.
 */
typedef NO_DISCARD_FN_PTR c_abstract_http_error_t (*http_send_multi_fn)(
    struct HttpTransportContext *ctx, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *multi, struct HttpFuture **futures);

/**
 * @brief High-level client context.
 */
struct HttpClient {
  struct HttpTransportContext
      *transport;    /**< Backend-specific context (CURL*, HINTERNET, etc.) */
  http_send_fn send; /**< Function pointer to execute requests */
  http_send_multi_fn
      send_multi;           /**< Function pointer for multi/async requests */
  char *base_url;           /**< Base URL for API calls */
  struct HttpConfig config; /**< Client configuration */

  /* Runtime State */
  struct ModalityEventLoop *loop; /**< Event loop for async mode */
  struct AbstractHttpThreadPool
      *thread_pool; /**< Thread pool for multi-threaded mode */
  struct AbstractHttpMessageBus
      *message_bus;         /**< Message bus for actor message-passing mode */
  int use_multiprocess_ipc; /**< 1 to dispatch MODALITY_MULTIPROCESS via child
                               IPC */
};

/**
 * @brief Send a single HTTP request through the unified client middleware
 * pipeline.
 *
 * Resolves relative URLs against `client->base_url`, flattens multipart parts,
 * injects matching cookies from `client->config.cookie_jar`, executes automatic
 * retries according to `client->config.retry_count` and
 * `client->config.retry_policy` (including `Retry-After` headers), and parses
 * response `Set-Cookie` headers back into `client->config.cookie_jar`.
 *
 * @param[in] client The HTTP client instance.
 * @param[in,out] req The HTTP request to execute.
 * @param[out] res Pointer receiving the allocated response on success.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, or an error enum on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_client_send(struct HttpClient *client, struct HttpRequest *req,
                 struct HttpResponse **res);

/**
 * @brief Progress callback for multi-request downloads.
 * @param[in] current_bytes Bytes transferred so far across all requests.
 * @param[in] total_bytes Total expected bytes (0 if unknown).
 * @param[in] user_data User context.
 * @return 0 to continue, non-zero to abort all transfers.
 */
typedef NO_DISCARD_FN_PTR c_abstract_http_error_t (*http_multi_progress_cb)(
    size_t current_bytes, size_t total_bytes, void *user_data);

/**
 * @brief Dispatch multiple requests concurrently based on the client's
 * modality.
 * @param[in] client The HTTP client.
 * @param[in] requests The array of requests to execute.
 * @param[in] num_requests Number of requests.
 * @param[out] futures Array of futures (must be pre-allocated to size
 * `num_requests`).
 * @param[in] progress_cb Optional progress callback.
 * @param[in] user_data User data for the progress callback.
 * @param[in] fail_fast 1 to abort all remaining requests if one fails, 0 to
 * continue.
 * @return 0 on successful dispatch (futures may still report individual
 * errors), error code otherwise.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t http_client_send_multi(
    struct HttpClient *client, struct HttpRequest *const *requests,
    size_t num_requests, struct HttpFuture **futures,
    http_multi_progress_cb progress_cb, void *user_data, int fail_fast);

/* --- Lifecycle Management --- */

/**
 * @brief Executes the http_headers_init operation.
 * @param headers The headers parameter.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_headers_init(struct HttpHeaders *headers);

/**
 * @brief Executes the http_headers_free operation.
 * @param headers The headers parameter.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_headers_free(struct HttpHeaders *headers);

/**
 * @brief Executes the http_headers_add operation.
 * @param headers The headers parameter.
 * @param key The key parameter.
 * @param value The value parameter.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t http_headers_add(
    struct HttpHeaders *headers, const char *key, const char *value);

/**
 * @brief Retrieves the value for a specific header key.
 * @param headers The headers container.
 * @param key The header key to search for (case-insensitive).
 * @param out Pointer to store the found header value.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, C_ABSTRACT_HTTP_ERR_INVAL if not
 * found or on invalid input.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t http_headers_get(
    const struct HttpHeaders *headers, const char *key, const char **out);

/**
 * @brief Removes a header by key.
 * @param headers The headers container.
 * @param key The header key to remove (case-insensitive).
 * @return C_ABSTRACT_HTTP_SUCCESS on success, C_ABSTRACT_HTTP_ERR_INVAL if not
 * found or on invalid input.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_headers_remove(struct HttpHeaders *headers, const char *key);

/**
 * @brief Initialize a cookie jar.
 * @param jar The cookie jar to initialize.
 * @return 0 on success, EINVAL if jar is NULL.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_cookie_jar_init(struct HttpCookieJar *jar);

/**
 * @brief Free resources held by a cookie jar.
 * @param jar The cookie jar to free.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_cookie_jar_free(struct HttpCookieJar *jar);

/**
 * @brief Add or update a cookie in the jar.
 * @param jar The cookie jar.
 * @param name Cookie name.
 * @param value Cookie value.
 * @return 0 on success, ENOMEM on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t http_cookie_jar_set(
    struct HttpCookieJar *jar, const char *name, const char *value);

/**
 * @brief Get a cookie value from the jar.
 * @param jar The cookie jar.
 * @param name Cookie name.
 * @param out Pointer to store the found cookie value string.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, C_ABSTRACT_HTTP_ERR_INVAL if not
 * found or on invalid input.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t http_cookie_jar_get(
    const struct HttpCookieJar *jar, const char *name, const char **out);

/**
 * @brief Parse an RFC 6265 Set-Cookie header string into the cookie jar.
 *
 * Extracts cookie name, value, Domain, Path, Expires, Max-Age, Secure,
 * HttpOnly, and SameSite attributes and inserts or updates the matching entry.
 *
 * @param[in,out] jar Target cookie jar.
 * @param[in] set_cookie_header Raw Set-Cookie header value.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, or an error enum on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_cookie_jar_parse_set_cookie(struct HttpCookieJar *jar,
                                 const char *set_cookie_header);

/**
 * @brief Build an outgoing RFC 6265 Cookie header value for a request URL.
 *
 * Filters stored cookies by Domain, Path, Secure scheme, and expiration time.
 * Sets `*out_cookie_header` to NULL with C_ABSTRACT_HTTP_SUCCESS when no
 * cookies match.
 *
 * @param[in] jar Source cookie jar.
 * @param[in] request_url Target request URL (optional).
 * @param[out] out_cookie_header Output pointer receiving allocated header
 * string or NULL.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, or an error enum on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_cookie_jar_build_header(const struct HttpCookieJar *jar,
                             const char *request_url, char **out_cookie_header);

/**
 * @brief Executes the http_config_init operation.
 * @param config The config parameter.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_config_init(struct HttpConfig *config);

/**
 * @brief Executes the http_config_free operation.
 * @param config The config parameter.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_config_free(struct HttpConfig *config);

/**
 * @brief Executes the http_client_init operation.
 * @param client The client parameter.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_client_init(struct HttpClient *client);

/**
 * @brief Executes the http_client_free operation.
 * @param client The client parameter.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_client_free(struct HttpClient *client);

/**
 * @brief Executes the http_request_init operation.
 * @param req The req parameter.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_init(struct HttpRequest *req);

/**
 * @brief Executes the http_request_free operation.
 * @param req The req parameter.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_free(struct HttpRequest *req);

/**
 * @brief Initialize a ModalityContext.
 * @param ctx Context to initialize.
 * @return 0 on success.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_modality_context_init(struct ModalityContext *ctx);

/**
 * @brief Free a ModalityContext.
 * @param ctx Context to free.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_modality_context_free(struct ModalityContext *ctx);

/**
 * @brief Initialize a HttpFuture.
 * @param future Future to initialize.
 * @return 0 on success.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_future_init(struct HttpFuture *future);

/**
 * @brief Free a HttpFuture.
 * @param future Future to free.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_future_free(struct HttpFuture *future);

/**
 * @brief Wait for a deferred HttpFuture to complete and return its status enum.
 * @param[in,out] future Target future handle.
 * @return Resulting error enum from the completed future, or
 * C_ABSTRACT_HTTP_ERR_INVAL if unscheduled and unready.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_future_await(struct HttpFuture *future);

/**
 * @brief Mark an HttpFuture as cancelled and notify any waiting callers.
 * @param[in,out] future Target future handle to cancel.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, or an error enum on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_future_cancel(struct HttpFuture *future);

/**
 * @brief Initialize an HttpMultiRequest.
 * @param multi Multi-request to initialize.
 * @return 0 on success.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_multi_request_init(struct HttpMultiRequest *multi);

/**
 * @brief Free an HttpMultiRequest.
 * @param multi Multi-request to free.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_multi_request_free(struct HttpMultiRequest *multi);

/**
 * @brief Add a request to a multi-request struct.
 * @param multi Multi-request struct.
 * @param req Request to add.
 * @return 0 on success, ENOMEM on allocation failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_multi_request_add(struct HttpMultiRequest *multi, struct HttpRequest *req);

/**
 * @brief Executes the http_request_set_auth_bearer operation.
 * @param req The req parameter.
 * @param token The token parameter.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_set_auth_bearer(struct HttpRequest *req, const char *token);
/**
 * @brief Set HTTP Basic Authorization header with a pre-encoded token.
 *
 * The token must be the base64-encoded "username:password" string.
 *
 * @param[in,out] req The request to modify.
 * @param[in] token Base64-encoded "username:password".
 * @return 0 on success, error code otherwise.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_set_auth_basic(struct HttpRequest *req, const char *token);

/**
 * @brief Set HTTP Basic Authorization header by encoding username and password.
 *
 * Base64 encodes the "username:password" and applies the Authorization header.
 *
 * @param[in,out] req The request to modify.
 * @param[in] username The username.
 * @param[in] password The password.
 * @return 0 on success, error code otherwise.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_set_auth_basic_userpwd(struct HttpRequest *req,
                                    const char *username, const char *password);

/**
 * @brief Construct an OAuth 2.0 Password Grant Request.
 *
 * Configures the provided HttpRequest object for a POST to the specified token
 * endpoint with application/x-www-form-urlencoded content.
 *
 * @param[in,out] req The request object to initialize/configure.
 * @param[in] token_endpoint_url The URL of the OAuth 2.0 token endpoint.
 * @param[in] username The resource owner username.
 * @param[in] password The resource owner password.
 * @param[in] client_id Optional Client ID.
 * @param[in] client_secret Optional Client Secret.
 * @param[in] scope Optional scope.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_init_oauth2_password_grant(
    struct HttpRequest *req, const char *token_endpoint_url,
    const char *username, const char *password, const char *client_id,
    const char *client_secret, const char *scope);

/**
 * @brief Construct an OAuth 2.0 Refresh Token Grant Request.
 *
 * Configures the provided HttpRequest object for a POST to the specified token
 * endpoint with application/x-www-form-urlencoded content.
 *
 * @param[in,out] req The request object to initialize/configure.
 * @param[in] token_endpoint_url The URL of the OAuth 2.0 token endpoint.
 * @param[in] refresh_token The refresh token string.
 * @param[in] client_id Optional Client ID.
 * @param[in] client_secret Optional Client Secret.
 * @param[in] scope Optional scope.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_init_oauth2_refresh_token_grant(struct HttpRequest *req,
                                             const char *token_endpoint_url,
                                             const char *refresh_token,
                                             const char *client_id,
                                             const char *client_secret,
                                             const char *scope);

/**
 * @brief Construct an OAuth 2.0 Authorization Code Grant Request.
 *
 * Configures the provided HttpRequest object for a POST to the specified token
 * endpoint with application/x-www-form-urlencoded content.
 *
 * @param[in,out] req The request object to initialize/configure.
 * @param[in] token_endpoint_url The URL of the OAuth 2.0 token endpoint.
 * @param[in] code The authorization code received from the authorization
 * server.
 * @param[in] redirect_uri Optional redirect URI used in the initial
 * authorization request.
 * @param[in] client_id Optional Client ID.
 * @param[in] client_secret Optional Client Secret.
 * @param[in] code_verifier Optional PKCE code verifier (RFC 7636).
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_init_oauth2_authorization_code_grant(
    struct HttpRequest *req, const char *token_endpoint_url, const char *code,
    const char *redirect_uri, const char *client_id, const char *client_secret,
    const char *code_verifier);

/**
 * @brief Construct an OAuth 2.0 Client Credentials Grant Request.
 *
 * Configures the provided HttpRequest object for a POST to the specified token
 * endpoint with application/x-www-form-urlencoded content.
 *
 * @param[in,out] req The request object to initialize/configure.
 * @param[in] token_endpoint_url The URL of the OAuth 2.0 token endpoint.
 * @param[in] client_id Optional Client ID.
 * @param[in] client_secret Optional Client Secret.
 * @param[in] scope Optional scope.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_init_oauth2_client_credentials_grant(
    struct HttpRequest *req, const char *token_endpoint_url,
    const char *client_id, const char *client_secret, const char *scope);

/**
 * @brief Construct an OAuth 2.0 JWT Bearer Grant Request (RFC 7523).
 *
 * Configures the provided HttpRequest object for a POST to the specified token
 * endpoint with application/x-www-form-urlencoded content.
 *
 * @param[in,out] req The request object to initialize/configure.
 * @param[in] token_endpoint_url The URL of the OAuth 2.0 token endpoint.
 * @param[in] assertion The JWT string.
 * @param[in] scope Optional scope.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_init_oauth2_jwt_bearer_grant(struct HttpRequest *req,
                                          const char *token_endpoint_url,
                                          const char *assertion,
                                          const char *scope);

/**
 * @brief Construct an OAuth 2.0 Device Authorization Request (RFC 8628).
 *
 * Configures the provided HttpRequest object for a POST to the specified device
 * authorization endpoint.
 *
 * @param[in,out] req The request object to initialize/configure.
 * @param[in] device_endpoint_url The URL of the device authorization endpoint.
 * @param[in] client_id The Client ID.
 * @param[in] scope Optional scope.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_init_oauth2_device_authorization_request(
    struct HttpRequest *req, const char *device_endpoint_url,
    const char *client_id, const char *scope);

/**
 * @brief Construct an OAuth 2.0 Device Access Token Request (RFC 8628).
 *
 * Configures the provided HttpRequest object for a POST to the token endpoint
 * to poll for a device code.
 *
 * @param[in,out] req The request object to initialize/configure.
 * @param[in] token_endpoint_url The URL of the token endpoint.
 * @param[in] client_id The Client ID.
 * @param[in] device_code The device code from the authorization response.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_init_oauth2_device_access_token_request(
    struct HttpRequest *req, const char *token_endpoint_url,
    const char *client_id, const char *device_code);

/**
 * @brief Construct an OAuth 2.0 Token Revocation Request (RFC 7009).
 *
 * Configures the provided HttpRequest object for a POST to the token revocation
 * endpoint.
 *
 * @param[in,out] req The request object to initialize/configure.
 * @param[in] revocation_endpoint_url The URL of the revocation endpoint.
 * @param[in] token The token to revoke.
 * @param[in] token_type_hint Optional token type hint ("access_token" or
 * "refresh_token").
 * @param[in] client_id Optional Client ID.
 * @param[in] client_secret Optional Client Secret.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_init_oauth2_token_revocation(struct HttpRequest *req,
                                          const char *revocation_endpoint_url,
                                          const char *token,
                                          const char *token_type_hint,
                                          const char *client_id,
                                          const char *client_secret);

/**
 * @brief Construct an OAuth 2.0 Token Introspection Request (RFC 7662).
 *
 * Configures the provided HttpRequest object for a POST to the token
 * introspection endpoint.
 *
 * @param[in,out] req The request object to initialize/configure.
 * @param[in] introspection_endpoint_url The URL of the introspection endpoint.
 * @param[in] token The token to introspect.
 * @param[in] token_type_hint Optional token type hint ("access_token" or
 * "refresh_token").
 * @param[in] client_id Optional Client ID.
 * @param[in] client_secret Optional Client Secret.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_init_oauth2_token_introspection(
    struct HttpRequest *req, const char *introspection_endpoint_url,
    const char *token, const char *token_type_hint, const char *client_id,
    const char *client_secret);

/**
 * @brief Construct an OAuth 2.0 Authorization Request URL.
 *
 * Builds the URL to redirect the user's browser to for authorization.
 *
 * @param[in] auth_endpoint The URL of the authorization endpoint.
 * @param[in] client_id The Client ID.
 * @param[in] response_type The response type (e.g., "code", "token").
 * @param[in] redirect_uri The redirect URI (e.g., "http://127.0.0.1:8080/cb").
 * @param[in] scope Optional scope.
 * @param[in] state Optional state string.
 * @param[in] code_challenge Optional PKCE code challenge (RFC 7636).
 * @param[in] code_challenge_method Optional PKCE method (e.g., "S256").
 * @param[out] out_url Pointer to store the newly allocated URL string.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_oauth2_build_authorization_url(
    const char *auth_endpoint, const char *client_id, const char *response_type,
    const char *redirect_uri, const char *scope, const char *state,
    const char *code_challenge, const char *code_challenge_method,
    char **out_url);

/**
 * @brief Synchronous localhost server intercept for OAuth 2.0 loopback flow.
 *
 * Starts a minimal HTTP server on 127.0.0.1 at the specified port, accepts
 * exactly one incoming connection, parses the HTTP GET request line for
 * query parameters ('code', 'state', 'error', 'error_description'), and
 * responds with the provided HTML success/failure message.
 *
 * @param[in] port Port to bind to (e.g., 8080).
 * @param[in] html_response Complete HTTP response to send (e.g., "HTTP/1.1 200
 * OK\\r\\n\\r\\n...").
 * @param[out] out_code Allocated string containing 'code' (or NULL if not
 * found).
 * @param[out] out_state Allocated string containing 'state' (or NULL if not
 * found).
 * @param[out] out_error Allocated string containing 'error' (or NULL if not
 * found).
 * @param[out] out_error_desc Allocated string containing 'error_description'
 * (or NULL if not found).
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_oauth2_localhost_intercept(unsigned short port, const char *html_response,
                                char **out_code, char **out_state,
                                char **out_error, char **out_error_desc);

/**
 * @brief Executes the http_response_init operation.
 * @param res The res parameter.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_response_init(struct HttpResponse *res);

/**
 * @brief Executes the http_response_free operation.
 * @param res The res parameter.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_response_free(struct HttpResponse *res);

/**
 * @brief Saves an HTTP response to a file.
 * @param res The HTTP response object.
 * @param path The path to the file.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_response_save_to_file(const struct HttpResponse *res, const char *path);

/* --- Multipart Management --- */

/**
 * @brief Initialize parts container.
 * @param[out] parts Container to init.
 * @return 0 on success.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_parts_init(struct HttpParts *parts);

/**
 * @brief Free parts container contents.
 * @param[in] parts Container to clean.
 * @return 0 on success, or an error code.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_parts_free(struct HttpParts *parts);

/**
 * @brief Add a part to the request.
 *
 * @param[in,out] req The request object.
 * @param[in] name Field name.
 * @param[in] filename Optional filename (NULL for text fields).
 * @param[in] content_type Optional MIME type (NULL autodetects/defaults).
 * @param[in] data Pointer to payload.
 * @param[in] data_len Length of payload.
 * @return 0 on success, ENOMEM on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t http_request_add_part(
    struct HttpRequest *req, const char *name, const char *filename,
    const char *content_type, const void *data, size_t data_len);

/**
 * @brief Add a header to the most recently added multipart part.
 *
 * @param[in,out] req The request object.
 * @param[in] key Header name.
 * @param[in] value Header value.
 * @return 0 on success, EINVAL if no part exists or inputs are invalid.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_add_part_header_last(struct HttpRequest *req, const char *key,
                                  const char *value);

/**
 * @brief Flatten parts into a single multipart/form-data body buffer.
 *
 * Generates the boundary, headers, and payload for all parts, concatenates them
 * into `req->body`, and sets the `Content-Type` header on `req`.
 * Used by transport layers that lack native multipart support or for
 * consistency.
 *
 * @param[in,out] req The request structure.
 * @return 0 on success, ENOMEM on allocation failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_flatten_parts(struct HttpRequest *req);

#ifdef __cplusplus
}
#endif /* __cplusplus */
#endif /* C_ABSTRACT_HTTP_HTTP_TYPES_H */
