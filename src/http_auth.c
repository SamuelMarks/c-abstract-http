/**
 * @file http_auth.c
 * @brief Bearer, Basic, URL form-encoding, and OAuth 2.0 grant request
 * builders.
 */

/* clang-format off */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <c_abstract_http/http_types.h>
#include <c89stringutils_string_extras.h>

#include "http_auth_internal.h"
#include "http_types_internal.h"
/* clang-format on */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Fault-injection countdown for cah_urlencode_append */
extern int g_mock_urlencode_append_fail;
#endif

/** @brief Set Bearer token Authorization header on an HTTP request */
NO_DISCARD c_abstract_http_error_t
http_request_set_auth_bearer(struct HttpRequest *req, const char *token) {
  char *val = NULL;
  size_t len;
  c_abstract_http_error_t rc;

  if (!req || !token)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  len = strlen(token) + 8;
  val = (char *)malloc(len);
  if (!val)
    return C_ABSTRACT_HTTP_ERR_NOMEM;

#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  /* MSVC Safe Path */
  sprintf_s(val, len, "Bearer %s", token);
#else
  /* Standard POSIX / GCC Path */
  c89stringutils_snprintf(val, len, "Bearer %s", token);
#endif

  rc = http_headers_add(&req->headers, "Authorization", val);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(val);
    return rc;
  }
  free(val);

  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Set Basic token Authorization header on an HTTP request */
NO_DISCARD c_abstract_http_error_t
http_request_set_auth_basic(struct HttpRequest *req, const char *token) {
  char *val = NULL;
  size_t len;
  c_abstract_http_error_t rc;

  if (!req || !token)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  len = strlen(token) + 7;
  val = (char *)malloc(len);
  if (!val)
    return C_ABSTRACT_HTTP_ERR_NOMEM;

#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  /* MSVC Safe Path */
  sprintf_s(val, len, "Basic %s", token);
#else
  /* Standard POSIX / GCC Path */
  c89stringutils_snprintf(val, len, "Basic %s", token);
#endif

  rc = http_headers_add(&req->headers, "Authorization", val);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(val);
    return rc;
  }
  free(val);

  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Encode binary bytes into a newly allocated Base64 string.
 * @param src Source byte buffer.
 * @param len Byte length of src.
 * @param out Output pointer receiving allocated Base64 string.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
http_types_base64_encode(const unsigned char *src, size_t len, char **out) {
  static const char b64[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  char *res;
  size_t olen = 4 * ((len + 2) / 3);
  size_t i, j;

  res = (char *)malloc(olen + 1);
  if (!res)
    return C_ABSTRACT_HTTP_ERR_NOMEM;

  i = 0;
  j = 0;
  while (i < len) {
    unsigned long octet_a = src[i++];
    unsigned long octet_b = i < len ? src[i++] : 0;
    unsigned long octet_c = i < len ? src[i++] : 0;
    unsigned long triple = (octet_a << 0x10) + (octet_b << 0x08) + octet_c;

    res[j++] = b64[(triple >> 3 * 6) & 0x3F];
    res[j++] = b64[(triple >> 2 * 6) & 0x3F];
    res[j++] = b64[(triple >> 1 * 6) & 0x3F];
    res[j++] = b64[(triple >> 0 * 6) & 0x3F];
  }

  if (len % 3 == 1) {
    res[olen - 1] = '=';
    res[olen - 2] = '=';
  } else if (len % 3 == 2) {
    res[olen - 1] = '=';
  }
  res[olen] = '\0';
  *out = res;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Set Basic username/password Authorization header on an HTTP request
 */
NO_DISCARD c_abstract_http_error_t http_request_set_auth_basic_userpwd(
    struct HttpRequest *req, const char *username, const char *password) {
  c_abstract_http_error_t rc;
  char *raw;
  char *encoded = NULL;
  size_t len;
  if (!req || !username || !password)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  len = strlen(username) + strlen(password) + 2;
  raw = (char *)malloc(len);
  if (!raw)
    return C_ABSTRACT_HTTP_ERR_NOMEM;

#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  /* MSVC Safe Path */
  sprintf_s(raw, len, "%s:%s", username, password);
#else
  /* Standard POSIX / GCC Path */
  c89stringutils_snprintf(raw, len, "%s:%s", username, password);
#endif

  rc = http_types_base64_encode((const unsigned char *)raw, len - 1, &encoded);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(raw);
    return rc;
  }
  free(raw);

  rc = http_request_set_auth_basic(req, encoded);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(encoded);
    return rc;
  }
  free(encoded);

  return C_ABSTRACT_HTTP_SUCCESS;
}

