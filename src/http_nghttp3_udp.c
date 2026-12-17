/*
 * @file http_nghttp3_udp.c
 * @brief Real-network ngtcp2 UDP socket pump, TLS 1.3 crypto callbacks, SPKI
 * pin verification, and HTTP/3 client session initialization.
 */

/* clang-format off */
#include "http_nghttp3_udp.h"
/* clang-format on */

#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_NGHTTP3)
/**
 * @brief Query current wall/monotonic clock in nanoseconds for `ngtcp2_tstamp`.
 * @param out_ns Output timestamp in nanoseconds.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_real_now_ns(ngtcp2_tstamp *out_ns) {
#if defined(_WIN32)
  FILETIME ft;
  ULARGE_INTEGER uli;
  if (!out_ns) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  GetSystemTimeAsFileTime(&ft);
  uli.LowPart = ft.dwLowDateTime;
  uli.HighPart = ft.dwHighDateTime;
  *out_ns = (ngtcp2_tstamp)uli.QuadPart * (ngtcp2_tstamp)100U;
  return C_ABSTRACT_HTTP_SUCCESS;
#else
  struct timeval tv;
  ngtcp2_tstamp ns_per_s = (ngtcp2_tstamp)1000000UL * (ngtcp2_tstamp)1000UL;
  if (!out_ns) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  gettimeofday(&tv, NULL);
  *out_ns = (ngtcp2_tstamp)tv.tv_sec * ns_per_s +
            (ngtcp2_tstamp)tv.tv_usec * (ngtcp2_tstamp)1000UL;
  return C_ABSTRACT_HTTP_SUCCESS;
#endif
}

/**
 * @brief Put UDP socket @p fd into non-blocking mode.
 * @param fd Open UDP socket descriptor.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD static c_abstract_http_error_t
ngh3_real_set_nonblock(ngh3_udp_sock_t fd) {
#if defined(_WIN32)
  u_long nb = 1UL;
  return ioctlsocket(fd, FIONBIO, &nb) == 0 ? C_ABSTRACT_HTTP_SUCCESS
                                            : C_ABSTRACT_HTTP_ERR_IO;
#else
  int fl = fcntl(fd, F_GETFL, 0);
  if (fl < 0 || fcntl(fd, F_SETFL, fl | O_NONBLOCK) < 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
#endif
}

/** @brief Dispatch an enum-returning helper inside a void ngtcp2 callback */
#define NGH3_VOID_CB_DISPATCH(expr)                                            \
  do {                                                                         \
    c_abstract_http_error_t _ngh3_rc = (expr);                                 \
    if (_ngh3_rc != C_ABSTRACT_HTTP_SUCCESS) {                                 \
      LOG_DEBUG("ngh3_cb: helper returned %d", (int)_ngh3_rc);                 \
    }                                                                          \
  } while (0)

/**
 * @brief Fill @p dest with CSPRNG bytes or deterministic fallback bytes.
 * @param dest Destination buffer.
 * @param destlen Requested byte length.
 * @return C_ABSTRACT_HTTP_SUCCESS or RNG error enum.
 */
NO_DISCARD static c_abstract_http_error_t ngh3_real_rand_impl(uint8_t *dest,
                                                              size_t destlen) {
  c_abstract_http_error_t rc = c_abstract_http_random_bytes(dest, destlen);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    memset(dest, 0x42, destlen);
    return rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Populate random bytes requested by ngtcp2 callbacks.
 * @param dest Destination buffer.
 * @param destlen Requested byte length.
 * @param rand_ctx Optional ngtcp2 random context.
 */
static void ngh3_real_rand_cb(uint8_t *dest, size_t destlen,
                              const ngtcp2_rand_ctx *rand_ctx) {
  if (rand_ctx) {
  }
  NGH3_VOID_CB_DISPATCH(ngh3_real_rand_impl(dest, destlen));
}

#if defined(NGTCP2_VERSION_NUM) && NGTCP2_VERSION_NUM >= 0x011600
/**
 * @brief Generate a new connection ID and stateless reset token (`ngtcp2`
 * >= 1.22).
 * @param conn Active ngtcp2 connection.
 * @param cid Output connection ID structure.
 * @param token Output stateless reset token structure.
 * @param cidlen Requested CID byte length.
 * @param user_data Connection user pointer.
 * @return 0 on success, negative ngtcp2 error code on failure.
 */
static int ngh3_real_get_new_cid2_cb(ngtcp2_conn *conn, ngtcp2_cid *cid,
                                     ngtcp2_stateless_reset_token *token,
                                     size_t cidlen, void *user_data) {
  c_abstract_http_error_t rc;
  if (conn || user_data) {
  }
  rc = c_abstract_http_random_bytes(cid->data, cidlen);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return NGTCP2_ERR_CALLBACK_FAILURE;
  }
  rc = c_abstract_http_random_bytes(token->data, sizeof(token->data));
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return NGTCP2_ERR_CALLBACK_FAILURE;
  }
  cid->datalen = cidlen;
  return 0;
}
#else
/**
 * @brief Generate a new connection ID and stateless reset token (`ngtcp2`
 * < 1.22).
 * @param conn Active ngtcp2 connection.
 * @param cid Output connection ID structure.
 * @param token Output stateless reset token buffer.
 * @param cidlen Requested CID byte length.
 * @param user_data Connection user pointer.
 * @return 0 on success, negative ngtcp2 error code on failure.
 */
static int ngh3_real_get_new_cid_cb(ngtcp2_conn *conn, ngtcp2_cid *cid,
                                    uint8_t *token, size_t cidlen,
                                    void *user_data) {
  c_abstract_http_error_t rc;
  if (conn || user_data) {
  }
  rc = c_abstract_http_random_bytes(cid->data, cidlen);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return NGTCP2_ERR_CALLBACK_FAILURE;
  }
  rc = c_abstract_http_random_bytes(token, NGTCP2_STATELESS_RESET_TOKENLEN);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return NGTCP2_ERR_CALLBACK_FAILURE;
  }
  cid->datalen = cidlen;
  return 0;
}
#endif

