/**
 * @file test_http_fs.h
 * @brief Unit, integration, and OOM/fault-injection tests for `c-fs` HTTP
 * filesystem utilities (`http_fs.h` / `src/http_fs.c`).
 */

#ifndef TEST_HTTP_FS_H
#define TEST_HTTP_FS_H

/* clang-format off */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <c_abstract_http/http_fs.h>
#include <c_abstract_http/http_types.h>
#include <cfs/cfs.h>
#if defined(CFS_OS_DOS)
#include <dos.h>
#endif
#include <greatest.h>
#include "mock_alloc.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/**
 * @brief Return non-zero when the active OS supports hierarchical
 * subdirectories (false only on MS-DOS 1.x `_osmajor < 2`).
 * @return 1 when subdirectories are supported, 0 on flat FCB MS-DOS 1.x.
 */
static int math_cah_test_fs_has_subdirs(void) {
#if defined(CFS_OS_DOS)
  return (_osmajor >= 2) ? 1 : 0;
#else
  return 1;
#endif
}

TEST test_http_fs_paths_and_mime(void) {
  char *norm = NULL;
  char *fname = NULL;
  char *tmp_p = NULL;
  const char *mime = NULL;

  /* Invalid arguments */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_normalize_path(NULL, &norm));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_normalize_path("", &norm));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_normalize_path("a/b", NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_extract_filename(NULL, &fname));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_extract_filename("", &fname));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_extract_filename("a/b", NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_fs_extract_filename("dir/", &fname));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_fs_extract_filename("dir\\", &fname));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_extract_filename(".", &fname));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_extract_filename("..", &fname));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_infer_content_type(NULL, &mime));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_infer_content_type("", &mime));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_fs_infer_content_type("a.json", NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_temp_file_path(NULL, &tmp_p));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_temp_file_path("", &tmp_p));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_temp_file_path("x.tmp", NULL));

  /* Normalization */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_normalize_path("cahdir/sub/../file.txt", &norm));
  ASSERT(norm != NULL);
  ASSERT(strstr(norm, "file.txt") != NULL);
  ASSERT(strstr(norm, "..") == NULL);
  free(norm);
  norm = NULL;

  /* Filename extraction across POSIX and Windows separators */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_extract_filename("alpha/beta/report.pdf", &fname));
  ASSERT_STR_EQ("report.pdf", fname);
  free(fname);
  fname = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_extract_filename("C:\\Users\\alice\\photo.PNG", &fname));
  ASSERT_STR_EQ("photo.PNG", fname);
  free(fname);
  fname = NULL;

  /* MIME type inference */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_infer_content_type("dir/payload.JSON", &mime));
  ASSERT_STR_EQ("application/json", mime);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_infer_content_type("notes.txt", &mime));
  ASSERT_STR_EQ("text/plain", mime);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_infer_content_type("index.html", &mime));
  ASSERT_STR_EQ("text/html", mime);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_infer_content_type("avatar.PNG", &mime));
  ASSERT_STR_EQ("image/png", mime);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_infer_content_type("archive.tar.gz", &mime));
  ASSERT_STR_EQ("application/gzip", mime);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_infer_content_type("README", &mime));
  ASSERT_STR_EQ("application/octet-stream", mime);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_infer_content_type("blob.unknownext", &mime));
  ASSERT_STR_EQ("application/octet-stream", mime);

  /* Temp file path */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_temp_file_path("cah_tmp.dat", &tmp_p));
  ASSERT(tmp_p != NULL);
  ASSERT(strstr(tmp_p, "cah_tmp.dat") != NULL);
  free(tmp_p);

  PASS();
}