/*
 * @brief Compute encoded byte length for application/x-www-form-urlencoded
 * text.
 * @param src NUL-terminated input string.
 * @return Encoded length excluding NUL terminator.
 */
size_t math_cah_urlencode_len(const char *src) {
  size_t len = 0;
  const char *p;

  for (p = src; *p; p++) {
    unsigned char c = (unsigned char)*p;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
        c == '~') {
      len++;
    } else if (c == ' ') {
      len++;
    } else {
      len += 3;
    }
  }
  return len;
}

/*
 * @brief Percent-encode a string into a cursor buffer and advance the cursor.
 * @param dest Pointer to destination cursor pointer.
 * @param src NUL-terminated input string.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on invalid input/failure.
 */
NO_DISCARD c_abstract_http_error_t cah_urlencode_append(char **dest,
                                                        const char *src) {
  static const char *hex = "0123456789ABCDEF";
  const char *p;
  char *q;

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_urlencode_append_fail > 0) {
    if (--g_mock_urlencode_append_fail == 0)
      return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif

  if (!dest || !*dest)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  if (!src)
    return C_ABSTRACT_HTTP_SUCCESS;

  q = *dest;
  for (p = src; *p; p++) {
    unsigned char c = (unsigned char)*p;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
        c == '~') {
      *q++ = (char)c;
    } else if (c == ' ') {
      *q++ = '+';
    } else {
      *q++ = '%';
      *q++ = hex[c >> 4];
      *q++ = hex[c & 15];
    }
  }
  *dest = q;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Initialize an OAuth2 Resource Owner Password Credentials request */
