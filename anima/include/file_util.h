#ifndef FILE_UTIL_H
#define FILE_UTIL_H

#include <stdbool.h>
#include <stddef.h>

/*
 * FILE_UTIL.H
 *
 * Shared filesystem helpers for native platform/host code.
 */

/* Read an entire file into a malloc'd NUL-terminated buffer and store the
 * byte count. Returns NULL on failure. */
unsigned char *bfe_file_read_all(const char *path, size_t *size_out);

/* Create path and any missing parent directories. Existing directories are
 * accepted. mode is ignored on Windows. */
bool bfe_mkdir_p(const char *path, unsigned int mode);

/* Write the parent directory portion of path to out. If path has no
 * separator, writes fallback; if the separator is at the start, writes "/".
 * Returns false for invalid arguments. */
bool bfe_path_dirname(const char *path, char *out, size_t out_size,
                      const char *fallback);

#endif // FILE_UTIL_H