TEST test_http_fs_read_write_atomic_and_response(void) {
  unsigned char *rbuf = NULL;
  size_t rlen = 0;
  size_t rm_count = 0;
  unsigned char big_buf[1400];
  struct HttpResponse res;
  size_t i;
  const int has_subdirs = math_cah_test_fs_has_subdirs();
  const char *empty_path =
      has_subdirs ? "cahfsdir/sub/empty.dat" : "cahemp.dat";
  const char *resp_path =
      has_subdirs ? "cahfsdir/deep/resp.txt" : "cahresp.txt";

  /* Clean any prior leftover test tree */
  if (has_subdirs) {
    if (http_fs_remove_all("cahfsdir", NULL) != C_ABSTRACT_HTTP_SUCCESS) {
      rm_count = 0;
    }
  } else {
    if (http_fs_remove_all("cahemp.dat", NULL) != C_ABSTRACT_HTTP_SUCCESS) {
      rm_count = 0;
    }
    if (http_fs_remove_all("cahresp.txt", NULL) != C_ABSTRACT_HTTP_SUCCESS) {
      rm_count = 0;
    }
  }

  /* Invalid arguments */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_read_file(NULL, &rbuf, &rlen));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_read_file("", &rbuf, &rlen));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_read_file("x", NULL, &rlen));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_read_file("x", &rbuf, NULL));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_ERR_IO,
      http_fs_read_file(has_subdirs ? "cahfsdir/missing.bin" : "cahmiss.bin",
                        &rbuf, &rlen));

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_write_file(NULL, "a", 1U, 0, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_write_file("", "a", 1U, 0, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_write_file("x", NULL, 5U, 0, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_remove_all(NULL, &rm_count));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_fs_remove_all("", &rm_count));

  /* Writing into missing parent without create_parent_dirs fails */
  if (has_subdirs) {
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_fs_write_file("cahfsdir/no_par/f.txt", "hi", 2U, 0, 0));
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
              http_fs_write_file("cahfsdir/no_par/f.txt", "hi", 2U, 0, 1));
  } else {
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOTSUP,
              http_fs_write_file("cahfsdir/sub/f.txt", "hi", 2U, 1, 0));
  }

  /* Bare filename with create_parent_dirs=1 (empty parent path branch) */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_write_file("cahbare.txt", "bare", 4U, 1, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_read_file("cahbare.txt", &rbuf, &rlen));
  ASSERT_EQ(4U, rlen);
  ASSERT_MEM_EQ("bare", rbuf, 4U);
  free(rbuf);
  rbuf = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_fs_remove_all("cahbare.txt", NULL));

  /* Empty 0-byte atomic write (with nested directory creation when supported)
   */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_write_file(empty_path, NULL, 0U, 1, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_read_file(empty_path, &rbuf, &rlen));
  ASSERT_EQ(0U, rlen);
  ASSERT(rbuf != NULL);
  ASSERT_EQ('\0', rbuf[0]);
  free(rbuf);
  rbuf = NULL;

  /* Directory target rejection for both read and write */
  ASSERT_EQ(
      C_ABSTRACT_HTTP_ERR_INVAL,
      http_fs_read_file(has_subdirs ? "cahfsdir/sub" : ".", &rbuf, &rlen));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_ERR_INVAL,
      http_fs_write_file(has_subdirs ? "cahfsdir/sub" : ".", "hi", 2U, 0, 0));

  /* Multi-chunk (> 1024 bytes) atomic overwrite + read growth */
  for (i = 0; i < sizeof(big_buf); ++i) {
    big_buf[i] = (unsigned char)('A' + (i % 26U));
  }
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_write_file(empty_path, big_buf, sizeof(big_buf), 1, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_read_file(empty_path, &rbuf, &rlen));
  ASSERT_EQ(sizeof(big_buf), rlen);
  ASSERT_MEM_EQ(big_buf, rbuf, sizeof(big_buf));
  free(rbuf);
  rbuf = NULL;

  /* http_response_save_to_file_ex validation & atomic write */
  memset(&res, 0, sizeof(res));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_init(&res));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_response_save_to_file_ex(NULL, resp_path, 1, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_response_save_to_file_ex(&res, NULL, 1, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_response_save_to_file_ex(&res, "", 1, 1));
  res.body = NULL;
  res.body_len = 3U;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_response_save_to_file_ex(&res, resp_path, 1, 1));

  res.body = (void *)"ok!";
  res.body_len = 3U;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_response_save_to_file_ex(&res, resp_path, 1, 1));
  res.body = NULL;
  res.body_len = 0U;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_response_free(&res));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_read_file(resp_path, &rbuf, &rlen));
  ASSERT_EQ(3U, rlen);
  ASSERT_MEM_EQ("ok!", rbuf, 3U);
  free(rbuf);
  rbuf = NULL;

  if (has_subdirs) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_fs_remove_all("cahfsdir", &rm_count));
    ASSERT(rm_count >= 3U);
  } else {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_fs_remove_all(empty_path, &rm_count));
    ASSERT_EQ(1U, rm_count);
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_fs_remove_all(resp_path, &rm_count));
    ASSERT_EQ(1U, rm_count);
  }

  PASS();
}

