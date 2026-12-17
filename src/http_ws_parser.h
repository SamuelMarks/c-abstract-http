/**
 * @file http_ws_parser.h
 * @brief Internal RFC 6455 WebSocket handshake signing, masking, frame header
 * packing, and incremental parser module interface.
 */

#ifndef C_ABSTRACT_HTTP_HTTP_WS_PARSER_H
#define C_ABSTRACT_HTTP_HTTP_WS_PARSER_H

/* clang-format off */
#include "ws_internal.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/** @brief Non-empty translation unit marker typedef for WebSocket parser */
typedef int cah_http_ws_parser_module_t;

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* C_ABSTRACT_HTTP_HTTP_WS_PARSER_H */
