/**
 * @file crypto_tls_providers.c
 * @brief Third-party C TLS socket providers
 * (OpenSSL/LibreSSL/BoringSSL/wolfSSL, MbedTLS, and GnuTLS).
 */

/* clang-format off */
#include "crypto_tls_providers.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#if !defined(C_ABSTRACT_HTTP_TEST_OOM)
#if defined(C_ABSTRACT_HTTP_USE_WOLFSSL)
#include <wolfssl/options.h>
#include <wolfssl/openssl/err.h>
#include <wolfssl/openssl/ssl.h>
#include <wolfssl/openssl/x509.h>
#elif defined(C_ABSTRACT_HTTP_USE_OPENSSL) || defined(C_ABSTRACT_HTTP_USE_LIBRESSL) || defined(C_ABSTRACT_HTTP_USE_BORINGSSL)
#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#elif defined(C_ABSTRACT_HTTP_USE_MBEDTLS)
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/error.h>
#include <mbedtls/pk.h>
#include <mbedtls/ssl.h>
#include <mbedtls/version.h>
#include <mbedtls/x509_crt.h>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
/** @brief Exclude rarely-used APIs from Win32 headers */
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#else
#include <sys/socket.h>
#endif
#elif defined(C_ABSTRACT_HTTP_USE_GNUTLS)
#include <gnutls/abstract.h>
#include <gnutls/crypto.h>
#include <gnutls/gnutls.h>
#include <gnutls/x509.h>
#endif
#endif
/* clang-format on */

/** @brief Non-empty translation unit anchor variable */
typedef int cah_crypto_tls_providers_tu_guard_t;

#if !defined(C_ABSTRACT_HTTP_TEST_OOM) && defined(CAH_HAVE_OPENSSL_COMPAT_TLS)
/** @brief OpenSSL/LibreSSL/BoringSSL/WolfSSL concrete TLS session state */
struct cah_ossl_tls_session {
  SSL_CTX *ssl_ctx;   /**< OpenSSL context handle */
  SSL *ssl;           /**< OpenSSL connection state */
  char *cert_pin;     /**< Optional SPKI SHA-256 pin string */
  int verify_peer;    /**< Non-zero when peer verification is enabled */
  int handshake_done; /**< Non-zero once TLS handshake completed */
};

