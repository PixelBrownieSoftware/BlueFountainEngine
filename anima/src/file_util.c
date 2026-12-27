#include "file_util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <sys/stat.h>
#include <windows.h>
#define BFE_MKDIR(path, mode) _mkdir(path)
#define BFE_PATH_MAX 4096
static bool bfe_is_directory(const char *path) {
    DWORD attrs = GetFileAttributesA(path);
    return attrs != INVALID_FILE_ATTRIBUTES &&
           (attrs & FILE_ATTRIBUTE_DIRECTORY);
}
#else
#include <limits.h>
#include <sys/stat.h>
#include <sys/types.h>
#define BFE_MKDIR(path, mode) mkdir((path), (mode_t)(mode))
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#define BFE_PATH_MAX PATH_MAX
static bool bfe_is_directory(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}
#endif

unsigned char *bfe_file_read_all(const char *path, size_t *size_out) {
    if (!path || !*path) return NULL;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long n = ftell(f);
    if (n < 0) { fclose(f); return NULL; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    size_t size = (size_t)n;
    unsigned char *data = malloc(size + 1);
    if (!data) { fclose(f); return NULL; }
    size_t got = fread(data, 1, size, f);
    fclose(f);
    if (got != size) { free(data); return NULL; }
    data[size] = '\0';
    if (size_out) *size_out = got;
    return data;
}

bool bfe_mkdir_p(const char *path, unsigned int mode) {
    if (!path || !*path) return false;
    char tmp[BFE_PATH_MAX];
    size_t len = strlen(path);
    if (len >= sizeof(tmp)) return false;
    memcpy(tmp, path, len + 1);
    while (len > 1 && (tmp[len - 1] == '/' || tmp[len - 1] == '\\'))
        tmp[--len] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p != '/' && *p != '\\') continue;
        char saved = *p;
        *p = '\0';
        if (BFE_MKDIR(tmp, mode) != 0 && !bfe_is_directory(tmp)) return false;
        *p = saved;
    }
    if (BFE_MKDIR(tmp, mode) != 0 && !bfe_is_directory(tmp)) return false;
    return true;
}

bool bfe_path_dirname(const char *path, char *out, size_t out_size,
                      const char *fallback) {
    if (!path || !out || out_size == 0) return false;
    const char *slash = NULL;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == '\\') slash = p;
    }
    if (!slash) {
        snprintf(out, out_size, "%s", fallback ? fallback : "");
        return true;
    }
    if (slash == path) {
        snprintf(out, out_size, "%s", "/");
        return true;
    }
    size_t n = (size_t)(slash - path);
    if (n >= out_size) n = out_size - 1;
    memcpy(out, path, n);
    out[n] = '\0';
    return true;
}
