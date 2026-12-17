/**
 * @file http_ws.c
 * @brief WebSocket client session lifecycle, synchronous read loop, async
 * thread-pool/loop dispatch, and masked frame queueing/closing APIs.
 */

/* clang-format off */
#if defined(_WIN32) || defined(__WIN32__) || defined(__WINDOWS__)
#ifndef _WIN32_WINNT
/** @brief Target Windows Vista+ API level */
#define _WIN32_WINNT 0x0600
#endif
#ifndef WIN32_LEAN_AND_MEAN
/** @brief Exclude rarely-used APIs from Win32 headers */
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#elif !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
#include <unistd.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "c_abstract_http/http_ws.h"
#include "c_abstract_http/log.h"
#include "c_abstract_http/thread_pool.h"
#include "http_ws_parser.h"
#include "http_ws_upgrade.h"
#include "ws_config.h"
/* clang-format on */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Fault-injection flag for condition variable init failure */
extern int g_mock_cond_init_fail;
/** @brief Fault-injection flag for mutex destruction failure */
extern int g_mock_mutex_free_fail;
/** @brief Fault-injection flag for condition variable destruction failure */
extern int g_mock_cond_free_fail;
/** @brief Fault-injection flag for WebSocket send-queue allocation failure */
extern int g_mock_queue_malloc_fail;
#endif

/**
 * @brief Streaming upload callback draining queued outgoing WebSocket frames.
 * @param user_data Pointer to struct ws_stream_ctx.
 * @param buf Destination upload buffer.
 * @param buf_len Maximum bytes to copy into buf.
 * @param out_read Output byte count written (0 signals EOF).
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on synchronization failure.
 */
NO_DISCARD static c_abstract_http_error_t
ws_read_chunk_cb(void *user_data, void *buf, size_t buf_len, size_t *out_read) {
  c_abstract_http_error_t rc;
  struct ws_stream_ctx *sctx = (struct ws_stream_ctx *)user_data;
  if (!sctx)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  rc = abstract_http_mutex_lock(sctx->mutex);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("ws_read_chunk_cb: mutex lock failed with %d", (int)rc);
    return rc;
  }
  while (sctx->queue_len == 0 && !sctx->close_requested) {
    /* Wait for data or close */
    rc = abstract_http_cond_wait(sctx->cond, sctx->mutex);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      c_abstract_http_error_t u_rc = abstract_http_mutex_unlock(sctx->mutex);
      if (u_rc != C_ABSTRACT_HTTP_SUCCESS) {
        LOG_DEBUG("ws_read_chunk_cb: unlock error %d", (int)u_rc);
        return u_rc;
      }
      LOG_DEBUG("ws_read_chunk_cb: cond_wait failed with %d", (int)rc);
      return rc;
    }
  }

  if (sctx->queue_len > 0) {
    size_t to_copy = sctx->queue_len;
    if (to_copy > buf_len)
      to_copy = buf_len;
    memcpy(buf, sctx->queue, to_copy);

    memmove(sctx->queue, sctx->queue + to_copy, sctx->queue_len - to_copy);
    sctx->queue_len -= to_copy;
    *out_read = to_copy;
  } else {
    /* queue_len == 0 and close_requested == 1 */
    *out_read = 0; /* EOF */
  }

  rc = abstract_http_mutex_unlock(sctx->mutex);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    LOG_DEBUG("ws_read_chunk_cb: mutex unlock failed with %d", (int)rc);
    return rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Close a raw socket descriptor (balancing Winsock ref if owned) and
 * return `orig_rc`.
 * @param sctx WebSocket stream context.
 * @param fd Socket descriptor to close.
 * @param orig_rc Status enum to return.
 * @return `orig_rc`.
 */
NO_DISCARD c_abstract_http_error_t cah_ws_close_fd_and_return(
    struct ws_stream_ctx *sctx, int fd, c_abstract_http_error_t orig_rc) {
#if defined(_WIN32)
  closesocket((SOCKET)fd);
  if (sctx && sctx->wsa_started) {
    sctx->wsa_started = 0;
    WSACleanup();
  }
#elif !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
  (void)sctx;
  close(fd);
#else
  (void)sctx;
  (void)fd;
#endif
  return orig_rc;
}

