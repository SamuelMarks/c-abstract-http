/**
 * @file http_cookie.c
 * @brief RFC 6265 HTTP Cookie Jar management, Set-Cookie parsing, and request
 * Cookie header generation.
 */

/* clang-format off */
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <c_abstract_http/http_types.h>

#include "http_cookie.h"
#include "http_types_internal.h"
/* clang-format on */

/** @brief Initialize a cookie jar */
NO_DISCARD c_abstract_http_error_t
http_cookie_jar_init(struct HttpCookieJar *jar) {
  if (!jar)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  jar->cookies = NULL;
  jar->count = 0;
  jar->capacity = 0;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Free a cookie jar */
NO_DISCARD c_abstract_http_error_t
http_cookie_jar_free(struct HttpCookieJar *jar) {
  size_t i;
  if (!jar)
    return C_ABSTRACT_HTTP_SUCCESS;
  if (jar->cookies) {
    for (i = 0; i < jar->count; ++i) {
      free(jar->cookies[i].name);
      free(jar->cookies[i].value);
      free(jar->cookies[i].domain);
      free(jar->cookies[i].path);
      free(jar->cookies[i].same_site);
    }
    free(jar->cookies);
    jar->cookies = NULL;
  }
  jar->count = 0;
  jar->capacity = 0;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Set or update a cookie in the cookie jar */
NO_DISCARD c_abstract_http_error_t http_cookie_jar_set(
    struct HttpCookieJar *jar, const char *name, const char *value) {
  c_abstract_http_error_t rc;
  size_t i;

  if (!jar || !name || !value)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  /* Check for existing */
  for (i = 0; i < jar->count; ++i) {
    if (strcmp(jar->cookies[i].name, name) == 0) {
      char *new_val = NULL;
      rc = c_abstract_http_strdup(value, &new_val);
      if (rc != C_ABSTRACT_HTTP_SUCCESS)
        return rc;
      free(jar->cookies[i].value);
      jar->cookies[i].value = new_val;
      return C_ABSTRACT_HTTP_SUCCESS;
    }
  }

  /* Insert new */
  if (jar->count >= jar->capacity) {
    size_t new_cap = (jar->capacity == 0) ? 4 : jar->capacity * 2;
    struct HttpCookie *new_arr = (struct HttpCookie *)realloc(
        jar->cookies, new_cap * sizeof(struct HttpCookie));
    if (!new_arr)
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    jar->cookies = new_arr;
    jar->capacity = new_cap;
  }

  memset(&jar->cookies[jar->count], 0, sizeof(struct HttpCookie));

  rc = c_abstract_http_strdup(name, &jar->cookies[jar->count].name);
  if (rc != C_ABSTRACT_HTTP_SUCCESS)
    return rc;

  rc = c_abstract_http_strdup(value, &jar->cookies[jar->count].value);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(jar->cookies[jar->count].name);
    jar->cookies[jar->count].name = NULL;
    return rc;
  }

  jar->count++;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Retrieve a cookie value by name */
NO_DISCARD c_abstract_http_error_t http_cookie_jar_get(
    const struct HttpCookieJar *jar, const char *name, const char **out) {
  size_t i;
  if (!jar || !name || !out)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  for (i = 0; i < jar->count; ++i) {
    if (strcmp(jar->cookies[i].name, name) == 0) {
      *out = jar->cookies[i].value;
      return C_ABSTRACT_HTTP_SUCCESS;
    }
  }
  return C_ABSTRACT_HTTP_ERR_INVAL;
}

/**
 * @brief Duplicate a trimmed ASCII substring `[start, end)`.
 * @param start Inclusive start pointer.
 * @param end Exclusive end pointer.
 * @param out Output pointer receiving NUL-terminated heap string.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_NOMEM.
 */
NO_DISCARD static c_abstract_http_error_t
cookie_slice_dup(const char *start, const char *end, char **out) {
  size_t len;
  char *buf;
  while (start < end && (*start == ' ' || *start == '\t')) {
    start++;
  }
  while (end > start && (end[-1] == ' ' || end[-1] == '\t')) {
    end--;
  }
  len = (size_t)(end - start);
  buf = (char *)malloc(len + 1);
  if (!buf) {
    *out = NULL;
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  if (len > 0) {
    memcpy(buf, start, len);
  }
  buf[len] = '\0';
  *out = buf;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Pure predicate checking RFC 6265 domain suffix match between request
 * host and cookie domain.
 * @param host Request host slice start.
 * @param host_len Request host byte length.
 * @param cookie_dom Stored normalized cookie domain (without leading dot).
 * @return 1 on match, 0 otherwise.
 */
static int math_cookie_domain_matches(const char *host, size_t host_len,
                                      const char *cookie_dom) {
  size_t dom_len = strlen(cookie_dom);
  size_t i;
  const char *suffix;
  if (dom_len == 0 || host_len < dom_len) {
    return 0;
  }
  if (host_len > dom_len && host[host_len - dom_len - 1] != '.') {
    return 0;
  }
  suffix = host + (host_len - dom_len);
  for (i = 0; i < dom_len; ++i) {
    if (tolower((unsigned char)suffix[i]) !=
        tolower((unsigned char)cookie_dom[i])) {
      return 0;
    }
  }
  return 1;
}

/** @brief Parse an RFC 6265 Set-Cookie header into the cookie jar */
NO_DISCARD c_abstract_http_error_t http_cookie_jar_parse_set_cookie(
    struct HttpCookieJar *jar, const char *set_cookie_header) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  const char *semi;
  const char *eq;
  const char *cursor;
  char *name = NULL;
  char *value = NULL;
  char *domain = NULL;
  char *path = NULL;
  char *same_site = NULL;
  long expires = 0;
  int has_max_age = 0;
  int secure = 0;
  int http_only = 0;
  size_t i;
  size_t target_idx = 0;
  int found = 0;

  if (!jar || !set_cookie_header) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  semi = strchr(set_cookie_header, ';');
  if (!semi) {
    semi = set_cookie_header + strlen(set_cookie_header);
  }
  eq = (const char *)memchr(set_cookie_header, '=',
                            (size_t)(semi - set_cookie_header));
  if (!eq) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  rc = cookie_slice_dup(set_cookie_header, eq, &name);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (name[0] == '\0') {
    rc = C_ABSTRACT_HTTP_ERR_INVAL;
    goto cleanup;
  }
  rc = cookie_slice_dup(eq + 1, semi, &value);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  cursor = (*semi == ';') ? (semi + 1) : semi;
  while (*cursor != '\0') {
    static const char *const k_attrs[7] = {"Domain",  "Path",    "SameSite",
                                           "Max-Age", "Expires", "Secure",
                                           "HttpOnly"};
    const char *next_semi = strchr(cursor, ';');
    const char *seg_end = next_semi ? next_semi : (cursor + strlen(cursor));
    const char *attr_eq =
        (const char *)memchr(cursor, '=', (size_t)(seg_end - cursor));
    char *attr_key = NULL;
    char *attr_val = NULL;
    int matched = -1;
    size_t ai;

    if (attr_eq) {
      rc = cookie_slice_dup(cursor, attr_eq, &attr_key);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      rc = cookie_slice_dup(attr_eq + 1, seg_end, &attr_val);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        free(attr_key);
        goto cleanup;
      }
    } else {
      rc = cookie_slice_dup(cursor, seg_end, &attr_key);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
    }

    for (ai = 0; ai < 7; ++ai) {
      int diff = 0;
      rc = cah_strcasecmp_portable(attr_key, k_attrs[ai], &diff);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        free(attr_key);
        free(attr_val);
        goto cleanup;
      }
      if (diff == 0) {
        matched = (int)ai;
        break;
      }
    }
    free(attr_key);

    if (matched == 0 && attr_val) {
      const char *dom_src = (attr_val[0] == '.') ? (attr_val + 1) : attr_val;
      free(domain);
      domain = NULL;
      rc = c_abstract_http_strdup(dom_src, &domain);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        free(attr_val);
        goto cleanup;
      }
      free(attr_val);
    } else if (matched == 1 && attr_val) {
      free(path);
      path = attr_val;
    } else if (matched == 2 && attr_val) {
      free(same_site);
      same_site = attr_val;
    } else if (matched == 3 && attr_val) {
      long sec = atol(attr_val);
      has_max_age = 1;
      expires = (sec <= 0) ? 1L : ((long)time(NULL) + sec);
      free(attr_val);
    } else if (matched == 4 && attr_val) {
      if (!has_max_age) {
        long ep = atol(attr_val);
        if (ep > 0) {
          expires = ep;
        }
      }
      free(attr_val);
    } else {
      if (matched == 5) {
        secure = 1;
      } else if (matched == 6) {
        http_only = 1;
      }
      free(attr_val);
    }

    cursor = next_semi ? (next_semi + 1) : seg_end;
  }

  for (i = 0; i < jar->count; ++i) {
    int dom_eq = 0;
    int path_eq = 0;
    if (strcmp(jar->cookies[i].name, name) != 0) {
      continue;
    }
    if (!domain && !jar->cookies[i].domain) {
      dom_eq = 1;
    } else if (domain && jar->cookies[i].domain) {
      int d = 0;
      rc = cah_strcasecmp_portable(domain, jar->cookies[i].domain, &d);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
      dom_eq = (d == 0);
    }
    if (!path && !jar->cookies[i].path) {
      path_eq = 1;
    } else if (path && jar->cookies[i].path &&
               strcmp(path, jar->cookies[i].path) == 0) {
      path_eq = 1;
    }
    if (dom_eq && path_eq) {
      target_idx = i;
      found = 1;
      break;
    }
  }

  if (!found) {
    if (jar->count >= jar->capacity) {
      size_t new_cap = (jar->capacity == 0) ? 4 : jar->capacity * 2;
      struct HttpCookie *new_arr = (struct HttpCookie *)realloc(
          jar->cookies, new_cap * sizeof(struct HttpCookie));
      if (!new_arr) {
        rc = C_ABSTRACT_HTTP_ERR_NOMEM;
        goto cleanup;
      }
      jar->cookies = new_arr;
      jar->capacity = new_cap;
    }
    target_idx = jar->count++;
    memset(&jar->cookies[target_idx], 0, sizeof(struct HttpCookie));
    jar->cookies[target_idx].name = name;
    name = NULL;
  } else {
    free(jar->cookies[target_idx].value);
    free(jar->cookies[target_idx].domain);
    free(jar->cookies[target_idx].path);
    free(jar->cookies[target_idx].same_site);
  }

  jar->cookies[target_idx].value = value;
  jar->cookies[target_idx].domain = domain;
  jar->cookies[target_idx].path = path;
  jar->cookies[target_idx].same_site = same_site;
  jar->cookies[target_idx].expires = expires;
  jar->cookies[target_idx].secure = secure;
  jar->cookies[target_idx].http_only = http_only;
  value = NULL;
  domain = NULL;
  path = NULL;
  same_site = NULL;

cleanup:
  free(name);
  free(value);
  free(domain);
  free(path);
  free(same_site);
  return rc;
}

