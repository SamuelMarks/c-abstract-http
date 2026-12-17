/**
 * @file http_apple_internal.h
 * @brief Shared internal Apple CFNetwork, Security.framework, and pure-C89
 * Objective-C NSURLSession runtime bridge types and prototypes.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_APPLE_INTERNAL_H
#define C_ABSTRACT_HTTP_HTTP_APPLE_INTERNAL_H

/* clang-format off */
#include <c_abstract_http/event_loop.h>
#include <c_abstract_http/http_apple.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "c_abstract_http/log.h"

#if defined(__APPLE__)
#ifndef OBJC_OLD_DISPATCH_PROTOTYPES
/** @brief Enforce non-variadic objc_msgSend declaration */
#define OBJC_OLD_DISPATCH_PROTOTYPES 0
#endif
#include <AvailabilityMacros.h>
#include <CFNetwork/CFNetwork.h>
#include <CoreFoundation/CoreFoundation.h>
#include <fcntl.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <unistd.h>
#endif
#include "crypto_utils.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Non-empty translation unit marker typedef for Apple transport */
typedef int cah_http_apple_module_t;

#if defined(__APPLE__)

/** @brief Generic function pointer to `objc_msgSend` for ISO C89 typed dispatch
 */
extern void (*const cah_objc_msg_send)(void);
#undef objc_msgSend
/** @brief Redirect `objc_msgSend` casts through `cah_objc_msg_send` variable */
#define objc_msgSend cah_objc_msg_send

#if (defined(MAC_OS_X_VERSION_MIN_REQUIRED) &&                                 \
     MAC_OS_X_VERSION_MIN_REQUIRED >= 101100) ||                               \
    defined(C_ABSTRACT_HTTP_APPLE_NO_CFSTREAM)
/** @brief Zero when legacy CFHTTPStream APIs are deprecated on target OS */
#define C_ABSTRACT_HTTP_APPLE_HAVE_CFSTREAM 0
#else
/** @brief Non-zero when legacy CFHTTPStream APIs are available */
#define C_ABSTRACT_HTTP_APPLE_HAVE_CFSTREAM 1
#endif

#if !C_ABSTRACT_HTTP_APPLE_HAVE_CFSTREAM ||                                    \
    defined(C_ABSTRACT_HTTP_APPLE_USE_NSURLSESSION)
/** @brief Default runtime selection for NSURLSession C-bridge */
#define C_ABSTRACT_HTTP_APPLE_DEFAULT_NSURLSESSION 1
#else
/** @brief Default runtime selection for legacy CFStream */
#define C_ABSTRACT_HTTP_APPLE_DEFAULT_NSURLSESSION 0
#endif

/** @brief Opaque Apple Security.framework X.509 certificate handle */
typedef const struct __SecCertificate *CahSecCertificateRef;
/** @brief Opaque Apple Security.framework cryptographic key handle */
typedef const struct __SecKey *CahSecKeyRef;
/** @brief Opaque Apple Security.framework client identity handle */
typedef const struct __SecIdentity *CahSecIdentityRef;
/** @brief Opaque Apple Security.framework trust evaluation handle */
typedef struct __SecTrust *CahSecTrustRef;

/** @cond INTERNAL */
extern CahSecCertificateRef SecCertificateCreateWithData(CFAllocatorRef alloc,
                                                         CFDataRef data);
extern CFDataRef SecCertificateCopyData(CahSecCertificateRef certificate);
extern OSStatus SecTrustSetAnchorCertificates(CahSecTrustRef trust,
                                              CFArrayRef anchorCertificates);
extern OSStatus SecTrustSetAnchorCertificatesOnly(CahSecTrustRef trust,
                                                  Boolean only);
extern Boolean SecTrustEvaluateWithError(CahSecTrustRef trust,
                                         CFErrorRef *error);
extern CFArrayRef SecTrustCopyCertificateChain(CahSecTrustRef trust);
extern CahSecKeyRef SecTrustCopyKey(CahSecTrustRef trust);
extern CFDataRef SecKeyCopyExternalRepresentation(CahSecKeyRef key,
                                                  CFErrorRef *error);