/**
 * @brief Forward incoming QUIC STREAM payload frames from `ngtcp2` into
 * `nghttp3_conn_read_stream`.
 * @param conn Active ngtcp2 connection.
 * @param flags Stream data flags (`NGTCP2_STREAM_DATA_FLAG_FIN`, etc.).
 * @param stream_id QUIC stream identifier.
 * @param offset Byte offset within the stream.
 * @param data Stream payload buffer.
 * @param datalen Stream payload byte length.
 * @param user_data Session pointer (`struct ngh3_real_udp_sess *`).
 * @param stream_user_data Per-stream user pointer.
 * @return 0 on success, or `NGTCP2_ERR_CALLBACK_FAILURE` on error.
 */
static int ngh3_real_recv_stream_data_cb(ngtcp2_conn *conn, uint32_t flags,
                                         int64_t stream_id, uint64_t offset,
                                         const uint8_t *data, size_t datalen,
                                         void *user_data,
                                         void *stream_user_data) {
  struct ngh3_real_udp_sess *s = (struct ngh3_real_udp_sess *)user_data;
  int fin = (flags & NGTCP2_STREAM_DATA_FLAG_FIN) ? 1 : 0;
  nghttp3_ssize nconsumed;
  if (offset || stream_user_data) {
  }
  if (!s || !s->h3conn) {
    return 0;
  }
  nconsumed =
      nghttp3_conn_read_stream(s->h3conn, stream_id, data, datalen, fin);
  if (nconsumed < 0) {
    return NGTCP2_ERR_CALLBACK_FAILURE;
  }
  ngtcp2_conn_extend_max_stream_offset(conn, stream_id, (uint64_t)nconsumed);
  ngtcp2_conn_extend_max_offset(conn, (uint64_t)nconsumed);
  return 0;
}

/**
 * @brief Notify `nghttp3` of acknowledged QUIC stream data bytes.
 * @param conn Active ngtcp2 connection.
 * @param stream_id QUIC stream identifier.
 * @param offset Acknowledged byte offset.
 * @param datalen Acknowledged byte count.
 * @param user_data Session pointer (`struct ngh3_real_udp_sess *`).
 * @param stream_user_data Per-stream user pointer.
 * @return 0 on success, or `NGTCP2_ERR_CALLBACK_FAILURE` on error.
 */
static int ngh3_real_acked_stream_data_cb(ngtcp2_conn *conn, int64_t stream_id,
                                          uint64_t offset, uint64_t datalen,
                                          void *user_data,
                                          void *stream_user_data) {
  struct ngh3_real_udp_sess *s = (struct ngh3_real_udp_sess *)user_data;
  if (conn || offset || stream_user_data) {
  }
  if (s && s->h3conn &&
      nghttp3_conn_add_ack_offset(s->h3conn, stream_id, datalen) != 0) {
    return NGTCP2_ERR_CALLBACK_FAILURE;
  }
  return 0;
}

/**
 * @brief Notify `nghttp3` when a QUIC stream closes.
 * @param conn Active ngtcp2 connection.
 * @param flags Stream close flags.
 * @param stream_id Closed QUIC stream identifier.
 * @param app_error_code Application error code.
 * @param user_data Session pointer (`struct ngh3_real_udp_sess *`).
 * @param stream_user_data Per-stream user pointer.
 * @return 0 on success, or `NGTCP2_ERR_CALLBACK_FAILURE` on error.
 */
static int ngh3_real_stream_close_cb(ngtcp2_conn *conn, uint32_t flags,
                                     int64_t stream_id, uint64_t app_error_code,
                                     void *user_data, void *stream_user_data) {
  struct ngh3_real_udp_sess *s = (struct ngh3_real_udp_sess *)user_data;
  if (conn || stream_user_data) {
  }
  if (!(flags & NGTCP2_STREAM_CLOSE_FLAG_APP_ERROR_CODE_SET)) {
    app_error_code = NGHTTP3_H3_NO_ERROR;
  }
  if (s && s->h3conn) {
    int rv = nghttp3_conn_close_stream(s->h3conn, stream_id, app_error_code);
    if (rv != 0 && rv != NGHTTP3_ERR_STREAM_NOT_FOUND) {
      return NGTCP2_ERR_CALLBACK_FAILURE;
    }
  }
  return 0;
}

/**
 * @brief Unblock flow-controlled `nghttp3` stream when `MAX_STREAM_DATA` grows.
 * @param conn Active ngtcp2 connection.
 * @param stream_id QUIC stream identifier.
 * @param max_data Updated maximum stream data credit.
 * @param user_data Session pointer (`struct ngh3_real_udp_sess *`).
 * @param stream_user_data Per-stream user pointer.
 * @return 0 on success, or `NGTCP2_ERR_CALLBACK_FAILURE` on error.
 */
static int ngh3_real_extend_max_stream_data_cb(ngtcp2_conn *conn,
                                               int64_t stream_id,
                                               uint64_t max_data,
                                               void *user_data,
                                               void *stream_user_data) {
  struct ngh3_real_udp_sess *s = (struct ngh3_real_udp_sess *)user_data;
  if (conn || max_data || stream_user_data) {
  }
  if (s && s->h3conn &&
      nghttp3_conn_unblock_stream(s->h3conn, stream_id) != 0) {
    return NGTCP2_ERR_CALLBACK_FAILURE;
  }
  return 0;
}

#if defined(CAH_NGTCP2_HAVE_OSSL) || defined(CAH_NGTCP2_HAVE_QUICTLS) ||       \
    defined(CAH_NGTCP2_HAVE_GNUTLS) || defined(CAH_NGTCP2_HAVE_PICOTLS)
/**
 * @brief Resolve `ngtcp2_conn *` from `ngtcp2_crypto_conn_ref`.
 * @param conn_ref Crypto connection reference.
 * @return Bound `ngtcp2_conn *` handle.
 */
static ngtcp2_conn *ngh3_real_get_conn_cb(ngtcp2_crypto_conn_ref *conn_ref) {
  struct ngh3_real_udp_sess *s =
      (struct ngh3_real_udp_sess *)conn_ref->user_data;
  return s->qconn;
}