/**
 * @brief Pure predicate checking if a stored cookie applies to a parsed
 * request target.
 * @param c Candidate cookie.
 * @param now_ts Current epoch timestamp.
 * @param is_https Non-zero if target scheme is HTTPS.
 * @param has_url Non-zero if target has host authority.
 * @param host_start Pointer to request host slice.
 * @param host_len Length of request host slice.
 * @param req_path Request path starting with '/'.
 * @return 1 if cookie should be sent, 0 otherwise.
 */
static int math_cookie_matches_request(const struct HttpCookie *c, long now_ts,
                                       int is_https, int has_url,
                                       const char *host_start, size_t host_len,
                                       const char *req_path) {
  if (c->expires > 0 && c->expires <= now_ts) {
    return 0;
  }
  if (c->secure && !is_https) {
    return 0;
  }
  if (c->domain && (!has_url || !math_cookie_domain_matches(
                                    host_start, host_len, c->domain))) {
    return 0;
  }
  if (c->path && strncmp(req_path, c->path, strlen(c->path)) != 0) {
    return 0;
  }
  return 1;
}

/** @brief Build an RFC 6265 Cookie header string matching a request URL */
NO_DISCARD c_abstract_http_error_t http_cookie_jar_build_header(
    const struct HttpCookieJar *jar, const char *request_url,
    char **out_cookie_header) {
  size_t i;
  size_t total_len = 0;
  size_t match_count = 0;
  int is_https = 0;
  int has_url = 0;
  const char *host_start = NULL;
  size_t host_len = 0;
  const char *req_path = "/";
  long now_ts;
  char *buf;
  size_t pos = 0;

  if (!jar || !out_cookie_header) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *out_cookie_header = NULL;
  if (jar->count == 0) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  if (request_url) {
    const char *scheme_sep = strstr(request_url, "://");
    if (scheme_sep) {
      const char *slash;
      const char *colon;
      size_t scheme_len = (size_t)(scheme_sep - request_url);
      has_url = 1;
      if (scheme_len == 5 && tolower((unsigned char)request_url[0]) == 'h' &&
          tolower((unsigned char)request_url[4]) == 's') {
        is_https = 1;
      }
      host_start = scheme_sep + 3;
      slash = strchr(host_start, '/');
      if (slash) {
        req_path = slash;
        host_len = (size_t)(slash - host_start);
      } else {
        host_len = strlen(host_start);
      }
      colon = (const char *)memchr(host_start, ':', host_len);
      if (colon) {
        host_len = (size_t)(colon - host_start);
      }
    } else if (request_url[0] == '/') {
      req_path = request_url;
    }
  }

  now_ts = (long)time(NULL);
  for (i = 0; i < jar->count; ++i) {
    const struct HttpCookie *c = &jar->cookies[i];
    if (!math_cookie_matches_request(c, now_ts, is_https, has_url, host_start,
                                     host_len, req_path)) {
      continue;
    }
    if (match_count > 0) {
      total_len += 2;
    }
    total_len += strlen(c->name) + 1 + strlen(c->value);
    match_count++;
  }

  if (match_count == 0) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  buf = (char *)malloc(total_len + 1);
  if (!buf) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  match_count = 0;
  for (i = 0; i < jar->count; ++i) {
    const struct HttpCookie *c = &jar->cookies[i];
    size_t nlen;
    size_t vlen;
    if (!math_cookie_matches_request(c, now_ts, is_https, has_url, host_start,
                                     host_len, req_path)) {
      continue;
    }
    if (match_count > 0) {
      buf[pos++] = ';';
      buf[pos++] = ' ';
    }
    nlen = strlen(c->name);
    vlen = strlen(c->value);
    memcpy(buf + pos, c->name, nlen);
    pos += nlen;
    buf[pos++] = '=';
    memcpy(buf + pos, c->value, vlen);
    pos += vlen;
    match_count++;
  }
  buf[pos] = '\0';
  *out_cookie_header = buf;
  return C_ABSTRACT_HTTP_SUCCESS;
}
