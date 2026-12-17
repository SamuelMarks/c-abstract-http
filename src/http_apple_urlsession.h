/**
 * @file http_apple_urlsession.h
 * @brief Internal pure-C89 Objective-C NSURLSession runtime bridge interface.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_APPLE_URLSESSION_H
#define C_ABSTRACT_HTTP_HTTP_APPLE_URLSESSION_H

/* clang-format off */
#include "http_apple_internal.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Non-empty translation unit marker typedef for NSURLSession bridge */
typedef int cah_http_apple_urlsession_module_t;

#if defined(__APPLE__)

/** @brief Unique address key for Objective-C associated transport context */
extern char g_cah_urlsession_ctx_key;
/** @brief One-time delegate class registration guard */
extern pthread_once_t g_cah_urlsession_once;

/** @brief Shared non-blocking multi-request batch state for NSURLSession */
struct AppleURLSessionBatch {
  struct ModalityEventLoop *loop;     /**< Event loop woken on completion */
  struct AppleURLSessionState *tasks; /**< Per-task states array */
  size_t count;                       /**< Total slots in `tasks` */
  size_t remaining;                   /**< In-flight NSURLSessionDataTasks */
  int notify_pipe[2];                 /**< kqueue fd bridge pipe */
  int has_pipe;                       /**< Non-zero when pipe is on `loop` */
  int sync_wait;                      /**< Non-zero when caller awaits cv */
  int batch_done;                     /**< Non-zero once remaining == 0 */
  c_abstract_http_error_t wake_rc;    /**< Wakeup status recorded on finish */
  pthread_mutex_t mtx;                /**< Batch synchronization mutex */
  pthread_cond_t cv;                  /**< Batch completion condition var */
};

/** @brief Synchronization and buffer state for an NSURLSession data task */
struct AppleURLSessionState {
  struct HttpTransportContext *ctx;   /**< Owning transport context */
  const struct HttpRequest *req;      /**< Originating HTTP request */
  struct HttpRequest flat_req;        /**< Scratch flattened multipart req */
  int flattened;                      /**< Non-zero if `flat_req` is active */
  struct HttpResponse *res;           /**< Output HTTP response */
  struct HttpFuture *async_future;    /**< Optional async future slot */
  struct AppleURLSessionBatch *batch; /**< Optional owning multi-batch */
  CFMutableDataRef body_data;         /**< Buffered response payload */
  c_abstract_http_error_t error;      /**< Recorded transport/callback error */
  int done;                           /**< Task completion flag */
  pthread_mutex_t mtx;                /**< Completion mutex */
  pthread_cond_t cv;                  /**< Completion condition variable */
};

/**
 * @brief Flatten multipart request parts if needed for Apple send paths.
 * @param req Input HTTP request.
 * @param flat_req Scratch flattened request structure.
 * @param out_flattened Output flag set when @p flat_req owns memory.
 * @param out_eff Output pointer receiving effective request.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_apple_prepare_effective_request(
    const struct HttpRequest *req, struct HttpRequest *flat_req,
    int *out_flattened, const struct HttpRequest **out_eff);

/**
 * @brief Release scratch flattened request resources if @p flattened is set.
 * @param flat_req Scratch flattened request.
 * @param flattened Non-zero when @p flat_req owns memory.
 * @return C_ABSTRACT_HTTP_SUCCESS or cleanup error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_apple_cleanup_effective_request(
    struct HttpRequest *flat_req, int flattened);

/**
 * @brief Verify DER-encoded X.509 certificate bytes against an SPKI SHA-256
 * pin.
 * @param der DER-encoded X.509 certificate buffer.
 * @param der_len Byte length of @p der.
 * @param pin_str Expected SHA-256 SPKI pin string.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_ACCES.
 */
NO_DISCARD c_abstract_http_error_t cah_apple_verify_cert_der_pin(
    const unsigned char *der, size_t der_len, const char *pin_str);

/**
 * @brief Verify an evaluated `SecTrustRef` leaf certificate against an SPKI
 * pin.
 * @param trust Evaluated Apple trust handle.
 * @param pin_str Expected SHA-256 SPKI pin string.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_ACCES.
 */
NO_DISCARD c_abstract_http_error_t
cah_apple_verify_trust_spki_pin(CahSecTrustRef trust, const char *pin_str);

/**
 * @brief Objective-C `URLSession:dataTask:didReceiveData:` IMP callback.
 * @param self Delegate object.
 * @param _cmd Selector.
 * @param session NSURLSession object.
 * @param data_task NSURLSessionDataTask object.
 * @param data NSData chunk.
 */
void cah_urlsession_did_receive_data(id self, SEL _cmd, id session,
                                     id data_task, id data);

/**
 * @brief Internal task completion handler for `CAHURLSessionDelegate`.
 * @param st Task synchronization state.
 * @param session NSURLSession object.
 * @param task NSURLSessionTask object.
 * @param error Optional CFErrorRef failure.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_urlsession_handle_complete(
    struct AppleURLSessionState *st, id session, id task, CFErrorRef error);

/**
 * @brief Objective-C `URLSession:task:didCompleteWithError:` IMP callback.
 * @param self Delegate object.
 * @param _cmd Selector.
 * @param session NSURLSession object.
 * @param task NSURLSessionTask object.
 * @param error Optional NSError object.
 */
void cah_urlsession_did_complete(id self, SEL _cmd, id session, id task,
                                 id error);

/**
 * @brief Register the `CAHURLSessionDelegate` Objective-C class via
 * pthread_once.
 */
void cah_register_urlsession_delegate(void);

/**
 * @brief Execute a synchronous HTTP request over `NSURLSession`.
 * @param ctx Apple transport context.
 * @param req Outgoing HTTP request.
 * @param res Output allocated HTTP response.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_http_apple_nsurlsession_send(
    struct HttpTransportContext *ctx, const struct HttpRequest *req,
    struct HttpResponse **res);

/**
 * @brief Execute a multi-request batch asynchronously over `NSURLSession`.
 * @param ctx Apple transport context.
 * @param loop Optional ModalityEventLoop notified via pipe on completion.
 * @param multi Multi-request batch.
 * @param futures Pre-allocated futures array.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_apple_nsurlsession_send_multi_async(
    struct HttpTransportContext *ctx, struct ModalityEventLoop *loop,
    const struct HttpMultiRequest *multi, struct HttpFuture **futures);

#endif /* defined(__APPLE__) */

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_APPLE_URLSESSION_H */