/**
 * @brief Wire standard `ngtcp2_crypto_*_cb` TLS 1.3 callbacks into @p qcbs.
 * @param qcbs Destination `ngtcp2_callbacks` table.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t
ngh3_real_wire_crypto_cbs(ngtcp2_callbacks *qcbs) {
  qcbs->client_initial = ngtcp2_crypto_client_initial_cb;
  qcbs->recv_crypto_data = ngtcp2_crypto_recv_crypto_data_cb;
  qcbs->encrypt = ngtcp2_crypto_encrypt_cb;
  qcbs->decrypt = ngtcp2_crypto_decrypt_cb;
  qcbs->hp_mask = ngtcp2_crypto_hp_mask_cb;
  qcbs->recv_retry = ngtcp2_crypto_recv_retry_cb;
  qcbs->update_key = ngtcp2_crypto_update_key_cb;
  qcbs->delete_crypto_aead_ctx = ngtcp2_crypto_delete_crypto_aead_ctx_cb;
  qcbs->delete_crypto_cipher_ctx = ngtcp2_crypto_delete_crypto_cipher_ctx_cb;
#if defined(NGTCP2_VERSION_NUM) && NGTCP2_VERSION_NUM >= 0x011600
  qcbs->get_path_challenge_data2 = ngtcp2_crypto_get_path_challenge_data2_cb;
#else
  qcbs->get_path_challenge_data = ngtcp2_crypto_get_path_challenge_data_cb;
#endif
  qcbs->version_negotiation = ngtcp2_crypto_version_negotiation_cb;
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

/*
 * @brief Release a real UDP + TLS 1.3 QUIC session and close its UDP socket.
 * @param ctx Owning transport context.
 * @param qconn Active ngtcp2 connection or NULL.
 * @param h3conn Active nghttp3 connection or NULL.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD c_abstract_http_error_t
cah_ngh3_real_free_sess(struct HttpTransportContext *ctx, ngtcp2_conn *qconn,
                        nghttp3_conn *h3conn) {
  struct ngh3_real_udp_sess *s =
      (struct ngh3_real_udp_sess *)ctx->active_real_sess;
  ctx->active_real_sess = NULL;
  if (!h3conn && s) {
    h3conn = s->h3conn;
  }
  if (!qconn && s) {
    qconn = s->qconn;
  }
  if (h3conn) {
    nghttp3_conn_del(h3conn);
  }
  if (qconn) {
    ngtcp2_conn_del(qconn);
  }
  if (s) {
    s->h3conn = NULL;
    s->qconn = NULL;
#if defined(CAH_NGTCP2_HAVE_OSSL)
    if (s->ssl) {
      SSL_set_app_data(s->ssl, NULL);
      SSL_free(s->ssl);
      s->ssl = NULL;
    }
    if (s->ossl_ctx) {
      ngtcp2_crypto_ossl_ctx_del(s->ossl_ctx);
      s->ossl_ctx = NULL;
    }
    if (s->ssl_ctx) {
      SSL_CTX_free(s->ssl_ctx);
      s->ssl_ctx = NULL;
    }
#elif defined(CAH_NGTCP2_HAVE_QUICTLS)
    if (s->ssl) {
      SSL_set_app_data(s->ssl, NULL);
      SSL_free(s->ssl);
      s->ssl = NULL;
    }
    if (s->ssl_ctx) {
      SSL_CTX_free(s->ssl_ctx);
      s->ssl_ctx = NULL;
    }
#elif defined(CAH_NGTCP2_HAVE_GNUTLS)
    if (s->has_gtls_sess) {
      gnutls_deinit(s->gtls_sess);
    }
    if (s->has_gtls_cred) {
      gnutls_certificate_free_credentials(s->gtls_cred);
    }
#elif defined(CAH_NGTCP2_HAVE_PICOTLS)
    if (s->has_ptls) {
      if (s->has_ptls_session) {
        ngtcp2_crypto_picotls_deconfigure_session(&s->ptls_cctx);
        s->has_ptls_session = 0;
      }
      if (s->ptls_cctx.ptls) {
        ptls_free(s->ptls_cctx.ptls);
        s->ptls_cctx.ptls = NULL;
      }
      ngtcp2_crypto_picotls_deinit(&s->ptls_cctx);
      s->has_ptls = 0;
    }
#endif
    if (s->udp_fd != NGH3_INVALID_SOCK) {
      NGH3_CLOSE_SOCK(s->udp_fd);
    }
    free(s);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Release a real UDP + TLS 1.3 QUIC session while preserving
 * @p primary_rc.
 * @param ctx Owning transport context.
 * @param qconn Active ngtcp2 connection or NULL.
 * @param h3conn Active nghttp3 connection or NULL.
 * @param primary_rc Primary operation status to preserve if non-zero.
 * @return @p primary_rc if non-zero, otherwise `cah_ngh3_real_free_sess`
 * status.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_real_free_sess_with_err(
    struct HttpTransportContext *ctx, ngtcp2_conn *qconn, nghttp3_conn *h3conn,
    c_abstract_http_error_t primary_rc) {
  c_abstract_http_error_t frc = cah_ngh3_real_free_sess(ctx, qconn, h3conn);
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return primary_rc != C_ABSTRACT_HTTP_SUCCESS ? primary_rc : frc;
  }
  return primary_rc;
}

#if defined(CAH_NGTCP2_HAVE_PICOTLS)
/**
 * @brief Void-returning CSPRNG trampoline matching
 * `ptls_context_t.random_bytes` signature without function-pointer ABI casting.
 * @param buf Destination byte buffer.
 * @param len Byte count to fill.
 */
static void ngh3_ptls_random_bytes_cb(void *buf, size_t len) {
  c_abstract_http_error_t rrc = c_abstract_http_random_bytes(buf, len);
  if (rrc != C_ABSTRACT_HTTP_SUCCESS && buf && len > 0U) {
    memset(buf, 0, len);
  }
}
#endif

