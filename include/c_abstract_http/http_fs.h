/**
 * @file http_fs.h
 * @brief Cross-platform `c-fs` (`std::filesystem`-style) HTTP file, multipart,
 * cookie-jar, and TLS path utilities.
 *
 * @author Samuel Marks
 */

#ifndef C_ABSTRACT_HTTP_HTTP_FS_H
#define C_ABSTRACT_HTTP_HTTP_FS_H

/* clang-format off */
#include <stddef.h>
#include "http_types.h"
/* clang-format on */

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/**
 * @brief Lexically normalize a UTF-8 filesystem path using native OS
 * separators via `c-fs`.
 *
 * @param[in] path Source NUL-terminated UTF-8 path string (must be non-empty).
 * @param[out] out_normalized Output pointer receiving a newly allocated UTF-8
 * path string (caller must `free()`).
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, or an error enum on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_fs_normalize_path(const char *path, char **out_normalized);

/**
 * @brief Extract the terminal filename component of a UTF-8 path via `c-fs`.
 *
 * @param[in] path Source NUL-terminated UTF-8 path string.
 * @param[out] out_filename Output pointer receiving a newly allocated UTF-8
 * filename string (caller must `free()`).
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, `C_ABSTRACT_HTTP_ERR_INVAL` if
 * @p path has no terminal filename component, or an error enum on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_fs_extract_filename(const char *path, char **out_filename);

/**
 * @brief Infer an HTTP MIME `Content-Type` from a path's extension via `c-fs`.
 *
 * Returns `"application/octet-stream"` when the path has no extension or an
 * unrecognized extension.
 *
 * @param[in] path Source NUL-terminated UTF-8 path string.
 * @param[out] out_content_type Output pointer receiving a static MIME string.
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, or an error enum on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_fs_infer_content_type(const char *path, const char **out_content_type);

/**
 * @brief Join a filename onto the OS temporary directory via `c-fs`.
 *
 * @param[in] filename Relative filename component (must be non-empty).
 * @param[out] out_path Output pointer receiving a newly allocated UTF-8 path
 * string inside the system temporary directory (caller must `free()`).
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, or an error enum on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_fs_temp_file_path(const char *filename, char **out_path);

/**
 * @brief Read an entire regular file into a NUL-terminated heap byte buffer via
 * `c-fs`.
 *
 * Verifies via `cfs_status` that @p path exists and is not a directory, uses
 * `cfs_file_size` to pre-size the allocation when available, and supports
 * Windows UTF-8 paths natively.
 *
 * @param[in] path Source NUL-terminated UTF-8 file path.
 * @param[out] out_buf Output pointer receiving the newly allocated buffer
 * (always NUL-terminated at `(*out_buf)[*out_len]`; caller must `free()`).
 * @param[out] out_len Output pointer receiving the exact byte length read.
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, or an error enum on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_fs_read_file(const char *path, unsigned char **out_buf, size_t *out_len);

/**
 * @brief Write a byte buffer to disk with optional parent directory creation
 * and atomic staging rename via `c-fs`.
 *
 * Rejects directory targets via `cfs_exists_path` / `cfs_is_directory`. When
 * @p create_parent_dirs is non-zero, missing parent directories are created
 * recursively via `cfs_create_directories`. When @p atomic is non-zero, bytes
 * are written to a sibling staging file and committed via `cfs_rename` (with
 * automatic `cfs_remove` cleanup on failure).
 *
 * @param[in] path Destination NUL-terminated UTF-8 file path.
 * @param[in] data Byte payload to write (may be NULL only when @p len is 0).
 * @param[in] len Number of bytes to write.
 * @param[in] create_parent_dirs Non-zero to create missing parent directories.
 * @param[in] atomic Non-zero to stage and commit via `cfs_rename`.
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, or an error enum on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_fs_write_file(const char *path, const void *data, size_t len,
                   int create_parent_dirs, int atomic);

/**
 * @brief Recursively remove a file or directory tree via `c-fs`.
 *
 * @param[in] path Target NUL-terminated UTF-8 file or directory path.
 * @param[out] out_removed_count Optional pointer receiving the number of
 * removed filesystem entries (may be NULL).
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, or an error enum on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_fs_remove_all(const char *path, size_t *out_removed_count);

/**
 * @brief Save an HTTP response body to disk with optional parent directory
 * creation and atomic staging via `c-fs`.
 *
 * @param[in] res Source HTTP response.
 * @param[in] path Destination NUL-terminated UTF-8 file path.
 * @param[in] create_parent_dirs Non-zero to create missing parent directories.
 * @param[in] atomic Non-zero to stage and commit via `cfs_rename`.
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, or an error enum on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_response_save_to_file_ex(const struct HttpResponse *res, const char *path,
                              int create_parent_dirs, int atomic);

/**
 * @brief Read a file from disk via `c-fs` and attach it as an RFC 7578
 * `multipart/form-data` upload part.
 *
 * When @p filename_override is NULL, extracts the terminal filename component
 * of @p file_path via `http_fs_extract_filename`. When @p content_type is NULL,
 * infers the MIME type from @p file_path's extension via
 * `http_fs_infer_content_type`.
 *
 * @param[in,out] req Target HTTP request.
 * @param[in] name Form field name.
 * @param[in] file_path Source NUL-terminated UTF-8 file path on disk.
 * @param[in] filename_override Optional multipart filename override (or NULL).
 * @param[in] content_type Optional MIME Content-Type override (or NULL).
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, or an error enum on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_request_add_part_file(struct HttpRequest *req, const char *name,
                           const char *file_path, const char *filename_override,
                           const char *content_type);

/**
 * @brief Persist an `HttpCookieJar` to a Netscape-format cookie file via
 * `c-fs`.
 *
 * @param[in] jar Source cookie jar.
 * @param[in] path Destination NUL-terminated UTF-8 file path.
 * @param[in] create_parent_dirs Non-zero to create missing parent directories.
 * @param[in] atomic Non-zero to write atomically via `cfs_rename`.
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, or an error enum on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_cookie_jar_save_file(const struct HttpCookieJar *jar, const char *path,
                          int create_parent_dirs, int atomic);

/**
 * @brief Load cookies from a Netscape-format cookie file into an
 * `HttpCookieJar` via `c-fs`.
 *
 * @param[in,out] jar Target cookie jar (must be initialized).
 * @param[in] path Source NUL-terminated UTF-8 cookie file path.
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, or an error enum on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_cookie_jar_load_file(struct HttpCookieJar *jar, const char *path);

/**
 * @brief Validate and optionally canonicalize configured TLS file paths on an
 * `HttpConfig` via `c-fs`.
 *
 * Verifies that `client_cert_path` and `client_key_path` are provided as a pair
 * (or both NULL), checks that every configured TLS path (`ca_path`,
 * `client_cert_path`, `client_key_path`) exists and refers to a regular file,
 * and when @p normalize_in_place is non-zero replaces each path atomically with
 * its `cfs_weakly_canonical` representation.
 *
 * @param[in,out] config Target HTTP configuration.
 * @param[in] normalize_in_place Non-zero to replace paths with canonical
 * strings.
 * @return `C_ABSTRACT_HTTP_SUCCESS` on success, or an error enum on failure.
 */
NO_DISCARD C_ABSTRACT_HTTP_API c_abstract_http_error_t
http_config_validate_tls_paths(struct HttpConfig *config,
                               int normalize_in_place);

#ifdef __cplusplus
}
#endif /* __cplusplus */
#endif /* C_ABSTRACT_HTTP_HTTP_FS_H */
