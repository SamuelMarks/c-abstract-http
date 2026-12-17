/*
 * @file http_types.c
 * @brief Core HTTP headers, multipart form-data, config, request, response,
 * and logging utilities.
 */

/* clang-format off */
#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <c_abstract_http/http_fs.h>
#include <c_abstract_http/http_types.h>
#include <c_abstract_http/log.h>
#include <c89stringutils_string_extras.h>

#include "http_auth_internal.h"
#include "http_types_internal.h"
/* clang-format on */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Fault-injection flag for portable case-insensitive string compare */
extern int g_mock_strcasecmp_fail;
/** @brief Fault-injection flag for http_headers_init */
extern int g_mock_headers_init_fail;
/** @brief Fault-injection flag for http_parts_init */
extern int g_mock_parts_init_fail;
/** @brief Fault-injection flag for http_multi_request_init */
extern int g_mock_multi_init_fail;

/** @brief Fault-injection flag for mutex destruction failure */
extern int g_mock_mutex_free_fail;
/** @brief Fault-injection flag for condition variable destruction failure */
extern int g_mock_cond_free_fail;
/** @brief Fault-injection flag for http_headers_free */
extern int g_mock_headers_free_fail;
/** @brief Fault-injection flag for http_parts_free */
extern int g_mock_parts_free_fail;
/** @brief Fault-injection flag for http_multi_request_free */
extern int g_mock_multi_free_fail;
/** @brief Fault-injection flag for http_response_free */
extern int g_mock_response_free_fail;
/** @brief Fault-injection flag for http_config_free */
extern int g_mock_config_free_fail;

/** @brief Fault-injection countdown for c_abstract_http_strdup */
extern int g_mock_http_types_strdup_fail;
/** @brief Fault-injection countdown for sprintf_s_wrapper */
extern int g_mock_sprintf_s_wrapper_fail;
/** @brief Fault-injection countdown for cah_urlencode_append */
extern int g_mock_urlencode_append_fail;
#endif

/**
 * @brief Compare two ASCII strings case-insensitively.
 * @param s1 First NUL-terminated string.
 * @param s2 Second NUL-terminated string.
 * @param out_diff Output pointer receiving lexical difference (0 if equal).
 * @return C_ABSTRACT_HTTP_SUCCESS or simulated error enum.
 */
NO_DISCARD c_abstract_http_error_t cah_strcasecmp_portable(const char *s1,
                                                           const char *s2,
                                                           int *out_diff) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_strcasecmp_fail > 0)
    return C_ABSTRACT_HTTP_ERR_IO;
  if (g_mock_strcasecmp_fail < 0 && ++g_mock_strcasecmp_fail == 0)
    return C_ABSTRACT_HTTP_ERR_IO;
#endif
  while (*s1 && *s2) {
    int diff = tolower((unsigned char)*s1) - tolower((unsigned char)*s2);
    if (diff != 0) {
      *out_diff = diff;
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    s1++;
    s2++;
  }
  *out_diff = tolower((unsigned char)*s1) - tolower((unsigned char)*s2);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Format text into a bounded buffer starting at an offset using Safe CRT
 * when available.
 * @param out_written Output pointer receiving number of characters written.
 * @param buf Destination buffer base.
 * @param start Offset in buf where writing begins.
 * @param cap Total byte capacity of buf.
 * @param fmt Printf-style format string.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on invalid bounds/failure.
 */
NO_DISCARD static c_abstract_http_error_t
sprintf_s_wrapper(size_t *out_written, char *buf, size_t start, size_t cap,
                  const char *fmt, ...)
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 5, 6)))
#endif
    ;

/**
 * @brief Format text into a bounded buffer starting at an offset using Safe CRT
 * when available.
 * @param out_written Output pointer receiving number of characters written.
 * @param buf Destination buffer base.
 * @param start Offset in buf where writing begins.
 * @param cap Total byte capacity of buf.
 * @param fmt Printf-style format string.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on invalid bounds/failure.
 */