/**
 * @brief Initialize TLS 1.3 native handle (`ossl` / `quictls` / `gnutls` /
 * `picotls`) and bind onto `s->qconn`.
 * @param s Active real UDP QUIC session.
 * @param cfg HTTP configuration (custom CA, mTLS, verify_peer).
 * @param conn_host Target server SNI hostname.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
ngh3_real_bind_tls13(struct ngh3_real_udp_sess *s, const struct HttpConfig *cfg,
                     const char *conn_host) {
#if defined(CAH_NGTCP2_HAVE_OSSL) || defined(CAH_NGTCP2_HAVE_QUICTLS)
  static const unsigned char k_h3_alpn[] = {2, 'h', '3'};
  if (conn_host || cfg) {
  }
#if defined(CAH_NGTCP2_HAVE_OSSL)
  if (ngtcp2_crypto_ossl_init() != 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#else
  if (ngtcp2_crypto_quictls_init() != 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  s->ssl_ctx = SSL_CTX_new(TLS_client_method());
  if (!s->ssl_ctx) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
#if !defined(CAH_NGTCP2_HAVE_OSSL)
  if (ngtcp2_crypto_quictls_configure_client_context(s->ssl_ctx) != 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  SSL_CTX_set_verify(
      s->ssl_ctx,
      (cfg && !cfg->verify_peer) ? SSL_VERIFY_NONE : SSL_VERIFY_PEER, NULL);
  if (cfg && cfg->ca_path) {
    if (SSL_CTX_load_verify_locations(s->ssl_ctx, cfg->ca_path, NULL) != 1) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
  } else if (!cfg || !cfg->ca_buffer || cfg->ca_buffer_len == 0U) {
    SSL_CTX_set_default_verify_paths(s->ssl_ctx);
  }
#if !defined(C_ABSTRACT_HTTP_USE_WOLFSSL)
  if (cfg && cfg->ca_buffer && cfg->ca_buffer_len > 0U) {
    BIO *cbio =
        BIO_new_mem_buf((const void *)cfg->ca_buffer, (int)cfg->ca_buffer_len);
    X509_STORE *st = SSL_CTX_get_cert_store(s->ssl_ctx);
    int added = 0;
    if (!cbio || !st) {
      if (cbio) {
        BIO_free(cbio);
      }
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    for (;;) {
      X509 *xc = PEM_read_bio_X509(cbio, NULL, NULL, NULL);
      if (!xc) {
        break;
      }
      if (X509_STORE_add_cert(st, xc) == 1) {
        added = 1;
      }
      X509_free(xc);
    }
    BIO_free(cbio);
    if (!added) {
      const unsigned char *dp = cfg->ca_buffer;
      X509 *dxc = d2i_X509(NULL, &dp, (long)cfg->ca_buffer_len);
      if (!dxc) {
        return C_ABSTRACT_HTTP_ERR_ACCES;
      }
      added = (X509_STORE_add_cert(st, dxc) == 1) ? 1 : 0;
      X509_free(dxc);
      if (!added) {
        return C_ABSTRACT_HTTP_ERR_ACCES;
      }
    }
  }
#endif
  if (cfg && cfg->client_cert_path && cfg->client_key_path) {
    if (SSL_CTX_use_certificate_chain_file(s->ssl_ctx, cfg->client_cert_path) !=
            1 ||
        SSL_CTX_use_PrivateKey_file(s->ssl_ctx, cfg->client_key_path,
                                    SSL_FILETYPE_PEM) != 1) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
  }
  s->ssl = SSL_new(s->ssl_ctx);
  if (!s->ssl) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
#if defined(CAH_NGTCP2_HAVE_OSSL)
  if (ngtcp2_crypto_ossl_ctx_new(&s->ossl_ctx, s->ssl) != 0 ||
      ngtcp2_crypto_ossl_configure_client_session(s->ssl) != 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  s->conn_ref.get_conn = ngh3_real_get_conn_cb;
  s->conn_ref.user_data = s;
  SSL_set_app_data(s->ssl, &s->conn_ref);
  SSL_set_connect_state(s->ssl);
  SSL_set_alpn_protos(s->ssl, k_h3_alpn, (unsigned int)sizeof(k_h3_alpn));
  if (conn_host && conn_host[0] != '\0') {
    SSL_set_tlsext_host_name(s->ssl, conn_host);
  }
#if defined(CAH_NGTCP2_HAVE_OSSL)
  ngtcp2_conn_set_tls_native_handle(s->qconn, s->ossl_ctx);
#else
  ngtcp2_conn_set_tls_native_handle(s->qconn, s->ssl);
#endif
  return C_ABSTRACT_HTTP_SUCCESS;
#elif defined(CAH_NGTCP2_HAVE_GNUTLS)
  gnutls_datum_t alpn_h3;
  if (gnutls_certificate_allocate_credentials(&s->gtls_cred) != 0) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  s->has_gtls_cred = 1;
  if (cfg && cfg->ca_path) {
    if (gnutls_certificate_set_x509_trust_file(s->gtls_cred, cfg->ca_path,
                                               GNUTLS_X509_FMT_PEM) < 0) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
  } else if (!cfg || !cfg->ca_buffer || cfg->ca_buffer_len == 0U) {
    gnutls_certificate_set_x509_system_trust(s->gtls_cred);
  }
  if (cfg && cfg->ca_buffer && cfg->ca_buffer_len > 0U) {
    gnutls_datum_t ca_mem;
    ca_mem.data = cfg->ca_buffer;
    ca_mem.size = (unsigned int)cfg->ca_buffer_len;
    if (gnutls_certificate_set_x509_trust_mem(s->gtls_cred, &ca_mem,
                                              GNUTLS_X509_FMT_PEM) < 0 &&
        gnutls_certificate_set_x509_trust_mem(s->gtls_cred, &ca_mem,
                                              GNUTLS_X509_FMT_DER) < 0) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
  }
  if (cfg && cfg->client_cert_path && cfg->client_key_path) {
    if (gnutls_certificate_set_x509_key_file(
            s->gtls_cred, cfg->client_cert_path, cfg->client_key_path,
            GNUTLS_X509_FMT_PEM) < 0) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
  }
  if (gnutls_init(&s->gtls_sess, GNUTLS_CLIENT | GNUTLS_ENABLE_EARLY_DATA |
                                     GNUTLS_NO_END_OF_EARLY_DATA) != 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  s->has_gtls_sess = 1;
  if (ngtcp2_crypto_gnutls_configure_client_session(s->gtls_sess) != 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  s->conn_ref.get_conn = ngh3_real_get_conn_cb;
  s->conn_ref.user_data = s;
  gnutls_session_set_ptr(s->gtls_sess, &s->conn_ref);
  gnutls_credentials_set(s->gtls_sess, GNUTLS_CRD_CERTIFICATE, s->gtls_cred);
  alpn_h3.data = (unsigned char *)"h3";
  alpn_h3.size = 2U;
  gnutls_alpn_set_protocols(s->gtls_sess, &alpn_h3, 1, GNUTLS_ALPN_MANDATORY);
  if (conn_host && conn_host[0] != '\0') {
    gnutls_server_name_set(s->gtls_sess, GNUTLS_NAME_DNS, conn_host,
                           strlen(conn_host));
  }
  ngtcp2_conn_set_tls_native_handle(s->qconn, s->gtls_sess);
  return C_ABSTRACT_HTTP_SUCCESS;
#elif defined(CAH_NGTCP2_HAVE_PICOTLS)
  if (cfg) {
  }
  if (ngtcp2_crypto_picotls_init() != 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  ngtcp2_crypto_picotls_ctx_init(&s->ptls_cctx);
  s->has_ptls = 1;
  memset(&s->ptls_ctx, 0, sizeof(s->ptls_ctx));
  s->ptls_ctx.random_bytes = ngh3_ptls_random_bytes_cb;
  s->ptls_ctx.get_time = &ptls_get_time;
  if (ngtcp2_crypto_picotls_configure_client_context(&s->ptls_ctx) != 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  s->ptls_cctx.ptls = ptls_client_new(&s->ptls_ctx);
  if (!s->ptls_cctx.ptls) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memset(s->ptls_exts, 0, sizeof(s->ptls_exts));
  s->ptls_cctx.handshake_properties.additional_extensions = s->ptls_exts;
  if (ngtcp2_crypto_picotls_configure_client_session(&s->ptls_cctx, s->qconn) !=
      0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  s->has_ptls_session = 1;
  s->conn_ref.get_conn = ngh3_real_get_conn_cb;
  s->conn_ref.user_data = s;
  *ptls_get_data_ptr(s->ptls_cctx.ptls) = &s->conn_ref;
  if (conn_host && conn_host[0] != '\0') {
    ptls_set_server_name(s->ptls_cctx.ptls, conn_host, strlen(conn_host));
  }
  ngtcp2_conn_set_tls_native_handle(s->qconn, &s->ptls_cctx);
  return C_ABSTRACT_HTTP_SUCCESS;
#else
  if (s || cfg || conn_host) {
  }
  return C_ABSTRACT_HTTP_ERR_NOTSUP;
#endif
}

/**
 * @brief Verify post-handshake peer X.509 certificate SPKI SHA-256 pin when
 * configured.
 * @param s Active real UDP QUIC session.
 * @param cfg HTTP configuration.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_ACCES.
 */
