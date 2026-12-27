#ifndef BEAL_FILE_TIMES_H
#define BEAL_FILE_TIMES_H

#include <sys/stat.h>
#include <time.h>

#ifdef _WIN32
typedef struct _stat64 beal_stat_struct;
#else
typedef struct stat beal_stat_struct;
#endif

static inline struct timespec beal_stat_mtime_timespec(const beal_stat_struct *st) {
#ifdef _WIN32
    struct timespec ts = { (time_t)st->st_mtime, 0 };
    return ts;
#elif defined(__APPLE__)
    return st->st_mtimespec;
#else
    return st->st_mtim;
#endif
}

static inline struct timespec beal_stat_ctime_timespec(const beal_stat_struct *st) {
#ifdef _WIN32
    struct timespec ts = { (time_t)st->st_ctime, 0 };
    return ts;
#elif defined(__APPLE__)
    return st->st_ctimespec;
#else
    return st->st_ctim;
#endif
}

#define BEAL_STAT_MTIME(st) beal_stat_mtime_timespec(st)
#define BEAL_STAT_CTIME(st) beal_stat_ctime_timespec(st)

#endif