/**
 * @brief Detach from event loop and close the owned upgraded socket fd if open.
 * @param sctx WebSocket stream context.
 * @param orig_rc Fallback return status when socket removal succeeds.
 * @return Event-loop removal error if non-zero, otherwise @p orig_rc.
 */
NO_DISCARD static c_abstract_http_error_t
ws_detach_and_close_fd(struct ws_stream_ctx *sctx,
                       c_abstract_http_error_t orig_rc) {
  if (sctx->loop_registered && sctx->loop && sctx->has_upgraded_fd) {
    int fd = sctx->upgraded_fd;
    c_abstract_http_error_t rm_rc;
    sctx->loop_registered = 0;
    sctx->has_upgraded_fd = 0;
    sctx->upgraded_fd = -1;
    rm_rc = http_loop_remove_fd(sctx->loop, fd);
    if (rm_rc != C_ABSTRACT_HTTP_SUCCESS) {
      return cah_ws_close_fd_and_return(sctx, fd, rm_rc);
    }
    return cah_ws_close_fd_and_return(sctx, fd, orig_rc);
  }
  if (sctx->has_upgraded_fd) {
    int fd = sctx->upgraded_fd;
    sctx->has_upgraded_fd = 0;
    sctx->upgraded_fd = -1;
    return cah_ws_close_fd_and_return(sctx, fd, orig_rc);
  }
  return orig_rc;
}

/*
 * @brief Detach from event loop and close the owned upgraded socket if open.
 * @param sctx WebSocket stream context.
 * @return C_ABSTRACT_HTTP_SUCCESS or event-loop/TLS removal error enum.
 */
NO_DISCARD c_abstract_http_error_t
cah_ws_close_upgraded_socket(struct ws_stream_ctx *sctx) {
  if (sctx->tls_session) {
    void *ts = sctx->tls_session;
    c_abstract_http_error_t tls_rc;
    sctx->tls_session = NULL;
    sctx->tls_want = 0;
    tls_rc = sctx->tls_hooks.close(ts);
    if (tls_rc != C_ABSTRACT_HTTP_SUCCESS) {
      return ws_detach_and_close_fd(sctx, tls_rc);
    }
  }
  return ws_detach_and_close_fd(sctx, C_ABSTRACT_HTTP_SUCCESS);
}

#if !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
/*
 * @brief Close upgraded socket and propagate cleanup or primary error enum.
 * @param sctx WebSocket stream context.
 * @param orig_rc Primary error enum.
 * @return Cleanup error if socket removal fails, otherwise `orig_rc`.
 */
NO_DISCARD c_abstract_http_error_t cah_ws_fail_upgraded_socket(
    struct ws_stream_ctx *sctx, c_abstract_http_error_t orig_rc) {
  c_abstract_http_error_t cl_rc;
  cl_rc = cah_ws_close_upgraded_socket(sctx);
  if (cl_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return cl_rc;
  }
  return orig_rc;
}
#endif

/**
 * @brief Destroy and free a WebSocket streaming queue context.
 * @param sctx Streaming context pointer (may be NULL).
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on mutex/cond cleanup failure.
 */