NO_DISCARD c_abstract_http_error_t http_request_init_oauth2_password_grant(
    struct HttpRequest *req, const char *token_endpoint_url,
    const char *username, const char *password, const char *client_id,
    const char *client_secret, const char *scope) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  size_t body_len = 0;
  char *url = NULL;
  char *body = NULL;
  char *p = NULL;
  const char *grant_type = "password";

  if (!req || !token_endpoint_url || !username || !password)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  rc = c_abstract_http_strdup(token_endpoint_url, &url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  /* Calculate length */
  body_len += 11 + math_cah_urlencode_len(grant_type); /* grant_type=... */
  body_len += 10 + math_cah_urlencode_len(username);   /* &username=... */
  body_len += 10 + math_cah_urlencode_len(password);   /* &password=... */

  if (client_id)
    body_len += 11 + math_cah_urlencode_len(client_id); /* &client_id=... */
  if (client_secret)
    body_len +=
        15 + math_cah_urlencode_len(client_secret); /* &client_secret=... */
  if (scope)
    body_len += 7 + math_cah_urlencode_len(scope); /* &scope=... */

  body = (char *)malloc(body_len + 1);
  if (!body) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  p = body;
  /* grant_type=password */
  memcpy(p, "grant_type=", 11);
  p += 11;
  rc = cah_urlencode_append(&p, grant_type);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  /* &username=... */
  memcpy(p, "&username=", 10);
  p += 10;
  rc = cah_urlencode_append(&p, username);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  /* &password=... */
  memcpy(p, "&password=", 10);
  p += 10;
  rc = cah_urlencode_append(&p, password);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (client_id) {
    memcpy(p, "&client_id=", 11);
    p += 11;
    rc = cah_urlencode_append(&p, client_id);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (client_secret) {
    memcpy(p, "&client_secret=", 15);
    p += 15;
    rc = cah_urlencode_append(&p, client_secret);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (scope) {
    memcpy(p, "&scope=", 7);
    p += 7;
    rc = cah_urlencode_append(&p, scope);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  *p = '\0';

  rc = http_headers_add(&req->headers, "Content-Type",
                        "application/x-www-form-urlencoded");
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  free(req->url);
  free(req->body);
  req->url = url;
  url = NULL;
  req->body = body;
  body = NULL;
  req->body_len = body_len;
  req->method = HTTP_POST;
  req->ws_ctx = NULL;
  req->sse_ctx = NULL;

cleanup:
  free(url);
  free(body);
  return rc;
}

/** @brief Initialize an OAuth2 Refresh Token grant request */
NO_DISCARD c_abstract_http_error_t http_request_init_oauth2_refresh_token_grant(
    struct HttpRequest *req, const char *token_endpoint_url,
    const char *refresh_token, const char *client_id, const char *client_secret,
    const char *scope) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  size_t body_len = 0;
  char *url = NULL;
  char *body = NULL;
  char *p = NULL;
  const char *grant_type = "refresh_token";

  if (!req || !token_endpoint_url || !refresh_token)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  rc = c_abstract_http_strdup(token_endpoint_url, &url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  /* Calculate length */
  body_len += 11 + math_cah_urlencode_len(grant_type); /* grant_type=... */
  body_len +=
      15 + math_cah_urlencode_len(refresh_token); /* &refresh_token=... */

  if (client_id)
    body_len += 11 + math_cah_urlencode_len(client_id); /* &client_id=... */
  if (client_secret)
    body_len +=
        15 + math_cah_urlencode_len(client_secret); /* &client_secret=... */
  if (scope)
    body_len += 7 + math_cah_urlencode_len(scope); /* &scope=... */

  body = (char *)malloc(body_len + 1);
  if (!body) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  p = body;
  /* grant_type=refresh_token */
  memcpy(p, "grant_type=", 11);
  p += 11;
  rc = cah_urlencode_append(&p, grant_type);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  /* &refresh_token=... */
  memcpy(p, "&refresh_token=", 15);
  p += 15;
  rc = cah_urlencode_append(&p, refresh_token);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (client_id) {
    memcpy(p, "&client_id=", 11);
    p += 11;
    rc = cah_urlencode_append(&p, client_id);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (client_secret) {
    memcpy(p, "&client_secret=", 15);
    p += 15;
    rc = cah_urlencode_append(&p, client_secret);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (scope) {
    memcpy(p, "&scope=", 7);
    p += 7;
    rc = cah_urlencode_append(&p, scope);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  *p = '\0';

  rc = http_headers_add(&req->headers, "Content-Type",
                        "application/x-www-form-urlencoded");
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  free(req->url);
  free(req->body);
  req->url = url;
  url = NULL;
  req->body = body;
  body = NULL;
  req->body_len = body_len;
  req->method = HTTP_POST;
  req->ws_ctx = NULL;
  req->sse_ctx = NULL;

cleanup:
  free(url);
  free(body);
  return rc;
}

/** @brief Initialize an OAuth2 Authorization Code grant request */
NO_DISCARD c_abstract_http_error_t
http_request_init_oauth2_authorization_code_grant(
    struct HttpRequest *req, const char *token_endpoint_url, const char *code,
    const char *redirect_uri, const char *client_id, const char *client_secret,
    const char *code_verifier) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  size_t body_len = 0;
  char *url = NULL;
  char *body = NULL;
  char *p = NULL;
  const char *grant_type = "authorization_code";

  if (!req || !token_endpoint_url || !code)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  rc = c_abstract_http_strdup(token_endpoint_url, &url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  /* Calculate length */
  body_len += 11 + math_cah_urlencode_len(grant_type); /* grant_type=... */
  body_len += 6 + math_cah_urlencode_len(code);        /* &code=... */

  if (redirect_uri)
    body_len +=
        14 + math_cah_urlencode_len(redirect_uri); /* &redirect_uri=... */
  if (client_id)
    body_len += 11 + math_cah_urlencode_len(client_id); /* &client_id=... */
  if (client_secret)
    body_len +=
        15 + math_cah_urlencode_len(client_secret); /* &client_secret=... */
  if (code_verifier)
    body_len +=
        15 + math_cah_urlencode_len(code_verifier); /* &code_verifier=... */

  body = (char *)malloc(body_len + 1);
  if (!body) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  p = body;
  /* grant_type=authorization_code */
  memcpy(p, "grant_type=", 11);
  p += 11;
  rc = cah_urlencode_append(&p, grant_type);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  /* &code=... */
  memcpy(p, "&code=", 6);
  p += 6;
  rc = cah_urlencode_append(&p, code);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (redirect_uri) {
    memcpy(p, "&redirect_uri=", 14);
    p += 14;
    rc = cah_urlencode_append(&p, redirect_uri);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (client_id) {
    memcpy(p, "&client_id=", 11);
    p += 11;
    rc = cah_urlencode_append(&p, client_id);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (client_secret) {
    memcpy(p, "&client_secret=", 15);
    p += 15;
    rc = cah_urlencode_append(&p, client_secret);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (code_verifier) {
    memcpy(p, "&code_verifier=", 15);
    p += 15;
    rc = cah_urlencode_append(&p, code_verifier);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  *p = '\0';

  rc = http_headers_add(&req->headers, "Content-Type",
                        "application/x-www-form-urlencoded");
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  free(req->url);
  free(req->body);
  req->url = url;
  url = NULL;
  req->body = body;
  body = NULL;
  req->body_len = body_len;
  req->method = HTTP_POST;
  req->ws_ctx = NULL;
  req->sse_ctx = NULL;

cleanup:
  free(url);
  free(body);
  return rc;
}

/** @brief Initialize an OAuth2 Client Credentials grant request */
NO_DISCARD c_abstract_http_error_t
http_request_init_oauth2_client_credentials_grant(
    struct HttpRequest *req, const char *token_endpoint_url,
    const char *client_id, const char *client_secret, const char *scope) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  size_t body_len = 0;
  char *url = NULL;
  char *body = NULL;
  char *p = NULL;
  const char *grant_type = "client_credentials";

  if (!req || !token_endpoint_url)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  rc = c_abstract_http_strdup(token_endpoint_url, &url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  /* Calculate length */
  body_len += 11 + math_cah_urlencode_len(grant_type); /* grant_type=... */

  if (client_id)
    body_len += 11 + math_cah_urlencode_len(client_id); /* &client_id=... */
  if (client_secret)
    body_len +=
        15 + math_cah_urlencode_len(client_secret); /* &client_secret=... */
  if (scope)
    body_len += 7 + math_cah_urlencode_len(scope); /* &scope=... */

  body = (char *)malloc(body_len + 1);
  if (!body) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  p = body;
  /* grant_type=client_credentials */
  memcpy(p, "grant_type=", 11);
  p += 11;
  rc = cah_urlencode_append(&p, grant_type);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (client_id) {
    memcpy(p, "&client_id=", 11);
    p += 11;
    rc = cah_urlencode_append(&p, client_id);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (client_secret) {
    memcpy(p, "&client_secret=", 15);
    p += 15;
    rc = cah_urlencode_append(&p, client_secret);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (scope) {
    memcpy(p, "&scope=", 7);
    p += 7;
    rc = cah_urlencode_append(&p, scope);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  *p = '\0';

  rc = http_headers_add(&req->headers, "Content-Type",
                        "application/x-www-form-urlencoded");
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  free(req->url);
  free(req->body);
  req->url = url;
  url = NULL;
  req->body = body;
  body = NULL;
  req->body_len = body_len;
  req->method = HTTP_POST;
  req->ws_ctx = NULL;
  req->sse_ctx = NULL;

cleanup:
  free(url);
  free(body);
  return rc;
}

/** @brief Initialize an OAuth2 JWT Bearer grant request */
NO_DISCARD c_abstract_http_error_t http_request_init_oauth2_jwt_bearer_grant(
    struct HttpRequest *req, const char *token_endpoint_url,
    const char *assertion, const char *scope) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  size_t body_len = 0;
  char *url = NULL;
  char *body = NULL;
  char *p = NULL;
  const char *grant_type = "urn:ietf:params:oauth:grant-type:jwt-bearer";

  if (!req || !token_endpoint_url || !assertion)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  rc = c_abstract_http_strdup(token_endpoint_url, &url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  /* Calculate length */
  body_len += 11 + math_cah_urlencode_len(grant_type); /* grant_type=... */
  body_len += 11 + math_cah_urlencode_len(assertion);  /* &assertion=... */

  if (scope)
    body_len += 7 + math_cah_urlencode_len(scope); /* &scope=... */

  body = (char *)malloc(body_len + 1);
  if (!body) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  p = body;
  /* grant_type=... */
  memcpy(p, "grant_type=", 11);
  p += 11;
  rc = cah_urlencode_append(&p, grant_type);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  /* &assertion=... */
  memcpy(p, "&assertion=", 11);
  p += 11;
  rc = cah_urlencode_append(&p, assertion);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (scope) {
    memcpy(p, "&scope=", 7);
    p += 7;
    rc = cah_urlencode_append(&p, scope);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  *p = '\0';

  rc = http_headers_add(&req->headers, "Content-Type",
                        "application/x-www-form-urlencoded");
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  free(req->url);
  free(req->body);
  req->url = url;
  url = NULL;
  req->body = body;
  body = NULL;
  req->body_len = body_len;
  req->method = HTTP_POST;
  req->ws_ctx = NULL;
  req->sse_ctx = NULL;

cleanup:
  free(url);
  free(body);
  return rc;
}

/** @brief Initialize an OAuth2 Device Authorization request */
NO_DISCARD c_abstract_http_error_t
http_request_init_oauth2_device_authorization_request(
    struct HttpRequest *req, const char *device_endpoint_url,
    const char *client_id, const char *scope) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  size_t body_len = 0;
  char *url = NULL;
  char *body = NULL;
  char *p = NULL;

  if (!req || !device_endpoint_url || !client_id)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  rc = c_abstract_http_strdup(device_endpoint_url, &url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  body_len += 10 + math_cah_urlencode_len(client_id); /* client_id=... */
  if (scope)
    body_len += 7 + math_cah_urlencode_len(scope); /* &scope=... */

  body = (char *)malloc(body_len + 1);
  if (!body) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  p = body;
  memcpy(p, "client_id=", 10);
  p += 10;
  rc = cah_urlencode_append(&p, client_id);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (scope) {
    memcpy(p, "&scope=", 7);
    p += 7;
    rc = cah_urlencode_append(&p, scope);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  *p = '\0';

  rc = http_headers_add(&req->headers, "Content-Type",
                        "application/x-www-form-urlencoded");
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  free(req->url);
  free(req->body);
  req->url = url;
  url = NULL;
  req->body = body;
  body = NULL;
  req->body_len = body_len;
  req->method = HTTP_POST;
  req->ws_ctx = NULL;
  req->sse_ctx = NULL;

cleanup:
  free(url);
  free(body);
  return rc;
}

/** @brief Initialize an OAuth2 Device Access Token poll request */
NO_DISCARD c_abstract_http_error_t
http_request_init_oauth2_device_access_token_request(
    struct HttpRequest *req, const char *token_endpoint_url,
    const char *client_id, const char *device_code) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  size_t body_len = 0;
  char *url = NULL;
  char *body = NULL;
  char *p = NULL;
  const char *grant_type = "urn:ietf:params:oauth:grant-type:device_code";

  if (!req || !token_endpoint_url || !client_id || !device_code)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  rc = c_abstract_http_strdup(token_endpoint_url, &url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  body_len += 11 + math_cah_urlencode_len(grant_type);  /* grant_type=... */
  body_len += 11 + math_cah_urlencode_len(client_id);   /* &client_id=... */
  body_len += 13 + math_cah_urlencode_len(device_code); /* &device_code=... */

  body = (char *)malloc(body_len + 1);
  if (!body) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  p = body;
  memcpy(p, "grant_type=", 11);
  p += 11;
  rc = cah_urlencode_append(&p, grant_type);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  memcpy(p, "&client_id=", 11);
  p += 11;
  rc = cah_urlencode_append(&p, client_id);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  memcpy(p, "&device_code=", 13);
  p += 13;
  rc = cah_urlencode_append(&p, device_code);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  *p = '\0';

  rc = http_headers_add(&req->headers, "Content-Type",
                        "application/x-www-form-urlencoded");
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  free(req->url);
  free(req->body);
  req->url = url;
  url = NULL;
  req->body = body;
  body = NULL;
  req->body_len = body_len;
  req->method = HTTP_POST;
  req->ws_ctx = NULL;
  req->sse_ctx = NULL;

cleanup:
  free(url);
  free(body);
  return rc;
}

/** @brief Initialize an OAuth2 Token Revocation request */
NO_DISCARD c_abstract_http_error_t http_request_init_oauth2_token_revocation(
    struct HttpRequest *req, const char *revocation_endpoint_url,
    const char *token, const char *token_type_hint, const char *client_id,
    const char *client_secret) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  size_t body_len = 0;
  char *url = NULL;
  char *body = NULL;
  char *p = NULL;

  if (!req || !revocation_endpoint_url || !token)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  rc = c_abstract_http_strdup(revocation_endpoint_url, &url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  body_len += 6 + math_cah_urlencode_len(token); /* token=... */

  if (token_type_hint)
    body_len +=
        17 + math_cah_urlencode_len(token_type_hint); /* &token_type_hint=... */
  if (client_id)
    body_len += 11 + math_cah_urlencode_len(client_id); /* &client_id=... */
  if (client_secret)
    body_len +=
        15 + math_cah_urlencode_len(client_secret); /* &client_secret=... */

  body = (char *)malloc(body_len + 1);
  if (!body) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  p = body;
  memcpy(p, "token=", 6);
  p += 6;
  rc = cah_urlencode_append(&p, token);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (token_type_hint) {
    memcpy(p, "&token_type_hint=", 17);
    p += 17;
    rc = cah_urlencode_append(&p, token_type_hint);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (client_id) {
    memcpy(p, "&client_id=", 11);
    p += 11;
    rc = cah_urlencode_append(&p, client_id);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (client_secret) {
    memcpy(p, "&client_secret=", 15);
    p += 15;
    rc = cah_urlencode_append(&p, client_secret);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  *p = '\0';

  rc = http_headers_add(&req->headers, "Content-Type",
                        "application/x-www-form-urlencoded");
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  free(req->url);
  free(req->body);
  req->url = url;
  url = NULL;
  req->body = body;
  body = NULL;
  req->body_len = body_len;
  req->method = HTTP_POST;
  req->ws_ctx = NULL;
  req->sse_ctx = NULL;

cleanup:
  free(url);
  free(body);
  return rc;
}

/** @brief Initialize an OAuth2 Token Introspection request */
NO_DISCARD c_abstract_http_error_t http_request_init_oauth2_token_introspection(
    struct HttpRequest *req, const char *introspection_endpoint_url,
    const char *token, const char *token_type_hint, const char *client_id,
    const char *client_secret) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  size_t body_len = 0;
  char *url = NULL;
  char *body = NULL;
  char *p = NULL;

  if (!req || !introspection_endpoint_url || !token)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  rc = c_abstract_http_strdup(introspection_endpoint_url, &url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  body_len += 6 + math_cah_urlencode_len(token); /* token=... */

  if (token_type_hint)
    body_len +=
        17 + math_cah_urlencode_len(token_type_hint); /* &token_type_hint=... */
  if (client_id)
    body_len += 11 + math_cah_urlencode_len(client_id); /* &client_id=... */
  if (client_secret)
    body_len +=
        15 + math_cah_urlencode_len(client_secret); /* &client_secret=... */

  body = (char *)malloc(body_len + 1);
  if (!body) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  p = body;
  memcpy(p, "token=", 6);
  p += 6;
  rc = cah_urlencode_append(&p, token);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (token_type_hint) {
    memcpy(p, "&token_type_hint=", 17);
    p += 17;
    rc = cah_urlencode_append(&p, token_type_hint);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (client_id) {
    memcpy(p, "&client_id=", 11);
    p += 11;
    rc = cah_urlencode_append(&p, client_id);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (client_secret) {
    memcpy(p, "&client_secret=", 15);
    p += 15;
    rc = cah_urlencode_append(&p, client_secret);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  *p = '\0';

  rc = http_headers_add(&req->headers, "Content-Type",
                        "application/x-www-form-urlencoded");
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  free(req->url);
  free(req->body);
  req->url = url;
  url = NULL;
  req->body = body;
  body = NULL;
  req->body_len = body_len;
  req->method = HTTP_POST;
  req->ws_ctx = NULL;
  req->sse_ctx = NULL;

cleanup:
  free(url);
  free(body);
  return rc;
}