TEST test_http_fs_multipart_cookies_and_tls(void) {
  struct HttpRequest req;
  struct HttpCookieJar jar_out;
  struct HttpCookieJar jar_in;
  struct HttpConfig cfg;
  const char *val = NULL;
  char *cookie_hdr = NULL;
  const int has_subdirs = math_cah_test_fs_has_subdirs();
#if defined(CFS_OS_DOS)
  const char *part_path = has_subdirs ? "cahfsdir/up/item.txt" : "cahitem.txt";
  const char *expected_part_fname = has_subdirs ? "item.txt" : "cahitem.txt";
  const char *expected_part_mime = "text/plain";
#else
  const char *part_path = "cahfsdir/up/item.json";
  const char *expected_part_fname = "item.json";
  const char *expected_part_mime = "application/json";
#endif
  const char *jar_path =
      has_subdirs ? "cahfsdir/jar/cookies.txt" : "cahcook.txt";
  const char *raw_jar_path =
      has_subdirs ? "cahfsdir/jar/raw.txt" : "cahraw.txt";
  const char *ca_path = has_subdirs ? "cahfsdir/tls/ca.pem" : "cahca.pem";
  const char *cli_path = has_subdirs ? "cahfsdir/tls/cli.pem" : "cahcli.pem";
  const char *key_path = has_subdirs ? "cahfsdir/tls/key.pem" : "cahkey.pem";
  const char *dir_target = has_subdirs ? "cahfsdir/up" : ".";
  const char *raw_cookies =
      "# Netscape HTTP Cookie File\r\n"
      "\r\n"
      "# Comment line\n"
      "malformed_without_tabs\r\n"
      "example.com\tFALSE\t/\tFALSE\t0\t\tempty_name_skipped\r\n"
      "\tFALSE\t/\tFALSE\t0\temptydom\tv0\n"
      "localhost\tFALSE\t\tFALSE\t0\tnopath\tv\r\n"
      "#SameSite=\n"
      "example.com\tFALSE\t/\tFALSE\t0\temptyss\tv2\n"
      "#SameSite=Lax\r\n"
      "#HttpOnly_.example.com\tTRUE\t/app\tTRUE\t1999999999\tsid\txyz123";

  if (has_subdirs) {
    if (http_fs_remove_all("cahfsdir", NULL) != C_ABSTRACT_HTTP_SUCCESS) {
      val = NULL;
    }
  }

  /* 1. Multipart file upload */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part_file(NULL, "f", "p", NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part_file(&req, NULL, "p", NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part_file(&req, "", "p", NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part_file(&req, "f", NULL, NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part_file(&req, "f", "", NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_request_add_part_file(&req, "f", "cahfsdir/", NULL, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_request_add_part_file(
                &req, "f", has_subdirs ? "cahfsdir/nope.txt" : "cahnope.txt",
                NULL, NULL));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_write_file(part_path, "{\"a\":1}", 7U, 1, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part_file(&req, "meta", part_path, NULL, NULL));
  ASSERT_EQ(1U, req.parts.count);
  ASSERT_STR_EQ(expected_part_fname, req.parts.parts[0].filename);
  ASSERT_STR_EQ(expected_part_mime, req.parts.parts[0].content_type);
  ASSERT_EQ(7U, req.parts.parts[0].data_len);
  ASSERT_MEM_EQ("{\"a\":1}", req.parts.parts[0].data, 7U);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_request_add_part_file(&req, "override", part_path,
                                       "custom.dat", "application/x-custom"));
  ASSERT_EQ(2U, req.parts.count);
  ASSERT_STR_EQ("custom.dat", req.parts.parts[1].filename);
  ASSERT_STR_EQ("application/x-custom", req.parts.parts[1].content_type);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_flatten_parts(&req));
  ASSERT(req.body != NULL && req.body_len > 20U);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

  /* 2. Cookie jar file persistence */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar_out));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar_in));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_cookie_jar_save_file(NULL, jar_path, 1, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_cookie_jar_save_file(&jar_out, NULL, 1, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_cookie_jar_save_file(&jar_out, "", 1, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_cookie_jar_load_file(NULL, jar_path));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_cookie_jar_load_file(&jar_in, NULL));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_cookie_jar_load_file(&jar_in, ""));
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO,
            http_cookie_jar_load_file(
                &jar_in, has_subdirs ? "cahfsdir/nocook.txt" : "cahnojar.txt"));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_parse_set_cookie(
                &jar_out, "auth=tok_1234567890_abcdefghijklmnopqrstuvwxyz; "
                          "Domain=.example.com; Path=/api; Secure; HttpOnly; "
                          "SameSite=Strict"));
  jar_out.cookies[0].expires = 1893456000L;
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_cookie_jar_set(
          &jar_out, "plain",
          "val_abcdefghijklmnopqrstuvwxyz_0123456789_padding_for_grow_"
          "0123456789_abcdefghijklmnopqrstuvwxyz_0123456789_abcdefghijklmnop_"
          "0123456789_abcdefghijklmnopqrstuvwxyz_0123456789_multi_double_cap"));
  /* Exercise empty-string fallback branches on cookie fields */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_set(&jar_out, "edge", "ev"));
  free(jar_out.cookies[2].domain);
  jar_out.cookies[2].domain = NULL;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("", &jar_out.cookies[2].domain));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("", &jar_out.cookies[2].path));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            c_abstract_http_strdup("", &jar_out.cookies[2].same_site));

  /* Writing cookie jar onto an existing directory fails cleanly */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL,
            http_cookie_jar_save_file(&jar_out, dir_target, 0, 0));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_save_file(&jar_out, jar_path, 1, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_load_file(&jar_in, jar_path));
  ASSERT_EQ(3U, jar_in.count);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_get(&jar_in, "auth", &val));
  ASSERT_STR_EQ("tok_1234567890_abcdefghijklmnopqrstuvwxyz", val);
  ASSERT_EQ(1, jar_in.cookies[0].secure);
  ASSERT_EQ(1, jar_in.cookies[0].http_only);
  ASSERT_EQ(1893456000L, jar_in.cookies[0].expires);
  ASSERT(jar_in.cookies[0].same_site != NULL);
  ASSERT_STR_EQ("Strict", jar_in.cookies[0].same_site);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_build_header(
                &jar_in, "https://sub.example.com/api/v1", &cookie_hdr));
  ASSERT(cookie_hdr != NULL);
  ASSERT(strstr(cookie_hdr, "auth=") != NULL);
  free(cookie_hdr);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar_in));

  /* Also cover NULL name/value serialization guard without persisting invalid
   * record */
  {
    char *saved_name = jar_out.cookies[2].name;
    char *saved_val = jar_out.cookies[2].value;
    jar_out.cookies[2].name = NULL;
    jar_out.cookies[2].value = NULL;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_cookie_jar_save_file(&jar_out, jar_path, 1, 0));
    jar_out.cookies[2].name = saved_name;
    jar_out.cookies[2].value = saved_val;
  }

  /* Parse CRLF, LF, comments, malformed lines, and trailing line without LF */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar_in));
  ASSERT_EQ(
      C_ABSTRACT_HTTP_SUCCESS,
      http_fs_write_file(raw_jar_path, raw_cookies, strlen(raw_cookies), 1, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_cookie_jar_load_file(&jar_in, raw_jar_path));
  ASSERT_EQ(4U, jar_in.count);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_get(&jar_in, "sid", &val));
  ASSERT_STR_EQ("xyz123", val);
  ASSERT_STR_EQ("Lax", jar_in.cookies[3].same_site);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar_in));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar_out));

  /* 3. TLS path validation & canonicalization */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_config_validate_tls_paths(NULL, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));
  /* All NULL TLS paths -> valid */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_validate_tls_paths(&cfg, 1));

  /* Unpaired client_cert_path / client_key_path */
  cfg.client_cert_path = (char *)part_path;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_config_validate_tls_paths(&cfg, 0));
  cfg.client_cert_path = NULL;
  cfg.client_key_path = (char *)part_path;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_config_validate_tls_paths(&cfg, 0));
  cfg.client_key_path = NULL;

  /* Empty string, directory, and nonexistent paths */
  cfg.ca_path = (char *)"";
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_config_validate_tls_paths(&cfg, 0));
  cfg.ca_path = (char *)dir_target;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, http_config_validate_tls_paths(&cfg, 0));
  cfg.ca_path = (char *)(has_subdirs ? "cahfsdir/missca.pem" : "cahmsca.pem");
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_config_validate_tls_paths(&cfg, 0));
  cfg.ca_path = NULL;

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_write_file(ca_path, "CA", 2U, 1, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_write_file(cli_path, "CERT", 4U, 1, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_write_file(key_path, "KEY", 3U, 1, 0));

  cfg.ca_path = (char *)ca_path;
  cfg.client_cert_path =
      (char *)(has_subdirs ? "cahfsdir/tls/misscrt.pem" : "cahmcrt.pem");
  cfg.client_key_path = (char *)key_path;
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_config_validate_tls_paths(&cfg, 0));
  cfg.client_cert_path = (char *)cli_path;
  cfg.client_key_path =
      (char *)(has_subdirs ? "cahfsdir/tls/misskey.pem" : "cahmkey.pem");
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, http_config_validate_tls_paths(&cfg, 0));
  cfg.ca_path = NULL;
  cfg.client_cert_path = NULL;
  cfg.client_key_path = NULL;

  /* Heap-owned relative paths canonicalized in place */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_normalize_path(has_subdirs ? "cahfsdir/tls/../tls/ca.pem"
                                               : ca_path,
                                   &cfg.ca_path));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_normalize_path(cli_path, &cfg.client_cert_path));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_normalize_path(key_path, &cfg.client_key_path));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_validate_tls_paths(&cfg, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_validate_tls_paths(&cfg, 1));
  ASSERT(cfg.ca_path != NULL &&
         strstr(cfg.ca_path, has_subdirs ? "ca.pem" : "cahca.pem") != NULL);
  ASSERT(cfg.client_cert_path != NULL &&
         strstr(cfg.client_cert_path, has_subdirs ? "cli.pem" : "cahcli.pem") !=
             NULL);
  ASSERT(cfg.client_key_path != NULL &&
         strstr(cfg.client_key_path, has_subdirs ? "key.pem" : "cahkey.pem") !=
             NULL);
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));

  if (has_subdirs) {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_fs_remove_all("cahfsdir", NULL));
  } else {
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_fs_remove_all(part_path, NULL));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_fs_remove_all(jar_path, NULL));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_fs_remove_all(raw_jar_path, NULL));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_fs_remove_all(ca_path, NULL));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_fs_remove_all(cli_path, NULL));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_fs_remove_all(key_path, NULL));
  }
  PASS();
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM) && !defined(C_ABSTRACT_HTTP_HEADER_ONLY)
TEST test_http_fs_oom_and_cfs_fault_sweeps(void) {
  static const struct {
    int cfs_code;
    c_abstract_http_error_t expected;
  } k_err_cases[] = {
      {0, C_ABSTRACT_HTTP_ERR_NOMEM},
      {(int)cfs_errc_invalid_argument, C_ABSTRACT_HTTP_ERR_INVAL},
      {(int)cfs_errc_permission_denied, C_ABSTRACT_HTTP_ERR_ACCES},
      {(int)cfs_errc_file_exists, C_ABSTRACT_HTTP_ERR_EXIST},
      {(int)cfs_errc_not_enough_memory, C_ABSTRACT_HTTP_ERR_NOMEM},
      {(int)cfs_errc_file_too_large, C_ABSTRACT_HTTP_ERR_MSGSIZE},
      {(int)cfs_errc_not_supported, C_ABSTRACT_HTTP_ERR_NOTSUP},
      {(int)cfs_errc_timed_out, C_ABSTRACT_HTTP_ERR_TIMEOUT},
      {(int)cfs_errc_operation_canceled, C_ABSTRACT_HTTP_ERR_CANCELED},
      {(int)cfs_errc_io_error, C_ABSTRACT_HTTP_ERR_IO}};
  size_t idx;
  int step;
  unsigned char big_payload[700];

  memset(big_payload, 'Z', sizeof(big_payload));
  if (http_fs_remove_all("cahfsoom", NULL) != C_ABSTRACT_HTTP_SUCCESS) {
    step = 0;
  }

  /* 1. Exercise every case of cah_map_cfs_errc */
  for (idx = 0; idx < sizeof(k_err_cases) / sizeof(k_err_cases[0]); ++idx) {
    char *out = NULL;
    g_mock_cfs_fail = 1;
    g_mock_cfs_fail_errc = k_err_cases[idx].cfs_code;
    ASSERT_EQ(k_err_cases[idx].expected,
              http_fs_normalize_path("a/b.txt", &out));
    ASSERT_EQ(NULL, out);
  }
  g_mock_cfs_fail = 0;
  g_mock_cfs_fail_errc = 0;

  /* Seed test files for read/multipart/cookie/tls fault sweeps */
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_write_file("cahfsoom/sub/big.json", big_payload,
                               sizeof(big_payload), 1, 1));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_write_file("cahfsoom/sub/ca.pem", "CA", 2U, 1, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_write_file("cahfsoom/sub/cli.pem", "CERT", 4U, 1, 0));
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            http_fs_write_file("cahfsoom/sub/key.pem", "KEY", 3U, 1, 0));

  /* 2. fwrite & fclose fault injection on atomic write (including remove fail)
   */
  {
    c_abstract_http_error_t fw_rc;
    g_mock_fwrite_fail = 1;
    fw_rc = http_fs_write_file("cahfsoom/sub/fw.txt", "abc", 3U, 1, 1);
    g_mock_fwrite_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, fw_rc);

    /* Atomic write fwrite fail + staging remove cfs_fail */
    g_mock_fwrite_fail = 1;