NO_DISCARD static c_abstract_http_error_t
ws_stream_ctx_free(struct ws_stream_ctx *sctx) {
  c_abstract_http_error_t sc_rc = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t pr_rc = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t m_rc = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t c_rc = C_ABSTRACT_HTTP_SUCCESS;

  if (!sctx)
    return C_ABSTRACT_HTTP_SUCCESS;

  sc_rc = cah_ws_close_upgraded_socket(sctx);
  if (sc_rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto ws_free_parser;
  }
ws_free_parser:;
  if (sctx->has_async_parser) {
    sctx->has_async_parser = 0;
    pr_rc = ws_parser_destroy(&sctx->async_parser);
    if (pr_rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto ws_free_mutex;
    }
  }
ws_free_mutex:;
  if (sctx->mutex) {
    struct AbstractHttpMutex *m = sctx->mutex;
    sctx->mutex = NULL;
    m_rc = abstract_http_mutex_free(m);
    if (m_rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto ws_free_cond;
    }
  }
ws_free_cond:;
  if (sctx->cond) {
    struct AbstractHttpCond *c = sctx->cond;
    sctx->cond = NULL;
    c_rc = abstract_http_cond_free(c);
    if (c_rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto ws_free_mem;
    }
  }
ws_free_mem:;
  if (sctx->queue)
    free(sctx->queue);
  free(sctx);

  if (sc_rc != C_ABSTRACT_HTTP_SUCCESS)
    return sc_rc;
  if (pr_rc != C_ABSTRACT_HTTP_SUCCESS)
    return pr_rc;
  if (m_rc != C_ABSTRACT_HTTP_SUCCESS)
    return m_rc;
  if (c_rc != C_ABSTRACT_HTTP_SUCCESS)
    return c_rc;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Initialize a WebSocket condition variable with OOM fault-injection
 * support.
 * @param cond Output pointer receiving the initialized condition variable.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, or error code on failure.
 */
NO_DISCARD static c_abstract_http_error_t
ws_cond_init_checked(struct AbstractHttpCond **cond) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_cond_init_fail)
    return C_ABSTRACT_HTTP_ERR_IO;
#endif
  return abstract_http_cond_init(cond);
}

NO_DISCARD c_abstract_http_error_t c_abstract_http_ws_init(
    struct HttpRequest *req, const struct c_abstract_http_ws_config *config) {
  char key[25] = {0};
  c_abstract_http_error_t res = C_ABSTRACT_HTTP_SUCCESS;
  int created_ctx = 0;
  size_t orig_hdr_count = 0;

  if (!req)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  orig_hdr_count = req->headers.count;
  created_ctx = (req->ws_ctx == NULL) ? 1 : 0;
  if (!req->ws_ctx) {
    struct ws_stream_ctx *sctx =
        (struct ws_stream_ctx *)calloc(1, sizeof(struct ws_stream_ctx));
    if (!sctx)
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    res = abstract_http_mutex_init(&sctx->mutex);
    if (res != C_ABSTRACT_HTTP_SUCCESS) {
      free(sctx);
      return (c_abstract_http_error_t)res;
    }
    res = ws_cond_init_checked(&sctx->cond);
    if (res != C_ABSTRACT_HTTP_SUCCESS) {
      {
        c_abstract_http_error_t rc_tmp = abstract_http_mutex_free(sctx->mutex);
        if (rc_tmp != C_ABSTRACT_HTTP_SUCCESS) {
          free(sctx);
          return rc_tmp;
        }
      }
      free(sctx);
      return (c_abstract_http_error_t)res;
    }
    sctx->queue_cap = 4096;
    sctx->queue = (unsigned char *)malloc(sctx->queue_cap);
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_queue_malloc_fail) {
      free(sctx->queue);
      sctx->queue = NULL;
    }
#endif
    if (!sctx->queue) {
      {
        c_abstract_http_error_t rc_tmp = abstract_http_cond_free(sctx->cond);
        if (rc_tmp != C_ABSTRACT_HTTP_SUCCESS) {
          c_abstract_http_error_t rc_mtx;
          rc_mtx = abstract_http_mutex_free(sctx->mutex);
          if (rc_mtx != C_ABSTRACT_HTTP_SUCCESS) {
            free(sctx);
            return rc_mtx;
          }
          free(sctx);
          return rc_tmp;
        }
      }
      {
        c_abstract_http_error_t rc_tmp = abstract_http_mutex_free(sctx->mutex);
        if (rc_tmp != C_ABSTRACT_HTTP_SUCCESS) {
          free(sctx);
          return rc_tmp;
        }
      }
      free(sctx);
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    req->ws_ctx = sctx;
    req->read_chunk = ws_read_chunk_cb;
    req->read_chunk_user_data = sctx;
  }

  res = ws_generate_key(key);
  if (res != C_ABSTRACT_HTTP_SUCCESS)
    goto cleanup;

  res = http_headers_add(&req->headers, "Upgrade", "websocket");
  if (res != C_ABSTRACT_HTTP_SUCCESS)
    goto cleanup;

  res = http_headers_add(&req->headers, "Connection", "Upgrade");
  if (res != C_ABSTRACT_HTTP_SUCCESS)
    goto cleanup;

  res = http_headers_add(&req->headers, "Sec-WebSocket-Key", key);
  if (res != C_ABSTRACT_HTTP_SUCCESS)
    goto cleanup;

  res = http_headers_add(&req->headers, "Sec-WebSocket-Version", "13");
  if (res != C_ABSTRACT_HTTP_SUCCESS)
    goto cleanup;

  if (config && config->subprotocols) {
    res = http_headers_add(&req->headers, "Sec-WebSocket-Protocol",
                           config->subprotocols);
    if (res != C_ABSTRACT_HTTP_SUCCESS)
      goto cleanup;
  }

  if (config && config->custom_headers) {
    int i = 0;
    while (config->custom_headers[i] && config->custom_headers[i + 1]) {
      res = http_headers_add(&req->headers, config->custom_headers[i],
                             config->custom_headers[i + 1]);
      if (res != C_ABSTRACT_HTTP_SUCCESS)
        goto cleanup;
      i += 2;
    }
  }

  return C_ABSTRACT_HTTP_SUCCESS;

cleanup:
  while (req->headers.count > orig_hdr_count) {
    req->headers.count--;
    free(req->headers.headers[req->headers.count].key);
    req->headers.headers[req->headers.count].key = NULL;
    free(req->headers.headers[req->headers.count].value);
    req->headers.headers[req->headers.count].value = NULL;
  }
  if (created_ctx && req->ws_ctx) {
    struct ws_stream_ctx *sctx = (struct ws_stream_ctx *)req->ws_ctx;
    c_abstract_http_error_t frc;
    req->ws_ctx = NULL;
    req->read_chunk = NULL;
    req->read_chunk_user_data = NULL;
    frc = ws_stream_ctx_free(sctx);
    if (frc != C_ABSTRACT_HTTP_SUCCESS) {
      return frc;
    }
  }
  return res;
}

