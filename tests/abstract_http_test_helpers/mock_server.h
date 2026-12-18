
/**
 * @file mock_server.h
 * @brief Lightweight, cross-platform TCP server for integration testing.
 *
 * Provides a threaded socket server that accepts a single connection (per
 * cycle), reads the request payload, stores it for inspection, and sends a
 * canned response. Supports both Winsock2 (Windows) and BSD Sockets (POSIX).
 *
 * @author Samuel Marks
 */

#ifndef ABSTRACT_HTTP_TEST_HELPERS_MOCK_SERVER_H
#define ABSTRACT_HTTP_TEST_HELPERS_MOCK_SERVER_H

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* clang-format off */
#include <stddef.h>
#include <c_abstract_http/http_types.h>
/* clang-format on */

/**
 * @brief Opaque handle for the server instance.
 */
typedef struct MockServer_ *MockServerPtr;

/**
 * @brief Captured transaction details.
 */
struct MockServerRequest {
  char *raw_header;  /**< The raw request headers received */
  size_t header_len; /**< Length of raw_header */
};

/**
 * @brief Initialize a mock server instance.
 *
 * Allocates memory and initializes synchronization primitives
 * (mutexes/conditions). Does not start the network thread yet.
 *
 * @param[out] out Output pointer receiving the allocated server handle.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code on failure.
 */
NO_DISCARD extern c_abstract_http_error_t mock_server_init(MockServerPtr *out);

/**
 * @brief Destroy a mock server instance.
 *
 * Stops the thread if running, closes sockets, and frees memory.
 *
 * @param[in] server The server handle.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code on failure.
 */
NO_DISCARD extern c_abstract_http_error_t
mock_server_destroy(MockServerPtr server);

/**
 * @brief Start the server thread listening on loopback.
 *
 * Binds to 127.0.0.1 on an ephemeral port.
 *
 * @param[in] server The server handle.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code on failure.
 */
NO_DISCARD extern c_abstract_http_error_t
mock_server_start(MockServerPtr server);

/**
 * @brief Get the port number the server is listening on.
 *
 * @param[in] server The server handle.
 * @return The port number (host byte order), or 0 if not running.
 */
extern int math_mock_server_get_port(MockServerPtr server);

/**
 * @brief Wait for a client request and capture the headers.
 *
 * Blocks until a client connects, sends data, and the server receives it.
 * The server automatically replies with "200 OK" upon receipt.
 *
 * @param[in] server The server handle.
 * @param[out] out_req Pointer to struct to receive request data.
 *                     Caller must free contents.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, error code on failure.
 */
NO_DISCARD extern c_abstract_http_error_t
mock_server_wait_for_request(MockServerPtr server,
                             struct MockServerRequest *out_req);

/**
 * @brief Helper to free the request content captured by wait_for_request.
 *
 * @param[in] req The request structure to clean.
 * @return C_ABSTRACT_HTTP_SUCCESS on completion.
 */
NO_DISCARD extern c_abstract_http_error_t
mock_server_request_cleanup(struct MockServerRequest *req);

/**
 * @brief Synthetic test hook to inject captured request bytes into a server.
 *
 * @param[in] server Server handle.
 * @param[in] data Null-terminated request string to store, or NULL.
 * @return C_ABSTRACT_HTTP_SUCCESS on completion.
 */
NO_DISCARD extern c_abstract_http_error_t
abstract_http_mock_server_force_request(MockServerPtr server, const char *data);

/**
 * @brief Query whether the mock server currently holds a captured request.
 *
 * @param[in] server Server handle.
 * @param[out] out_has Output flag set to non-zero if a request is queued.
 * @return C_ABSTRACT_HTTP_SUCCESS on completion.
 */
NO_DISCARD extern c_abstract_http_error_t
abstract_http_mock_server_has_request(MockServerPtr server, int *out_has);

/**
 * @brief Clear any queued captured request from the mock server.
 *
 * @param[in] server Server handle.
 * @return C_ABSTRACT_HTTP_SUCCESS on completion.
 */
NO_DISCARD extern c_abstract_http_error_t
abstract_http_mock_server_clear_request(MockServerPtr server);

/**
 * @brief Override the listening socket descriptor on a mock server for tests.
 *
 * @param[in] server Server handle.
 * @param[in] fd Socket descriptor value to install.
 * @return C_ABSTRACT_HTTP_SUCCESS on completion.
 */
NO_DISCARD extern c_abstract_http_error_t
abstract_http_mock_server_force_fd(MockServerPtr server, int fd);

/**
 * @brief Signal the request-ready condition variable on a mock server.
 *
 * @param[in] server Server handle.
 * @return C_ABSTRACT_HTTP_SUCCESS on completion.
 */
NO_DISCARD extern c_abstract_http_error_t
abstract_http_mock_server_signal_ready(MockServerPtr server);

/**
 * @brief Invoke the mock server worker routine once with `running = 0`.
 *
 * @param[in] server Server handle.
 * @return C_ABSTRACT_HTTP_SUCCESS on completion.
 */
NO_DISCARD extern c_abstract_http_error_t
abstract_http_mock_server_run_thread_once(MockServerPtr server);

/**
 * @brief Override the `running` state flag on a mock server for edge tests.
 *
 * @param[in] server Server handle.
 * @param[in] running Desired running state flag.
 * @return C_ABSTRACT_HTTP_SUCCESS on completion.
 */
NO_DISCARD extern c_abstract_http_error_t
abstract_http_mock_server_force_running(MockServerPtr server, int running);

/**
 * @brief Override the recorded listening port on a mock server for edge tests.
 *
 * @param[in] server Server handle.
 * @param[in] port Desired port value.
 * @return C_ABSTRACT_HTTP_SUCCESS on completion.
 */
NO_DISCARD extern c_abstract_http_error_t
abstract_http_mock_server_force_port(MockServerPtr server, int port);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* ABSTRACT_HTTP_TEST_HELPERS_MOCK_SERVER_H */