#if defined(CFS_OS_WINDOWS) && defined(CFS_UNICODE)
    g_mock_cfs_fail = 14;
#else
    g_mock_cfs_fail = 12;
#endif
    fw_rc = http_fs_write_file("cahfsoom/sub/fw2.txt", "abc", 3U, 1, 1);
    g_mock_cfs_fail = 0;
    g_mock_fwrite_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, fw_rc);
    if (http_fs_remove_all("cahfsoom/sub/fw2.txt.tmp", NULL) !=
        C_ABSTRACT_HTTP_SUCCESS) {
      step = 0;
    }

    g_mock_fclose_fail = 1;
    fw_rc = http_fs_write_file("cahfsoom/sub/fc.txt", "abc", 3U, 1, 1);
    g_mock_fclose_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, fw_rc);
  }

  /* 3. Sweep g_mock_cfs_fail across all http_fs operations */
  for (step = 1; step <= 26; ++step) {
    char *s = NULL;
    const char *m = NULL;
    unsigned char *rb = NULL;
    size_t rl = 0;
    size_t rmc = 0;
    c_abstract_http_error_t orc;

    g_mock_cfs_fail = step;
    orc = http_fs_normalize_path("cahfsoom/sub/big.json", &s);
    g_mock_cfs_fail = 0;
    free(s);
    s = NULL;

    g_mock_cfs_fail = step;
    orc = http_fs_extract_filename("cahfsoom/sub/big.json", &s);
    g_mock_cfs_fail = 0;
    free(s);
    s = NULL;

    g_mock_cfs_fail = step;
    orc = http_fs_infer_content_type("cahfsoom/sub/big.json", &m);
    g_mock_cfs_fail = 0;

    g_mock_cfs_fail = step;
    orc = http_fs_temp_file_path("cah_oom.tmp", &s);
    g_mock_cfs_fail = 0;
    free(s);
    s = NULL;

    g_mock_cfs_fail = step;
    orc = http_fs_read_file("cahfsoom/sub/big.json", &rb, &rl);
    g_mock_cfs_fail = 0;
    free(rb);

    g_mock_cfs_fail = step;
    orc = http_fs_write_file("cahfsoom/sub/big.json", big_payload,
                             sizeof(big_payload), 1, 1);
    g_mock_cfs_fail = 0;
    if (http_fs_remove_all("cahfsoom/sub/big.json.tmp", NULL) !=
        C_ABSTRACT_HTTP_SUCCESS) {
      rmc = 0;
    }

    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_fs_write_file("cahfsoom/rm_me.txt", "x", 1U, 0, 0));
    g_mock_cfs_fail = step;
    orc = http_fs_remove_all("cahfsoom/rm_me.txt", &rmc);
    g_mock_cfs_fail = 0;
    if (orc != C_ABSTRACT_HTTP_SUCCESS) {
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                http_fs_remove_all("cahfsoom/rm_me.txt", NULL));
    }

    {
      struct HttpConfig cfg;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));
      ASSERT_EQ(
          C_ABSTRACT_HTTP_SUCCESS,
          c_abstract_http_mock_strdup("cahfsoom/sub/ca.pem", &cfg.ca_path));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_mock_strdup("cahfsoom/sub/cli.pem",
                                            &cfg.client_cert_path));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_mock_strdup("cahfsoom/sub/key.pem",
                                            &cfg.client_key_path));
      g_mock_cfs_fail = step;
      orc = http_config_validate_tls_paths(&cfg, 1);
      g_mock_cfs_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));
    }
  }

  /* 4. Sweep g_mock_alloc_fail (heap OOM) across all http_fs operations */
  {
    struct HttpCookieJar jar;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar));
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_cookie_jar_parse_set_cookie(
                  &jar, "s=v1234567890; Domain=.example.com; Path=/a; Secure; "
                        "HttpOnly; SameSite=Strict"));
    jar.cookies[0].expires = 1800000000L;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
              http_cookie_jar_save_file(&jar, "cahfsoom/sub/jar.txt", 1, 1));

    for (step = 0; step < 22; ++step) {
      char *s = NULL;
      const char *m = NULL;
      unsigned char *rb = NULL;
      size_t rl = 0;
      struct HttpRequest req;
      struct HttpCookieJar jar2;
      struct HttpConfig cfg;
      c_abstract_http_error_t orc;

      g_mock_alloc_fail = 1;
      g_mock_alloc_count = step;
      orc = http_fs_normalize_path("cahfsoom/sub/big.json", &s);
      g_mock_alloc_fail = 0;
      free(s);
      s = NULL;

      g_mock_alloc_fail = 1;
      g_mock_alloc_count = step;
      orc = http_fs_extract_filename("cahfsoom/sub/big.json", &s);
      g_mock_alloc_fail = 0;
      free(s);
      s = NULL;

      g_mock_alloc_fail = 1;
      g_mock_alloc_count = step;
      orc = http_fs_infer_content_type("cahfsoom/sub/big.json", &m);
      g_mock_alloc_fail = 0;

      g_mock_alloc_fail = 1;
      g_mock_alloc_count = step;
      orc = http_fs_temp_file_path("cah_oom.tmp", &s);
      g_mock_alloc_fail = 0;
      free(s);

      g_mock_alloc_fail = 1;
      g_mock_alloc_count = step;
      orc = http_fs_read_file("cahfsoom/sub/big.json", &rb, &rl);
      g_mock_alloc_fail = 0;
      free(rb);

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_init(&req));
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = step;
      orc = http_request_add_part_file(&req, "up", "cahfsoom/sub/big.json",
                                       NULL, NULL);
      g_mock_alloc_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_request_free(&req));

      g_mock_alloc_fail = 1;
      g_mock_alloc_count = step;
      orc = http_cookie_jar_save_file(&jar, "cahfsoom/sub/jar_oom.txt", 1, 1);
      g_mock_alloc_fail = 0;

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_init(&jar2));
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = step;
      orc = http_cookie_jar_load_file(&jar2, "cahfsoom/sub/jar.txt");
      g_mock_alloc_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar2));

      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_init(&cfg));
      ASSERT_EQ(
          C_ABSTRACT_HTTP_SUCCESS,
          c_abstract_http_mock_strdup("cahfsoom/sub/ca.pem", &cfg.ca_path));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_mock_strdup("cahfsoom/sub/cli.pem",
                                            &cfg.client_cert_path));
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
                c_abstract_http_mock_strdup("cahfsoom/sub/key.pem",
                                            &cfg.client_key_path));
      g_mock_alloc_fail = 1;
      g_mock_alloc_count = step;
      orc = http_config_validate_tls_paths(&cfg, 1);
      g_mock_alloc_fail = 0;
      ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_config_free(&cfg));
      if (orc == C_ABSTRACT_HTTP_SUCCESS) {
        rl = 0;
      }
    }
    g_mock_alloc_count = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_cookie_jar_free(&jar));
  }

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, http_fs_remove_all("cahfsoom", NULL));
  PASS();
}
#endif

SUITE(http_fs_suite) {
  RUN_TEST(test_http_fs_paths_and_mime);
  RUN_TEST(test_http_fs_read_write_atomic_and_response);
  RUN_TEST(test_http_fs_multipart_cookies_and_tls);
#if defined(C_ABSTRACT_HTTP_TEST_OOM) && !defined(C_ABSTRACT_HTTP_HEADER_ONLY)
  RUN_TEST(test_http_fs_oom_and_cfs_fault_sweeps);
#endif
}

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* TEST_HTTP_FS_H */