/* Execute a synchronous WebSocket read loop */
NO_DISCARD c_abstract_http_error_t c_abstract_http_ws_sync_read_loop(
    struct HttpClient *client, struct HttpRequest *req,
    c_abstract_http_ws_on_message on_msg, c_abstract_http_ws_on_error on_err,
    c_abstract_http_ws_on_close on_close, void *user_data,
    volatile int *exit_flag) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t p_rc = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t r_rc = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t w_rc = C_ABSTRACT_HTTP_SUCCESS;
  struct HttpResponse *res = NULL;
  struct ws_parser_ctx parser;
  int parser_inited = 0;
  cah_cppcheck_mut_ptr(exit_flag);

  if (!client || !req) {
    LOG_DEBUG("c_abstract_http_ws_sync_read_loop: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  if (exit_flag && *exit_flag)
    return C_ABSTRACT_HTTP_SUCCESS;

  if (!client->send) {
    return cah_ws_sync_upgraded_socket_loop(client, req, on_msg, on_err,
                                            on_close, user_data, exit_flag);
  }

  rc = c_abstract_http_ws_init(req, NULL);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto notify_err;
  }

  rc = ws_parser_init(&parser, on_msg, on_err, on_close, user_data);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto notify_err;
  }
  parser_inited = 1;

  rc = client->send(client->transport, req, &res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto notify_err;
  }
  if (!res) {
    goto notify_err;
  }

  if (res->body && res->body_len > 0) {
    rc = ws_parser_feed(&parser, (const unsigned char *)res->body,
                        res->body_len);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto notify_err;
    }
  }

  if (on_close) {
    rc = on_close(200, user_data);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }
  goto cleanup;