NO_DISCARD static c_abstract_http_error_t
ngh3_real_verify_spki_pin(struct ngh3_real_udp_sess *s,
                          const struct HttpConfig *cfg) {
  if (!cfg || !cfg->cert_pin_sha256 || cfg->cert_pin_sha256[0] == '\0') {
    if (s) {
    }
    return C_ABSTRACT_HTTP_SUCCESS;
  }
#if defined(CAH_NGTCP2_HAVE_OSSL) || defined(CAH_NGTCP2_HAVE_QUICTLS)
  {
    X509 *peer = SSL_get_peer_certificate(s->ssl);
    unsigned char *spki_der = NULL;
    int spki_len;
    c_abstract_http_error_t prc;
    if (!peer) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    spki_len = i2d_X509_PUBKEY(X509_get_X509_PUBKEY(peer), &spki_der);
    X509_free(peer);
    if (spki_len <= 0 || !spki_der) {
      if (spki_der) {
        OPENSSL_free(spki_der);
      }
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    prc = c_abstract_http_verify_spki_pin_sha256(spki_der, (size_t)spki_len,
                                                 cfg->cert_pin_sha256);
    if (prc != C_ABSTRACT_HTTP_SUCCESS) {
      OPENSSL_free(spki_der);
      return prc;
    }
    OPENSSL_free(spki_der);
    return C_ABSTRACT_HTTP_SUCCESS;
  }
#elif defined(CAH_NGTCP2_HAVE_GNUTLS)
  {
    unsigned int list_size = 0;
    const gnutls_datum_t *certs =
        gnutls_certificate_get_peers(s->gtls_sess, &list_size);
    gnutls_x509_crt_t crt = NULL;
    gnutls_pubkey_t pubkey = NULL;
    gnutls_datum_t spki = {NULL, 0};
    c_abstract_http_error_t prc;
    if (!certs || list_size == 0U || gnutls_x509_crt_init(&crt) < 0) {
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    if (gnutls_x509_crt_import(crt, &certs[0], GNUTLS_X509_FMT_DER) < 0 ||
        gnutls_pubkey_init(&pubkey) < 0) {
      gnutls_x509_crt_deinit(crt);
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    if (gnutls_pubkey_import_x509(pubkey, crt, 0) < 0 ||
        gnutls_pubkey_export2(pubkey, GNUTLS_X509_FMT_DER, &spki) < 0) {
      gnutls_pubkey_deinit(pubkey);
      gnutls_x509_crt_deinit(crt);
      return C_ABSTRACT_HTTP_ERR_ACCES;
    }
    prc = c_abstract_http_verify_spki_pin_sha256(spki.data, (size_t)spki.size,
                                                 cfg->cert_pin_sha256);
    if (prc != C_ABSTRACT_HTTP_SUCCESS) {
      gnutls_free(spki.data);
      gnutls_pubkey_deinit(pubkey);
      gnutls_x509_crt_deinit(crt);
      return prc;
    }
    gnutls_free(spki.data);
    gnutls_pubkey_deinit(pubkey);
    gnutls_x509_crt_deinit(crt);
    return C_ABSTRACT_HTTP_SUCCESS;
  }
#else
  if (s) {
  }
  return C_ABSTRACT_HTTP_ERR_ACCES;
#endif
}

/*
 * @brief Perform non-blocking UDP `sendto` flush, timer expiry check, and
 * `recvfrom` drain on @p s without sleeping.
 * @param s Active real UDP QUIC session.
 * @param h3_ready Non-zero once HTTP/3 control streams are bound.
 * @param deadline_ns Absolute timeout deadline in nanoseconds.
 * @return C_ABSTRACT_HTTP_SUCCESS, C_ABSTRACT_HTTP_ERR_TIMEOUT, or I/O error.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_real_io_nonblock(
    struct ngh3_real_udp_sess *s, int h3_ready, ngtcp2_tstamp deadline_ns) {
  uint8_t pkt[1452];
  ngtcp2_path_storage ps;
  ngtcp2_pkt_info pi;
  ngtcp2_tstamp ts = 0U;
  c_abstract_http_error_t rc = cah_ngh3_real_now_ns(&ts);

  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  if (ts >= deadline_ns) {
    return C_ABSTRACT_HTTP_ERR_TIMEOUT;
  }

  if (ts >= ngtcp2_conn_get_expiry(s->qconn)) {
    int hrc = ngtcp2_conn_handle_expiry(s->qconn, ts);
    if (hrc != 0) {
      return hrc == NGTCP2_ERR_IDLE_CLOSE ? C_ABSTRACT_HTTP_ERR_TIMEOUT
                                          : C_ABSTRACT_HTTP_ERR_CONNREFUSED;
    }
  }

  for (;;) {
    uint8_t rx[2048];
    struct sockaddr_storage rx_remote;
    socklen_t rx_remote_len = (socklen_t)sizeof(rx_remote);
    ngtcp2_path rx_path;
    ngtcp2_tstamp rx_ts = 0U;
    int nr = (int)recvfrom(s->udp_fd, (char *)rx, sizeof(rx), 0,
                           (struct sockaddr *)&rx_remote, &rx_remote_len);
    if (nr < 0) {
#if defined(_WIN32)
      int werr = WSAGetLastError();
      if (werr == WSAEWOULDBLOCK) {
        break;
      }
      return C_ABSTRACT_HTTP_ERR_CONNREFUSED;
#else
      if (errno == EAGAIN
#if defined(EWOULDBLOCK) && (!defined(EAGAIN) || (EWOULDBLOCK != EAGAIN))
          || errno == EWOULDBLOCK
#endif
      ) {
        break;
      }
      if (errno == EINTR) {
        continue;
      }
      return C_ABSTRACT_HTTP_ERR_CONNREFUSED;
#endif
    }
    if (nr == 0) {
      break;
    }
    rc = cah_ngh3_real_now_ns(&rx_ts);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    memset(&rx_path, 0, sizeof(rx_path));
    rx_path.local.addr = (ngtcp2_sockaddr *)&s->local_addr;
    rx_path.local.addrlen = s->local_len;
    rx_path.remote.addr = (ngtcp2_sockaddr *)&rx_remote;
    rx_path.remote.addrlen = (ngtcp2_socklen)rx_remote_len;
    memset(&pi, 0, sizeof(pi));
    if (ngtcp2_conn_read_pkt(s->qconn, &rx_path, &pi, rx, (size_t)nr, rx_ts) !=
        0) {
      return C_ABSTRACT_HTTP_ERR_CONNREFUSED;
    }
  }

  ngtcp2_path_storage_zero(&ps);
  for (;;) {
    nghttp3_vec h3v[8];
    nghttp3_ssize vcnt = 0;
    int64_t stream_id = -1;
    int fin = 0;
    uint32_t wflags = NGTCP2_WRITE_STREAM_FLAG_NONE;
    ngtcp2_ssize ndatalen = -1;
    ngtcp2_ssize nwrite;
    ngtcp2_tstamp tx_ts = 0U;
    const struct sockaddr *dst_sa;
    socklen_t dst_len;

    if (h3_ready && s->h3conn) {
      vcnt = nghttp3_conn_writev_stream(s->h3conn, &stream_id, &fin, h3v, 8);
      if (vcnt < 0) {
        return C_ABSTRACT_HTTP_ERR_IO;
      }
      if (fin) {
        wflags |= NGTCP2_WRITE_STREAM_FLAG_FIN;
      }
      if (vcnt > 0 || stream_id != -1) {
        wflags |= NGTCP2_WRITE_STREAM_FLAG_MORE;
      }
    }

    rc = cah_ngh3_real_now_ns(&tx_ts);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    memset(&pi, 0, sizeof(pi));
    nwrite = ngtcp2_conn_writev_stream(
        s->qconn, &ps.path, &pi, pkt, sizeof(pkt), &ndatalen, wflags, stream_id,
        (const ngtcp2_vec *)h3v, (size_t)(vcnt > 0 ? vcnt : 0), tx_ts);
    if (nwrite < 0) {
      if (nwrite == NGTCP2_ERR_WRITE_MORE && h3_ready && ndatalen >= 0) {
        if (nghttp3_conn_add_write_offset(s->h3conn, stream_id,
                                          (size_t)ndatalen) != 0) {
          return C_ABSTRACT_HTTP_ERR_IO;
        }
        continue;
      }
      if (nwrite == NGTCP2_ERR_STREAM_DATA_BLOCKED && h3_ready) {
        nghttp3_conn_block_stream(s->h3conn, stream_id);
        continue;
      }
      if (nwrite == NGTCP2_ERR_STREAM_SHUT_WR && h3_ready) {
        nghttp3_conn_shutdown_stream_write(s->h3conn, stream_id);
        continue;
      }
      return C_ABSTRACT_HTTP_ERR_CONNREFUSED;
    }
    if (h3_ready && ndatalen >= 0) {
      if (nghttp3_conn_add_write_offset(s->h3conn, stream_id,
                                        (size_t)ndatalen) != 0) {
        return C_ABSTRACT_HTTP_ERR_IO;
      }
    }
    if (nwrite == 0) {
      break;
    }
    dst_sa = ps.path.remote.addrlen > 0
                 ? (const struct sockaddr *)ps.path.remote.addr
                 : (const struct sockaddr *)&s->remote_addr;
    dst_len = ps.path.remote.addrlen > 0 ? (socklen_t)ps.path.remote.addrlen
                                         : (socklen_t)s->remote_len;
    if (sendto(s->udp_fd, (const char *)pkt, (int)nwrite, 0, dst_sa, dst_len) <
        0) {
#if defined(_WIN32)
      if (WSAGetLastError() != WSAEWOULDBLOCK)
#else
      if (errno != EAGAIN
#if defined(EWOULDBLOCK) && (!defined(EAGAIN) || (EWOULDBLOCK != EAGAIN))
          && errno != EWOULDBLOCK
#endif
          && errno != EINTR)
#endif
      {
        return C_ABSTRACT_HTTP_ERR_CONNREFUSED;
      }
      break;
    }
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Pump one round of outbound QUIC + HTTP/3 UDP datagrams via `sendto`,
 * wait up to QUIC expiry, and drain inbound UDP datagrams via `recvfrom`.
 * @param s Active real UDP QUIC session.
 * @param h3_ready Non-zero once HTTP/3 control streams are bound.
 * @param deadline_ns Absolute timeout deadline in nanoseconds.
 * @return C_ABSTRACT_HTTP_SUCCESS, C_ABSTRACT_HTTP_ERR_TIMEOUT, or I/O error.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_real_step_udp(
    struct ngh3_real_udp_sess *s, int h3_ready, ngtcp2_tstamp deadline_ns) {
  c_abstract_http_error_t rc =
      cah_ngh3_real_io_nonblock(s, h3_ready, deadline_ns);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  /* Wait on UDP readability up to min(QUIC timer expiry, deadline) */
  {
    ngtcp2_tstamp exp_ns = ngtcp2_conn_get_expiry(s->qconn);
    ngtcp2_tstamp now_ns = 0U;
    ngtcp2_tstamp wait_ns;
    fd_set rfds;
    struct timeval tv;
    int sel_rc;

    rc = cah_ngh3_real_now_ns(&now_ns);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
    wait_ns = deadline_ns > now_ns ? (deadline_ns - now_ns) : 0U;

    if (exp_ns != UINT64_MAX) {
      ngtcp2_tstamp rem_exp = exp_ns > now_ns ? (exp_ns - now_ns) : 0U;
      if (rem_exp < wait_ns) {
        wait_ns = rem_exp;
      }
    }
    if (wait_ns > (ngtcp2_tstamp)50000000UL) {
      wait_ns = (ngtcp2_tstamp)50000000UL;
    }
    FD_ZERO(&rfds);
    FD_SET(s->udp_fd, &rfds);
    {
      ngtcp2_tstamp ns_per_s = (ngtcp2_tstamp)1000000UL * (ngtcp2_tstamp)1000UL;
      tv.tv_sec = (long)(wait_ns / ns_per_s);
      tv.tv_usec = (int)((wait_ns % ns_per_s) / (ngtcp2_tstamp)1000UL);
    }
    sel_rc = select((int)s->udp_fd + 1, &rfds, NULL, NULL, &tv);
    if (sel_rc < 0) {
#if !defined(_WIN32)
      if (errno == EINTR) {
        return C_ABSTRACT_HTTP_SUCCESS;
      }
#endif
      return C_ABSTRACT_HTTP_ERR_IO;
    }
  }

  return cah_ngh3_real_io_nonblock(s, h3_ready, deadline_ns);
}

/*
 * @brief Compute absolute QUIC operation deadline in nanoseconds.
 * @param ctx Owning HTTP transport context.
 * @param out_deadline Output deadline timestamp in nanoseconds.
 * @return C_ABSTRACT_HTTP_SUCCESS or clock error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_ngh3_real_deadline_ns(
    const struct HttpTransportContext *ctx, ngtcp2_tstamp *out_deadline) {
  unsigned int t_ms = ctx->timeout_ms > 0U ? ctx->timeout_ms : 10000U;
  ngtcp2_tstamp now_ns = 0U;
  c_abstract_http_error_t rc;
  if (!out_deadline) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (ctx->config.connect_timeout_ms > 0 &&
      (unsigned int)ctx->config.connect_timeout_ms < t_ms) {
    t_ms = (unsigned int)ctx->config.connect_timeout_ms;
  }
  rc = cah_ngh3_real_now_ns(&now_ns);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  *out_deadline = now_ns + (ngtcp2_tstamp)t_ms * (ngtcp2_tstamp)1000000UL;
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

/*
 * @brief Open and bind ngtcp2 + nghttp3 client connection & control streams.
 * @param ctx Transport context.
 * @param conn_host Target QUIC authority/proxy hostname.
 * @param conn_port Target QUIC UDP port.
 * @param out_qconn Output ngtcp2 connection handle.
 * @param out_h3conn Output nghttp3 connection handle.
 * @return C_ABSTRACT_HTTP_SUCCESS or error code.
 */
NO_DISCARD c_abstract_http_error_t
cah_ngh3_open_h3_session(struct HttpTransportContext *ctx,
                         const char *conn_host, unsigned short conn_port,
                         ngtcp2_conn **out_qconn, nghttp3_conn **out_h3conn) {
  nghttp3_callbacks cbs;
  ngtcp2_conn *qconn = NULL;
  nghttp3_conn *h3conn = NULL;
  int64_t ctrl_id = 0;
  int64_t qenc_id = 0;
  int64_t qdec_id = 0;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_NGHTTP3)
  struct addrinfo hints;
  struct addrinfo *ai = NULL;
  struct ngh3_real_udp_sess *s = NULL;
  char port_str[16];
  ngtcp2_cid dcid;
  ngtcp2_cid scid;
  ngtcp2_path path;
  ngtcp2_callbacks qcbs;
  ngtcp2_tstamp dl_ns = 0U;
  int qrc;
#endif

#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_NGHTTP3)
  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_DGRAM;
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(port_str, sizeof(port_str), "%u", (unsigned int)conn_port);
#else
  c89stringutils_snprintf(port_str, sizeof(port_str), "%u",
                          (unsigned int)conn_port);
#endif
  if (getaddrinfo(conn_host, port_str, &hints, &ai) != 0 || !ai) {
    rc = C_ABSTRACT_HTTP_ERR_HOSTUNREACH;
    goto cleanup;
  }

  s = (struct ngh3_real_udp_sess *)calloc(1, sizeof(*s));
  if (!s) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }
  s->udp_fd = NGH3_INVALID_SOCK;
  s->ctx = ctx;
  ctx->active_real_sess = s;

  s->udp_fd = socket(ai->ai_family, SOCK_DGRAM, 0);
  if (s->udp_fd == NGH3_INVALID_SOCK) {
    rc = C_ABSTRACT_HTTP_ERR_CONNREFUSED;
    goto cleanup;
  }
  {
    struct sockaddr_storage bind_sa;
    socklen_t bind_len = 0;
    memset(&bind_sa, 0, sizeof(bind_sa));
    if (ai->ai_family == AF_INET) {
      struct sockaddr_in *b4 = (struct sockaddr_in *)&bind_sa;
      b4->sin_family = AF_INET;
      bind_len = (socklen_t)sizeof(*b4);
    } else {
      bind_sa.ss_family = ai->ai_family;
      bind_len = (socklen_t)ai->ai_addrlen;
    }
    if (bind(s->udp_fd, (const struct sockaddr *)&bind_sa, bind_len) != 0) {
      rc = C_ABSTRACT_HTTP_ERR_CONNREFUSED;
      goto cleanup;
    }
  }
  rc = ngh3_real_set_nonblock(s->udp_fd);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  memcpy(&s->remote_addr, ai->ai_addr, ai->ai_addrlen);
  s->remote_len = (ngtcp2_socklen)ai->ai_addrlen;
  s->local_len = (ngtcp2_socklen)sizeof(s->local_addr);
  if (getsockname(s->udp_fd, (struct sockaddr *)&s->local_addr,
                  (socklen_t *)&s->local_len) != 0) {
    s->local_addr.ss_family = ai->ai_family;
    s->local_len = (ngtcp2_socklen)ai->ai_addrlen;
  }
  freeaddrinfo(ai);
  ai = NULL;

  memset(&dcid, 0, sizeof(dcid));
  memset(&scid, 0, sizeof(scid));
  dcid.datalen = 16;
  scid.datalen = 16;
  rc = c_abstract_http_random_bytes(dcid.data, dcid.datalen);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = c_abstract_http_random_bytes(scid.data, scid.datalen);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  memset(&path, 0, sizeof(path));
  path.local.addr = (ngtcp2_sockaddr *)&s->local_addr;
  path.local.addrlen = s->local_len;
  path.remote.addr = (ngtcp2_sockaddr *)&s->remote_addr;
  path.remote.addrlen = s->remote_len;
  memset(&qcbs, 0, sizeof(qcbs));
  qcbs.rand = ngh3_real_rand_cb;
#if defined(NGTCP2_VERSION_NUM) && NGTCP2_VERSION_NUM >= 0x011600
  qcbs.get_new_connection_id2 = ngh3_real_get_new_cid2_cb;
#else
  qcbs.get_new_connection_id = ngh3_real_get_new_cid_cb;
#endif
  qcbs.recv_stream_data = ngh3_real_recv_stream_data_cb;
  qcbs.acked_stream_data_offset = ngh3_real_acked_stream_data_cb;
  qcbs.stream_close = ngh3_real_stream_close_cb;
  qcbs.extend_max_stream_data = ngh3_real_extend_max_stream_data_cb;
#if defined(CAH_NGTCP2_HAVE_OSSL) || defined(CAH_NGTCP2_HAVE_QUICTLS) ||       \
    defined(CAH_NGTCP2_HAVE_GNUTLS) || defined(CAH_NGTCP2_HAVE_PICOTLS)
  rc = ngh3_real_wire_crypto_cbs(&qcbs);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
#endif
  rc = cah_ngh3_real_now_ns(&ctx->q_settings.initial_ts);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  ctx->q_params.original_dcid = dcid;
  ctx->q_params.original_dcid_present = 1;
  ctx->q_params.initial_max_streams_uni = 3;
  ctx->q_params.initial_max_streams_bidi = 32;
  ctx->q_params.initial_max_data = 1048576U;
  ctx->q_params.initial_max_stream_data_bidi_local = 262144U;
  ctx->q_params.initial_max_stream_data_bidi_remote = 262144U;
  ctx->q_params.initial_max_stream_data_uni = 262144U;
  qrc =
      ngtcp2_conn_client_new(&qconn, &dcid, &scid, &path, NGTCP2_PROTO_VER_V1,
                             &qcbs, &ctx->q_settings, &ctx->q_params, NULL, s);
  if (qrc != 0) {
    rc = C_ABSTRACT_HTTP_ERR_CONNREFUSED;
    goto cleanup;
  }
  s->qconn = qconn;

  rc = ngh3_real_bind_tls13(s, &ctx->config, conn_host);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  /* Drive non-blocking UDP TLS 1.3 handshake until peer uni stream credits
   * arrive */
  rc = cah_ngh3_real_deadline_ns(ctx, &dl_ns);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  while (!ngtcp2_conn_get_handshake_completed(qconn) ||
         ngtcp2_conn_get_streams_uni_left(qconn) < 3U) {
    rc = cah_ngh3_real_step_udp(s, 0, dl_ns);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }
  rc = ngh3_real_verify_spki_pin(s, &ctx->config);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
#else
  if (ngtcp2_conn_client_new(&qconn, conn_host, conn_port, &ctx->q_settings,
                             &ctx->q_params) != 0) {
    rc = C_ABSTRACT_HTTP_ERR_CONNREFUSED;
    goto cleanup;
  }
#endif

  memset(&cbs, 0, sizeof(cbs));
  cbs.recv_header = cah_ngh3_cb_recv_header;
  cbs.recv_data = cah_ngh3_cb_recv_data;
  cbs.end_stream = cah_ngh3_cb_end_stream;

  if (nghttp3_conn_client_new(&h3conn, &cbs, &ctx->h3_settings, NULL, ctx) !=
      0) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_NGHTTP3)
  if (ctx->active_real_sess) {
    ((struct ngh3_real_udp_sess *)ctx->active_real_sess)->h3conn = h3conn;
  }
