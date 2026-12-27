#ifndef PLATFORM_COMPAT_H
#define PLATFORM_COMPAT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * PLATFORM_COMPAT.H
 *
 * Small cross-platform filesystem/process/environment helpers used by the C
 * host.  BEAL owns engine behavior; this layer only bridges host APIs that
 * differ between POSIX (Linux/macOS) and Windows.
 */

#ifndef BFE_PATH_MAX
#define BFE_PATH_MAX 4096
#endif

char *bfe_strdup(const char *text);
bool bfe_env_set(const char *name, const char *value);
bool bfe_env_unset(const char *name);
bool bfe_path_realpath(const char *path, char *out, size_t out_size);
bool bfe_chdir(const char *path);
bool bfe_path_readable(const char *path);
bool bfe_path_exists(const char *path);
bool bfe_path_is_directory(const char *path);
long bfe_process_id(void);
bool bfe_file_mtime_seconds(const char *path, double *out);
double bfe_monotonic_us(void);
bool bfe_rename_replace(const char *from, const char *to);
bool bfe_remove_file(const char *path);
bool bfe_make_temp_path(const char *prefix, const char *suffix,
                        char *out, size_t out_size);
bool bfe_dir_list(const char *path, char ***names_out, size_t *count_out);
void bfe_dir_list_free(char **names, size_t count);
void bfe_random_bytes(unsigned char *out, size_t count);
int bfe_file_mode(const char *path);
bool bfe_exec_wait(const char *program, const char *const *argv);

#endif // PLATFORM_COMPAT_H