notify_err:;
  if (on_err) {
    c_abstract_http_error_t saved_err = rc;
    rc = on_err(saved_err, user_data);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    rc = saved_err;
  }

cleanup:;
  if (parser_inited) {
    p_rc = ws_parser_destroy(&parser);
    if (p_rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup_res;
    }
  }
cleanup_res:;
  if (res) {
    struct HttpResponse *tmp_res = res;
    res = NULL;
    r_rc = http_response_free(tmp_res);
    if (r_rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(tmp_res);
      goto cleanup_ws;
    }
    free(tmp_res);
  }
cleanup_ws:;
  w_rc = c_abstract_http_ws_free(req);
  if (w_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return w_rc;
  }
  if (p_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return p_rc;
  }
  if (r_rc != C_ABSTRACT_HTTP_SUCCESS) {
    return r_rc;
  }
  return rc;
}

/**
 * @brief Background worker task running the WebSocket read loop asynchronously.
 * @param arg Owned pointer to struct c_abstract_http_ws_async_ctx.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t
c_abstract_http_ws_async_task(void *arg) {
  c_abstract_http_error_t err;
  struct c_abstract_http_ws_async_ctx *ctx =
      (struct c_abstract_http_ws_async_ctx *)arg;
  volatile int exit_flag = 0;
  if (!ctx)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  err = c_abstract_http_ws_sync_read_loop(ctx->client, ctx->req, ctx->on_msg,
                                          ctx->on_err, ctx->on_close,
                                          ctx->user_data, &exit_flag);
  if (err != C_ABSTRACT_HTTP_SUCCESS) {
    if (ctx->on_err) {
      c_abstract_http_error_t err_rc = ctx->on_err(err, ctx->user_data);
      if (err_rc != C_ABSTRACT_HTTP_SUCCESS) {
        free(ctx);
        return err_rc;
      }
    }
    free(ctx);
    return err;
  }
  free(ctx);
  return C_ABSTRACT_HTTP_SUCCESS;
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/**
 * @brief Test helper for WebSocket async task.
 * @param arg Owned pointer to struct c_abstract_http_ws_async_ctx.
 * @return Result from c_abstract_http_ws_async_task.
 */
NO_DISCARD c_abstract_http_error_t abstract_http_test_ws_async_task(void *arg);
/**
 * @brief Test helper for WebSocket async task.
 * @param arg Owned pointer to struct c_abstract_http_ws_async_ctx.
 * @return Result from c_abstract_http_ws_async_task.
 */
NO_DISCARD c_abstract_http_error_t abstract_http_test_ws_async_task(void *arg) {
  return c_abstract_http_ws_async_task(arg);
}
#endif

