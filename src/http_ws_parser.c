/**
 * @file http_ws_parser.c
 * @brief RFC 6455 WebSocket key signing, byte-order utilities, masking,
 * header packing, and incremental frame/fragmentation state-machine parser.
 */

/* clang-format off */
#include <stdlib.h>
#include <string.h>

#include <c89stringutils_string_extras.h>
#include "c_abstract_http/log.h"
#include "crypto_utils.h"
#include "http_ws_parser.h"
#include "ws_config.h"
/* clang-format on */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Fault-injection flag for WebSocket parser destruction failure */
extern int g_mock_parser_destroy_fail;
/** @brief Fault-injection mode for WebSocket mask key helpers */
extern int g_mock_mask_key_fail;
/** @brief Fault-injection mode for WebSocket frame header packers */
extern int g_mock_pack_header_fail;
#endif

/** @brief Generate a Base64-encoded 16-byte Sec-WebSocket-Key */
NO_DISCARD c_abstract_http_error_t ws_generate_key(char out_key[25]) {
  unsigned char random_bytes[16];
  char *base64_str = NULL;
  size_t base64_len = 0;
  c_abstract_http_error_t res;

  res = c_abstract_http_random_bytes(random_bytes, 16);
  if (res != C_ABSTRACT_HTTP_SUCCESS)
    return res;

  res = base64_encode(random_bytes, 16, &base64_str, &base64_len);
  if (res != 0)
    return res;

  c89stringutils_strcpy_s(out_key, 25, base64_str);
  free(base64_str);

  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Sign a client Sec-WebSocket-Key to produce Sec-WebSocket-Accept */
NO_DISCARD c_abstract_http_error_t ws_sign_key(const char *client_key,
                                               char out_accept[29]) {
  c_abstract_http_error_t rc;
  const char *magic_guid = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  char concatenated[100];
  struct sha1_ctx ctx;
  unsigned char hash[20];
  char *base64_str = NULL;
  size_t base64_len = 0;
  c_abstract_http_error_t res;
  size_t len1 = strlen(client_key);
  size_t len2 = strlen(magic_guid);

  if (len1 + len2 >= sizeof(concatenated))
    return C_ABSTRACT_HTTP_ERR_INVAL;

  c89stringutils_strcpy_s(concatenated, sizeof(concatenated), client_key);
  c89stringutils_strcpy_s(concatenated + len1, sizeof(concatenated) - len1,
                          magic_guid);

  rc = sha1_init(&ctx);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = sha1_update(&ctx, (const unsigned char *)concatenated, len1 + len2);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  rc = sha1_final(&ctx, hash);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  res = base64_encode(hash, 20, &base64_str, &base64_len);
  if (res != C_ABSTRACT_HTTP_SUCCESS)
    return res;

  c89stringutils_strcpy_s(out_accept, 29, base64_str);
  free(base64_str);

  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Verify server Sec-WebSocket-Accept header against client key */
NO_DISCARD c_abstract_http_error_t ws_verify_accept(const char *client_key,
                                                    const char *server_accept) {
  char expected_accept[29];
  c_abstract_http_error_t res;
  res = ws_sign_key(client_key, expected_accept);
  if (res != C_ABSTRACT_HTTP_SUCCESS)
    return res;

  if (math_is_const_time_streq(expected_accept, server_accept)) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  return C_ABSTRACT_HTTP_ERR_WS_HANDSHAKE;
}

uint16_t math_ws_htons(uint16_t hostshort) {
  uint16_t out;
  unsigned char *p = (unsigned char *)&out;
  p[0] = (unsigned char)(hostshort >> 8);
  p[1] = (unsigned char)(hostshort & 0xFF);
  return out;
}

uint64_t math_ws_htonll(uint64_t hostqword) {
  uint64_t out;
  unsigned char *p = (unsigned char *)&out;
  p[0] = (unsigned char)((hostqword >> 56) & 0xFF);
  p[1] = (unsigned char)((hostqword >> 48) & 0xFF);
  p[2] = (unsigned char)((hostqword >> 40) & 0xFF);
  p[3] = (unsigned char)((hostqword >> 32) & 0xFF);
  p[4] = (unsigned char)((hostqword >> 24) & 0xFF);
  p[5] = (unsigned char)((hostqword >> 16) & 0xFF);
  p[6] = (unsigned char)((hostqword >> 8) & 0xFF);
  p[7] = (unsigned char)(hostqword & 0xFF);
  return out;
}

uint16_t math_ws_ntohs(uint16_t netshort) {
  const unsigned char *p = (const unsigned char *)&netshort;
  return (uint16_t)((p[0] << 8) | p[1]);
}

uint64_t math_ws_ntohll(uint64_t netqword) {
  unsigned char p[8];
  memcpy(p, &netqword, 8);
  return ((uint64_t)p[0] << 56) | ((uint64_t)p[1] << 48) |
         ((uint64_t)p[2] << 40) | ((uint64_t)p[3] << 32) |
         ((uint64_t)p[4] << 24) | ((uint64_t)p[5] << 16) |
         ((uint64_t)p[6] << 8) | (uint64_t)p[7];
}

/** @brief Generate a 4-byte WebSocket masking key */
NO_DISCARD c_abstract_http_error_t
ws_generate_mask_key(unsigned char out_key[4]) {
  if (!out_key)
    return C_ABSTRACT_HTTP_ERR_INVAL;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_mask_key_fail == 1)
    return C_ABSTRACT_HTTP_ERR_IO;
#endif
  return c_abstract_http_random_bytes(out_key, 4);
}

/** @brief Apply XOR mask to WebSocket frame payload */
NO_DISCARD c_abstract_http_error_t ws_apply_mask(
    unsigned char *payload, size_t len, const unsigned char mask_key[4]) {
  size_t i;
  if (!payload || len == 0)
    return C_ABSTRACT_HTTP_SUCCESS;
  if (!mask_key)
    return C_ABSTRACT_HTTP_ERR_INVAL;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_mask_key_fail == 2)
    return C_ABSTRACT_HTTP_ERR_IO;
#endif
  for (i = 0; i < len; i++) {
    payload[i] ^= mask_key[i % 4];
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t ws_pack_header_small(
    unsigned char *buf, int fin, enum c_abstract_http_ws_opcode opcode,
    int mask, size_t len, size_t *out_len) {
  if (!buf || len > 125)
    return C_ABSTRACT_HTTP_ERR_INVAL;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_pack_header_fail == 1)
    return C_ABSTRACT_HTTP_ERR_IO;
#endif
  buf[0] = (unsigned char)((fin ? 0x80 : 0x00) | (opcode & 0x0F));
  buf[1] = (unsigned char)((mask ? 0x80 : 0x00) | (len & 0x7F));
  if (out_len)
    *out_len = 2;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t ws_pack_header_medium(
    unsigned char *buf, int fin, enum c_abstract_http_ws_opcode opcode,
    int mask, size_t len, size_t *out_len) {
  uint16_t net_len;
  if (!buf || len <= 125 || (unsigned long)len > 65535UL)
    return C_ABSTRACT_HTTP_ERR_INVAL;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_pack_header_fail == 2)
    return C_ABSTRACT_HTTP_ERR_IO;
#endif
  buf[0] = (unsigned char)((fin ? 0x80 : 0x00) | (opcode & 0x0F));
  buf[1] = (unsigned char)((mask ? 0x80 : 0x00) | 126);
  net_len = math_ws_htons((uint16_t)len);
  memcpy(buf + 2, &net_len, 2);
  if (out_len)
    *out_len = 4;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t ws_pack_header_large(
    unsigned char *buf, int fin, enum c_abstract_http_ws_opcode opcode,
    int mask, size_t len, size_t *out_len) {
  uint64_t net_len;
  if (!buf || (unsigned long)len <= 65535UL)
    return C_ABSTRACT_HTTP_ERR_INVAL;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_pack_header_fail == 3)
    return C_ABSTRACT_HTTP_ERR_IO;
#endif
  buf[0] = (unsigned char)((fin ? 0x80 : 0x00) | (opcode & 0x0F));
  buf[1] = (unsigned char)((mask ? 0x80 : 0x00) | 127);
  net_len = math_ws_htonll((uint64_t)len);
  memcpy(buf + 2, &net_len, 8);
  if (out_len)
    *out_len = 10;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Initialize a WebSocket frame parser context */
NO_DISCARD c_abstract_http_error_t
ws_parser_init(struct ws_parser_ctx *ctx, c_abstract_http_ws_on_message on_msg,
               c_abstract_http_ws_on_error on_err,
               c_abstract_http_ws_on_close on_cls, void *user_data) {
  if (!ctx)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  memset(ctx, 0, sizeof(*ctx));

  ctx->payload_capacity = 4096;
  ctx->payload_buffer = (unsigned char *)malloc(ctx->payload_capacity);
  if (!ctx->payload_buffer)
    return C_ABSTRACT_HTTP_ERR_NOMEM; /* ENOMEM fallback */

  ctx->on_message = on_msg;
  ctx->on_error = on_err;
  ctx->on_close = on_cls;
  ctx->user_data = user_data;

  ctx->state = WS_PARSER_READ_OPCODE;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Destroy a WebSocket frame parser context */
NO_DISCARD c_abstract_http_error_t
ws_parser_destroy(struct ws_parser_ctx *ctx) {
  if (ctx) {
    free(ctx->payload_buffer);
    free(ctx->reassembly_buffer);
    memset(ctx, 0, sizeof(*ctx));
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_parser_destroy_fail)
    return C_ABSTRACT_HTTP_ERR_IO;
#endif
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Feed raw bytes into the WebSocket frame parser */
NO_DISCARD c_abstract_http_error_t ws_parser_feed(struct ws_parser_ctx *ctx,
                                                  const unsigned char *chunk,
                                                  size_t len) {
  size_t i = 0;
  if (!ctx || (!chunk && len > 0)) {
    LOG_DEBUG("ws_parser_feed: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  while (i < len) {
    switch ((int)ctx->state) {
    case WS_PARSER_READ_OPCODE: {
      unsigned char b = chunk[i++];
      ctx->current_frame.fin = (b >> 7) & 1;
      ctx->current_frame.opcode = (enum c_abstract_http_ws_opcode)(b & 0x0F);

      /* Fail if any RSV bits are set */
      if (b & 0x70) {
        if (ctx->on_error) {
          c_abstract_http_error_t cb_rc =
              ctx->on_error(C_ABSTRACT_HTTP_ERR_WS_FRAMING, ctx->user_data);
          if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
            return cb_rc;
        }
        return C_ABSTRACT_HTTP_ERR_WS_FRAMING;
      }

      /* Fail if control frame is fragmented */
      if (!ctx->current_frame.fin && ctx->current_frame.opcode >= 0x08) {
        if (ctx->on_error) {
          c_abstract_http_error_t cb_rc =
              ctx->on_error(C_ABSTRACT_HTTP_ERR_WS_FRAMING, ctx->user_data);
          if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
            return cb_rc;
        }
        return C_ABSTRACT_HTTP_ERR_WS_FRAMING;
      }

      ctx->state = WS_PARSER_READ_LEN;
      break;
    }
    case WS_PARSER_READ_LEN: {
      unsigned char b = chunk[i++];
      unsigned char base_len = b & 0x7F;
      ctx->current_frame.mask = (b >> 7) & 1;

      if (base_len >= 126 && ctx->current_frame.opcode >= 0x08) {
        if (ctx->on_error) {
          c_abstract_http_error_t cb_rc =
              ctx->on_error(C_ABSTRACT_HTTP_ERR_WS_FRAMING, ctx->user_data);
          if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
            return cb_rc;
        }
        return C_ABSTRACT_HTTP_ERR_WS_FRAMING;
      }

      if (base_len == 126) {
        ctx->state = WS_PARSER_READ_EXT_LEN_16;
        ctx->ext_len_offset = 0;
      } else if (base_len == 127) {
        ctx->state = WS_PARSER_READ_EXT_LEN_64;
        ctx->ext_len_offset = 0;
      } else {
        ctx->current_frame.payload_len = base_len;
        ctx->state = ctx->current_frame.mask ? WS_PARSER_READ_MASK
                                             : WS_PARSER_READ_PAYLOAD;
        ctx->payload_offset = 0;
      }
      break;
    }
    case WS_PARSER_READ_EXT_LEN_16: {
      ctx->ext_len_buffer[ctx->ext_len_offset++] = chunk[i++];
      if (ctx->ext_len_offset == 2) {
        uint16_t net_len;
        memcpy(&net_len, ctx->ext_len_buffer, 2);
        ctx->current_frame.payload_len = math_ws_ntohs(net_len);
        ctx->state = ctx->current_frame.mask ? WS_PARSER_READ_MASK
                                             : WS_PARSER_READ_PAYLOAD;
        ctx->payload_offset = 0;
      }
      break;
    }
    case WS_PARSER_READ_EXT_LEN_64: {
      ctx->ext_len_buffer[ctx->ext_len_offset++] = chunk[i++];
      if (ctx->ext_len_offset == 8) {
        uint64_t net_len;
        memcpy(&net_len, ctx->ext_len_buffer, 8);
        ctx->current_frame.payload_len = math_ws_ntohll(net_len);
        ctx->state = ctx->current_frame.mask ? WS_PARSER_READ_MASK
                                             : WS_PARSER_READ_PAYLOAD;
        ctx->payload_offset = 0;

        /* EMSGSIZE logic */
        if (ctx->current_frame.payload_len >
            C_ABSTRACT_HTTP_WS_MAX_FRAME_SIZE) {
          if (ctx->on_error) {
            c_abstract_http_error_t cb_rc =
                ctx->on_error(C_ABSTRACT_HTTP_ERR_MSGSIZE, ctx->user_data);
            if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
              return cb_rc;
          }
          return C_ABSTRACT_HTTP_ERR_MSGSIZE;
        }
      }
      break;
    }
    case WS_PARSER_READ_MASK: {
      ctx->current_frame.masking_key[ctx->mask_offset++] = chunk[i++];
      if (ctx->mask_offset == 4) {
        ctx->state = WS_PARSER_READ_PAYLOAD;
        ctx->payload_offset = 0;
      }
      break;
    }
    case WS_PARSER_READ_PAYLOAD: {
      size_t remaining =
          (size_t)ctx->current_frame.payload_len - ctx->payload_offset;
      size_t available = len - i;
      size_t to_copy = available < remaining ? available : remaining;

      /* Ensure payload buffer is large enough */
      if (ctx->current_frame.payload_len > ctx->payload_capacity) {
        unsigned char *new_buf = (unsigned char *)realloc(
            ctx->payload_buffer, (size_t)ctx->current_frame.payload_len);
        if (!new_buf) {
          if (ctx->on_error) {
            c_abstract_http_error_t cb_rc =
                ctx->on_error(C_ABSTRACT_HTTP_ERR_NOMEM, ctx->user_data);
            if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
              return cb_rc;
          }
          return C_ABSTRACT_HTTP_ERR_NOMEM;
        }
        ctx->payload_buffer = new_buf;
        ctx->payload_capacity = (size_t)ctx->current_frame.payload_len;
      }

      memcpy(ctx->payload_buffer + ctx->payload_offset, chunk + i, to_copy);

      /* Unmask on the fly */
      if (ctx->current_frame.mask) {
        size_t j;
        for (j = 0; j < to_copy; ++j) {
          ctx->payload_buffer[ctx->payload_offset + j] ^=
              ctx->current_frame.masking_key[(ctx->payload_offset + j) % 4];
        }
      }

      ctx->payload_offset += to_copy;
      i += to_copy;

      if (ctx->payload_offset == ctx->current_frame.payload_len) {
        /* Frame Complete */

        if (ctx->current_frame.opcode == C_ABSTRACT_HTTP_WS_OPCODE_CLOSE) {
          int status;
          status = 1005; /* Default */
          if (ctx->current_frame.payload_len >= 2) {
            uint16_t net_status;
            memcpy(&net_status, ctx->payload_buffer, 2);
            status = math_ws_ntohs(net_status);
          }
          if (ctx->on_close) {
            c_abstract_http_error_t cb_rc =
                ctx->on_close(status, ctx->user_data);
            if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
              return cb_rc;
          }
        } else if (ctx->current_frame.opcode ==
                   C_ABSTRACT_HTTP_WS_OPCODE_PING) {
          struct c_abstract_http_ws_event ev;
          ev.opcode = ctx->current_frame.opcode;
          ev.payload = ctx->payload_buffer;
          ev.payload_len = (size_t)ctx->current_frame.payload_len;
          ev.is_fin = ctx->current_frame.fin;
          if (ctx->on_message) {
            c_abstract_http_error_t cb_rc =
                ctx->on_message(&ev, ctx->user_data);
            if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
              return cb_rc;
          }
        } else if (ctx->current_frame.opcode ==
                   C_ABSTRACT_HTTP_WS_OPCODE_PONG) {
          struct c_abstract_http_ws_event ev;
          ev.opcode = ctx->current_frame.opcode;
          ev.payload = ctx->payload_buffer;
          ev.payload_len = (size_t)ctx->current_frame.payload_len;
          ev.is_fin = ctx->current_frame.fin;
          if (ctx->on_message) {
            c_abstract_http_error_t cb_rc =
                ctx->on_message(&ev, ctx->user_data);
            if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
              return cb_rc;
          }
        } else {
          /* Data Frame (Text or Binary or Continuation) */
          if (ctx->current_frame.opcode ==
                  C_ABSTRACT_HTTP_WS_OPCODE_CONTINUATION &&
              !ctx->in_fragment && ctx->reassembly_offset == 0) {
            if (ctx->on_error) {
              c_abstract_http_error_t cb_rc =
                  ctx->on_error(C_ABSTRACT_HTTP_ERR_WS_FRAMING, ctx->user_data);
              if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
                return cb_rc;
            }
            return C_ABSTRACT_HTTP_ERR_WS_FRAMING;
          }
          if (!ctx->current_frame.fin) {
            /* Fragmented message */
            if (ctx->current_frame.opcode !=
                    C_ABSTRACT_HTTP_WS_OPCODE_CONTINUATION &&
                (ctx->in_fragment || ctx->reassembly_offset > 0)) {
              /* EPROTO: new data frame before old
               * continuation finished */
              if (ctx->on_error) {
                c_abstract_http_error_t cb_rc = ctx->on_error(
                    C_ABSTRACT_HTTP_ERR_WS_FRAMING, ctx->user_data);
                if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
                  return cb_rc;
              }
              return C_ABSTRACT_HTTP_ERR_WS_FRAMING;
            }
            if (!ctx->in_fragment) {
              ctx->in_fragment = 1;
              ctx->fragment_opcode = ctx->current_frame.opcode;
            }

            /* Expand reassembly buffer */
            if ((uint64_t)ctx->reassembly_offset +
                    ctx->current_frame.payload_len >
                (uint64_t)ctx->reassembly_capacity) {
              uint64_t needed_cap = (uint64_t)ctx->reassembly_offset +
                                    ctx->current_frame.payload_len;
              uint64_t new_cap64 =
                  ctx->reassembly_capacity == 0
                      ? (uint64_t)4096U
                      : (uint64_t)ctx->reassembly_capacity * (uint64_t)2U;
              size_t new_cap;
              while (new_cap64 < needed_cap)
                new_cap64 *= (uint64_t)2U;

              /* Memory limit bounds check */
              if (new_cap64 > (uint64_t)C_ABSTRACT_HTTP_WS_MAX_FRAME_SIZE ||
                  new_cap64 > (uint64_t)((size_t)-1)) {
                if (ctx->on_error) {
                  c_abstract_http_error_t cb_rc = ctx->on_error(
                      C_ABSTRACT_HTTP_ERR_MSGSIZE, ctx->user_data);
                  if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
                    return cb_rc;
                }
                return C_ABSTRACT_HTTP_ERR_MSGSIZE;
              }
              new_cap = (size_t)new_cap64;

              {
                unsigned char *new_buf =
                    (unsigned char *)realloc(ctx->reassembly_buffer, new_cap);
                if (!new_buf) {
                  if (ctx->on_error) {
                    c_abstract_http_error_t cb_rc = ctx->on_error(
                        C_ABSTRACT_HTTP_ERR_NOMEM, ctx->user_data);
                    if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
                      return cb_rc;
                  }
                  return C_ABSTRACT_HTTP_ERR_NOMEM;
                }
                ctx->reassembly_buffer = new_buf;
                ctx->reassembly_capacity = new_cap;
              }
            }

            memcpy(ctx->reassembly_buffer + ctx->reassembly_offset,
                   ctx->payload_buffer, (size_t)ctx->current_frame.payload_len);
            ctx->reassembly_offset += (size_t)ctx->current_frame.payload_len;

          } else {
            /* Final frame */
            struct c_abstract_http_ws_event ev;
            if (ctx->current_frame.opcode !=
                    C_ABSTRACT_HTTP_WS_OPCODE_CONTINUATION &&
                (ctx->in_fragment || ctx->reassembly_offset > 0)) {
              if (ctx->on_error) {
                c_abstract_http_error_t cb_rc = ctx->on_error(
                    C_ABSTRACT_HTTP_ERR_WS_FRAMING, ctx->user_data);
                if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
                  return cb_rc;
              }
              return C_ABSTRACT_HTTP_ERR_WS_FRAMING;
            }
            ev.opcode = (ctx->in_fragment && ctx->fragment_opcode != 0)
                            ? ctx->fragment_opcode
                            : ctx->current_frame.opcode;
            ev.is_fin = 1;

            if (ctx->in_fragment || ctx->reassembly_offset > 0) {
              /* Expand to fit final chunk */
              if (ctx->reassembly_offset + ctx->current_frame.payload_len >
                  ctx->reassembly_capacity) {
                size_t new_cap = ctx->reassembly_offset +
                                 (size_t)ctx->current_frame.payload_len;
                unsigned char *new_buf =
                    (unsigned char *)realloc(ctx->reassembly_buffer, new_cap);
                if (!new_buf) {
                  if (ctx->on_error) {
                    c_abstract_http_error_t cb_rc = ctx->on_error(
                        C_ABSTRACT_HTTP_ERR_NOMEM, ctx->user_data);
                    if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
                      return cb_rc;
                  }
                  return C_ABSTRACT_HTTP_ERR_NOMEM;
                }
                ctx->reassembly_buffer = new_buf;
                ctx->reassembly_capacity = new_cap;
              }
              memcpy(ctx->reassembly_buffer + ctx->reassembly_offset,
                     ctx->payload_buffer,
                     (size_t)ctx->current_frame.payload_len);
              ctx->reassembly_offset += (size_t)ctx->current_frame.payload_len;

              ev.payload = ctx->reassembly_buffer;
              ev.payload_len = ctx->reassembly_offset;
              ctx->reassembly_offset = 0; /* Reset for next message */
              ctx->in_fragment = 0;
              ctx->fragment_opcode = C_ABSTRACT_HTTP_WS_OPCODE_CONTINUATION;
              if (ctx->on_message) {
                c_abstract_http_error_t cb_rc =
                    ctx->on_message(&ev, ctx->user_data);
                if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
                  return cb_rc;
              }
            } else {
              /* Single frame message */
              ev.payload = ctx->payload_buffer;
              ev.payload_len = (size_t)ctx->current_frame.payload_len;
              if (ctx->on_message) {
                c_abstract_http_error_t cb_rc =
                    ctx->on_message(&ev, ctx->user_data);
                if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
                  return cb_rc;
              }
            }
          }
        }

        /* Reset for next frame */
        ctx->state = WS_PARSER_READ_OPCODE;
        ctx->mask_offset = 0;
        ctx->ext_len_offset = 0;
        memset(&ctx->current_frame, 0, sizeof(ctx->current_frame));
      }
      break;
    }
    default: {
      if (ctx->on_error) {
        c_abstract_http_error_t cb_rc =
            ctx->on_error(C_ABSTRACT_HTTP_ERR_WS_FRAMING, ctx->user_data);
        if (cb_rc != C_ABSTRACT_HTTP_SUCCESS)
          return cb_rc;
      }
      return C_ABSTRACT_HTTP_ERR_WS_FRAMING;
    }
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
