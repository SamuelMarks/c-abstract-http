/**
 * @file test_http_raw_common.h
 * @brief Shared mock TLS hooks and chunk callbacks for raw socket HTTP/1.1
 * backend tests.
 */

#ifndef TEST_HTTP_RAW_COMMON_H
#define TEST_HTTP_RAW_COMMON_H

/* clang-format off */
#include "greatest.h"
#include <c_abstract_http/http_raw.h>
#include <c_abstract_http/http_types.h>
#include "../src/crypto_utils.h"
#include "mock_alloc.h"
#include "abstract_http_test_helpers/mock_server.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#if !defined(_MSC_VER)
#include <unistd.h>
#endif
#if !defined(_WIN32) && !defined(__MSDOS__) && !defined(__DOS__) &&            \
    !defined(DOS)
#include <fcntl.h>
#endif
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
NO_DISCARD extern c_abstract_http_error_t
c_abstract_http_test_raw_edges(int step);
#endif

NO_DISCARD static c_abstract_http_error_t
raw_chunk_cb_success(void *user_data, const void *data, size_t len) {
  size_t *total = (size_t *)user_data;
  if (data && total)
    *total += len;
  return 0;
}

NO_DISCARD static c_abstract_http_error_t
raw_chunk_cb_fail(void *user_data, const void *data, size_t len) {
  if (user_data || data || len) {
    /* pass */
  }
  return C_ABSTRACT_HTTP_ERR_IO;
}

struct raw_mock_tls_cfg {
  int open_fail;
  int hs_fail;
  int hs_wants;
  int write_fail;
  int write_wants;
  int write_zero;
  int read_fail;
  int read_wants;
  int close_fail;
  int *close_count_ptr;
  const char *cert_cn;
  const unsigned char *spki_der;
  size_t spki_len;
  const char *first_resp;
  const char *canned_resp;
  int calls;
};

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
struct raw_mock_tls_sess {
  int sock_fd;
  struct raw_mock_tls_cfg cfg;
  int hs_step;
  int wr_step;
  int rd_step;
  size_t canned_off;
};

NO_DISCARD static c_abstract_http_error_t
raw_mock_tls_open(void *provider_data, int sock_fd, const char *host,
                  const struct HttpConfig *config, void **out_session) {
  struct raw_mock_tls_cfg *pcfg = (struct raw_mock_tls_cfg *)provider_data;
  struct raw_mock_tls_sess *s;
  c_abstract_http_error_t rc;

  if (pcfg && pcfg->open_fail) {
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }
  if (config && pcfg && pcfg->cert_cn) {
    rc = c_abstract_http_tls_verify_handshake_config(
        config, host, pcfg->cert_cn, pcfg->spki_der, pcfg->spki_len);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      return rc;
    }
  }
  s = (struct raw_mock_tls_sess *)calloc(1, sizeof(*s));
  if (!s) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  s->sock_fd = sock_fd;
  if (pcfg) {
    s->cfg = *pcfg;
    if (pcfg->calls == 0 && pcfg->first_resp) {
      s->cfg.canned_resp = pcfg->first_resp;
    }
    pcfg->calls++;
  }
  *out_session = s;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
raw_mock_tls_handshake(void *session, int *out_want) {
  struct raw_mock_tls_sess *s = (struct raw_mock_tls_sess *)session;
  *out_want = 0;
  if (s->cfg.hs_fail) {
    return C_ABSTRACT_HTTP_ERR_ACCES;
  }
  if (s->hs_step < s->cfg.hs_wants) {
    s->hs_step++;
    *out_want = 2;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
raw_mock_tls_write(void *session, const void *buf, size_t len, size_t *out_n,
                   int *out_want) {
  struct raw_mock_tls_sess *s = (struct raw_mock_tls_sess *)session;
  long rv;
  *out_want = 0;
  *out_n = 0;
  if (s->cfg.write_fail) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  if (s->wr_step < s->cfg.write_wants) {
    s->wr_step++;
    *out_want = 2;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (s->cfg.write_zero) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (s->cfg.canned_resp) {
    *out_n = len;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
#if defined(_WIN32)
  rv = (long)send((SOCKET)s->sock_fd, (const char *)buf, (int)len, 0);
#else
  rv = (long)send(s->sock_fd, buf, len, 0);
#endif
  if (rv <= 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  *out_n = (size_t)rv;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t
raw_mock_tls_read(void *session, void *buf, size_t cap, size_t *out_n,
                  int *out_want) {
  struct raw_mock_tls_sess *s = (struct raw_mock_tls_sess *)session;
  int rv;
  *out_want = 0;
  *out_n = 0;
  if (s->cfg.read_fail) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  if (s->cfg.read_wants < 0) {
    *out_want = 1;
    g_mock_select_fail = 1;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (s->rd_step < s->cfg.read_wants) {
    s->rd_step++;
    *out_want = (s->cfg.canned_resp != NULL) ? 2 : 1;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (s->cfg.canned_resp) {
    size_t slen = strlen(s->cfg.canned_resp);
    size_t rem;
    if (s->canned_off >= slen) {
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    rem = slen - s->canned_off;
    if (rem > cap) {
      rem = cap;
    }
    memcpy(buf, s->cfg.canned_resp + s->canned_off, rem);
    s->canned_off += rem;
    *out_n = rem;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
#if defined(_WIN32)
  rv = (int)recv((SOCKET)s->sock_fd, (char *)buf, (int)cap, 0);
#else
  rv = (int)recv(s->sock_fd, buf, cap, 0);
#endif
  if (rv < 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  *out_n = (size_t)rv;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD static c_abstract_http_error_t raw_mock_tls_close(void *session) {
  struct raw_mock_tls_sess *s = (struct raw_mock_tls_sess *)session;
  int fail = s ? s->cfg.close_fail : 0;
  if (s && s->cfg.close_count_ptr) {
    (*s->cfg.close_count_ptr)++;
  }
  free(s);
  return fail ? C_ABSTRACT_HTTP_ERR_IO : C_ABSTRACT_HTTP_SUCCESS;
}

struct raw_upload_state {
  int step;
  int fail_on;
};

NO_DISCARD static c_abstract_http_error_t raw_upload_read_cb(void *user_data,
                                                             void *buf,
                                                             size_t max_len,
                                                             size_t *out_read) {
  struct raw_upload_state *st = (struct raw_upload_state *)user_data;
  (void)max_len;
  if (st->fail_on > 0 && st->step + 1 >= st->fail_on) {
    return C_ABSTRACT_HTTP_ERR_CANCELED;
  }
  if (st->step == 0) {
    memcpy(buf, "hello-", 6);
    *out_read = 6;
    st->step = 1;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (st->step == 1) {
    memcpy(buf, "stream", 6);
    *out_read = 6;
    st->step = 2;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  *out_read = 0;
  return C_ABSTRACT_HTTP_SUCCESS;
}

static int g_redir_counter = 0;

#endif

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_RAW_COMMON_H */
