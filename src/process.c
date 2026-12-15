/**
 * @file process.c
 * @brief Cross-platform child process spawning, IPC pipes, and serialization.
 */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Fault-injection mode for waitpid/WaitForSingleObject tests */
extern int g_mock_waitpid_fail;
/** @brief Redirect _exit to exit during OOM/unit test instrumentation */
#define _exit exit
#endif

/* clang-format off */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) || defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
#include <io.h>
#else
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
#endif

#if defined(_WIN32) || defined(__WIN32__) || defined(__WINDOWS__)
#ifndef __cplusplus
#if !defined(inline)
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
/** @brief C89 inline compatibility macro for MSVC */
#define inline __inline
#elif defined(__GNUC__) || defined(__clang__)
/** @brief C89 inline compatibility macro for GCC/Clang */
#define inline __inline__
#endif
#endif
#endif
#ifndef WIN32_LEAN_AND_MEAN
/** @brief Exclude rarely-used APIs from Win32 headers */
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#elif defined(__MSDOS__) || defined(__DOS__) || defined(DOS)
#include <dos.h>
#else
#include <sys/types.h>
#include <sys/wait.h>
#endif

#include <c_abstract_http/process.h>
#include "c_abstract_http/log.h"
/* clang-format on */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
#ifndef _WIN32
extern int g_mock_write_partial;
/** @brief Flag to simulate partial write() return in OOM/IPC tests */
int g_mock_write_partial = 0;
#endif
#ifdef _MSC_VER
/** @brief Signed size type fallback for MSVC */
typedef int ssize_t;
#endif
#ifndef _WIN32
/**
 * @brief Mock write() wrapper supporting partial-write injection in tests.
 * @param fd File descriptor.
 * @param buf Source buffer.
 * @param count Byte count to write.
 * @return Number of bytes written or -1 on error.
 */
static ssize_t c_abstract_http_mock_write(int fd, const void *buf,
                                          size_t count) {
  if (g_mock_write_partial == 1) {
    g_mock_write_partial = 0;
    return 0;
  }
  if (g_mock_write_partial == 2) {
    g_mock_write_partial = 0;
    return write(fd, buf, 1);
  }
#undef write
  return write(fd, buf, count);
}
/** @brief Redirect write to mock wrapper under OOM test builds */
#define write c_abstract_http_mock_write
#endif
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Fault-injection counter for IPC pipe creation and cleanup tests */
extern int g_mock_pipe_fail;
#endif

/** @brief Optional global hooks overriding process spawn/wait and IPC I/O */
static struct AbstractHttpProcessHooks g_process_hooks = {NULL, NULL, NULL,
                                                          NULL};

