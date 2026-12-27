#define _POSIX_C_SOURCE 200809L
#include "platform_compat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <io.h>
#include <process.h>
#include <sys/stat.h>
#else
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#ifndef BFE_PATH_MAX
#define BFE_PATH_MAX 4096
#endif

char *bfe_strdup(const char *text) {
    if (!text) return NULL;
    size_t length = strlen(text) + 1;
    char *copy = malloc(length);
    if (copy) memcpy(copy, text, length);
    return copy;
}

static void bfe_fallback_random(unsigned char *out, size_t count) {
    unsigned int seed = (unsigned int)time(NULL) ^
                        (unsigned int)(uintptr_t)out ^
                        (unsigned int)bfe_process_id();
    for (size_t i = 0; i < count; i++) {
        seed = seed * 1103515245u + 12345u;
        out[i] = (unsigned char)(seed >> 16);
    }
}

#ifdef _WIN32

bool bfe_env_set(const char *name, const char *value) {
    if (!name || !*name) return false;
    return _putenv_s(name, value ? value : "") == 0;
}

bool bfe_env_unset(const char *name) {
    if (!name || !*name) return false;
    return _putenv_s(name, "") == 0;
}

bool bfe_chdir(const char *path) {
    return path && SetCurrentDirectoryA(path) != 0;
}

bool bfe_path_exists(const char *path) {
    if (!path || !*path) return false;
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

bool bfe_path_is_directory(const char *path) {
    if (!path || !*path) return false;
    DWORD attrs = GetFileAttributesA(path);
    return attrs != INVALID_FILE_ATTRIBUTES &&
           (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool bfe_path_readable(const char *path) {
    return bfe_path_exists(path);
}

bool bfe_path_realpath(const char *path, char *out, size_t out_size) {
    if (!path || !*path || !out || out_size == 0) return false;
    if (!bfe_path_exists(path)) return false;
    DWORD written = GetFullPathNameA(path, (DWORD)out_size, out, NULL);
    return written > 0 && (size_t)written < out_size;
}

long bfe_process_id(void) {
    return (long)_getpid();
}

bool bfe_file_mtime_seconds(const char *path, double *out) {
    if (!path || !*path || !out) return false;
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &data)) return false;
    uint64_t ticks = ((uint64_t)data.ftLastWriteTime.dwHighDateTime << 32) |
                     (uint64_t)data.ftLastWriteTime.dwLowDateTime;
    /* FILETIME is 100ns ticks since 1601-01-01; convert to Unix seconds. */
    *out = (double)ticks / 10000000.0 - 11644473600.0;
    return true;
}

double bfe_monotonic_us(void) {
    static LARGE_INTEGER frequency;
    LARGE_INTEGER counter;
    if (frequency.QuadPart == 0) {
        if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart == 0)
            frequency.QuadPart = 10000000;
    }
    if (!QueryPerformanceCounter(&counter)) return 0.0;
    return (double)counter.QuadPart * 1000000.0 / (double)frequency.QuadPart;
}

