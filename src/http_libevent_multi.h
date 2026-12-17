/**
 * @file http_libevent_multi.h
 * @brief Internal libevent single-request redirect loop and ModalityEventLoop
 * non-blocking `http_libevent_send_multi` batch driver interface.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_LIBEVENT_MULTI_H
#define C_ABSTRACT_HTTP_HTTP_LIBEVENT_MULTI_H

/* clang-format off */
#include "http_libevent_internal.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Non-empty translation unit marker typedef for libevent multi */
typedef int cah_http_libevent_multi_module_t;

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_LIBEVENT_MULTI_H */