/** @brief Register an asynchronous WebSocket reader */
NO_DISCARD c_abstract_http_error_t c_abstract_http_ws_async_register(
    struct HttpClient *client, struct HttpRequest *req,
    c_abstract_http_ws_on_message on_msg, c_abstract_http_ws_on_error on_err,
    c_abstract_http_ws_on_close on_close, void *user_data) {
  c_abstract_http_error_t rc;
  struct c_abstract_http_ws_async_ctx *ctx;

  if (!client || !req) {
    LOG_DEBUG("c_abstract_http_ws_async_register: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  if (client->loop) {
    return c_abstract_http_ws_async_connect(client, req, on_msg, on_err,
                                            on_close, user_data);
  }

  if (client->thread_pool) {
    ctx = (struct c_abstract_http_ws_async_ctx *)malloc(sizeof(*ctx));
    if (!ctx) {
      LOG_DEBUG("c_abstract_http_ws_async_register: Error ENOMEM");
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    ctx->client = client;
    ctx->req = req;
    ctx->on_msg = on_msg;
    ctx->on_err = on_err;
    ctx->on_close = on_close;
    ctx->user_data = user_data;

    rc = abstract_http_thread_pool_push(client->thread_pool,
                                        c_abstract_http_ws_async_task, ctx);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      LOG_DEBUG("c_abstract_http_ws_async_register: Error "
                "thread pool push failed");
      free(ctx);
      return rc;
    }
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  LOG_DEBUG("c_abstract_http_ws_async_register: Error "
            "ENOTSUP (No thread pool "
            "available)");
  return C_ABSTRACT_HTTP_ERR_NOTSUP;
}

NO_DISCARD c_abstract_http_error_t c_abstract_http_ws_send_async(
    struct HttpRequest *req, enum c_abstract_http_ws_opcode opcode,
    const unsigned char *payload, size_t len) {
  return c_abstract_http_ws_send(req, opcode, payload, len);
}

NO_DISCARD c_abstract_http_error_t c_abstract_http_ws_send(
    struct HttpRequest *req, enum c_abstract_http_ws_opcode opcode,
    const unsigned char *payload, size_t len) {
  struct ws_stream_ctx *sctx;
  unsigned char header[10];
  size_t header_len = 0;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  unsigned char mask_key[4] = {0, 0, 0, 0};
  unsigned char *masked_payload = NULL;
  int locked = 0;
#if !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
  int need_wakeup = 0;
#endif

  if (!req || !req->ws_ctx)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  sctx = (struct ws_stream_ctx *)req->ws_ctx;

  /* Standard requires client-to-server frames to be masked */
  rc = ws_generate_mask_key(mask_key);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (len > 0) {
    masked_payload = (unsigned char *)malloc(len);
    if (!masked_payload) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
      goto cleanup;
    }
    memcpy(masked_payload, payload, len);
    rc = ws_apply_mask(masked_payload, len, mask_key);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (len <= 125) {
    rc = ws_pack_header_small(header, 1, opcode, 1, len, &header_len);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  } else if ((unsigned long)len <= 65535UL) {
    rc = ws_pack_header_medium(header, 1, opcode, 1, len, &header_len);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  } else {
    rc = ws_pack_header_large(header, 1, opcode, 1, len, &header_len);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  rc = abstract_http_mutex_lock(sctx->mutex);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  locked = 1;

  if (sctx->close_requested) {
    rc = C_ABSTRACT_HTTP_ERR_INVAL;
    goto cleanup;
  }

  /* Expand queue if necessary */
  if (sctx->queue_len + header_len + 4 + len > sctx->queue_cap) {
    size_t new_cap = sctx->queue_cap == 0 ? 4096 : sctx->queue_cap * 2;
    unsigned char *new_queue;
    while (new_cap < sctx->queue_len + header_len + 4 + len)
      new_cap *= 2;
    new_queue = (unsigned char *)realloc(sctx->queue, new_cap);
    if (!new_queue) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
      goto cleanup;
    }
    sctx->queue = new_queue;
    sctx->queue_cap = new_cap;
  }

  memcpy(sctx->queue + sctx->queue_len, header, header_len);
  sctx->queue_len += header_len;

  memcpy(sctx->queue + sctx->queue_len, mask_key, 4);
  sctx->queue_len += 4;

  if (len > 0) {
    memcpy(sctx->queue + sctx->queue_len, masked_payload, len);
    sctx->queue_len += len;
  }

#if !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
  if (sctx->has_upgraded_fd) {
    rc = cah_ws_flush_upgraded_queue_locked(sctx);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    need_wakeup = (sctx->queue_len > 0 && sctx->loop != NULL) ? 1 : 0;
    goto cleanup;
  }
#endif

  rc = abstract_http_cond_signal(sctx->cond);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

cleanup:
  if (locked) {
    c_abstract_http_error_t u_rc = abstract_http_mutex_unlock(sctx->mutex);
    if (u_rc != C_ABSTRACT_HTTP_SUCCESS) {
      LOG_DEBUG("c_abstract_http_ws_send: unlock error %d", (int)u_rc);
      free(masked_payload);
      return u_rc;
    }
  }
  free(masked_payload);
#if !defined(__MSDOS__) && !defined(__DOS__) && !defined(DOS)
  if (rc == C_ABSTRACT_HTTP_SUCCESS && need_wakeup) {
    return http_loop_wakeup(sctx->loop);
  }
#endif
  return rc;
}

/* Send a WebSocket close frame and close the stream */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_ws_close(struct HttpRequest *req, int status_code) {
  struct ws_stream_ctx *sctx;
  unsigned char payload[2];
  uint16_t net_status = math_ws_htons((uint16_t)status_code);
  int should_close = 0;
  int send_failed = 0;
  int locked = 0;
  c_abstract_http_error_t first_err = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  if (!req || !req->ws_ctx)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  sctx = (struct ws_stream_ctx *)req->ws_ctx;

  memcpy(payload, &net_status, 2);
  rc =
      c_abstract_http_ws_send(req, C_ABSTRACT_HTTP_WS_OPCODE_CLOSE, payload, 2);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    first_err = rc;
    send_failed = 1;
    goto ws_close_mark_state;
  }

ws_close_mark_state:;
  rc = abstract_http_mutex_lock(sctx->mutex);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    if (first_err == C_ABSTRACT_HTTP_SUCCESS) {
      first_err = rc;
    }
    should_close = sctx->has_upgraded_fd ? 1 : 0;
    goto ws_close_socket;
  }
  locked = 1;
  sctx->close_requested = 1;
  should_close =
      (sctx->has_upgraded_fd && (sctx->queue_len == 0 || send_failed)) ? 1 : 0;
  rc = abstract_http_cond_signal(sctx->cond);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    if (first_err == C_ABSTRACT_HTTP_SUCCESS) {
      first_err = rc;
    }
    goto ws_close_unlock;
  }