/**
 * @brief Open an OpenSSL-compatible client TLS session over @p sock_fd.
 * @param provider_data Unused provider context pointer.
 * @param sock_fd Connected underlying TCP socket descriptor.
 * @param host Target server hostname for SNI and X.509 verification.
 * @param config Optional HTTP transport configuration.
 * @param out_session Receives allocated TLS session pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
cah_ossl_tls_open(void *provider_data, int sock_fd, const char *host,
                  const struct HttpConfig *config, void **out_session) {
  struct cah_ossl_tls_session *s;
  c_abstract_http_error_t rc;
  (void)provider_data;

  s = (struct cah_ossl_tls_session *)calloc(1, sizeof(*s));
  if (!s) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  s->ssl_ctx = SSL_CTX_new(TLS_client_method());
  if (!s->ssl_ctx) {
    free(s);
    return C_ABSTRACT_HTTP_ERR_IO;
  }

  if (config) {
    s->verify_peer = config->verify_peer;
    SSL_CTX_set_verify(s->ssl_ctx,
                       config->verify_peer ? SSL_VERIFY_PEER : SSL_VERIFY_NONE,
                       NULL);
    if (config->ca_path) {
      if (SSL_CTX_load_verify_locations(s->ssl_ctx, config->ca_path, NULL) !=
          1) {
        SSL_CTX_free(s->ssl_ctx);
        free(s);
        return C_ABSTRACT_HTTP_ERR_ACCES;
      }
    } else if (config->verify_peer) {
      if (SSL_CTX_set_default_verify_paths(s->ssl_ctx) != 1) {
        LOG_DEBUG("cah_ossl_tls_open: SSL_CTX_set_default_verify_paths failed");
      }
    }
#if !defined(C_ABSTRACT_HTTP_USE_WOLFSSL)
    if (config->ca_buffer && config->ca_buffer_len > 0) {
      BIO *cbio = BIO_new_mem_buf((const void *)config->ca_buffer,
                                  (int)config->ca_buffer_len);
      X509_STORE *store = SSL_CTX_get_cert_store(s->ssl_ctx);
      if (cbio && store) {
        X509 *cacert = PEM_read_bio_X509(cbio, NULL, 0, NULL);
        if (cacert) {
          if (X509_STORE_add_cert(store, cacert) != 1) {
            LOG_DEBUG("cah_ossl_tls_open: X509_STORE_add_cert failed");
          }
          X509_free(cacert);
        }
      }
      if (cbio) {
        if (BIO_free(cbio) != 1) {
          LOG_DEBUG("cah_ossl_tls_open: BIO_free failed");
        }
      }
    }
#endif
    if (config->client_cert_path && config->client_key_path) {
      if (SSL_CTX_use_certificate_chain_file(s->ssl_ctx,
                                             config->client_cert_path) != 1 ||
          SSL_CTX_use_PrivateKey_file(s->ssl_ctx, config->client_key_path,
                                      SSL_FILETYPE_PEM) != 1) {
        SSL_CTX_free(s->ssl_ctx);
        free(s);
        return C_ABSTRACT_HTTP_ERR_ACCES;
      }
    }
    if (config->cert_pin_sha256) {
      rc = c_abstract_http_strdup(config->cert_pin_sha256, &s->cert_pin);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        SSL_CTX_free(s->ssl_ctx);
        free(s);
        return rc;
      }
    }
  }

  s->ssl = SSL_new(s->ssl_ctx);
  if (!s->ssl) {
    free(s->cert_pin);
    SSL_CTX_free(s->ssl_ctx);
    free(s);
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  if (SSL_set_fd(s->ssl, sock_fd) != 1) {
    SSL_free(s->ssl);
    free(s->cert_pin);
    SSL_CTX_free(s->ssl_ctx);
    free(s);
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  if (host) {
    if (SSL_set_tlsext_host_name(s->ssl, host) != 1) {
      LOG_DEBUG("cah_ossl_tls_open: SSL_set_tlsext_host_name failed");
    }
#if !defined(C_ABSTRACT_HTTP_USE_WOLFSSL) && !defined(LIBRESSL_VERSION_NUMBER)
    if (config && config->verify_host) {
      if (SSL_set1_host(s->ssl, host) != 1) {
        SSL_free(s->ssl);
        free(s->cert_pin);
        SSL_CTX_free(s->ssl_ctx);
        free(s);
        return C_ABSTRACT_HTTP_ERR_ACCES;
      }
    }
#endif
  }
  *out_session = s;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Drive non-blocking OpenSSL client handshake and SPKI pin check.
 * @param session Active OpenSSL TLS session.
 * @param out_want Receives 0=done, 1=want_read, 2=want_write.
 * @return C_ABSTRACT_HTTP_SUCCESS or TLS error code.
 */
