/**
 * @file http_fs.c
 * @brief Cross-platform `c-fs` (`std::filesystem`-style) HTTP file, multipart,
 * cookie-jar, and TLS path utilities.
 *
 * @author Samuel Marks
 */

/* clang-format off */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <c89stringutils_string_extras.h>
#include <cfs/cfs.h>

#include "c_abstract_http/http_fs.h"
#include "c_abstract_http/log.h"
/* clang-format on */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Countdown before `c-fs` wrapper calls inject a simulated failure */
extern int g_mock_cfs_fail;
/** @brief Optional `cfs_errc` code to simulate when `g_mock_cfs_fail` fires */
extern int g_mock_cfs_fail_errc;
#endif

/**
 * @brief Translate a `cfs_errc` status code to `c_abstract_http_error_t`.
 * @param[in] cfs_rc `cfs_errc` code returned by `c-fs`.
 * @return Corresponding `c_abstract_http_error_t` value.
 */
NO_DISCARD static c_abstract_http_error_t cah_map_cfs_errc(cfs_errc cfs_rc) {
  int code = (int)cfs_rc;
  switch (code) {
  case (int)cfs_errc_success:
    return C_ABSTRACT_HTTP_SUCCESS;
  case (int)cfs_errc_invalid_argument:
  case (int)cfs_errc_is_a_directory:
  case (int)cfs_errc_not_a_directory:
  case (int)cfs_errc_filename_too_long:
  case (int)cfs_errc_illegal_byte_sequence:
    return C_ABSTRACT_HTTP_ERR_INVAL;
  case (int)cfs_errc_permission_denied:
  case (int)cfs_errc_operation_not_permitted:
  case (int)cfs_errc_read_only_file_system:
    return C_ABSTRACT_HTTP_ERR_ACCES;
  case (int)cfs_errc_file_exists:
    return C_ABSTRACT_HTTP_ERR_EXIST;
  case (int)cfs_errc_not_enough_memory:
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  case (int)cfs_errc_file_too_large:
  case (int)cfs_errc_message_size:
    return C_ABSTRACT_HTTP_ERR_MSGSIZE;
  case (int)cfs_errc_function_not_supported:
  case (int)cfs_errc_not_supported:
  case (int)cfs_errc_operation_not_supported:
    return C_ABSTRACT_HTTP_ERR_NOTSUP;
  case (int)cfs_errc_timed_out:
  case (int)cfs_errc_stream_timeout:
    return C_ABSTRACT_HTTP_ERR_TIMEOUT;
  case (int)cfs_errc_operation_canceled:
    return C_ABSTRACT_HTTP_ERR_CANCELED;
  default:
    return C_ABSTRACT_HTTP_ERR_IO;
  }
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/**
 * @brief Evaluate `c-fs` fault-injection countdown hook under OOM test builds.
 * @return `C_ABSTRACT_HTTP_SUCCESS` normally, or mapped simulated error.
 */
NO_DISCARD static c_abstract_http_error_t cah_cfs_check_fault(void) {
  if (g_mock_cfs_fail > 0 && --g_mock_cfs_fail == 0) {
    cfs_errc sim_err = (g_mock_cfs_fail_errc != 0)
                           ? (cfs_errc)g_mock_cfs_fail_errc
                           : cfs_errc_not_enough_memory;
    return cah_map_cfs_errc(sim_err);
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}
#endif

/**
 * @brief Fault-injectable wrapper around `cfs_path_init_str`.
 * @param[out] p Destination `cfs_path`.
 * @param[in] src Source native character string.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_path_init_str(cfs_path *p, const cfs_char_t *src) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    cfs_path_init(p);
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_path_init_str(p, src));
}

/**
 * @brief Fault-injectable wrapper around `cfs_path_clone`.
 * @param[out] dst Destination `cfs_path`.
 * @param[in] src Source `cfs_path`.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_path_clone(cfs_path *dst, const cfs_path *src) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    cfs_path_init(dst);
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_path_clone(dst, src));
}

/**
 * @brief Fault-injectable wrapper around `cfs_path_lexically_normal`.
 * @param[in] p Input `cfs_path`.
 * @param[out] out Normalized `cfs_path`.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_path_lexically_normal(const cfs_path *p, cfs_path *out) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_path_lexically_normal(p, out));
}

/**
 * @brief Fault-injectable wrapper around `cfs_path_make_preferred`.
 * @param[in,out] p Target `cfs_path`.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_path_make_preferred(cfs_path *p) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_path_make_preferred(p));
}

/**
 * @brief Fault-injectable wrapper around `cfs_path_c_str`.
 * @param[in] p Source `cfs_path`.
 * @param[out] out Receives native NUL-terminated string pointer.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_path_c_str(const cfs_path *p, const cfs_char_t **out) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_path_c_str(p, out));
}

/**
 * @brief Fault-injectable wrapper around `cfs_path_filename`.
 * @param[in] p Source `cfs_path`.
 * @param[out] out Output filename `cfs_path`.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_path_filename(const cfs_path *p, cfs_path *out) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_path_filename(p, out));
}

/**
 * @brief Fault-injectable wrapper around `cfs_path_extension`.
 * @param[in] p Source `cfs_path`.
 * @param[out] out Output extension `cfs_path`.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_path_extension(const cfs_path *p, cfs_path *out) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_path_extension(p, out));
}

/**
 * @brief Fault-injectable wrapper around `cfs_path_parent_path`.
 * @param[in] p Source `cfs_path`.
 * @param[out] out Output parent `cfs_path`.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_path_parent_path(const cfs_path *p, cfs_path *out) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_path_parent_path(p, out));
}

/**
 * @brief Fault-injectable wrapper around `cfs_path_is_empty`.
 * @param[in] p Source `cfs_path`.
 * @param[out] out Receives non-zero if @p p is empty.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_path_is_empty(const cfs_path *p, cfs_bool *out) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_path_is_empty(p, out));
}

/**
 * @brief Fault-injectable wrapper around `cfs_path_append`.
 * @param[in,out] p Target `cfs_path`.
 * @param[in] comp Component to append.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_path_append(cfs_path *p, const cfs_char_t *comp) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_path_append(p, comp));
}

#if defined(CFS_OS_DOS)
/**
 * @brief Fault-injectable wrapper around `cfs_path_replace_filename`.
 * @param[in,out] p Target `cfs_path`.
 * @param[in] replacement Replacement filename string.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_path_replace_filename(cfs_path *p, const cfs_char_t *replacement) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_path_replace_filename(p, replacement));
}
#else
/**
 * @brief Fault-injectable wrapper around `cfs_path_concat`.
 * @param[in,out] p Target `cfs_path`.
 * @param[in] suffix Suffix string to concatenate.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_path_concat(cfs_path *p, const cfs_char_t *suffix) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_path_concat(p, suffix));
}
#endif

/**
 * @brief Fault-injectable wrapper around `cfs_temp_directory_path`.
 * @param[out] out Output temporary directory `cfs_path`.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_temp_directory_path(cfs_path *out) {
  cfs_error_code ec;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_temp_directory_path(out, &ec));
}

/**
 * @brief Fault-injectable wrapper around `cfs_weakly_canonical`.
 * @param[in] p Source `cfs_path`.
 * @param[out] out Output canonical `cfs_path`.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_weakly_canonical(const cfs_path *p, cfs_path *out) {
  cfs_error_code ec;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_weakly_canonical(p, out, &ec));
}

/**
 * @brief Fault-injectable wrapper around `cfs_status`.
 * @param[in] p Source `cfs_path`.
 * @param[out] out Output `cfs_file_status`.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t cah_cfs_status(const cfs_path *p,
                                                         cfs_file_status *out) {
  cfs_error_code ec;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_status(p, out, &ec));
}

/**
 * @brief Fault-injectable wrapper around `cfs_exists_path`.
 * @param[in] p Source `cfs_path`.
 * @param[out] out Receives non-zero if @p p exists.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t cah_cfs_exists_path(const cfs_path *p,
                                                              cfs_bool *out) {
  cfs_error_code ec;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_exists_path(p, out, &ec));
}

/**
 * @brief Fault-injectable wrapper around `cfs_is_directory`.
 * @param[in] st Queried `cfs_file_status`.
 * @param[out] out Receives non-zero when @p st is a directory.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_is_directory(cfs_file_status st, cfs_bool *out) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_is_directory(st, out));
}

/**
 * @brief Fault-injectable wrapper around `cfs_is_regular_file`.
 * @param[in] st Queried `cfs_file_status`.
 * @param[out] out Receives non-zero when @p st is a regular file.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_is_regular_file(cfs_file_status st, cfs_bool *out) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_is_regular_file(st, out));
}

/**
 * @brief Fault-injectable wrapper around `cfs_file_size`.
 * @param[in] p Source `cfs_path`.
 * @param[out] out Receives byte size of @p p.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_file_size(const cfs_path *p, cfs_uintmax_t *out) {
  cfs_error_code ec;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_file_size(p, out, &ec));
}

/**
 * @brief Fault-injectable wrapper around `cfs_create_directories`.
 * @param[in] p Directory `cfs_path` to create recursively.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_create_directories(const cfs_path *p) {
  cfs_error_code ec;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_create_directories(p, &ec));
}

/**
 * @brief Fault-injectable wrapper around `cfs_rename`.
 * @param[in] from_p Source `cfs_path`.
 * @param[in] to_p Destination `cfs_path`.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t cah_cfs_rename(const cfs_path *from_p,
                                                         const cfs_path *to_p) {
  cfs_error_code ec;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_rename(from_p, to_p, &ec));
}

/**
 * @brief Fault-injectable wrapper around `cfs_remove`.
 * @param[in] p Target `cfs_path` to delete.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t cah_cfs_remove(const cfs_path *p) {
  cfs_error_code ec;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_remove(p, &ec));
}

/**
 * @brief Fault-injectable wrapper around `cfs_remove_all`.
 * @param[in] p Target `cfs_path` to remove recursively.
 * @param[out] out_count Receives number of removed entries.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_remove_all(const cfs_path *p, cfs_size_t *out_count) {
  cfs_error_code ec;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_remove_all(p, out_count, &ec));
}

#if defined(CFS_OS_WINDOWS) && defined(CFS_UNICODE)
/**
 * @brief Fault-injectable wrapper around `cfs_utf8_to_utf16` on Windows
 * Unicode builds.
 * @param[in] utf8_str Source UTF-8 string.
 * @param[out] dst Optional UTF-16 output buffer.
 * @param[in] dst_cap Capacity of @p dst in `wchar_t` units.
 * @param[out] out_req Receives required wide buffer length.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_utf8_to_utf16(const char *utf8_str, wchar_t *dst, cfs_size_t dst_cap,
                      cfs_size_t *out_req) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_utf8_to_utf16(utf8_str, dst, dst_cap, out_req));
}

/**
 * @brief Fault-injectable wrapper around `cfs_utf16_to_utf8` on Windows
 * Unicode builds.
 * @param[in] wide_str Source UTF-16 string.
 * @param[out] dst Optional UTF-8 output buffer.
 * @param[in] dst_cap Capacity of @p dst in bytes.
 * @param[out] out_req Receives required UTF-8 byte length.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or mapped `c-fs` error.
 */
NO_DISCARD static c_abstract_http_error_t
cah_cfs_utf16_to_utf8(const wchar_t *wide_str, char *dst, cfs_size_t dst_cap,
                      cfs_size_t *out_req) {
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  return cah_map_cfs_errc(cfs_utf16_to_utf8(wide_str, dst, dst_cap, out_req));
}
#endif

/**
 * @brief Initialize a normalized native `cfs_path` from a UTF-8 string.
 * @param[in] utf8_path Non-empty NUL-terminated UTF-8 path string.
 * @param[out] out_path Output initialized and normalized `cfs_path`.
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, or an error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t
http_fs_utf8_to_norm_path(const char *utf8_path, cfs_path *out_path) {
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  cfs_path raw_path;
#if defined(CFS_OS_WINDOWS) && defined(CFS_UNICODE)
  wchar_t *wide_buf = NULL;
  cfs_size_t req_len = 0;
#endif

  cfs_path_init(&raw_path);
  cfs_path_init(out_path);

#if defined(CFS_OS_WINDOWS) && defined(CFS_UNICODE)
  rc = cah_cfs_utf8_to_utf16(utf8_path, NULL, 0, &req_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  wide_buf = (wchar_t *)malloc((req_len + 1U) * sizeof(wchar_t));
  if (!wide_buf) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }
  rc = cah_cfs_utf8_to_utf16(utf8_path, wide_buf, req_len + 1U, &req_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_cfs_path_init_str(&raw_path, wide_buf);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
#else
  rc = cah_cfs_path_init_str(&raw_path, utf8_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
#endif

  rc = cah_cfs_path_make_preferred(&raw_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_cfs_path_lexically_normal(&raw_path, out_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_cfs_path_make_preferred(out_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    cfs_path_destroy(out_path);
    cfs_path_init(out_path);
    goto cleanup;
  }

cleanup:;
#if defined(CFS_OS_WINDOWS) && defined(CFS_UNICODE)
  free(wide_buf);
#endif
  cfs_path_destroy(&raw_path);
  return rc;
}

/**
 * @brief Convert a `cfs_path` into a newly allocated UTF-8 C string.
 * @param[in] p Source `cfs_path`.
 * @param[out] out_utf8 Output pointer receiving newly allocated UTF-8 string.
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, or an error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t
http_fs_cfs_path_to_utf8(const cfs_path *p, char **out_utf8) {
  c_abstract_http_error_t rc;
  const cfs_char_t *native_str = NULL;
  char *dup = NULL;
#if defined(CFS_OS_WINDOWS) && defined(CFS_UNICODE)
  cfs_size_t req_bytes = 0;
#else
  size_t slen = 0;
#endif

  rc = cah_cfs_path_c_str(p, &native_str);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

#if defined(CFS_OS_WINDOWS) && defined(CFS_UNICODE)
  rc = cah_cfs_utf16_to_utf8(native_str, NULL, 0, &req_bytes);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }
  dup = (char *)malloc(req_bytes + 1U);
  if (!dup) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  rc = cah_cfs_utf16_to_utf8(native_str, dup, req_bytes + 1U, &req_bytes);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    free(dup);
    return rc;
  }
#else
  slen = strlen(native_str);
  dup = (char *)malloc(slen + 1U);
  if (!dup) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }
  memcpy(dup, native_str, slen + 1U);
#endif

  *out_utf8 = dup;
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Open a `cfs_path` as a binary `FILE *` stream (`"rb"` or `"wb"`).
 * @param[in] p Target `cfs_path`.
 * @param[in] is_write Non-zero for `"wb"`, 0 for `"rb"`.
 * @param[out] out_fp Receives opened `FILE *` handle.
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, or an error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t
http_fs_open_stream(const cfs_path *p, int is_write, FILE **out_fp) {
  c_abstract_http_error_t rc;
  const cfs_char_t *native_str = NULL;
  FILE *fp = NULL;

  rc = cah_cfs_path_c_str(p, &native_str);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

#if defined(CFS_OS_WINDOWS) && defined(CFS_UNICODE)
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  _wfopen_s(&fp, native_str, is_write ? L"wb" : L"rb");
#else
  fp = _wfopen(native_str, is_write ? L"wb" : L"rb");
#endif
#else
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  fopen_s(&fp, native_str, is_write ? "wb" : "rb");
#else
  fp = fopen(native_str, is_write ? "wb" : "rb");
#endif
#endif

  if (!fp) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  *out_fp = fp;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
http_fs_normalize_path(const char *path, char **out_normalized) {
  c_abstract_http_error_t rc;
  cfs_path norm_p;

  if (!path || path[0] == '\0' || !out_normalized) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *out_normalized = NULL;
  cfs_path_init(&norm_p);

  rc = http_fs_utf8_to_norm_path(path, &norm_p);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = http_fs_cfs_path_to_utf8(&norm_p, out_normalized);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

cleanup:;
  cfs_path_destroy(&norm_p);
  return rc;
}

NO_DISCARD c_abstract_http_error_t
http_fs_extract_filename(const char *path, char **out_filename) {
  c_abstract_http_error_t rc;
  cfs_path raw_p;
  cfs_path fname_p;
  cfs_bool is_empty = cfs_true;
  char *work_copy = NULL;
  size_t i;
  size_t plen;

  if (!path || path[0] == '\0' || !out_filename) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *out_filename = NULL;
  cfs_path_init(&raw_p);
  cfs_path_init(&fname_p);

  /* Normalize both '/' and '\\' separators so Windows-formatted paths also
   * decompose cleanly on POSIX hosts. */
  plen = strlen(path);
  work_copy = (char *)malloc(plen + 1U);
  if (!work_copy) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }
  for (i = 0; i <= plen; ++i) {
    work_copy[i] = (path[i] == '\\') ? '/' : path[i];
  }

  rc = http_fs_utf8_to_norm_path(work_copy, &raw_p);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_cfs_path_filename(&raw_p, &fname_p);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_cfs_path_is_empty(&fname_p, &is_empty);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (is_empty ||
      (plen > 0U && (path[plen - 1U] == '/' || path[plen - 1U] == '\\'))) {
    rc = C_ABSTRACT_HTTP_ERR_INVAL;
    goto cleanup;
  }
  rc = http_fs_cfs_path_to_utf8(&fname_p, out_filename);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (strcmp(*out_filename, ".") == 0 || strcmp(*out_filename, "..") == 0) {
    free(*out_filename);
    *out_filename = NULL;
    rc = C_ABSTRACT_HTTP_ERR_INVAL;
    goto cleanup;
  }

cleanup:;
  free(work_copy);
  cfs_path_destroy(&fname_p);
  cfs_path_destroy(&raw_p);
  return rc;
}