NO_DISCARD c_abstract_http_error_t
abstract_http_process_set_hooks(const struct AbstractHttpProcessHooks *hooks) {
  if (hooks) {
    g_process_hooks = *hooks;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

#if defined(_WIN32) || defined(__WIN32__) || defined(__WINDOWS__)

/** @brief Internal struct AbstractHttpProcess */
struct AbstractHttpProcess {
  HANDLE hProcess; /**< Win32 child process handle */
  HANDLE hThread;  /**< Win32 primary thread handle */
};

NO_DISCARD c_abstract_http_error_t
abstract_http_ipc_pipe_init(struct AbstractHttpIpcPipe *pipe) {
  SECURITY_ATTRIBUTES saAttr;
  HANDLE hRead, hWrite;

  LOG_DEBUG("abstract_http_ipc_pipe_init: Entering");
  if (!pipe) {
    LOG_DEBUG("abstract_http_ipc_pipe_init: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_pipe_fail > 0 && --g_mock_pipe_fail == 0) {
    return C_ABSTRACT_HTTP_ERR_IO;
  }
#endif

  saAttr.nLength = sizeof(SECURITY_ATTRIBUTES);
  saAttr.bInheritHandle = TRUE;
  saAttr.lpSecurityDescriptor = NULL;

  if (!CreatePipe(&hRead, &hWrite, &saAttr, 0)) {
    LOG_DEBUG("abstract_http_ipc_pipe_init: Error CreatePipe failed");
    return C_ABSTRACT_HTTP_ERR_IO;
  }

  pipe->read_handle = hRead;
  pipe->write_handle = hWrite;
  LOG_DEBUG("abstract_http_ipc_pipe_init: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
abstract_http_ipc_pipe_free(struct AbstractHttpIpcPipe *pipe) {
  LOG_DEBUG("abstract_http_ipc_pipe_free: Entering");
  if (pipe) {
    if (pipe->read_handle) {
      CloseHandle((HANDLE)pipe->read_handle);
      pipe->read_handle = NULL;
    }
    if (pipe->write_handle) {
      CloseHandle((HANDLE)pipe->write_handle);
      pipe->write_handle = NULL;
    }
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_pipe_fail < 0 && ++g_mock_pipe_fail == 0) {
      return C_ABSTRACT_HTTP_ERR_IO;
    }
#endif
  }
  LOG_DEBUG("abstract_http_ipc_pipe_free: Exiting");
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
abstract_http_process_spawn(struct AbstractHttpProcess **proc,
                            struct AbstractHttpIpcPipe *parent_to_child,
                            struct AbstractHttpIpcPipe *child_to_parent) {
  PROCESS_INFORMATION piProcInfo;
  STARTUPINFOA siStartInfo;
  BOOL bSuccess = FALSE;
  char szCmdline[MAX_PATH];
  char szModule[MAX_PATH];
  struct AbstractHttpProcess *p;

  LOG_DEBUG("abstract_http_process_spawn: Entering");
  if (g_process_hooks.spawn) {
    LOG_DEBUG("abstract_http_process_spawn: Hooking");
    return g_process_hooks.spawn(proc, parent_to_child, child_to_parent);
  }

  if (!proc || !parent_to_child || !child_to_parent) {
    LOG_DEBUG("abstract_http_process_spawn: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  p = (struct AbstractHttpProcess *)malloc(sizeof(struct AbstractHttpProcess));
  if (!p) {
    LOG_DEBUG("abstract_http_process_spawn: Error ENOMEM");
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  ZeroMemory(&piProcInfo, sizeof(PROCESS_INFORMATION));
  ZeroMemory(&siStartInfo, sizeof(STARTUPINFOA));
  siStartInfo.cb = sizeof(STARTUPINFOA);

  siStartInfo.hStdError = GetStdHandle(STD_ERROR_HANDLE);
  siStartInfo.hStdInput = (HANDLE)parent_to_child->read_handle;
  siStartInfo.hStdOutput = (HANDLE)child_to_parent->write_handle;
  siStartInfo.dwFlags |= STARTF_USESTDHANDLES;

  SetHandleInformation((HANDLE)parent_to_child->write_handle,
                       HANDLE_FLAG_INHERIT, 0);
  SetHandleInformation((HANDLE)child_to_parent->read_handle,
                       HANDLE_FLAG_INHERIT, 0);

  GetModuleFileNameA(NULL, szModule, MAX_PATH);
#if defined(_MSC_VER) && !defined(__INTEL_COMPILER)
  sprintf_s(szCmdline, MAX_PATH, "\"%s\" --test-worker", szModule);
#else
  snprintf(szCmdline, sizeof(szCmdline), "\"%s\" --test-worker", szModule);
#endif

  bSuccess = CreateProcessA(NULL, szCmdline, NULL, NULL, TRUE, 0, NULL, NULL,
                            &siStartInfo, &piProcInfo);

  if (!bSuccess) {
    LOG_DEBUG("abstract_http_process_spawn: Error EIO (CreateProcessA failed)");
    free(p);
    return C_ABSTRACT_HTTP_ERR_IO;
  }

  if (parent_to_child->read_handle) {
    CloseHandle((HANDLE)parent_to_child->read_handle);
    parent_to_child->read_handle = NULL;
  }
  if (child_to_parent->write_handle) {
    CloseHandle((HANDLE)child_to_parent->write_handle);
    child_to_parent->write_handle = NULL;
  }

  p->hProcess = piProcInfo.hProcess;
  p->hThread = piProcInfo.hThread;
  *proc = p;

  LOG_DEBUG("abstract_http_process_spawn: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t abstract_http_process_wait_and_free(
    struct AbstractHttpProcess *proc, int *exit_code) {
  DWORD dwExitCode = 0;
  DWORD dwWait;

  LOG_DEBUG("abstract_http_process_wait_and_free: Entering");
  if (g_process_hooks.wait_and_free) {
    LOG_DEBUG("abstract_http_process_wait_and_free: Hooking");
    return g_process_hooks.wait_and_free(proc, exit_code);
  }

  if (!proc) {
    LOG_DEBUG("abstract_http_process_wait_and_free: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_waitpid_fail) {
    if (exit_code) {
      *exit_code = -1;
    }
    free(proc);
    return C_ABSTRACT_HTTP_SUCCESS;
  }
#endif

  dwWait = WaitForSingleObject(proc->hProcess, 15000);
  if (dwWait == WAIT_TIMEOUT) {
    LOG_DEBUG(
        "abstract_http_process_wait_and_free: Child timed out, terminating");
    TerminateProcess(proc->hProcess, 1);
    WaitForSingleObject(proc->hProcess, 5000);
  }
  if (exit_code) {
    if (dwWait == WAIT_FAILED ||
        !GetExitCodeProcess(proc->hProcess, &dwExitCode)) {
      *exit_code = -1;
    } else {
      *exit_code = (int)dwExitCode;
    }
  }

  if (proc->hProcess)
    CloseHandle(proc->hProcess);
  if (proc->hThread)
    CloseHandle(proc->hThread);
  free(proc);
  LOG_DEBUG("abstract_http_process_wait_and_free: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t abstract_http_ipc_write(void *handle,
                                                           const void *data,
                                                           size_t len) {
  DWORD dwWritten;
  BOOL bSuccess;

  LOG_DEBUG("abstract_http_ipc_write: Entering");
  if (g_process_hooks.ipc_write) {
    LOG_DEBUG("abstract_http_ipc_write: Hooking");
    return g_process_hooks.ipc_write(handle, data, len);
  }

  if (!handle || !data) {
    LOG_DEBUG("abstract_http_ipc_write: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  bSuccess = WriteFile((HANDLE)handle, data, (DWORD)len, &dwWritten, NULL);
  if (!bSuccess || dwWritten != len) {
    LOG_DEBUG("abstract_http_ipc_write: Error EIO (WriteFile failed)");
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  LOG_DEBUG("abstract_http_ipc_write: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Read data from an IPC pipe handle */
NO_DISCARD c_abstract_http_error_t abstract_http_ipc_read(void *handle,
                                                          void *data,
                                                          size_t len) {
  DWORD dwRead;
  BOOL bSuccess;

  LOG_DEBUG("abstract_http_ipc_read: Entering");
  if (g_process_hooks.ipc_read) {
    LOG_DEBUG("abstract_http_ipc_read: Hooking");
    return g_process_hooks.ipc_read(handle, data, len);
  }

  if (!handle || !data) {
    LOG_DEBUG("abstract_http_ipc_read: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  bSuccess = ReadFile((HANDLE)handle, data, (DWORD)len, &dwRead, NULL);
  if (!bSuccess || dwRead != len) {
    LOG_DEBUG("abstract_http_ipc_read: Error EIO (ReadFile failed)");
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  LOG_DEBUG("abstract_http_ipc_read: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

#elif defined(__MSDOS__) || defined(__DOS__) || defined(DOS)

/** @brief Internal struct AbstractHttpProcess for DOS */
struct AbstractHttpProcess {
  /** @brief Placeholder status field */
  int status;
};

NO_DISCARD c_abstract_http_error_t
abstract_http_ipc_pipe_init(struct AbstractHttpIpcPipe *p) {
  if (!p) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  p->read_handle = NULL;
  p->write_handle = NULL;
  return C_ABSTRACT_HTTP_ERR_NOTSUP;
}

NO_DISCARD c_abstract_http_error_t
abstract_http_ipc_pipe_free(struct AbstractHttpIpcPipe *p) {
  if (p) {
    p->read_handle = NULL;
    p->write_handle = NULL;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
abstract_http_process_spawn(struct AbstractHttpProcess **proc,
                            struct AbstractHttpIpcPipe *parent_to_child,
                            struct AbstractHttpIpcPipe *child_to_parent) {
  if (g_process_hooks.spawn) {
    return g_process_hooks.spawn(proc, parent_to_child, child_to_parent);
  }
  if (!proc || !parent_to_child || !child_to_parent) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  return C_ABSTRACT_HTTP_ERR_NOTSUP;
}

NO_DISCARD c_abstract_http_error_t abstract_http_process_wait_and_free(
    struct AbstractHttpProcess *proc, int *exit_code) {
  if (g_process_hooks.wait_and_free) {
    return g_process_hooks.wait_and_free(proc, exit_code);
  }
  if (!proc) {
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  free(proc);
  return C_ABSTRACT_HTTP_ERR_NOTSUP;
}

NO_DISCARD c_abstract_http_error_t abstract_http_ipc_write(void *handle,
                                                           const void *data,
                                                           size_t len) {
  if (g_process_hooks.ipc_write) {
    return g_process_hooks.ipc_write(handle, data, len);
  }
  (void)handle;
  (void)data;
  (void)len;
  return C_ABSTRACT_HTTP_ERR_NOTSUP;
}

NO_DISCARD c_abstract_http_error_t abstract_http_ipc_read(void *handle,
                                                          void *data,
                                                          size_t len) {
  if (g_process_hooks.ipc_read) {
    return g_process_hooks.ipc_read(handle, data, len);
  }
  (void)handle;
  (void)data;
  (void)len;
  return C_ABSTRACT_HTTP_ERR_NOTSUP;
}

#else /* POSIX */

/** @brief Internal struct AbstractHttpProcess */
struct AbstractHttpProcess {
  /** @brief pid (variable) of struct AbstractHttpProcess */
  pid_t pid;
};

NO_DISCARD c_abstract_http_error_t
abstract_http_ipc_pipe_init(struct AbstractHttpIpcPipe *p) {
  int fd[2];
  int i;
  LOG_DEBUG("abstract_http_ipc_pipe_init: Entering");
  if (!p) {
    LOG_DEBUG("abstract_http_ipc_pipe_init: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }
  if (pipe(fd) == -1) {
    LOG_DEBUG("abstract_http_ipc_pipe_init: Error EIO (pipe failed)");
    return C_ABSTRACT_HTTP_ERR_IO;
  }
  for (i = 0; i < 2; ++i) {
    if (fd[i] == 0) {
      int nfd;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
      if (g_mock_write_partial == 3) {
        g_mock_write_partial = 0;
        nfd = -1;
      } else
#endif
      {
        nfd = dup(fd[i]);
      }
      if (nfd < 0) {
        goto cleanup;
      }
      close(fd[i]);
      fd[i] = nfd;
    }
  }
  p->read_handle = (void *)(size_t)fd[0];
  p->write_handle = (void *)(size_t)fd[1];
  LOG_DEBUG("abstract_http_ipc_pipe_init: Success");
  return C_ABSTRACT_HTTP_SUCCESS;

cleanup:
  close(fd[0]);
  close(fd[1]);
  LOG_DEBUG("abstract_http_ipc_pipe_init: Error EIO (dup failed)");
  return C_ABSTRACT_HTTP_ERR_IO;
}

NO_DISCARD c_abstract_http_error_t
abstract_http_ipc_pipe_free(struct AbstractHttpIpcPipe *pipe) {
  LOG_DEBUG("abstract_http_ipc_pipe_free: Entering");
  if (pipe) {
    if (pipe->read_handle)
      close((int)(size_t)pipe->read_handle);
    if (pipe->write_handle)
      close((int)(size_t)pipe->write_handle);
    pipe->read_handle = NULL;
    pipe->write_handle = NULL;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
    if (g_mock_pipe_fail < 0 && ++g_mock_pipe_fail == 0) {
      return C_ABSTRACT_HTTP_ERR_IO;
    }
#endif
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  LOG_DEBUG("abstract_http_ipc_pipe_free: Exiting");
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t
abstract_http_process_spawn(struct AbstractHttpProcess **proc,
                            struct AbstractHttpIpcPipe *parent_to_child,
                            struct AbstractHttpIpcPipe *child_to_parent) {
  pid_t pid;
  struct AbstractHttpProcess *p;

  LOG_DEBUG("abstract_http_process_spawn: Entering");
  if (g_process_hooks.spawn) {
    LOG_DEBUG("abstract_http_process_spawn: Hooking");
    return g_process_hooks.spawn(proc, parent_to_child, child_to_parent);
  }

  if (!proc || !parent_to_child || !child_to_parent) {
    LOG_DEBUG("abstract_http_process_spawn: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  p = (struct AbstractHttpProcess *)malloc(sizeof(struct AbstractHttpProcess));
  if (!p) {
    LOG_DEBUG("abstract_http_process_spawn: Error ENOMEM");
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  }

  pid = fork();
  if (pid == -1) {
    LOG_DEBUG("abstract_http_process_spawn: Error EIO (fork failed)");
    free(p);
    return C_ABSTRACT_HTTP_ERR_IO;
  } else if (pid == 0) {
    static char arg0[] = "test-worker";
    static char arg1[] = "--test-worker";
    char *argv[3];
    argv[0] = arg0;
    argv[1] = arg1;
    argv[2] = NULL;
    free(p);

    dup2((int)(size_t)parent_to_child->read_handle, STDIN_FILENO);
    dup2((int)(size_t)child_to_parent->write_handle, STDOUT_FILENO);

    close((int)(size_t)parent_to_child->write_handle);
    close((int)(size_t)child_to_parent->read_handle);
    close((int)(size_t)parent_to_child->read_handle);
    close((int)(size_t)child_to_parent->write_handle);

#if defined(__APPLE__)
    {
      char exe_path[1024];
      uint32_t exe_size = (uint32_t)sizeof(exe_path);
      if (_NSGetExecutablePath(exe_path, &exe_size) == 0) {
        execv(exe_path, argv);
      }
    }
#elif defined(__FreeBSD__)
    execv("/proc/curproc/file", argv);
#else
    execv("/proc/self/exe", argv);
#endif
    _exit(1);
  }

  close((int)(size_t)parent_to_child->read_handle);
  parent_to_child->read_handle = NULL;
  close((int)(size_t)child_to_parent->write_handle);
  child_to_parent->write_handle = NULL;

  p->pid = pid;
  *proc = p;
  LOG_DEBUG("abstract_http_process_spawn: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t abstract_http_process_wait_and_free(
    struct AbstractHttpProcess *proc, int *exit_code) {
  int status = 0;
  pid_t wrc;

  LOG_DEBUG("abstract_http_process_wait_and_free: Entering");
  if (g_process_hooks.wait_and_free) {
    LOG_DEBUG("abstract_http_process_wait_and_free: Hooking");
    return g_process_hooks.wait_and_free(proc, exit_code);
  }

  if (!proc) {
    LOG_DEBUG("abstract_http_process_wait_and_free: Error EINVAL");
    return C_ABSTRACT_HTTP_ERR_INVAL;
  }

  wrc = waitpid(proc->pid, &status, 0);
  if (exit_code) {
    if (wrc > 0 && WIFEXITED(status)) {
      *exit_code = WEXITSTATUS(status);
    } else {
      *exit_code = -1;
    }
  }

  free(proc);
  LOG_DEBUG("abstract_http_process_wait_and_free: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t abstract_http_ipc_write(void *handle,
                                                           const void *data,
                                                           size_t len) {
  const unsigned char *ptr = (const unsigned char *)data;
  size_t total = 0;

  LOG_DEBUG("abstract_http_ipc_write: Entering");
  if (g_process_hooks.ipc_write) {
    LOG_DEBUG("abstract_http_ipc_write: Hooking");
    return g_process_hooks.ipc_write(handle, data, len);
  }

  while (total < len) {
    ssize_t written = write((int)(size_t)handle, ptr + total, len - total);
    if (written <= 0) {
      LOG_DEBUG("abstract_http_ipc_write: Error EIO (write failed)");
      return C_ABSTRACT_HTTP_ERR_IO;
    }
    total += (size_t)written;
  }
  LOG_DEBUG("abstract_http_ipc_write: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

/** @brief Read data from an IPC pipe descriptor */
NO_DISCARD c_abstract_http_error_t abstract_http_ipc_read(void *handle,
                                                          void *data,
                                                          size_t len) {
  unsigned char *ptr = (unsigned char *)data;
  size_t total = 0;

  LOG_DEBUG("abstract_http_ipc_read: Entering");
  if (g_process_hooks.ipc_read) {
    LOG_DEBUG("abstract_http_ipc_read: Hooking");
    return g_process_hooks.ipc_read(handle, data, len);
  }

  while (total < len) {
    ssize_t r = read((int)(size_t)handle, ptr + total, len - total);
    if (r <= 0) {
      LOG_DEBUG("abstract_http_ipc_read: Error EIO (read failed)");
      return C_ABSTRACT_HTTP_ERR_IO;
    }
    total += (size_t)r;
  }
  LOG_DEBUG("abstract_http_ipc_read: Success");
  return C_ABSTRACT_HTTP_SUCCESS;
}

#endif /* POSIX vs WIN32 */

/* --- Simple Binary Serialization --- */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/** @brief Fault-injection countdown for IPC serialization write helpers */
extern int g_mock_serialize_fail;
#endif

/**
 * @brief Serialize an int value into the cursor buffer and advance cursor.
 * @param p Pointer to output cursor pointer.
 * @param val Integer value to write.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t write_int(char **p, int val) {
  if (!p || !*p)
    return C_ABSTRACT_HTTP_ERR_INVAL;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_serialize_fail > 0 && --g_mock_serialize_fail == 0)
    return C_ABSTRACT_HTTP_ERR_IO;
#endif
  memcpy(*p, &val, sizeof(int));
  *p += sizeof(int);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Serialize a size_t value into the cursor buffer and advance cursor.
 * @param p Pointer to output cursor pointer.
 * @param val Size value to write.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t write_size(char **p, size_t val) {
  if (!p || !*p)
    return C_ABSTRACT_HTTP_ERR_INVAL;
#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  if (g_mock_serialize_fail > 0 && --g_mock_serialize_fail == 0)
    return C_ABSTRACT_HTTP_ERR_IO;
#endif
  memcpy(*p, &val, sizeof(size_t));
  *p += sizeof(size_t);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Serialize a length-prefixed C string into the cursor buffer.
 * @param p Pointer to output cursor pointer.
 * @param str Optional NUL-terminated string (NULL written as length 0).
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on failure.
 */
NO_DISCARD static c_abstract_http_error_t write_str(char **p, const char *str) {
  size_t len;
  c_abstract_http_error_t rc;
  if (!p || !*p)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  len = str ? strlen(str) : 0;
  rc = write_size(p, len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS)
    return rc;
  if (len > 0) {
    memcpy(*p, str, len);
    *p += len;
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Deserialize an int value from a bounded buffer cursor.
 * @param p Pointer to input cursor pointer.
 * @param end One-past-end boundary of buffer.
 * @param val Output pointer receiving parsed int.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL on truncation.
 */
NO_DISCARD static c_abstract_http_error_t parse_int(const char **p,
                                                    const char *end, int *val) {
  if ((size_t)(end - *p) < sizeof(int))
    return C_ABSTRACT_HTTP_ERR_INVAL;
  memcpy(val, *p, sizeof(int));
  *p += sizeof(int);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Deserialize a size_t value from a bounded buffer cursor.
 * @param p Pointer to input cursor pointer.
 * @param end One-past-end boundary of buffer.
 * @param val Output pointer receiving parsed size_t.
 * @return C_ABSTRACT_HTTP_SUCCESS or C_ABSTRACT_HTTP_ERR_INVAL on truncation.
 */
NO_DISCARD static c_abstract_http_error_t
parse_size(const char **p, const char *end, size_t *val) {
  if ((size_t)(end - *p) < sizeof(size_t))
    return C_ABSTRACT_HTTP_ERR_INVAL;
  memcpy(val, *p, sizeof(size_t));
  *p += sizeof(size_t);
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Deserialize a length-prefixed NUL-terminated string copy.
 * @param p Pointer to input cursor pointer.
 * @param end One-past-end boundary of buffer.
 * @param str Output pointer receiving newly allocated string or NULL.
 * @return C_ABSTRACT_HTTP_SUCCESS or error enum on truncation/OOM.
 */
NO_DISCARD static c_abstract_http_error_t
parse_str(const char **p, const char *end, char **str) {
  size_t len;
  c_abstract_http_error_t rc = parse_size(p, end, &len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS)
    return rc;
  if (len == 0) {
    *str = NULL;
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  if ((size_t)(end - *p) < len)
    return C_ABSTRACT_HTTP_ERR_INVAL;
  *str = (char *)malloc(len + 1);
  if (!*str)
    return C_ABSTRACT_HTTP_ERR_NOMEM;
  memcpy(*str, *p, len);
  (*str)[len] = '\0';
  *p += len;
  return C_ABSTRACT_HTTP_SUCCESS;
}

NO_DISCARD c_abstract_http_error_t abstract_http_ipc_serialize_request(
    const struct HttpRequest *req, char **out_buf, size_t *out_len) {
  size_t i;
  size_t actual_body_len;
  size_t est_size = sizeof(int) + sizeof(size_t);
  char *buf = NULL;
  char *p = NULL;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  if (!req || !out_buf || !out_len)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  actual_body_len = (req->body && req->body_len > 0) ? req->body_len : 0;
  est_size += sizeof(size_t) + (req->url ? strlen(req->url) : 0);
  est_size += sizeof(size_t);
  for (i = 0; i < req->headers.count; ++i) {
    est_size +=
        sizeof(size_t) +
        (req->headers.headers[i].key ? strlen(req->headers.headers[i].key) : 0);
    est_size += sizeof(size_t) + (req->headers.headers[i].value
                                      ? strlen(req->headers.headers[i].value)
                                      : 0);
  }
  est_size += actual_body_len;

  buf = (char *)malloc(est_size);
  if (!buf)
    return C_ABSTRACT_HTTP_ERR_NOMEM;

  p = buf;
  rc = write_int(&p, (int)req->method);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = write_str(&p, req->url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = write_size(&p, req->headers.count);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  for (i = 0; i < req->headers.count; ++i) {
    rc = write_str(&p, req->headers.headers[i].key);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    rc = write_str(&p, req->headers.headers[i].value);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }
  rc = write_size(&p, actual_body_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (actual_body_len > 0) {
    memcpy(p, req->body, actual_body_len);
    p += actual_body_len;
  }

  *out_buf = buf;
  *out_len = (size_t)(p - buf);
  buf = NULL;

cleanup:
  free(buf);
  return rc;
}

NO_DISCARD c_abstract_http_error_t abstract_http_ipc_deserialize_request(
    const char *buf, size_t len, struct HttpRequest *req) {
  size_t hcount = 0;
  size_t body_len = 0;
  int method = 0;
  size_t i;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  const char *p = NULL;
  const char *end = NULL;

  if (!buf || !req)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  rc = http_request_init(req);
  if (rc != C_ABSTRACT_HTTP_SUCCESS)
    return rc;

  p = buf;
  end = buf + len;

  rc = parse_int(&p, end, &method);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  req->method = (enum HttpMethod)method;

  rc = parse_str(&p, end, &req->url);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  rc = parse_size(&p, end, &hcount);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  for (i = 0; i < hcount; ++i) {
    char *key = NULL;
    char *value = NULL;
    rc = parse_str(&p, end, &key);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    rc = parse_str(&p, end, &value);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(key);
      goto cleanup;
    }
    rc = http_headers_add(&req->headers, key, value);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(key);
      free(value);
      goto cleanup;
    }
    free(key);
    free(value);
  }

  rc = parse_size(&p, end, &body_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (body_len > 0) {
    if ((size_t)(end - p) < body_len) {
      rc = C_ABSTRACT_HTTP_ERR_INVAL;
      goto cleanup;
    }
    req->body = malloc(body_len);
    if (!req->body) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
      goto cleanup;
    }
    memcpy(req->body, p, body_len);
    req->body_len = body_len;
    p += body_len;
  } else {
    req->body = NULL;
    req->body_len = 0;
  }

cleanup:
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    c_abstract_http_error_t frc;
    req->body_len = 0;
    frc = http_request_free(req);
    if (frc != C_ABSTRACT_HTTP_SUCCESS) {
      return frc;
    }
  }
  return rc;
}

NO_DISCARD c_abstract_http_error_t abstract_http_ipc_serialize_response(
    const struct HttpResponse *res, char **out_buf, size_t *out_len) {
  size_t i;
  size_t actual_body_len;
  size_t est_size = sizeof(int) + sizeof(size_t);
  char *buf = NULL;
  char *p = NULL;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;

  if (!res || !out_buf || !out_len)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  actual_body_len = (res->body && res->body_len > 0) ? res->body_len : 0;
  est_size += sizeof(size_t);
  for (i = 0; i < res->headers.count; ++i) {
    est_size +=
        sizeof(size_t) +
        (res->headers.headers[i].key ? strlen(res->headers.headers[i].key) : 0);
    est_size += sizeof(size_t) + (res->headers.headers[i].value
                                      ? strlen(res->headers.headers[i].value)
                                      : 0);
  }
  est_size += actual_body_len;

  buf = (char *)malloc(est_size);
  if (!buf)
    return C_ABSTRACT_HTTP_ERR_NOMEM;

  p = buf;
  rc = write_int(&p, res->status_code);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  rc = write_size(&p, res->headers.count);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  for (i = 0; i < res->headers.count; ++i) {
    rc = write_str(&p, res->headers.headers[i].key);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    rc = write_str(&p, res->headers.headers[i].value);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
  }
  rc = write_size(&p, actual_body_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (actual_body_len > 0) {
    memcpy(p, res->body, actual_body_len);
    p += actual_body_len;
  }

  *out_buf = buf;
  *out_len = (size_t)(p - buf);
  buf = NULL;

cleanup:
  free(buf);
  return rc;
}

NO_DISCARD c_abstract_http_error_t abstract_http_ipc_deserialize_response(
    const char *buf, size_t len, struct HttpResponse *res) {
  size_t hcount = 0;
  size_t body_len = 0;
  size_t i;
  c_abstract_http_error_t rc = C_ABSTRACT_HTTP_SUCCESS;
  const char *p = NULL;
  const char *end = NULL;

  if (!buf || !res)
    return C_ABSTRACT_HTTP_ERR_INVAL;

  rc = http_response_init(res);
  if (rc != C_ABSTRACT_HTTP_SUCCESS)
    return rc;

  p = buf;
  end = buf + len;

  rc = parse_int(&p, end, &res->status_code);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }

  rc = parse_size(&p, end, &hcount);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  for (i = 0; i < hcount; ++i) {
    char *key = NULL;
    char *value = NULL;
    rc = parse_str(&p, end, &key);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      goto cleanup;
    }
    rc = parse_str(&p, end, &value);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(key);
      goto cleanup;
    }
    rc = http_headers_add(&res->headers, key, value);
    if (rc != C_ABSTRACT_HTTP_SUCCESS) {
      free(key);
      free(value);
      goto cleanup;
    }
    free(key);
    free(value);
  }

  rc = parse_size(&p, end, &body_len);
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    goto cleanup;
  }
  if (body_len > 0) {
    if ((size_t)(end - p) < body_len) {
      rc = C_ABSTRACT_HTTP_ERR_INVAL;
      goto cleanup;
    }
    res->body = malloc(body_len);
    if (!res->body) {
      rc = C_ABSTRACT_HTTP_ERR_NOMEM;
      goto cleanup;
    }
    memcpy(res->body, p, body_len);
    res->body_len = body_len;
    p += body_len;
  } else {
    res->body = NULL;
    res->body_len = 0;
  }

cleanup:
  if (rc != C_ABSTRACT_HTTP_SUCCESS) {
    c_abstract_http_error_t frc;
    res->body_len = 0;
    frc = http_response_free(res);
    if (frc != C_ABSTRACT_HTTP_SUCCESS) {
      return frc;
    }
  }
  return rc;
}

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
/**
 * @brief Reset g_mock_waitpid_fail and percolate status enum.
 * @param rc Status enum to return.
 * @return @p rc unchanged.
 */
NO_DISCARD static c_abstract_http_error_t
process_reset_waitpid_and_return(c_abstract_http_error_t rc) {
  g_mock_waitpid_fail = 0;
  return rc;
}

/**
 * @brief Test helper for waitpid failure.
 * @return Result from abstract_http_process_wait_and_free.
 */
NO_DISCARD c_abstract_http_error_t
abstract_http_process_test_waitpid_fail(void);
/**
 * @brief Test helper for waitpid failure.
 * @return Result from abstract_http_process_wait_and_free.
 */
NO_DISCARD c_abstract_http_error_t
abstract_http_process_test_waitpid_fail(void) {
  struct AbstractHttpProcess *p =
      (struct AbstractHttpProcess *)malloc(sizeof(struct AbstractHttpProcess));
  if (p) {
#if defined(_WIN32) || defined(__WIN32__) || defined(__WINDOWS__)
    p->hProcess = (HANDLE)(INT_PTR)123;
#else
    p->pid = 123;
#endif
    g_mock_waitpid_fail = 1;
    return process_reset_waitpid_and_return(
        abstract_http_process_wait_and_free(p, NULL));
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Test helper for abnormal waitpid exit status.
 * @return Result from abstract_http_process_wait_and_free.
 */
NO_DISCARD c_abstract_http_error_t
abstract_http_process_test_waitpid_exit(void);
/**
 * @brief Test helper for abnormal waitpid exit status.
 * @return Result from abstract_http_process_wait_and_free.
 */
NO_DISCARD c_abstract_http_error_t
abstract_http_process_test_waitpid_exit(void) {
  /* Test WIFEXITED == false */
  struct AbstractHttpProcess *p =
      (struct AbstractHttpProcess *)malloc(sizeof(struct AbstractHttpProcess));
  if (p) {
    int exit_code;
#if defined(_WIN32) || defined(__WIN32__) || defined(__WINDOWS__)
    p->hProcess = (HANDLE)(INT_PTR)123;
#else
    p->pid = 123;
#endif
    g_mock_waitpid_fail = 2;
    return process_reset_waitpid_and_return(
        abstract_http_process_wait_and_free(p, &exit_code));
  }
  return C_ABSTRACT_HTTP_SUCCESS;
}

/**
 * @brief Expose internal write helpers for branch coverage.
 *
 * @param step Integer selecting the helper test case to execute.
 * @return C_ABSTRACT_HTTP_SUCCESS on success, or error enum on failure.
 */
NO_DISCARD c_abstract_http_error_t
abstract_http_process_test_write_helpers(int step);
NO_DISCARD c_abstract_http_error_t
abstract_http_process_test_write_helpers(int step) {
  char *null_p = NULL;

  switch (step) {
  case 0: {
    return write_int(NULL, 0);
  }
  case 1: {
    return write_int(&null_p, 0);
  }
  case 2: {
    return write_size(NULL, 0);
  }
  case 3: {
    return write_size(&null_p, 0);
  }
  case 4: {
    return write_str(NULL, "test");
  }
  case 5: {
    return write_str(&null_p, "test");
  }
  default: {
    return C_ABSTRACT_HTTP_SUCCESS;
  }
  }
}
#endif

#if defined(C_ABSTRACT_HTTP_TEST_OOM) && defined(write)
#undef write
#endif