#endif

  if (ngtcp2_conn_open_uni_stream(qconn, &ctrl_id, NULL) != 0 ||
      ngtcp2_conn_open_uni_stream(qconn, &qenc_id, NULL) != 0 ||
      ngtcp2_conn_open_uni_stream(qconn, &qdec_id, NULL) != 0 ||
      nghttp3_conn_bind_control_stream(h3conn, ctrl_id) != 0 ||
      nghttp3_conn_bind_qpack_streams(h3conn, qenc_id, qdec_id) != 0) {
    rc = C_ABSTRACT_HTTP_ERR_IO;
    goto cleanup;
  }

  *out_qconn = qconn;
  *out_h3conn = h3conn;
  return C_ABSTRACT_HTTP_SUCCESS;

cleanup:
#if !defined(C_ABSTRACT_HTTP_TEST_OOM) ||                                      \
    defined(C_ABSTRACT_HTTP_HAVE_REAL_NGHTTP3)
  if (ai) {
    freeaddrinfo(ai);
  }
  return cah_ngh3_real_free_sess_with_err(ctx, qconn, h3conn, rc);
#else
  if (h3conn) {
    nghttp3_conn_del(h3conn);
  }
  if (qconn) {
    ngtcp2_conn_del(qconn);
  }
  return rc;
#endif
}