/**
 * @brief Match a file extension string (with leading `.`) to a static MIME
 * type.
 * @param[in] ext Extension string (e.g. `".json"`).
 * @param[out] out_mime Receives static MIME `Content-Type` string.
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, or simulated fault error enum.
 */
NO_DISCARD static c_abstract_http_error_t
http_fs_mime_for_ext(const char *ext, const char **out_mime) {
  static const struct {
    const char *ext;
    const char *mime;
  } k_mime_map[] = {{".json", "application/json"},
                    {".txt", "text/plain"},
                    {".html", "text/html"},
                    {".htm", "text/html"},
                    {".xml", "application/xml"},
                    {".css", "text/css"},
                    {".js", "application/javascript"},
                    {".csv", "text/csv"},
                    {".pdf", "application/pdf"},
                    {".png", "image/png"},
                    {".jpg", "image/jpeg"},
                    {".jpeg", "image/jpeg"},
                    {".gif", "image/gif"},
                    {".svg", "image/svg+xml"},
                    {".webp", "image/webp"},
                    {".zip", "application/zip"},
                    {".gz", "application/gzip"}};
  size_t i;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  c_abstract_http_error_t frc = cah_cfs_check_fault();
  if (frc != C_ABSTRACT_HTTP_SUCCESS) {
    return frc;
  }
#endif
  for (i = 0; i < sizeof(k_mime_map) / sizeof(k_mime_map[0]); ++i) {
    if (c89stringutils_strcasecmp(ext, k_mime_map[i].ext) == 0) {
      *out_mime = k_mime_map[i].mime;
      return C_ABSTRACT_HTTP_SUCCESS;
    }
  }
  *out_mime = "application/octet-stream";
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
http_fs_infer_content_type(const char *path, const char **out_content_type) {
  c_abstract_http_error_t rc;
  cfs_path norm_p;
  cfs_path ext_p;
  cfs_bool is_empty = cfs_true;
  char *ext_utf8 = NULL;

  if (!path || path[0] == '\0' || !out_content_type) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *out_content_type = NULL;
  cfs_path_init(&norm_p);
  cfs_path_init(&ext_p);

  rc = http_fs_utf8_to_norm_path(path, &norm_p);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_cfs_path_extension(&norm_p, &ext_p);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_cfs_path_is_empty(&ext_p, &is_empty);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (is_empty) {
    *out_content_type = "application/octet-stream";
    goto cleanup;
  }
  rc = http_fs_cfs_path_to_utf8(&ext_p, &ext_utf8);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = http_fs_mime_for_ext(ext_utf8, out_content_type);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

cleanup:;
  free(ext_utf8);
  cfs_path_destroy(&ext_p);
  cfs_path_destroy(&norm_p);
  return rc;
}

NO_DISCARD c_abstract_http_error_t http_fs_temp_file_path(const char *filename,
                                                          char **out_path) {
  c_abstract_http_error_t rc;
  cfs_path tmp_dir;
  cfs_path leaf_p;
  const cfs_char_t *leaf_native = NULL;

  if (!filename || filename[0] == '\0' || !out_path) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *out_path = NULL;
  cfs_path_init(&tmp_dir);
  cfs_path_init(&leaf_p);

  rc = cah_cfs_temp_directory_path(&tmp_dir);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = http_fs_utf8_to_norm_path(filename, &leaf_p);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_cfs_path_c_str(&leaf_p, &leaf_native);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_cfs_path_append(&tmp_dir, leaf_native);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_cfs_path_make_preferred(&tmp_dir);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = http_fs_cfs_path_to_utf8(&tmp_dir, out_path);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

cleanup:;
  cfs_path_destroy(&leaf_p);
  cfs_path_destroy(&tmp_dir);
  return rc;
}

NO_DISCARD c_abstract_http_error_t http_fs_read_file(const char *path,
                                                     unsigned char **out_buf,
                                                     size_t *out_len) {
  c_abstract_http_error_t rc;
  cfs_path norm_p;
  cfs_file_status st;
  cfs_bool is_reg = cfs_false;
  cfs_uintmax_t file_sz = 0;
  FILE *fp = NULL;
  unsigned char *buf = NULL;
  size_t len = 0;
  size_t cap = 64U;
  unsigned char chunk[1024];

  if (!path || path[0] == '\0' || !out_buf || !out_len) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  *out_buf = NULL;
  *out_len = 0;
  cfs_path_init(&norm_p);

  rc = http_fs_utf8_to_norm_path(path, &norm_p);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_cfs_status(&norm_p, &st);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_cfs_is_regular_file(st, &is_reg);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (!is_reg) {
    rc = C_ABSTRACT_HTTP_ERR_INVAL;
    goto cleanup;
  }
  rc = cah_cfs_file_size(&norm_p, &file_sz);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  cap = (file_sz > 0U && file_sz < 256U) ? ((size_t)file_sz + 1U) : 256U;

  rc = http_fs_open_stream(&norm_p, 0, &fp);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  buf = (unsigned char *)malloc(cap);
  if (!buf) {
    rc = C_ABSTRACT_HTTP_ERR_NOMEM;
    goto cleanup;
  }

  for (;;) {
    size_t nr = fread(chunk, 1U, sizeof(chunk), fp);
    if (nr > 0U) {
      if (len + nr + 1U > cap) {
        size_t ncap = (len + nr + 1U) * 2U;
        unsigned char *nb = (unsigned char *)realloc(buf, ncap);
        if (!nb) {
          rc = C_ABSTRACT_HTTP_ERR_NOMEM;
          goto cleanup;
        }
        buf = nb;
        cap = ncap;
      }
      memcpy(buf + len, chunk, nr);
      len += nr;
    }
    if (nr < sizeof(chunk)) {
      break;
    }
  }

  buf[len] = '\0';
  *out_buf = buf;
  *out_len = len;
  buf = NULL;
  rc = C_ABSTRACT_HTTP_SUCCESS;

cleanup:;
  if (fp) {
    fclose(fp);
  }
  free(buf);
  cfs_path_destroy(&norm_p);
  return rc;
}

NO_DISCARD c_abstract_http_error_t http_fs_write_file(const char *path,
                                                      const void *data,
                                                      size_t len,
                                                      int create_parent_dirs,
                                                      int atomic) {
  c_abstract_http_error_t rc;
  c_abstract_http_error_t rm_rc = C_ABSTRACT_HTTP_SUCCESS;
  cfs_path norm_p;
  cfs_path parent_p;
  cfs_path stage_p;
  cfs_bool exists = cfs_false;
  cfs_bool is_dir = cfs_false;
  cfs_bool parent_empty = cfs_true;
  FILE *fp = NULL;
  int stage_created = 0;

  if (!path || path[0] == '\0' || (!data && len > 0U)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  cfs_path_init(&norm_p);
  cfs_path_init(&parent_p);
  cfs_path_init(&stage_p);

  rc = http_fs_utf8_to_norm_path(path, &norm_p);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  rc = cah_cfs_exists_path(&norm_p, &exists);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (exists) {
    cfs_file_status st;
    rc = cah_cfs_status(&norm_p, &st);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    rc = cah_cfs_is_directory(st, &is_dir);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    if (is_dir) {
      rc = C_ABSTRACT_HTTP_ERR_INVAL;
      goto cleanup;
    }
  }

  if (create_parent_dirs) {
    rc = cah_cfs_path_parent_path(&norm_p, &parent_p);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    rc = cah_cfs_path_is_empty(&parent_p, &parent_empty);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    if (!parent_empty) {
      rc = cah_cfs_create_directories(&parent_p);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
    }
  }

  if (atomic) {
    rc = cah_cfs_path_clone(&stage_p, &norm_p);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
#if defined(CFS_OS_DOS)
    rc = cah_cfs_path_replace_filename(&stage_p, CFS_STR("cah_stge.tmp"));
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
#else
    rc = cah_cfs_path_concat(&stage_p, CFS_STR(".tmp"));
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
#endif
    rc = http_fs_open_stream(&stage_p, 1, &fp);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    stage_created = 1;
  } else {
    rc = http_fs_open_stream(&norm_p, 1, &fp);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  if (len > 0U) {
    size_t written = fwrite(data, 1U, len, fp);
    if (written != len) {
      rc = C_ABSTRACT_HTTP_ERR_IO;
      goto cleanup;
    }
  }

  if (fclose(fp) != 0) {
    fp = NULL;
    rc = C_ABSTRACT_HTTP_ERR_IO;
    goto cleanup;
  }
  fp = NULL;

  if (atomic) {
    rc = cah_cfs_rename(&stage_p, &norm_p);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    stage_created = 0;
  }

cleanup:;
  if (fp) {
    fclose(fp);
  }
  if (stage_created) {
    rm_rc = cah_cfs_remove(&stage_p);
    if (rm_rc != C_ABSTRACT_HTTP_SUCCESS) {
      LOG_DEBUG("http_fs_write_file: staging remove returned %d", (int)rm_rc);
      goto finish_write_cleanup;
    }
  }
finish_write_cleanup:;
  cfs_path_destroy(&stage_p);
  cfs_path_destroy(&parent_p);
  cfs_path_destroy(&norm_p);
  return (rc != C_ABSTRACT_HTTP_SUCCESS) ? rc : rm_rc;
}

NO_DISCARD c_abstract_http_error_t
http_fs_remove_all(const char *path, size_t *out_removed_count) {
  c_abstract_http_error_t rc;
  cfs_path norm_p;
  cfs_size_t removed = 0;

  if (!path || path[0] == '\0') {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (out_removed_count) {
    *out_removed_count = 0;
  }
  cfs_path_init(&norm_p);

  rc = http_fs_utf8_to_norm_path(path, &norm_p);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_cfs_remove_all(&norm_p, &removed);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (out_removed_count) {
    *out_removed_count = (size_t)removed;
  }

cleanup:;
  cfs_path_destroy(&norm_p);
  return rc;
}

NO_DISCARD c_abstract_http_error_t
http_response_save_to_file_ex(const struct HttpResponse *res, const char *path,
                              int create_parent_dirs, int atomic) {
  if (!res || !path || path[0] == '\0' || (!res->body && res->body_len > 0U)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  return http_fs_write_file(path, res->body, res->body_len, create_parent_dirs,
                            atomic);
}

NO_DISCARD c_abstract_http_error_t http_request_add_part_file(
    struct HttpRequest *req, const char *name, const char *file_path,
    const char *filename_override, const char *content_type) {
  c_abstract_http_error_t rc;
  unsigned char *file_buf = NULL;
  size_t file_len = 0;
  char *auto_filename = NULL;
  const char *eff_filename = filename_override;
  const char *eff_mime = content_type;

  if (!req || !name || name[0] == '\0' || !file_path || file_path[0] == '\0') {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  if (!eff_filename) {
    rc = http_fs_extract_filename(file_path, &auto_filename);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    eff_filename = auto_filename;
  }

  if (!eff_mime) {
    rc = http_fs_infer_content_type(file_path, &eff_mime);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

  rc = http_fs_read_file(file_path, &file_buf, &file_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  rc = http_request_add_part(req, name, eff_filename, eff_mime, file_buf,
                             file_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  req->parts.parts[req->parts.count - 1U].owns_data = 1;
  file_buf = NULL;

cleanup:;
  free(file_buf);
  free(auto_filename);
  return rc;
}

/**
 * @brief Append raw bytes onto a growable serialization buffer.
 * @param[in,out] io_buf Pointer to heap buffer pointer.
 * @param[in,out] io_len Pointer to current byte length.
 * @param[in,out] io_cap Pointer to current byte capacity.
 * @param[in] src Source bytes to append.
 * @param[in] slen Number of bytes to append.
 * @return `C_ABSTRACT_HTTP_SUCCESS` or `C_ABSTRACT_HTTP_ERR_NOMEM`.
 */
NO_DISCARD static c_abstract_http_error_t
cah_fs_buf_append(char **io_buf, size_t *io_len, size_t *io_cap,
                  const char *src, size_t slen) {
  if (*io_len + slen + 1U > *io_cap) {
    size_t ncap = (*io_cap == 0U) ? 64U : (*io_cap * 2U);
    char *nb;
    while (ncap < *io_len + slen + 1U) {
      ncap *= 2U;
    }
    nb = (char *)realloc(*io_buf, ncap);
    if (!nb) {
      return C_ABSTRACT_HTTP_ERR_NOMEM;
    }
    *io_buf = nb;
    *io_cap = ncap;
  }
  memcpy(*io_buf + *io_len, src, slen);
  *io_len += slen;
  (*io_buf)[*io_len] = '\0';
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
http_cookie_jar_save_file(const struct HttpCookieJar *jar, const char *path,
                          int create_parent_dirs, int atomic) {
  c_abstract_http_error_t rc;
  static const char k_hdr[] = "# Netscape HTTP Cookie File\n";
  char *out_buf = NULL;
  char *rec_buf = NULL;
  size_t out_len = 0;
  size_t out_cap = 0;
  size_t i;

  if (!jar || !path || path[0] == '\0') {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  rc = cah_fs_buf_append(&out_buf, &out_len, &out_cap, k_hdr,
                         sizeof(k_hdr) - 1U);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  for (i = 0; i < jar->count; ++i) {
    const struct HttpCookie *c = &jar->cookies[i];
    const char *dom =
        (c->domain && c->domain[0] != '\0') ? c->domain : "localhost";
    const char *include_sub = (dom[0] == '.') ? "TRUE" : "FALSE";
    const char *cpath = (c->path && c->path[0] != '\0') ? c->path : "/";
    const char *sec = c->secure ? "TRUE" : "FALSE";
    const char *ho_prefix = c->http_only ? "#HttpOnly_" : "";
    const char *cname = c->name ? c->name : "";
    const char *cval = c->value ? c->value : "";
    char exp_buf[32];
    size_t ss_len;
    size_t line_len;
    size_t rec_cap;

#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
    sprintf_s(exp_buf, sizeof(exp_buf), "%ld", c->expires);
#else
    c89stringutils_snprintf(exp_buf, sizeof(exp_buf), "%ld", c->expires);
#endif

    ss_len = (c->same_site && c->same_site[0] != '\0')
                 ? (10U + strlen(c->same_site) + 1U)
                 : 0U;
    line_len = strlen(ho_prefix) + strlen(dom) + 1U + strlen(include_sub) + 1U +
               strlen(cpath) + 1U + strlen(sec) + 1U + strlen(exp_buf) + 1U +
               strlen(cname) + 1U + strlen(cval) + 1U;
    rec_cap = ss_len + line_len + 1U;
    rec_buf = (char *)malloc(rec_cap);
    if (!rec_buf) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
      goto cleanup;
    }

    if (ss_len > 0U) {
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
      sprintf_s(rec_buf, rec_cap,
                "#SameSite=%s\n%s%s\t%s\t%s\t%s\t%s\t%s\t%s\n", c->same_site,
                ho_prefix, dom, include_sub, cpath, sec, exp_buf, cname, cval);
#else
      c89stringutils_snprintf(rec_buf, rec_cap,
                              "#SameSite=%s\n%s%s\t%s\t%s\t%s\t%s\t%s\t%s\n",
                              c->same_site, ho_prefix, dom, include_sub, cpath,
                              sec, exp_buf, cname, cval);
#endif
    } else {
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
      sprintf_s(rec_buf, rec_cap, "%s%s\t%s\t%s\t%s\t%s\t%s\t%s\n", ho_prefix,
                dom, include_sub, cpath, sec, exp_buf, cname, cval);
#else
      c89stringutils_snprintf(rec_buf, rec_cap,
                              "%s%s\t%s\t%s\t%s\t%s\t%s\t%s\n", ho_prefix, dom,
                              include_sub, cpath, sec, exp_buf, cname, cval);
#endif
    }

    rc = cah_fs_buf_append(&out_buf, &out_len, &out_cap, rec_buf,
                           ss_len + line_len);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    free(rec_buf);
    rec_buf = NULL;
  }

  rc = http_fs_write_file(path, out_buf, out_len, create_parent_dirs, atomic);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

cleanup:;
  free(rec_buf);
  free(out_buf);
  return rc;
}

/**
 * @brief Parse a single 7-column Netscape cookie line into an `HttpCookieJar`.
 * @param[in,out] jar Target cookie jar.
 * @param[in,out] line Mutable NUL-terminated line without trailing CR/LF.
 * @param[in] pending_same_site Optional `#SameSite=` value from preceding line.
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success (malformed lines are skipped),
 * or `C_ABSTRACT_HTTP_ERR_NOMEM` on allocation failure.
 */
NO_DISCARD static c_abstract_http_error_t
cah_parse_netscape_cookie_line(struct HttpCookieJar *jar, char *line,
                               const char *pending_same_site) {
  c_abstract_http_error_t rc;
  char *fields[7];
  size_t fidx = 0;
  char *cur = line;
  int is_http_only = 0;
  int is_secure = 0;
  int has_dom = 0;
  int has_path = 0;
  int has_ss = 0;
  long expires_val = 0;
  char *hdr_buf = NULL;
  size_t hdr_cap = 0;

  if (strncmp(cur, "#HttpOnly_", 10U) == 0) {
    is_http_only = 1;
    cur += 10U;
  } else if (cur[0] == '#' || cur[0] == '\0') {
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  while (fidx < 6U) {
    char *tab = strchr(cur, '\t');
    if (!tab) {
      return C_ABSTRACT_HTTP_SUCCESS;
    }
    *tab = '\0';
    fields[fidx++] = cur;
    cur = tab + 1;
  }
  fields[6] = cur;

  if (fields[5][0] == '\0') {
    return C_ABSTRACT_HTTP_SUCCESS;
  }

  is_secure = (c89stringutils_strcasecmp(fields[3], "TRUE") == 0) ? 1 : 0;
  expires_val = strtol(fields[4], NULL, 10);
  has_dom =
      (fields[0][0] != '\0' && strcmp(fields[0], "localhost") != 0) ? 1 : 0;
  has_path = (fields[2][0] != '\0') ? 1 : 0;
  has_ss = (pending_same_site && pending_same_site[0] != '\0') ? 1 : 0;

  /* Synthesize an RFC 6265 Set-Cookie header so
   * http_cookie_jar_parse_set_cookie populates name, value, Domain, Path,
   * Secure, HttpOnly, SameSite, and updates existing entries consistently. */
  hdr_cap = strlen(fields[5]) + 1U + strlen(fields[6]) +
            (has_dom ? (9U + strlen(fields[0])) : 0U) +
            (has_path ? (7U + strlen(fields[2])) : 0U) + (is_secure ? 8U : 0U) +
            (is_http_only ? 10U : 0U) +
            (has_ss ? (11U + strlen(pending_same_site)) : 0U) + 1U;
  hdr_buf = (char *)malloc(hdr_cap);
  if (!hdr_buf) {
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(hdr_buf, hdr_cap, "%s=%s%s%s%s%s%s%s%s%s", fields[5], fields[6],
            has_dom ? "; Domain=" : "", has_dom ? fields[0] : "",
            has_path ? "; Path=" : "", has_path ? fields[2] : "",
            is_secure ? "; Secure" : "", is_http_only ? "; HttpOnly" : "",
            has_ss ? "; SameSite=" : "", has_ss ? pending_same_site : "");
#else
  c89stringutils_snprintf(
      hdr_buf, hdr_cap, "%s=%s%s%s%s%s%s%s%s%s", fields[5], fields[6],
      has_dom ? "; Domain=" : "", has_dom ? fields[0] : "",
      has_path ? "; Path=" : "", has_path ? fields[2] : "",
      is_secure ? "; Secure" : "", is_http_only ? "; HttpOnly" : "",
      has_ss ? "; SameSite=" : "", has_ss ? pending_same_site : "");
#endif

  rc = http_cookie_jar_parse_set_cookie(jar, hdr_buf);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (expires_val > 0L && jar->count > 0U) {
    size_t idx;
    for (idx = 0; idx < jar->count; ++idx) {
      if (jar->cookies[idx].name &&
          strcmp(jar->cookies[idx].name, fields[5]) == 0) {
        jar->cookies[idx].expires = expires_val;
      }
    }
  }

cleanup:;
  free(hdr_buf);
  return rc;
}

NO_DISCARD c_abstract_http_error_t
http_cookie_jar_load_file(struct HttpCookieJar *jar, const char *path) {
  c_abstract_http_error_t rc;
  unsigned char *raw_buf = NULL;
  size_t raw_len = 0;
  char *cursor;
  const char *pending_same_site = NULL;

  if (!jar || !path || path[0] == '\0') {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  rc = http_fs_read_file(path, &raw_buf, &raw_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    return rc;
  }

  cursor = (char *)raw_buf;
  while (cursor && *cursor != '\0') {
    char *nl = strchr(cursor, '\n');
    char *line = cursor;
    size_t llen;
    if (nl) {
      *nl = '\0';
      cursor = nl + 1;
    } else {
      cursor = NULL;
    }
    llen = strlen(line);
    if (llen > 0U && line[llen - 1U] == '\r') {
      line[llen - 1U] = '\0';
    }
    if (strncmp(line, "#SameSite=", 10U) == 0) {
      pending_same_site = line + 10U;
    } else {
      const char *ss = pending_same_site;
      pending_same_site = NULL;
      rc = cah_parse_netscape_cookie_line(jar, line, ss);
      if (rc != C_ABSTRACT_HTTP_SUCCESS) {
        goto cleanup;
      }
    }
  }

cleanup:;
  free(raw_buf);
  return rc;
}

/**
 * @brief Validate a single optional TLS regular-file path and optionally
 * produce its `cfs_weakly_canonical` UTF-8 representation.
 * @param[in] path Optional configured TLS path (NULL is permitted).
 * @param[in] want_canonical Non-zero to allocate canonical UTF-8 string.
 * @param[out] out_canonical Receives newly allocated canonical string (or
 * NULL).
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, or an error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t
cah_validate_single_tls_path(const char *path, int want_canonical,
                             char **out_canonical) {
  c_abstract_http_error_t rc;
  cfs_path norm_p;
  cfs_path canon_p;
  cfs_file_status st;
  cfs_bool is_reg = cfs_false;

  *out_canonical = NULL;
  if (!path) {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if (path[0] == '\0') {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  cfs_path_init(&norm_p);
  cfs_path_init(&canon_p);

  rc = http_fs_utf8_to_norm_path(path, &norm_p);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_cfs_status(&norm_p, &st);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_cfs_is_regular_file(st, &is_reg);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (!is_reg) {
    rc = C_ABSTRACT_HTTP_ERR_INVAL;
    goto cleanup;
  }

  if (want_canonical) {
    rc = cah_cfs_weakly_canonical(&norm_p, &canon_p);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    rc = http_fs_cfs_path_to_utf8(&canon_p, out_canonical);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }

cleanup:;
  cfs_path_destroy(&canon_p);
  cfs_path_destroy(&norm_p);
  return rc;
}

NO_DISCARD c_abstract_http_error_t http_config_validate_tls_paths(
    struct HttpConfig *config, int normalize_in_place) {
  c_abstract_http_error_t rc;
  char *new_ca = NULL;
  char *new_cert = NULL;
  char *new_key = NULL;

  if (!config) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if ((config->client_cert_path != NULL) != (config->client_key_path != NULL)) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  rc = cah_validate_single_tls_path(config->ca_path, normalize_in_place,
                                    &new_ca);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_validate_single_tls_path(config->client_cert_path,
                                    normalize_in_place, &new_cert);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = cah_validate_single_tls_path(config->client_key_path, normalize_in_place,
                                    &new_key);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  if (normalize_in_place) {
    if (new_ca) {
      free(config->ca_path);
      config->ca_path = new_ca;
      new_ca = NULL;
    }
    if (new_cert) {
      free(config->client_cert_path);
      config->client_cert_path = new_cert;
      new_cert = NULL;
    }
    if (new_key) {
      free(config->client_key_path);
      config->client_key_path = new_key;
      new_key = NULL;
    }
  }

cleanup:;
  free(new_key);
  free(new_cert);
  free(new_ca);
  return rc;
}