NO_DISCARD static c_abstract_http_error_t
cah_ossl_tls_handshake(void *session, int *out_want) {
  struct cah_ossl_tls_session *s = (struct cah_ossl_tls_session *)session;
  int rv;
  *out_want = 0;
  if (s->handshake_done) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  rv = SSL_connect(s->ssl);
  if (rv == 1) {
    if (s->cert_pin) {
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
                                                   s->cert_pin);
      if (prc != C_ABSTRACT_HTTP_SUCCESS) {
        OPENSSL_free(spki_der);
        return prc;
      }
      OPENSSL_free(spki_der);
    }
    s->handshake_done = 1;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  {
    int err = SSL_get_error(s->ssl, rv);
    if (err == SSL_ERROR_WANT_READ) {
      *out_want = 1;
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    if (err == SSL_ERROR_WANT_WRITE) {
      *out_want = 2;
      return C_ABSTRACT_HTTP_SUCCESS;
    }
  }
  return s->verify_peer ? C_ABSTRACT_HTTP_ERR_ACCES : C_ABSTRACT_HTTP_ERR_IO;
}

/**
 * @brief Read decrypted application bytes from an OpenSSL TLS session.
 * @param session Active OpenSSL TLS session.
 * @param buf Destination buffer.
 * @param cap Maximum bytes to read.
 * @param out_n Receives byte count read (0 on clean EOF or want I/O).
 * @param out_want Receives 0=ok/eof, 1=want_read, 2=want_write.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD static c_abstract_http_error_t
cah_ossl_tls_read(void *session, void *buf, size_t cap, size_t *out_n,
                  int *out_want) {
  struct cah_ossl_tls_session *s = (struct cah_ossl_tls_session *)session;
  int rv = SSL_read(s->ssl, buf, (int)cap);
  *out_want = 0;
  *out_n = 0;
  if (rv > 0) {
    *out_n = (size_t)rv;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (rv == 0) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  {
    int err = SSL_get_error(s->ssl, rv);
    if (err == SSL_ERROR_WANT_READ) {
      *out_want = 1;
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    if (err == SSL_ERROR_WANT_WRITE) {
      *out_want = 2;
      return C_ABSTRACT_HTTP_SUCCESS;
    }
  }
  return C_ABSTRACT_HTTP_ERR_IO;
}

/**
 * @brief Write plaintext application bytes into an OpenSSL TLS session.
 * @param session Active OpenSSL TLS session.
 * @param buf Source plaintext buffer.
 * @param len Byte length to transmit.
 * @param out_n Receives byte count accepted by TLS record layer.
 * @param out_want Receives 0=ok, 1=want_read, 2=want_write.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD static c_abstract_http_error_t
cah_ossl_tls_write(void *session, const void *buf, size_t len, size_t *out_n,
                   int *out_want) {
  struct cah_ossl_tls_session *s = (struct cah_ossl_tls_session *)session;
  int rv = SSL_write(s->ssl, buf, (int)len);
  *out_want = 0;
  *out_n = 0;
  if (rv > 0) {
    *out_n = (size_t)rv;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  {
    int err = SSL_get_error(s->ssl, rv);
    if (err == SSL_ERROR_WANT_READ) {
      *out_want = 1;
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    if (err == SSL_ERROR_WANT_WRITE) {
      *out_want = 2;
      return C_ABSTRACT_HTTP_SUCCESS;
    }
  }
  return C_ABSTRACT_HTTP_ERR_IO;
}

/**
 * @brief Shut down and free an OpenSSL TLS session.
 * @param session OpenSSL TLS session to release.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t cah_ossl_tls_close(void *session) {
  struct cah_ossl_tls_session *s = (struct cah_ossl_tls_session *)session;
  if (!s) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (s->ssl) {
    if (SSL_shutdown(s->ssl) < 0) {
      LOG_DEBUG("cah_ossl_tls_close: SSL_shutdown incomplete");
    }
    SSL_free(s->ssl);
  }
  if (s->ssl_ctx) {
    SSL_CTX_free(s->ssl_ctx);
  }
  free(s->cert_pin);
  free(s);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Default OpenSSL-backed raw TLS hook table */
const struct HttpRawTlsHooks g_cah_third_party_tls_hooks = {
    NULL,
    cah_ossl_tls_open,
    cah_ossl_tls_handshake,
    cah_ossl_tls_read,
    cah_ossl_tls_write,
    cah_ossl_tls_close};
/** @brief Indicator that default compile-time TLS hooks are available */
#define CAH_HAS_DEFAULT_TLS_HOOKS 1
#elif !defined(C_ABSTRACT_HTTP_TEST_OOM) && defined(CAH_HAVE_MBEDTLS_TLS)
/** @brief mbedTLS concrete TLS session state */
struct cah_mbed_tls_session {
  int sock_fd;                       /**< Underlying socket descriptor */
  mbedtls_entropy_context entropy;   /**< Entropy pool context */
  mbedtls_ctr_drbg_context ctr_drbg; /**< CTR-DRBG CSPRNG context */
  mbedtls_ssl_context ssl;           /**< mbedTLS session state */
  mbedtls_ssl_config conf;           /**< mbedTLS configuration */
  mbedtls_x509_crt cacert;           /**< Trusted CA certificate chain */
  mbedtls_x509_crt clicert;          /**< Client mTLS certificate */
  mbedtls_pk_context clikey;         /**< Client mTLS private key */
  char *cert_pin;                    /**< Optional SPKI SHA-256 pin string */
  int verify_peer;                   /**< Non-zero if peer verification on */
  int handshake_done;                /**< Non-zero once handshake succeeded */
};

/**
 * @brief mbedTLS BIO socket send callback.
 * @param ctx Pointer to socket file descriptor.
 * @param buf Ciphertext buffer to transmit.
 * @param len Number of bytes to send.
 * @return Bytes sent or `MBEDTLS_ERR_SSL_WANT_WRITE`.
 */
static int cah_mbed_bio_send(void *ctx, const unsigned char *buf, size_t len) {
  int fd = *(int *)ctx;
#ifdef MSG_NOSIGNAL
  long rv = (long)send(fd, (const char *)buf, (int)len, MSG_NOSIGNAL);
#else
  long rv = (long)send(fd, (const char *)buf, (int)len, 0);
#endif
  if (rv < 0) {
    return MBEDTLS_ERR_SSL_WANT_WRITE;
  }
  return (int)rv;
}

/**
 * @brief mbedTLS BIO socket receive callback.
 * @param ctx Pointer to socket file descriptor.
 * @param buf Destination buffer for incoming ciphertext.
 * @param len Maximum bytes to read.
 * @return Bytes read or `MBEDTLS_ERR_SSL_WANT_READ`.
 */
static int cah_mbed_bio_recv(void *ctx, unsigned char *buf, size_t len) {
  int fd = *(int *)ctx;
  long rv = (long)recv(fd, (char *)buf, (int)len, 0);
  if (rv < 0) {
    return MBEDTLS_ERR_SSL_WANT_READ;
  }
  return (int)rv;
}

/**
 * @brief Tear down and free an mbedTLS session.
 * @param session mbedTLS session pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t cah_mbed_tls_close(void *session) {
  struct cah_mbed_tls_session *s = (struct cah_mbed_tls_session *)session;
  if (!s) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  mbedtls_ssl_free(&s->ssl);
  mbedtls_ssl_config_free(&s->conf);
  mbedtls_x509_crt_free(&s->cacert);
  mbedtls_x509_crt_free(&s->clicert);
  mbedtls_pk_free(&s->clikey);
  mbedtls_ctr_drbg_free(&s->ctr_drbg);
  mbedtls_entropy_free(&s->entropy);
  free(s->cert_pin);
  free(s);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Open an mbedTLS client session over @p sock_fd.
 * @param provider_data Unused provider context pointer.
 * @param sock_fd Connected socket descriptor.
 * @param host Target server hostname.
 * @param config Optional HTTP transport configuration.
 * @param out_session Receives allocated mbedTLS session pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
cah_mbed_tls_open(void *provider_data, int sock_fd, const char *host,
                  const struct HttpConfig *config, void **out_session) {
  struct cah_mbed_tls_session *s;
  c_abstract_http_error_t rc;
  (void)provider_data;

  s = (struct cah_mbed_tls_session *)calloc(1, sizeof(*s));
  if (!s) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  s->sock_fd = sock_fd;
  mbedtls_entropy_init(&s->entropy);
  mbedtls_ctr_drbg_init(&s->ctr_drbg);
  mbedtls_ssl_init(&s->ssl);
  mbedtls_ssl_config_init(&s->conf);
  mbedtls_x509_crt_init(&s->cacert);
  mbedtls_x509_crt_init(&s->clicert);
  mbedtls_pk_init(&s->clikey);

  if (mbedtls_ctr_drbg_seed(&s->ctr_drbg, mbedtls_entropy_func, &s->entropy,
                            NULL, 0) != 0 ||
      mbedtls_ssl_config_defaults(&s->conf, MBEDTLS_SSL_IS_CLIENT,
                                  MBEDTLS_SSL_TRANSPORT_STREAM,
                                  MBEDTLS_SSL_PRESET_DEFAULT) != 0) {
    c_abstract_http_error_t cl = cah_mbed_tls_close(s);
    if (cl != C_ABSTRACT_HTTP_SUCCESS) {
      return cl;
    }
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  mbedtls_ssl_conf_rng(&s->conf, mbedtls_ctr_drbg_random, &s->ctr_drbg);

  if (config) {
    s->verify_peer = config->verify_peer;
    mbedtls_ssl_conf_authmode(&s->conf, config->verify_peer
                                            ? MBEDTLS_SSL_VERIFY_REQUIRED
                                            : MBEDTLS_SSL_VERIFY_NONE);
    if (config->ca_path) {
      if (mbedtls_x509_crt_parse_file(&s->cacert, config->ca_path) != 0) {
        c_abstract_http_error_t cl = cah_mbed_tls_close(s);
        if (cl != C_ABSTRACT_HTTP_SUCCESS) {
          return cl;
        }
        return C_ABSTRACT_HTTP_ERR_ACCES;
      }
      mbedtls_ssl_conf_ca_chain(&s->conf, &s->cacert, NULL);
    }
    if (config->ca_buffer && config->ca_buffer_len > 0) {
      if (mbedtls_x509_crt_parse(&s->cacert, config->ca_buffer,
                                 config->ca_buffer_len) == 0) {
        mbedtls_ssl_conf_ca_chain(&s->conf, &s->cacert, NULL);
      }
    }
    if (config->client_cert_path && config->client_key_path) {
      int pk_rc;
      if (mbedtls_x509_crt_parse_file(&s->clicert, config->client_cert_path) !=
          0) {
        c_abstract_http_error_t cl = cah_mbed_tls_close(s);
        if (cl != C_ABSTRACT_HTTP_SUCCESS) {
          return cl;
        }
        return C_ABSTRACT_HTTP_ERR_ACCES;
      }
#if defined(MBEDTLS_VERSION_NUMBER) && (MBEDTLS_VERSION_NUMBER >= 0x03000000)
      pk_rc =
          mbedtls_pk_parse_keyfile(&s->clikey, config->client_key_path, NULL,
                                   mbedtls_ctr_drbg_random, &s->ctr_drbg);
#else
      pk_rc =
          mbedtls_pk_parse_keyfile(&s->clikey, config->client_key_path, NULL);
#endif
      if (pk_rc != 0 ||
          mbedtls_ssl_conf_own_cert(&s->conf, &s->clicert, &s->clikey) != 0) {
        c_abstract_http_error_t cl = cah_mbed_tls_close(s);
        if (cl != C_ABSTRACT_HTTP_SUCCESS) {
          return cl;
        }
        return C_ABSTRACT_HTTP_ERR_ACCES;
      }
    }
    if (config->cert_pin_sha256) {
      rc = c_abstract_http_strdup(config->cert_pin_sha256, &s->cert_pin);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        c_abstract_http_error_t cl = cah_mbed_tls_close(s);
        if (cl != C_ABSTRACT_HTTP_SUCCESS) {
          return cl;
        }
        return rc;
      }
    }
  }

  if (mbedtls_ssl_setup(&s->ssl, &s->conf) != 0) {
    c_abstract_http_error_t cl = cah_mbed_tls_close(s);
    if (cl != C_ABSTRACT_HTTP_SUCCESS) {
      return cl;
    }
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  if (host) {
    if (mbedtls_ssl_set_hostname(&s->ssl, host) != 0) {
      LOG_DEBUG("cah_mbed_tls_open: mbedtls_ssl_set_hostname failed");
    }
  }
  mbedtls_ssl_set_bio(&s->ssl, &s->sock_fd, cah_mbed_bio_send,
                      cah_mbed_bio_recv, NULL);
  *out_session = s;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Drive non-blocking mbedTLS client handshake and SPKI pin check.
 * @param session Active mbedTLS session.
 * @param out_want Receives 0=done, 1=want_read, 2=want_write.
 * @return C_ABSTRACT_HTTP_SUCCESS or TLS error code.
 */
NO_DISCARD static c_abstract_http_error_t
cah_mbed_tls_handshake(void *session, int *out_want) {
  struct cah_mbed_tls_session *s = (struct cah_mbed_tls_session *)session;
  int rv;
  *out_want = 0;
  if (s->handshake_done) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  rv = mbedtls_ssl_handshake(&s->ssl);
  if (rv == 0) {
    if (s->cert_pin) {
      const mbedtls_x509_crt *peer = mbedtls_ssl_get_peer_cert(&s->ssl);
      unsigned char spki_buf[4096];
      int spki_len;
      if (!peer) {
        return C_ABSTRACT_HTTP_ERR_ACCES;
      }
      spki_len = mbedtls_pk_write_pubkey_der(
          (mbedtls_pk_context *)(size_t)&peer->pk, spki_buf, sizeof(spki_buf));
      if (spki_len <= 0) {
        return C_ABSTRACT_HTTP_ERR_ACCES;
      }
      {
        c_abstract_http_error_t pin_rc = c_abstract_http_verify_spki_pin_sha256(
            spki_buf + (sizeof(spki_buf) - (size_t)spki_len), (size_t)spki_len,
            s->cert_pin);
        if (pin_rc != C_ABSTRACT_HTTP_SUCCESS) {
          return pin_rc;
        }
      }
    }
    s->handshake_done = 1;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (rv == MBEDTLS_ERR_SSL_WANT_READ) {
    *out_want = 1;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (rv == MBEDTLS_ERR_SSL_WANT_WRITE) {
    *out_want = 2;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  return s->verify_peer ? C_ABSTRACT_HTTP_ERR_ACCES : C_ABSTRACT_HTTP_ERR_IO;
}

/**
 * @brief Read decrypted application bytes from an mbedTLS session.
 * @param session Active mbedTLS session.
 * @param buf Destination buffer.
 * @param cap Maximum bytes to read.
 * @param out_n Receives byte count read.
 * @param out_want Receives 0=ok/eof, 1=want_read, 2=want_write.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD static c_abstract_http_error_t
cah_mbed_tls_read(void *session, void *buf, size_t cap, size_t *out_n,
                  int *out_want) {
  struct cah_mbed_tls_session *s = (struct cah_mbed_tls_session *)session;
  int rv = mbedtls_ssl_read(&s->ssl, (unsigned char *)buf, cap);
  *out_want = 0;
  *out_n = 0;
  if (rv > 0) {
    *out_n = (size_t)rv;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (rv == 0 || rv == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (rv == MBEDTLS_ERR_SSL_WANT_READ) {
    *out_want = 1;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (rv == MBEDTLS_ERR_SSL_WANT_WRITE) {
    *out_want = 2;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  return C_ABSTRACT_HTTP_ERR_IO;
}

/**
 * @brief Write plaintext application bytes into an mbedTLS session.
 * @param session Active mbedTLS session.
 * @param buf Source plaintext buffer.
 * @param len Byte length to transmit.
 * @param out_n Receives byte count written.
 * @param out_want Receives 0=ok, 1=want_read, 2=want_write.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD static c_abstract_http_error_t
cah_mbed_tls_write(void *session, const void *buf, size_t len, size_t *out_n,
                   int *out_want) {
  struct cah_mbed_tls_session *s = (struct cah_mbed_tls_session *)session;
  int rv = mbedtls_ssl_write(&s->ssl, (const unsigned char *)buf, len);
  *out_want = 0;
  *out_n = 0;
  if (rv > 0) {
    *out_n = (size_t)rv;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (rv == MBEDTLS_ERR_SSL_WANT_READ) {
    *out_want = 1;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (rv == MBEDTLS_ERR_SSL_WANT_WRITE) {
    *out_want = 2;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  return C_ABSTRACT_HTTP_ERR_IO;
}

/** @brief Default mbedTLS-backed raw TLS hook table */
const struct HttpRawTlsHooks g_cah_third_party_tls_hooks = {
    NULL,
    cah_mbed_tls_open,
    cah_mbed_tls_handshake,
    cah_mbed_tls_read,
    cah_mbed_tls_write,
    cah_mbed_tls_close};
/** @brief Indicator that default compile-time TLS hooks are available */
#define CAH_HAS_DEFAULT_TLS_HOOKS 1
#elif !defined(C_ABSTRACT_HTTP_TEST_OOM) && defined(CAH_HAVE_GNUTLS_TLS)
/** @brief GnuTLS concrete TLS session state */
struct cah_gtls_session {
  gnutls_certificate_credentials_t xcred; /**< X.509 credentials store */
  gnutls_session_t session;               /**< GnuTLS session handle */
  char *cert_pin;                         /**< Optional SPKI SHA-256 pin */
  int verify_peer;                        /**< Non-zero if peer verify on */
  int handshake_done;                     /**< Non-zero once handshake done */
};

/**
 * @brief Tear down and free a GnuTLS session while preserving a primary error.
 * @param s GnuTLS session pointer.
 * @param primary_rc Primary operation status to return.
 * @return @p primary_rc.
 */
NO_DISCARD static c_abstract_http_error_t
cah_gtls_close_with_err(struct cah_gtls_session *s,
                        c_abstract_http_error_t primary_rc) {
  if (s) {
    if (s->session) {
      gnutls_deinit(s->session);
    }
    if (s->xcred) {
      gnutls_certificate_free_credentials(s->xcred);
    }
    free(s->cert_pin);
    free(s);
  }
  return primary_rc;
}

/**
 * @brief Tear down and free a GnuTLS session.
 * @param session GnuTLS session pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS.
 */
NO_DISCARD static c_abstract_http_error_t cah_gtls_close(void *session) {
  return cah_gtls_close_with_err((struct cah_gtls_session *)session,
                                 C_ABSTRACT_HTTP_SUCCESS);
}

/**
 * @brief Open a GnuTLS client session over @p sock_fd.
 * @param provider_data Unused provider context pointer.
 * @param sock_fd Connected socket descriptor.
 * @param host Target server hostname.
 * @param config Optional HTTP transport configuration.
 * @param out_session Receives allocated GnuTLS session pointer.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum.
 */
NO_DISCARD static c_abstract_http_error_t
cah_gtls_open(void *provider_data, int sock_fd, const char *host,
              const struct HttpConfig *config, void **out_session) {
  struct cah_gtls_session *s;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  (void)provider_data;

  s = (struct cah_gtls_session *)calloc(1, sizeof(*s));
  if (!s) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  if (gnutls_certificate_allocate_credentials(&s->xcred) < 0) {
    s->xcred = NULL;
    rc = C_ABSTRACT_HTTP_ERR_IO;
    goto cleanup;
  }
  if (gnutls_init(&s->session, GNUTLS_CLIENT) < 0) {
    s->session = NULL;
    rc = C_ABSTRACT_HTTP_ERR_IO;
    goto cleanup;
  }
  gnutls_set_default_priority(s->session);
  if (config) {
    s->verify_peer = config->verify_peer;
    if (config->ca_path) {
      if (gnutls_certificate_set_x509_trust_file(s->xcred, config->ca_path,
                                                 GNUTLS_X509_FMT_PEM) < 0) {
        rc = C_ABSTRACT_HTTP_ERR_ACCES;
        goto cleanup;
      }
    } else if (config->ca_buffer && config->ca_buffer_len > 0) {
      gnutls_datum_t ca_mem;
      ca_mem.data = (unsigned char *)(size_t)config->ca_buffer;
      ca_mem.size = (unsigned int)config->ca_buffer_len;
      if (gnutls_certificate_set_x509_trust_mem(s->xcred, &ca_mem,
                                                GNUTLS_X509_FMT_PEM) < 0) {
        rc = C_ABSTRACT_HTTP_ERR_ACCES;
        goto cleanup;
      }
    } else if (config->verify_peer) {
      if (gnutls_certificate_set_x509_system_trust(s->xcred) < 0) {
        LOG_DEBUG(
            "cah_gtls_open: gnutls_certificate_set_x509_system_trust failed");
      }
    }
    if (config->client_cert_path && config->client_key_path) {
      if (gnutls_certificate_set_x509_key_file(
              s->xcred, config->client_cert_path, config->client_key_path,
              GNUTLS_X509_FMT_PEM) < 0) {
        rc = C_ABSTRACT_HTTP_ERR_ACCES;
        goto cleanup;
      }
    }
    if (config->cert_pin_sha256) {
      rc = c_abstract_http_strdup(config->cert_pin_sha256, &s->cert_pin);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
    }
  }
  gnutls_credentials_set(s->session, GNUTLS_CRD_CERTIFICATE, s->xcred);
  if (host) {
    if (gnutls_server_name_set(s->session, GNUTLS_NAME_DNS, host,
                               strlen(host)) < 0) {
      LOG_DEBUG("cah_gtls_open: gnutls_server_name_set failed");
    }
    if (config && config->verify_peer) {
      gnutls_session_set_verify_cert(s->session,
                                     config->verify_host ? host : NULL, 0);
    }
  }
  gnutls_transport_set_int(s->session, sock_fd);
  *out_session = s;
  return C_ABSTRACT_HTTP_SUCCESS;

cleanup:
  return cah_gtls_close_with_err(s, rc);
}

/**
 * @brief Drive non-blocking GnuTLS client handshake and SPKI pin check.
 * @param session Active GnuTLS session.
 * @param out_want Receives 0=done, 1=want_read, 2=want_write.
 * @return C_ABSTRACT_HTTP_SUCCESS or TLS error code.
 */
NO_DISCARD static c_abstract_http_error_t cah_gtls_handshake(void *session,
                                                             int *out_want) {
  struct cah_gtls_session *s = (struct cah_gtls_session *)session;
  int rv;
  *out_want = 0;
  if (s->handshake_done) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  rv = gnutls_handshake(s->session);
  if (rv == GNUTLS_E_SUCCESS) {
    if (s->cert_pin) {
      unsigned int list_size = 0;
      const gnutls_datum_t *certs =
          gnutls_certificate_get_peers(s->session, &list_size);
      gnutls_x509_crt_t crt = NULL;
      gnutls_pubkey_t pubkey = NULL;
      gnutls_datum_t spki = {NULL, 0};
      c_abstract_http_error_t pin_rc;
      if (!certs || list_size == 0 || gnutls_x509_crt_init(&crt) < 0) {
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
      pin_rc = c_abstract_http_verify_spki_pin_sha256(
          spki.data, (size_t)spki.size, s->cert_pin);
      if (pin_rc != C_ABSTRACT_HTTP_SUCCESS) {
        gnutls_free(spki.data);
        gnutls_pubkey_deinit(pubkey);
        gnutls_x509_crt_deinit(crt);
        return pin_rc;
      }
      gnutls_free(spki.data);
      gnutls_pubkey_deinit(pubkey);
      gnutls_x509_crt_deinit(crt);
    }
    s->handshake_done = 1;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (rv == GNUTLS_E_AGAIN || rv == GNUTLS_E_INTERRUPTED) {
    *out_want = gnutls_record_get_direction(s->session) ? 2 : 1;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  return s->verify_peer ? C_ABSTRACT_HTTP_ERR_ACCES : C_ABSTRACT_HTTP_ERR_IO;
}

/**
 * @brief Read decrypted application bytes from a GnuTLS session.
 * @param session Active GnuTLS session.
 * @param buf Destination buffer.
 * @param cap Maximum bytes to read.
 * @param out_n Receives byte count read.
 * @param out_want Receives 0=ok/eof, 1=want_read, 2=want_write.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD static c_abstract_http_error_t cah_gtls_read(void *session,
                                                        void *buf, size_t cap,
                                                        size_t *out_n,
                                                        int *out_want) {
  struct cah_gtls_session *s = (struct cah_gtls_session *)session;
  long rv = (long)gnutls_record_recv(s->session, buf, cap);
  *out_want = 0;
  *out_n = 0;
  if (rv > 0) {
    *out_n = (size_t)rv;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (rv == 0) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (rv == GNUTLS_E_AGAIN || rv == GNUTLS_E_INTERRUPTED) {
    *out_want = 1;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  return C_ABSTRACT_HTTP_ERR_IO;
}

/**
 * @brief Write plaintext application bytes into a GnuTLS session.
 * @param session Active GnuTLS session.
 * @param buf Source plaintext buffer.
 * @param len Byte length to transmit.
 * @param out_n Receives byte count written.
 * @param out_want Receives 0=ok, 1=want_read, 2=want_write.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_IO.
 */
NO_DISCARD static c_abstract_http_error_t
cah_gtls_write(void *session, const void *buf, size_t len, size_t *out_n,
               int *out_want) {
  struct cah_gtls_session *s = (struct cah_gtls_session *)session;
  long rv = (long)gnutls_record_send(s->session, buf, len);
  *out_want = 0;
  *out_n = 0;
  if (rv > 0) {
    *out_n = (size_t)rv;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (rv == GNUTLS_E_AGAIN || rv == GNUTLS_E_INTERRUPTED) {
    *out_want = 2;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  return C_ABSTRACT_HTTP_ERR_IO;
}

/** @brief Default GnuTLS-backed raw TLS hook table */
const struct HttpRawTlsHooks g_cah_third_party_tls_hooks = {
    NULL,          cah_gtls_open,  cah_gtls_handshake,
    cah_gtls_read, cah_gtls_write, cah_gtls_close};
/** @brief Indicator that default compile-time TLS hooks are available */
#define CAH_HAS_DEFAULT_TLS_HOOKS 1

#endif