bool bfe_rename_replace(const char *from, const char *to) {
    if (!from || !*from || !to || !*to) return false;
    return MoveFileExA(from, to,
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

bool bfe_remove_file(const char *path) {
    return path && *path && DeleteFileA(path) != 0;
}

bool bfe_make_temp_path(const char *prefix, const char *suffix,
                        char *out, size_t out_size) {
    if (!prefix || !out || out_size == 0) return false;
    char base[BFE_PATH_MAX];
    DWORD length = GetTempPathA((DWORD)sizeof(base), base);
    if (length == 0 || (size_t)length >= sizeof(base))
        snprintf(base, sizeof(base), ".");
    size_t base_len = strlen(base);
    const char *sep = (base_len > 0 && (base[base_len - 1] == '\\' ||
                                        base[base_len - 1] == '/')) ? "" : "\\";
    int written = snprintf(out, out_size, "%s%s%s-%ld%s", base, sep, prefix,
                           bfe_process_id(), suffix ? suffix : "");
    return written > 0 && (size_t)written < out_size;
}

bool bfe_dir_list(const char *path, char ***names_out, size_t *count_out) {
    if (!path || !*path || !names_out || !count_out) return false;
    *names_out = NULL;
    *count_out = 0;
    char pattern[BFE_PATH_MAX];
    size_t length = strlen(path);
    const char *sep = (length > 0 && (path[length - 1] == '\\' ||
                                      path[length - 1] == '/')) ? "" : "\\";
    int written = snprintf(pattern, sizeof(pattern), "%s%s*", path, sep);
    if (written <= 0 || (size_t)written >= sizeof(pattern)) return false;
    WIN32_FIND_DATAA data;
    HANDLE find = FindFirstFileA(pattern, &data);
    if (find == INVALID_HANDLE_VALUE) {
        if (!bfe_path_is_directory(path)) return false;
        return true; /* valid empty directory */
    }
    char **names = NULL;
    size_t count = 0, capacity = 0;
    bool ok = true;
    do {
        if (strcmp(data.cFileName, ".") == 0 ||
            strcmp(data.cFileName, "..") == 0)
            continue;
        if (count == capacity) {
            size_t next = capacity ? capacity * 2 : 16;
            char **grown = realloc(names, next * sizeof(*grown));
            if (!grown) { ok = false; break; }
            names = grown;
            capacity = next;
        }
        names[count] = bfe_strdup(data.cFileName);
        if (!names[count]) { ok = false; break; }
        count++;
    } while (FindNextFileA(find, &data));
    FindClose(find);
    if (!ok) {
        for (size_t i = 0; i < count; i++) free(names[i]);
        free(names);
        return false;
    }
    *names_out = names;
    *count_out = count;
    return true;
}

void bfe_dir_list_free(char **names, size_t count) {
    for (size_t i = 0; i < count; i++) free(names[i]);
    free(names);
}

void bfe_random_bytes(unsigned char *out, size_t count) {
    if (!out || count == 0) return;
    if (BCryptGenRandom(NULL, out, (ULONG)count,
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0)
        return;
    bfe_fallback_random(out, count);
}

int bfe_file_mode(const char *path) {
    if (!path || !*path) return 0;
    DWORD attrs = GetFileAttributesA(path);
    if (attrs == INVALID_FILE_ATTRIBUTES) return 0;
    if (attrs & FILE_ATTRIBUTE_DIRECTORY)
        return 0040000 | 0755;
    int mode = 0100000 | 0644;
    const char *dot = strrchr(path, '.');
    if (dot && (_stricmp(dot, ".exe") == 0 || _stricmp(dot, ".com") == 0 ||
                _stricmp(dot, ".bat") == 0 || _stricmp(dot, ".cmd") == 0))
        mode |= 0111;
    return mode;
}

static bool bfe_append_cmdline_arg(char *line, size_t size, size_t *used,
                                   const char *arg) {
    if (!arg) arg = "";
    if (*used > 0) {
        if (*used + 1 >= size) return false;
        line[(*used)++] = ' ';
    }
    bool quote = *arg == '\0';
    for (const char *p = arg; *p; p++)
        if (*p == ' ' || *p == '\t' || *p == '"') { quote = true; break; }
    if (!quote) {
        size_t length = strlen(arg);
        if (*used + length >= size) return false;
        memcpy(line + *used, arg, length);
        *used += length;
        line[*used] = '\0';
        return true;
    }
    if (*used + 1 >= size) return false;
    line[(*used)++] = '"';
    size_t backslashes = 0;
    for (const char *p = arg; *p; p++) {
        if (*p == '\\') {
            backslashes++;
            continue;
        }
        if (*p == '"') {
            for (size_t i = 0; i < backslashes * 2 + 1; i++) {
                if (*used + 1 >= size) return false;
                line[(*used)++] = '\\';
            }
            if (*used + 1 >= size) return false;
            line[(*used)++] = '"';
            backslashes = 0;
            continue;
        }
        for (size_t i = 0; i < backslashes; i++) {
            if (*used + 1 >= size) return false;
            line[(*used)++] = '\\';
        }
        backslashes = 0;
        if (*used + 1 >= size) return false;
        line[(*used)++] = *p;
    }
    for (size_t i = 0; i < backslashes; i++) {
        if (*used + 1 >= size) return false;
        line[(*used)++] = '\\';
    }
    if (*used + 1 >= size) return false;
    line[(*used)++] = '"';
    line[*used] = '\0';
    return true;
}

bool bfe_exec_wait(const char *program, const char *const *argv) {
    if (!program || !*program) return false;
    char line[16384];
    size_t used = 0;
    line[0] = '\0';
    if (!bfe_append_cmdline_arg(line, sizeof(line), &used, program)) return false;
    if (argv) {
        for (size_t i = (argv[0] ? 1 : 0); argv[i]; i++) {
            if (!bfe_append_cmdline_arg(line, sizeof(line), &used, argv[i]))
                return false;
        }
    }
    STARTUPINFOA startup;
    PROCESS_INFORMATION process;
    memset(&startup, 0, sizeof(startup));
    memset(&process, 0, sizeof(process));
    startup.cb = sizeof(startup);
    if (!CreateProcessA(program, line, NULL, NULL, FALSE, 0, NULL, NULL,
                        &startup, &process))
        return false;
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exit_code = 1;
    GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return exit_code == 0;
}

#else

bool bfe_env_set(const char *name, const char *value) {
    if (!name || !*name) return false;
    return setenv(name, value ? value : "", 1) == 0;
}

bool bfe_env_unset(const char *name) {
    if (!name || !*name) return false;
    return unsetenv(name) == 0;
}

bool bfe_chdir(const char *path) {
    return path && chdir(path) == 0;
}

bool bfe_path_exists(const char *path) {
    if (!path || !*path) return false;
    struct stat st;
    return stat(path, &st) == 0;
}

bool bfe_path_is_directory(const char *path) {
    if (!path || !*path) return false;
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

bool bfe_path_readable(const char *path) {
    return path && *path && access(path, R_OK) == 0;
}

bool bfe_path_realpath(const char *path, char *out, size_t out_size) {
    if (!path || !*path || !out || out_size == 0) return false;
    char resolved[BFE_PATH_MAX];
    if (!realpath(path, resolved)) return false;
    if (strlen(resolved) >= out_size) return false;
    snprintf(out, out_size, "%s", resolved);
    return true;
}

long bfe_process_id(void) {
    return (long)getpid();
}

bool bfe_file_mtime_seconds(const char *path, double *out) {
    if (!path || !*path || !out) return false;
    struct stat st;
    if (stat(path, &st) != 0) return false;
#if defined(__APPLE__)
    *out = (double)st.st_mtimespec.tv_sec +
           (double)st.st_mtimespec.tv_nsec / 1000000000.0;
#else
    *out = (double)st.st_mtim.tv_sec +
           (double)st.st_mtim.tv_nsec / 1000000000.0;
#endif
    return true;
}

double bfe_monotonic_us(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0.0;
    return (double)now.tv_sec * 1000000.0 + (double)now.tv_nsec / 1000.0;
}

bool bfe_rename_replace(const char *from, const char *to) {
    if (!from || !*from || !to || !*to) return false;
    return rename(from, to) == 0;
}

bool bfe_remove_file(const char *path) {
    return path && *path && unlink(path) == 0;
}

bool bfe_make_temp_path(const char *prefix, const char *suffix,
                        char *out, size_t out_size) {
    if (!prefix || !out || out_size == 0) return false;
    const char *base = getenv("TMPDIR");
    if (!base || !*base) base = "/tmp";
    size_t base_len = strlen(base);
    const char *sep = (base_len > 0 && base[base_len - 1] == '/') ? "" : "/";
    int written = snprintf(out, out_size, "%s%s%s-%ld%s", base, sep, prefix,
                           bfe_process_id(), suffix ? suffix : "");
    return written > 0 && (size_t)written < out_size;
}

bool bfe_dir_list(const char *path, char ***names_out, size_t *count_out) {
    if (!path || !*path || !names_out || !count_out) return false;
    *names_out = NULL;
    *count_out = 0;
    DIR *dir = opendir(path);
    if (!dir) return false;
    char **names = NULL;
    size_t count = 0, capacity = 0;
    bool ok = true;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0)
            continue;
        if (count == capacity) {
            size_t next = capacity ? capacity * 2 : 16;
            char **grown = realloc(names, next * sizeof(*grown));
            if (!grown) { ok = false; break; }
            names = grown;
            capacity = next;
        }
        names[count] = bfe_strdup(entry->d_name);
        if (!names[count]) { ok = false; break; }
        count++;
    }
    closedir(dir);
    if (!ok) {
        for (size_t i = 0; i < count; i++) free(names[i]);
        free(names);
        return false;
    }
    *names_out = names;
    *count_out = count;
    return true;
}

void bfe_dir_list_free(char **names, size_t count) {
    for (size_t i = 0; i < count; i++) free(names[i]);
    free(names);
}

void bfe_random_bytes(unsigned char *out, size_t count) {
    if (!out || count == 0) return;
    FILE *random_file = fopen("/dev/urandom", "rb");
    size_t offset = 0;
    if (random_file) {
        offset = fread(out, 1, count, random_file);
        fclose(random_file);
    }
    if (offset < count)
        bfe_fallback_random(out + offset, count - offset);
}

int bfe_file_mode(const char *path) {
    if (!path || !*path) return 0;
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    return (int)st.st_mode;
}

bool bfe_exec_wait(const char *program, const char *const *argv) {
    if (!program || !*program) return false;
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        if (argv && argv[0]) {
            execvp(program, (char *const *)argv);
        } else {
            execlp(program, program, (char *)NULL);
        }
        _exit(127);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

#endif
