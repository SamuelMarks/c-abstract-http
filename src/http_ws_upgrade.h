/**
 * @file http_ws_upgrade.h
 * @brief Internal upgraded non-blocking RFC 6455 WebSocket socket, TLS, and
 * ModalityEventLoop pump helpers.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_WS_UPGRADE_H
#define C_ABSTRACT_HTTP_HTTP_WS_UPGRADE_H

/* clang-format off */
#include "ws_internal.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/**
 * @brief Close a raw socket descriptor (balancing Winsock ref if owned) and
 * return @p orig_rc.
 * @param sctx WebSocket stream context (may be NULL).
 * @param fd Socket descriptor to close.
 * @param orig_rc Status enum to return.
 * @return @p orig_rc.
 */
NO_DISCARD c_abstract_http_error_t cah_ws_close_fd_and_return(
    struct ws_stream_ctx *sctx, int fd, c_abstract_http_error_t orig_rc);

/**
 * @brief Detach from event loop and close the owned upgraded socket if open.
 * @param sctx WebSocket stream context.
 * @return C_ABSTRACT_HTTP_SUCCESS or event-loop/TLS removal error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_ws_close_upgraded_socket(struct ws_stream_ctx *sctx);

#if !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
/**
 * @brief Close upgraded socket and propagate cleanup or primary error enum.
 * @param sctx WebSocket stream context.
 * @param orig_rc Primary error enum.
 * @return Cleanup error if socket removal fails, otherwise @p orig_rc.
 */
NO_DISCARD c_abstract_http_error_t cah_ws_fail_upgraded_socket(
    struct ws_stream_ctx *sctx, c_abstract_http_error_t orig_rc);

/**
 * @brief Flush queued outbound WebSocket bytes onto `sctx->upgraded_fd` (or
 * `sctx->tls_session` for `wss://`) while holding `sctx->mutex`.
 * @param sctx Active upgraded WebSocket stream context.
 * @return C_ABSTRACT_HTTP_SUCCESS or I/O / loop error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_ws_flush_upgraded_queue_locked(struct ws_stream_ctx *sctx);
#endif

/**
 * @brief Synchronous RFC 6455 upgraded-socket (`ws://` / `wss://`) read/write
 * loop when `client->send` is NULL.
 * @param client HTTP client configuration holder.
 * @param req WebSocket request with `ws://` or `wss://` URL.
 * @param on_msg Message callback.
 * @param on_err Error callback.
 * @param on_close Close callback.
 * @param user_data Callback context.
 * @param exit_flag Optional cooperative termination flag.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_ws_sync_upgraded_socket_loop(
    struct HttpClient *client, struct HttpRequest *req,
    c_abstract_http_ws_on_message on_msg, c_abstract_http_ws_on_error on_err,
    c_abstract_http_ws_on_close on_close, void *user_data,
    volatile int *exit_flag);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_WS_UPGRADE_H */