ws_close_unlock:;
  if (locked) {
    rc = abstract_http_mutex_unlock(sctx->mutex);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      LOG_DEBUG("c_abstract_http_ws_close: unlock error %d", (int)rc);
      if (first_err == C_ABSTRACT_HTTP_SUCCESS) {
        first_err = rc;
      }
      goto ws_close_socket;
    }
  }

ws_close_socket:;
  if (should_close) {
    rc = cah_ws_close_upgraded_socket(sctx);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return (C_ABSTRACT_HTTP_SUCCESS != first_err) ? first_err : rc;
    }
  }

  return (C_ABSTRACT_HTTP_SUCCESS != first_err) ? first_err
                                                : C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Register or clear custom TLS hooks on a WebSocket request */
NO_DISCARD c_abstract_http_error_t c_abstract_http_ws_set_tls_hooks(
    struct HttpRequest *req, const struct HttpRawTlsHooks *hooks) {
  struct ws_stream_ctx *sctx;
  c_abstract_http_error_t rc;

  if (!req) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (hooks && (!hooks->open || !hooks->handshake || !hooks->read ||
                !hooks->write || !hooks->close)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (!req->ws_ctx) {
    rc = c_abstract_http_ws_init(req, NULL);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }
  sctx = (struct ws_stream_ctx *)req->ws_ctx;
  if (hooks) {
    sctx->tls_hooks = *hooks;
    sctx->has_custom_tls = 1;
  } else {
    memset(&sctx->tls_hooks, 0, sizeof(sctx->tls_hooks));
    sctx->has_custom_tls = 0;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Free WebSocket stream resources attached to an HTTP request */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_ws_free(struct HttpRequest *req) {
  if (req) {
    if (req->ws_ctx) {
      struct ws_stream_ctx *sctx = (struct ws_stream_ctx *)req->ws_ctx;
      c_abstract_http_error_t rch;
      req->ws_ctx = NULL;
      if (req->read_chunk == ws_read_chunk_cb &&
          req->read_chunk_user_data == sctx) {
        req->read_chunk = NULL;
        req->read_chunk_user_data = NULL;
      }
      rch = ws_stream_ctx_free(sctx);
      if (rch != C_ABSTRACT_HTTP_SUCCESS)
        return rch;
      return C_ABSTRACT_HTTP_SUCCESS;
    } else {
      return ws_stream_ctx_free(NULL);
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