extern CahSecKeyRef SecKeyCreateWithData(CFDataRef keyData,
                                         CFDictionaryRef attributes,
                                         CFErrorRef *error);
extern CahSecIdentityRef SecIdentityCreate(CFAllocatorRef allocator,
                                           CahSecCertificateRef certificate,
                                           CahSecKeyRef privateKey);
extern OSStatus SecPKCS12Import(CFDataRef pkcs12_data, CFDictionaryRef options,
                                CFArrayRef *items);
extern const CFStringRef kSecAttrKeyType;
extern const CFStringRef kSecAttrKeyTypeRSA;
extern const CFStringRef kSecAttrKeyTypeECSECPrimeRandom;
extern const CFStringRef kSecAttrKeyClass;
extern const CFStringRef kSecAttrKeyClassPrivate;
extern const CFStringRef kSecImportExportPassphrase;
extern const CFStringRef kSecImportItemIdentity;
/** @endcond */

/** @brief ABI-compatible Apple Objective-C completionHandler block layout */
struct CahObjcAuthBlock {
  void *isa;                                     /**< Block class isa */
  int flags;                                     /**< Block ABI flags */
  int reserved;                                  /**< Reserved word */
  void (*invoke)(void *blk, long disp, id cred); /**< Block invoke function */
  void *descriptor;                              /**< Block descriptor */
};

/** @brief Internal Apple transport context */
struct HttpTransportContext {
  struct HttpConfig config;          /**< Active HTTP configuration */
  int use_nsurlsession;              /**< 1 for NSURLSession, 0 for CFStream */
  CFArrayRef ca_anchors;             /**< Optional custom root CA array */
  CahSecIdentityRef client_identity; /**< Optional mTLS client identity */
  volatile int tls_challenge_failed; /**< Set when TLS auth challenge cancels */
#if C_ABSTRACT_HTTP_APPLE_HAVE_CFSTREAM
  pthread_mutex_t cf_worker_lock; /**< Synchronizes active_cf_workers */
  pthread_cond_t cf_worker_cond;  /**< Signaled when CFStream workers exit */
  int active_cf_workers;          /**< Count of running CFStream workers */
#endif
};

/** @brief Worker context for Apple multi-request dispatch */
struct AppleMultiWorkerCtx {
  struct HttpTransportContext *ctx;     /**< Transport context */
  struct ModalityEventLoop *loop;       /**< Event loop */
  const struct HttpMultiRequest *multi; /**< Multi-request batch */
  struct HttpFuture **futures;          /**< Futures array */
};

/** @brief Dispatch an enum-returning helper inside a void Apple callback */
#define APPLE_VOID_CB_DISPATCH(expr)                                           \
  do {                                                                         \
    c_abstract_http_error_t _apple_rc = (expr);                                \
    if (_apple_rc != C_ABSTRACT_HTTP_SUCCESS) {                                \
      LOG_DEBUG("apple_cb: helper returned %d", (int)_apple_rc);               \
    }                                                                          \
  } while (0)

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Fault-injection flag for pthread creation failure */
extern int g_mock_pthread_fail;
/** @brief Fault-injection flag for synchronous pthread execution */
extern int g_mock_pthread_create_sync;
#endif

/**
 * @brief Map an HttpMethod enum to a CoreFoundation HTTP method string.
 * @param method Input HTTP method enumerator.
 * @param out Output CFStringRef constant.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD c_abstract_http_error_t
cah_apple_method_cfstr(enum HttpMethod method, CFStringRef *out);

/**
 * @brief Free a partially populated HttpResponse and return @p orig_rc.
 * @param res In/out response pointer.
 * @param orig_rc Primary error enum.
 * @return Cleanup failure enum or @p orig_rc.
 */
NO_DISCARD c_abstract_http_error_t cah_apple_cleanup_failed_res(
    struct HttpResponse **res, c_abstract_http_error_t orig_rc);

#endif /* defined(__APPLE__) */

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_APPLE_INTERNAL_H */