NO_DISCARD static c_abstract_http_error_t
sprintf_s_wrapper(size_t *out_written, char *buf, size_t start, size_t cap,
                  const char *fmt, ...) {
  size_t written;
  va_list args;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_sprintf_s_wrapper_fail > 0) {
    if (--g_mock_sprintf_s_wrapper_fail == 0)
      return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  if (!out_written || !buf || start > cap)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  va_start(args, fmt);
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  written = (size_t)vsprintf_s(buf + start, cap - start, fmt, args);
#else
  written =
      (size_t)c89stringutils_vsnprintf(buf + start, cap - start, fmt, args);
#endif
  va_end(args);
  *out_written = written;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Initialize an HTTP headers collection */
NO_DISCARD c_abstract_http_error_t
http_headers_init(struct HttpHeaders *headers) {
  if (!headers)
    return C_ABSTRACT_HTTP_ERR_INVAL;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_headers_init_fail)
    return C_ABSTRACT_HTTP_ERR_IO;
#endif
  headers->headers = NULL;
  headers->count = 0;
  headers->capacity = 0;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Free an HTTP headers collection */
NO_DISCARD c_abstract_http_error_t
http_headers_free(struct HttpHeaders *headers) {
  size_t i;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  int fail_now = 0;
  if (g_mock_headers_free_fail < 0 && ++g_mock_headers_free_fail == 0) {
    fail_now = 1;
  } else if (g_mock_headers_free_fail > 0) {
    fail_now = 1;
  }
#endif
  if (headers) {
    if (headers->headers) {
      for (i = 0; i < headers->count; ++i) {
        free(headers->headers[i].key);
        free(headers->headers[i].value);
      }
      free(headers->headers);
      headers->headers = NULL;
    }
    headers->count = 0;
    headers->capacity = 0;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (fail_now) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  return C_ABSTRACT_HTTP_SUCCESS;
}
/* Duplicate a NUL-terminated string onto the heap. */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
c_abstract_http_strdup(const char *s, char **out_s) {
  size_t len;
  char *d;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_http_types_strdup_fail > 0) {
    if (--g_mock_http_types_strdup_fail == 0) {
      if (out_s)
        *out_s = NULL;
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
  }
#endif
  if (!s)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  len = strlen(s);
  d = (char *)malloc(len + 1);
  if (!d) {
    if (out_s)
      *out_s = NULL;
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memcpy(d, s, len + 1);
  if (out_s)
    *out_s = d;
  else
    free(d);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Test helper for unmocked c_abstract_http_strdup.
 * @param s Source NUL-terminated string.
 * @param out_s Optional output pointer receiving newly allocated copy.
 * @return Result from c_abstract_http_strdup.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
abstract_http_test_real_strdup(const char *s, char **out_s);
/**
 * @brief Test helper for unmocked c_abstract_http_strdup.
 * @param s Source NUL-terminated string.
 * @param out_s Optional output pointer receiving newly allocated copy.
 * @return Result from c_abstract_http_strdup.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
abstract_http_test_real_strdup(const char *s, char **out_s) {
  return c_abstract_http_strdup(s, out_s);
}

/** @brief Add a key-value pair to an HTTP headers collection */
NO_DISCARD c_abstract_http_error_t http_headers_add(struct HttpHeaders *headers,
                                                    const char *key,
                                                    const char *value) {
  c_abstract_http_error_t rc;
  if (!headers || !key || !value)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  if (headers->count >= headers->capacity) {
    const size_t new_cap = (headers->capacity == 0) ? 8 : headers->capacity * 2;
    struct HttpHeader *new_arr = (struct HttpHeader *)realloc(
        headers->headers, new_cap * sizeof(struct HttpHeader));
    if (!new_arr)
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    headers->headers = new_arr;
    headers->capacity = new_cap;
  }

  rc = c_abstract_http_strdup(key, &headers->headers[headers->count].key);
  if (rc != C_ABSTRACT_HTTP_SUCCESS)
    return rc;

  rc = c_abstract_http_strdup(value, &headers->headers[headers->count].value);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(headers->headers[headers->count].key);
    headers->headers[headers->count].key = NULL;
    return rc;
  }

  headers->count++;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Retrieve a header value by case-insensitive key */
NO_DISCARD c_abstract_http_error_t http_headers_get(
    const struct HttpHeaders *headers, const char *key, const char **out) {
  size_t i;
  c_abstract_http_error_t rc;
  if (!headers || !key || !out)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  for (i = 0; i < headers->count; ++i) {
    int diff = -1;
    rc = cah_strcasecmp_portable(headers->headers[i].key, key, &diff);
    if (rc != C_ABSTRACT_HTTP_SUCCESS)
      return rc;
    if (diff == 0) {
      *out = headers->headers[i].value;
      return C_ABSTRACT_HTTP_SUCCESS;
    }
  }
  return C_ABSTRACT_HTTP_ERR_INVAL;
}

/** @brief Remove all headers matching a case-insensitive key */
NO_DISCARD c_abstract_http_error_t
http_headers_remove(struct HttpHeaders *headers, const char *key) {
  size_t i, j;
  int found = 0;
  c_abstract_http_error_t rc;

  if (!headers || !key)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  for (i = 0; i < headers->count;) {
    int diff = -1;
    rc = cah_strcasecmp_portable(headers->headers[i].key, key, &diff);
    if (rc != C_ABSTRACT_HTTP_SUCCESS)
      return rc;
    if (diff == 0) {
      /* Free memory */
      free(headers->headers[i].key);
      free(headers->headers[i].value);

      /* Shift remaining elements left */
      for (j = i; j < headers->count - 1; ++j) {
        headers->headers[j] = headers->headers[j + 1];
      }

      headers->count--;
      found = 1;
      /* Do not increment i, as we need to check the shifted element */
    } else {
      i++;
    }
  }

  return found ? C_ABSTRACT_HTTP_SUCCESS : C_ABSTRACT_HTTP_ERR_INVAL;
}

/* --- Multipart Implementation --- */

/** @brief Initialize a multipart parts collection */
NO_DISCARD c_abstract_http_error_t http_parts_init(struct HttpParts *parts) {
  if (!parts)
    return C_ABSTRACT_HTTP_ERR_INVAL;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_parts_init_fail)
    return C_ABSTRACT_HTTP_ERR_IO;
#endif
  parts->parts = NULL;
  parts->count = 0;
  parts->capacity = 0;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Free a multipart parts collection */
NO_DISCARD c_abstract_http_error_t http_parts_free(struct HttpParts *parts) {
  size_t i;
  c_abstract_http_error_t first_err = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  if (parts) {
    if (parts->parts) {
      for (i = 0; i < parts->count; ++i) {
        free(parts->parts[i].name);
        parts->parts[i].name = NULL;
        free(parts->parts[i].filename);
        parts->parts[i].filename = NULL;
        free(parts->parts[i].content_type);
        parts->parts[i].content_type = NULL;
        if (parts->parts[i].owns_data) {
          free(parts->parts[i].data);
        }
        parts->parts[i].data = NULL;
        parts->parts[i].data_len = 0;
        parts->parts[i].owns_data = 0;
        rc = http_headers_free(&parts->parts[i].headers);
        if (rc != C_ABSTRACT_HTTP_SUCCESS) {
          if (first_err == C_ABSTRACT_HTTP_SUCCESS) {
            first_err = rc;
          }
          goto next_part_free;
        }
      next_part_free:;
      }
      free(parts->parts);
      parts->parts = NULL;
    }
    parts->count = 0;
    parts->capacity = 0;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_parts_free_fail) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  return (first_err != C_ABSTRACT_HTTP_SUCCESS) ? first_err : rc;
}

NO_DISCARD c_abstract_http_error_t http_request_add_part(
    struct HttpRequest *req, const char *name, const char *filename,
    const char *content_type, const void *data, size_t data_len) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t rch = C_ABSTRACT_HTTP_SUCCESS;
  struct HttpParts *p = NULL;
  if (!req || !name || (!data && data_len > 0))
    return C_ABSTRACT_HTTP_ERR_INVAL;

  p = &req->parts;
  if (p->count >= p->capacity) {
    size_t new_cap = (p->capacity == 0) ? 4 : p->capacity * 2;
    struct HttpPart *new_arr =
        (struct HttpPart *)realloc(p->parts, new_cap * sizeof(struct HttpPart));
    if (!new_arr)
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    p->parts = new_arr;
    p->capacity = new_cap;
  }

  /* Zero new slot */
  memset(&p->parts[p->count], 0, sizeof(struct HttpPart));
  rc = http_headers_init(&p->parts[p->count].headers);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  rc = c_abstract_http_strdup(name, &p->parts[p->count].name);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (filename) {
    rc = c_abstract_http_strdup(filename, &p->parts[p->count].filename);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (content_type) {
    rc = c_abstract_http_strdup(content_type, &p->parts[p->count].content_type);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  /* Reference data, do not copy yet. Serialization will copy. */
  p->parts[p->count].data = (void *)(size_t)data;
  p->parts[p->count].data_len = data_len;

  p->count++;
  return C_ABSTRACT_HTTP_SUCCESS;

cleanup:
  free(p->parts[p->count].content_type);
  p->parts[p->count].content_type = NULL;
  free(p->parts[p->count].filename);
  p->parts[p->count].filename = NULL;
  free(p->parts[p->count].name);
  p->parts[p->count].name = NULL;
  rch = http_headers_free(&p->parts[p->count].headers);
  if (rch != C_ABSTRACT_HTTP_SUCCESS) {
    return rch;
  }
  return rc;
}

NO_DISCARD c_abstract_http_error_t http_request_add_part_header_last(
    struct HttpRequest *req, const char *key, const char *value) {
  struct HttpPart *part;
  if (!req || !key || !value)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  if (req->parts.count == 0)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  part = &req->parts.parts[req->parts.count - 1];
  return http_headers_add(&part->headers, key, value);
}

/** @brief Flatten multipart parts into a serialized request body */
NO_DISCARD c_abstract_http_error_t
http_request_flatten_parts(struct HttpRequest *req) {
  char boundary[64];
  size_t i;
  size_t estimated_size = 0;
  char *buffer = NULL;
  size_t pos = 0;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  if (!req || req->parts.count == 0)
    return C_ABSTRACT_HTTP_SUCCESS; /* Nothing to flatten */

  /* 1. Generate Boundary */
  if (req->body) {
    /* Already have a body, parts would conflict. Fail or warn? */
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  srand((unsigned int)time(NULL));
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  /* MSVC Safe Path */
  sprintf_s(boundary, sizeof(boundary), "------------------------cddbound%08x",
            rand());
#else
  /* Standard POSIX / GCC Path */
  c89stringutils_snprintf(boundary, sizeof(boundary),
                          "------------------------cddbound%08x", rand());
#endif

  /* 2. Calculate Size */
  for (i = 0; i < req->parts.count; ++i) {
    struct HttpPart *part = &req->parts.parts[i];
    size_t h;

    estimated_size += strlen(boundary) + 6; /* --bound\r\n */
    /* Content-Disposition: form-data; name="..." */
    estimated_size += 38 + strlen(part->name) + 4;
    if (part->filename) {
      /* ; filename="..." */
      estimated_size += 13 + strlen(part->filename) + 1;
    }
    estimated_size += 2; /* \r\n */

    if (part->content_type) {
      /* Content-Type: ...\r\n */
      estimated_size += 14 + strlen(part->content_type) + 2;
    } else if (part->filename) {
      /* Default to octet-stream for files */
      estimated_size +=
          14 + 24 + 2; /* Content-Type: application/octet-stream\r\n */
    }

    for (h = 0; h < part->headers.count; ++h) {
      const struct HttpHeader *hdr = &part->headers.headers[h];

      estimated_size += strlen(hdr->key) + 2 + strlen(hdr->value) + 2;
    }

    estimated_size += 2; /* \r\n (end of headers) */
    estimated_size += part->data_len;
    estimated_size += 2; /* \r\n (end of part) */
  }
  estimated_size += strlen(boundary) + 8; /* --bound--\r\n\0 */

  /* 3. Build Buffer */
  buffer = (char *)malloc(estimated_size);
  if (!buffer)
    return C_ABSTRACT_HTTP_ERR_NOMEM;

  for (i = 0; i < req->parts.count; ++i) {
    struct HttpPart *part = &req->parts.parts[i];
    size_t h;
    size_t written;

    /* Boundary start */
    rc = sprintf_s_wrapper(&written, buffer, pos, estimated_size, "--%s\r\n",
                           boundary);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    pos += written;

    /* Header */
    rc = sprintf_s_wrapper(&written, buffer, pos, estimated_size,
                           "Content-Disposition: form-data; name=\"%s\"",
                           part->name);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    pos += written;

    if (part->filename) {
      rc = sprintf_s_wrapper(&written, buffer, pos, estimated_size,
                             "; filename=\"%s\"", part->filename);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      pos += written;
    }
    rc = sprintf_s_wrapper(&written, buffer, pos, estimated_size, "\r\n");
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    pos += written;

    /* Content-Type */
    if (part->content_type) {
      rc = sprintf_s_wrapper(&written, buffer, pos, estimated_size,
                             "Content-Type: %s\r\n", part->content_type);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      pos += written;
    } else if (part->filename) {
      rc = sprintf_s_wrapper(&written, buffer, pos, estimated_size,
                             "Content-Type: application/octet-stream\r\n");
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      pos += written;
    }

    for (h = 0; h < part->headers.count; ++h) {
      const struct HttpHeader *hdr = &part->headers.headers[h];

      rc = sprintf_s_wrapper(&written, buffer, pos, estimated_size,
                             "%s: %s\r\n", hdr->key, hdr->value);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      pos += written;
    }

    /* End of headers */
    rc = sprintf_s_wrapper(&written, buffer, pos, estimated_size, "\r\n");
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    pos += written;

    /* Data */
    if (part->data_len > 0) {
      memcpy(buffer + pos, part->data, part->data_len);
      pos += part->data_len;
    }

    /* End of part */
    rc = sprintf_s_wrapper(&written, buffer, pos, estimated_size, "\r\n");
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    pos += written;
  }

  /* Final Boundary */
  {
    size_t written;
    rc = sprintf_s_wrapper(&written, buffer, pos, estimated_size, "--%s--\r\n",
                           boundary);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    pos += written;
  }

  {
    char ct[128];
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
    /* MSVC Safe Path */
    sprintf_s(ct, sizeof(ct), "multipart/form-data; boundary=%s", boundary);
#else
    /* Standard POSIX / GCC Path */
    c89stringutils_snprintf(ct, sizeof(ct), "multipart/form-data; boundary=%s",
                            boundary);
#endif
    rc = http_headers_add(&req->headers, "Content-Type", ct);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  /* 4. Update Request */
  req->body = buffer;
  req->body_len = pos;
  buffer = NULL;

cleanup:
  free(buffer);
  return rc;
}

/** @brief Initialize an HTTP configuration structure */
NO_DISCARD c_abstract_http_error_t http_config_init(struct HttpConfig *config) {
  c_abstract_http_error_t rc;
  if (!config)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  config->timeout_ms = 30000;
  config->connect_timeout_ms = 0;
  config->read_timeout_ms = 0;
  config->write_timeout_ms = 0;
  config->verify_peer = 1;
  config->verify_host = 1;
  config->follow_redirects = 1;
  config->proxy_url = NULL;
  config->proxy_username = NULL;
  config->proxy_password = NULL;
  config->cookie_jar = NULL;
  config->user_agent = NULL;

  /* Retry defaults */
  config->retry_count = 0;
  config->retry_policy = HTTP_RETRY_NONE;

  config->modality = MODALITY_SYNC;
  config->min_threads = 4;
  config->max_threads = 16;
  config->version_mask = HTTP_VERSION_DEFAULT;
  config->tls_version_mask = HTTP_TLS_VERSION_DEFAULT;
  config->http3_fallback = 1;
  config->ca_path = NULL;
  config->ca_buffer = NULL;
  config->ca_buffer_len = 0;
  config->client_cert_path = NULL;
  config->client_key_path = NULL;
  config->cert_pin_sha256 = NULL;
  config->keep_alive_enabled = 0;
  config->keep_alive_idle_ms = 0;
  config->max_idle_conns = 0;

  rc = c_abstract_http_strdup("c_abstract_http/0.1.0", &config->user_agent);
  if (rc != C_ABSTRACT_HTTP_SUCCESS)
    return rc;

  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Free an HTTP configuration structure */
NO_DISCARD c_abstract_http_error_t http_config_free(struct HttpConfig *config) {
  if (config) {
    if (config->user_agent) {
      free(config->user_agent);
      config->user_agent = NULL;
    }
    if (config->proxy_url) {
      free(config->proxy_url);
      config->proxy_url = NULL;
    }
    if (config->proxy_username) {
      free(config->proxy_username);
      config->proxy_username = NULL;
    }
    if (config->proxy_password) {
      free(config->proxy_password);
      config->proxy_password = NULL;
    }
    free(config->ca_path);
    config->ca_path = NULL;
    free(config->ca_buffer);
    config->ca_buffer = NULL;
    config->ca_buffer_len = 0;
    free(config->client_cert_path);
    config->client_cert_path = NULL;
    free(config->client_key_path);
    config->client_key_path = NULL;
    free(config->cert_pin_sha256);
    config->cert_pin_sha256 = NULL;
  }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_config_free_fail) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Initialize an HTTP request structure */
NO_DISCARD c_abstract_http_error_t http_request_init(struct HttpRequest *req) {
  c_abstract_http_error_t rc;
  if (!req)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  memset(req, 0, sizeof(*req));
  req->method = HTTP_GET;
  rc = http_headers_init(&req->headers);
  if (rc != C_ABSTRACT_HTTP_SUCCESS)
    return rc;
  rc = http_parts_init(&req->parts);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    c_abstract_http_error_t rch = http_headers_free(&req->headers);

    if (rch != C_ABSTRACT_HTTP_SUCCESS)
      return rch;
    return rc;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Free an HTTP request structure */
NO_DISCARD c_abstract_http_error_t http_request_free(struct HttpRequest *req) {
  c_abstract_http_error_t rch = C_ABSTRACT_HTTP_SUCCESS;
  c_abstract_http_error_t rcp = C_ABSTRACT_HTTP_SUCCESS;
  if (!req)
    return C_ABSTRACT_HTTP_SUCCESS;
  free(req->url);
  req->url = NULL;
  free(req->body);
  req->body = NULL;
  req->body_len = 0;
  rch = http_headers_free(&req->headers);
  if (rch != C_ABSTRACT_HTTP_SUCCESS) {
    goto free_req_parts;
  }
free_req_parts:;
  rcp = http_parts_free(&req->parts);
  if (rcp != C_ABSTRACT_HTTP_SUCCESS) {
    return (rch != C_ABSTRACT_HTTP_SUCCESS) ? rch : rcp;
  }
  if (rch != C_ABSTRACT_HTTP_SUCCESS) {
    return rch;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Initialize an HTTP response structure */
NO_DISCARD c_abstract_http_error_t
http_response_init(struct HttpResponse *res) {
  if (!res)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  res->status_code = 0;
  res->body = NULL;
  res->body_len = 0;
  return http_headers_init(&res->headers);
}

/** @brief Free an HTTP response structure */
NO_DISCARD c_abstract_http_error_t
http_response_free(struct HttpResponse *res) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_response_free_fail > 1) {
    g_mock_response_free_fail--;
  } else if (g_mock_response_free_fail == 1) {
    if (res) {
      c_abstract_http_error_t hrc;
      free(res->body);
      res->body = NULL;
      res->body_len = 0;
      hrc = http_headers_free(&res->headers);
      if (hrc != C_ABSTRACT_HTTP_SUCCESS) {
        return hrc;
      }
    }
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif
  if (!res)
    return C_ABSTRACT_HTTP_SUCCESS;
  free(res->body);
  res->body = NULL;
  res->body_len = 0;
  {
    c_abstract_http_error_t rch = http_headers_free(&res->headers);
    if (rch != C_ABSTRACT_HTTP_SUCCESS)
      return rch;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Save an HTTP response body to a file */
NO_DISCARD c_abstract_http_error_t
http_response_save_to_file(const struct HttpResponse *res, const char *path) {
  return http_response_save_to_file_ex(res, path, 0, 0);
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf, 1, 2)))
#endif
C_ABSTRACT_HTTP_API void
c_abstract_http_log_debug(const char *fmt, ...) {
#ifdef DEBUG
  va_list args;
  if (!fmt)
    return;
  va_start(args, fmt);
  vfprintf(stderr, fmt, args);
  va_end(args);
#else
  if (!fmt)
    return;
#endif
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/**
 * @brief Expose internal http_types helpers for test coverage.
 *
 * @param step Test case selector (0..6).
 * @return Error code returned by the exercised internal helper.
 */
NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_http_types_helpers(int step);

NO_DISCARD c_abstract_http_error_t
c_abstract_http_test_http_types_helpers(int step) {
  size_t written = 0;
  char buf[32];
  char *p = buf;
  char *null_p = NULL;

  switch (step) {
  case 0: {
    return sprintf_s_wrapper(NULL, buf, 0, sizeof(buf), "test");
  }
  case 1: {
    return sprintf_s_wrapper(&written, NULL, 0, sizeof(buf), "test");
  }
  case 2: {
    return sprintf_s_wrapper(&written, buf, 10, 5, "test");
  }
  case 3: {
    return cah_urlencode_append(NULL, "test");
  }
  case 4: {
    return cah_urlencode_append(&null_p, "test");
  }
  case 5: {
    return cah_urlencode_append(&p, NULL);
  }
  default: {
    c_abstract_http_log_debug(NULL);
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  }
}
#endif
