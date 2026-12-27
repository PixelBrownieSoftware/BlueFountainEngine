#define _POSIX_C_SOURCE 200809L
/* Binary bundle container reader/writer and low-level export primitives.
 * Export policy lives in beal/runtime/export_native.beal. */
#include "project_export.h"
#include "file_util.h"
#include "platform_compat.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#ifdef _WIN32
#ifdef PATH_MAX
#undef PATH_MAX
#endif
#define PATH_MAX BFE_PATH_MAX
#elif !defined(PATH_MAX)
#define PATH_MAX BFE_PATH_MAX
#endif

#define BFE_BUNDLE_MAGIC "BFEBUND1"
#define BFE_BUNDLE_VERSION 1u
#define BFE_BUNDLE_FOOTER_SIZE 48u
#define BFE_BUNDLE_ENTRY_HEADER 24u

typedef struct {
    char *name;
    char *source;
    char *data;
    size_t data_size;
    uint32_t mode;
} BundleEntry;

typedef struct {
    BundleEntry *items;
    size_t count;
    size_t capacity;
    char error[512];
} BundleList;

static BundleList export_list;
static char export_runtime_temp[PATH_MAX];

static void bundle_list_free(BundleList *list) {
    for (size_t i = 0; i < list->count; i++) {
        free(list->items[i].name);
        free(list->items[i].source);
        free(list->items[i].data);
    }
    free(list->items);
    memset(list, 0, sizeof(*list));
}

static BundleEntry *bundle_list_find(BundleList *list, const char *name) {
    for (size_t i = 0; i < list->count; i++)
        if (strcmp(list->items[i].name, name) == 0) return &list->items[i];
    return NULL;
}

static bool bundle_list_add(BundleList *list, const char *source,
                            const char *name, uint32_t mode) {
    if (bundle_list_find(list, name)) return true;
    if (list->count == list->capacity) {
        size_t next = list->capacity ? list->capacity * 2 : 64;
        BundleEntry *items = realloc(list->items, next * sizeof(*items));
        if (!items) return false;
        list->items = items;
        list->capacity = next;
    }
    BundleEntry *e = &list->items[list->count];
    memset(e, 0, sizeof(*e));
    e->name = bfe_strdup(name);
    e->source = source ? bfe_strdup(source) : NULL;
    e->mode = mode & 0777u;
    if (!e->name || (source && !e->source)) {
        free(e->name); free(e->source);
        return false;
    }
    list->count++;
    return true;
}

static bool bundle_list_add_data(BundleList *list, const char *name,
                                 const char *data, uint32_t mode) {
    if (bundle_list_find(list, name)) return true;
    if (!bundle_list_add(list, NULL, name, mode)) return false;
    BundleEntry *e = bundle_list_find(list, name);
    e->data_size = strlen(data);
    e->data = malloc(e->data_size + 1);
    if (!e->data) return false;
    memcpy(e->data, data, e->data_size + 1);
    return true;
}

static bool bundle_path_has_marker(const char *path) {
    size_t n = 0;
    char *data = (char *)bfe_file_read_all(path, &n);
    if (!data) return false;
    bool found = false;
    const char *marker = BFE_BUNDLE_HOST_MARKER;
    size_t mlen = strlen(marker);
    if (n >= mlen) {
        for (size_t i = 0; i + mlen <= n; i++) {
            if (memcmp(data + i, marker, mlen) == 0) { found = true; break; }
        }
    }
    free(data);
    return found;
}

static bool bundle_self_exe(const char *argv0, char *out, size_t out_size) {
#ifdef _WIN32
    (void)argv0;
    if (!out || out_size == 0) return false;
    DWORD written = GetModuleFileNameA(NULL, out, (DWORD)out_size);
    return written > 0 && (size_t)written < out_size;
#else
#ifdef __linux__
    ssize_t n = readlink("/proc/self/exe", out, out_size - 1);
    if (n > 0) { out[n] = '\0'; return true; }
#endif
    if (argv0 && bfe_path_realpath(argv0, out, out_size)) return true;
    if (argv0) {
        snprintf(out, out_size, "%s", argv0);
        return bfe_path_readable(out);
    }
    return false;
#endif
}

static uint32_t bundle_read_u32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t bundle_read_u64(const unsigned char *p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v |= (uint64_t)p[i] << (8 * i);
    return v;
}
static void bundle_write_u32(unsigned char *p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = (unsigned char)(v >> (8 * i));
}
static void bundle_write_u64(unsigned char *p, uint64_t v) {
    for (int i = 0; i < 8; i++) p[i] = (unsigned char)(v >> (8 * i));
}

bool bfe_bundle_probe(const char *argv0, BfeBundleInfo *info) {
    if (!info) return false;
    memset(info, 0, sizeof(*info));
    if (!bundle_self_exe(argv0, info->self_path, sizeof(info->self_path)))
        return false;
    FILE *f = fopen(info->self_path, "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    long end = ftell(f);
    if (end < (long)BFE_BUNDLE_FOOTER_SIZE) { fclose(f); return false; }
    unsigned char footer[BFE_BUNDLE_FOOTER_SIZE];
    if (fseek(f, end - (long)BFE_BUNDLE_FOOTER_SIZE, SEEK_SET) != 0 ||
        fread(footer, 1, sizeof(footer), f) != sizeof(footer)) {
        fclose(f); return false;
    }
    fclose(f);
    if (memcmp(footer, BFE_BUNDLE_MAGIC, 8) != 0) return false;
    uint32_t version = bundle_read_u32(footer + 8);
    if (version != BFE_BUNDLE_VERSION) return false;
    info->flags = bundle_read_u32(footer + 12);
    info->data_offset = bundle_read_u64(footer + 16);
    info->table_offset = bundle_read_u64(footer + 24);
    info->table_size = bundle_read_u64(footer + 32);
    info->file_size = (uint64_t)end;
    if (info->data_offset > info->table_offset ||
        info->table_offset + info->table_size >
            (uint64_t)end - BFE_BUNDLE_FOOTER_SIZE ||
        info->table_offset > (uint64_t)end)
        return false;
    return true;
}

typedef struct {
    char *name;
    uint32_t mode;
    uint64_t offset;
    uint64_t size;
} BundleTableEntry;

typedef struct {
    BundleTableEntry *items;
    size_t count;
} BundleTable;

static void bundle_table_free(BundleTable *table) {
    for (size_t i = 0; i < table->count; i++) free(table->items[i].name);
    free(table->items);
    memset(table, 0, sizeof(*table));
}

static bool bundle_table_load(const BfeBundleInfo *info, BundleTable *table) {
    memset(table, 0, sizeof(*table));
    if (info->table_size > 64u * 1024u * 1024u) return false;
    FILE *f = fopen(info->self_path, "rb");
    if (!f) return false;
    if (fseek(f, (long)info->table_offset, SEEK_SET) != 0) {
        fclose(f); return false;
    }
    unsigned char *bytes = malloc((size_t)info->table_size + 1);
    if (!bytes) { fclose(f); return false; }
    size_t got = fread(bytes, 1, (size_t)info->table_size, f);
    fclose(f);
    if (got != (size_t)info->table_size) { free(bytes); return false; }
    size_t pos = 0;
    bool first = true;
    while (pos + BFE_BUNDLE_ENTRY_HEADER <= got) {
        uint32_t name_len = bundle_read_u32(bytes + pos);
        uint32_t mode = bundle_read_u32(bytes + pos + 4);
        uint64_t offset = bundle_read_u64(bytes + pos + 8);
        uint64_t size = bundle_read_u64(bytes + pos + 16);
        pos += BFE_BUNDLE_ENTRY_HEADER;
        if (name_len == 0 || name_len > 4096 || pos + name_len > got) break;
        if (!first && pos == got) break;
        first = false;
        char *name = malloc((size_t)name_len + 1);
        if (!name) break;
        memcpy(name, bytes + pos, name_len);
        name[name_len] = '\0';
        pos += name_len;
        if (offset < info->data_offset || offset + size > info->table_offset ||
            strstr(name, "..") != NULL || name[0] == '/' || name[0] == '\\') {
            free(name); break;
        }
        BundleTableEntry *items = realloc(table->items,
                                          (table->count + 1) * sizeof(*items));
        if (!items) { free(name); break; }
        table->items = items;
        table->items[table->count].name = name;
        table->items[table->count].mode = mode;
        table->items[table->count].offset = offset;
        table->items[table->count].size = size;
        table->count++;
    }
    free(bytes);
    return table->count > 0;
}

int bfe_bundle_list(const char *argv0) {
    BfeBundleInfo info;
    if (!bfe_bundle_probe(argv0, &info)) {
        fprintf(stderr, "[BUNDLE] No embedded project bundle in %s\n",
                argv0 ? argv0 : "executable");
        return 1;
    }
    BundleTable table;
    if (!bundle_table_load(&info, &table)) {
        fprintf(stderr, "[BUNDLE] Could not read embedded bundle table\n");
        return 1;
    }
    printf("bundle version=1 mode=%s entry=%s files=%zu\n",
           (info.flags & BFE_BUNDLE_FLAG_ARC) ? "arc" : "windowed",
           "project/manifest.beal", table.count);
    for (size_t i = 0; i < table.count; i++) {
        printf("%06o %8llu %s\n",
               (unsigned)table.items[i].mode,
               (unsigned long long)table.items[i].size,
               table.items[i].name);
    }
    bundle_table_free(&table);
    return 0;
}

static bool bundle_extract_to(const char *argv0, const char *destination,
                              char *root_out, size_t root_size) {
    BfeBundleInfo info;
    if (!bfe_bundle_probe(argv0, &info)) return false;
    BundleTable table;
    if (!bundle_table_load(&info, &table)) return false;
    char dest[PATH_MAX];
    if (destination && *destination) {
        snprintf(dest, sizeof(dest), "%s", destination);
    } else {
        const char *env = getenv("BFE_BUNDLE_DIR");
        if (env && *env) {
            snprintf(dest, sizeof(dest), "%s", env);
        } else {
            unsigned long long hash = 1469598103934665603ULL;
            for (size_t i = 0; i < sizeof(info.data_offset); i++) {
                unsigned char c = (unsigned char)(info.data_offset >> (8 * i));
                hash = (hash ^ c) * 1099511628211ULL;
            }
            hash ^= (unsigned long long)info.table_size;
            hash *= 1099511628211ULL;
            hash ^= (unsigned long long)info.file_size;
            hash *= 1099511628211ULL;
            char base[PATH_MAX];
#ifdef _WIN32
            const char *local = getenv("LOCALAPPDATA");
            const char *temp = getenv("TEMP");
            const char *profile = getenv("USERPROFILE");
            if (local && *local)
                snprintf(base, sizeof(base), "%s/BlueFountainEngine/bundles", local);
            else if (temp && *temp)
                snprintf(base, sizeof(base), "%s/BlueFountainEngine/bundles", temp);
            else if (profile && *profile)
                snprintf(base, sizeof(base), "%s/.cache/bluefountain-engine/bundles", profile);
            else
                snprintf(base, sizeof(base), "BlueFountainEngine/bundles");
#else
            const char *cache = getenv("XDG_CACHE_HOME");
            if (cache && *cache) {
                snprintf(base, sizeof(base), "%s/bluefountain-engine/bundles", cache);
            } else {
                const char *home = getenv("HOME");
                if (home && *home)
                    snprintf(base, sizeof(base), "%s/.cache/bluefountain-engine/bundles", home);
                else
                    snprintf(base, sizeof(base), "/tmp/bluefountain-engine-%ld/bundles",
                             bfe_process_id());
            }
#endif
            snprintf(dest, sizeof(dest), "%s/%016llx", base, hash);
        }
    }
    if (!bfe_mkdir_p(dest, 0755)) {
        fprintf(stderr, "[BUNDLE] Could not create extraction directory: %s\n", dest);
        bundle_table_free(&table);
        return false;
    }
    FILE *exe = fopen(info.self_path, "rb");
    if (!exe) { bundle_table_free(&table); return false; }
    bool ok = true;
    for (size_t i = 0; i < table.count && ok; i++) {
        const BundleTableEntry *e = &table.items[i];
        char full[PATH_MAX], parent[PATH_MAX];
        snprintf(full, sizeof(full), "%s/%s", dest, e->name);
        bfe_path_dirname(e->name, parent, sizeof(parent), "");
        char pdir[PATH_MAX];
        if (parent[0])
            snprintf(pdir, sizeof(pdir), "%s/%s", dest, parent);
        else
            snprintf(pdir, sizeof(pdir), "%s", dest);
        if (!bfe_mkdir_p(pdir, 0755)) { ok = false; break; }
        char tmp[PATH_MAX];
        snprintf(tmp, sizeof(tmp), "%s.tmp.%ld", full, bfe_process_id());
        if (fseek(exe, (long)e->offset, SEEK_SET) != 0) { ok = false; break; }
        FILE *out = fopen(tmp, "wb");
        if (!out) { ok = false; break; }
        unsigned char buf[16384];
        uint64_t remaining = e->size;
        while (remaining > 0) {
            size_t chunk = remaining > sizeof(buf) ? sizeof(buf) : (size_t)remaining;
            if (fread(buf, 1, chunk, exe) != chunk ||
                fwrite(buf, 1, chunk, out) != chunk) {
                ok = false; break;
            }
            remaining -= chunk;
        }
        if (fclose(out) != 0) ok = false;
        if (ok) {
#ifndef _WIN32
            chmod(tmp, (mode_t)(e->mode & 0777u));
#endif
            if (!bfe_rename_replace(tmp, full)) {
                bfe_remove_file(tmp);
                ok = false;
            }
        } else {
            bfe_remove_file(tmp);
        }
    }
    fclose(exe);
    bundle_table_free(&table);
    if (!ok) {
        fprintf(stderr, "[BUNDLE] Extraction failed\n");
        return false;
    }
    if (root_out && root_size) snprintf(root_out, root_size, "%s", dest);
    return true;
}

int bfe_bundle_extract(const char *argv0, const char *destination) {
    if (!destination || !*destination) {
        fprintf(stderr, "[BUNDLE] --bundle-extract requires a destination directory\n");
        return 1;
    }
    char root[PATH_MAX];
    if (!bundle_extract_to(argv0, destination, root, sizeof(root))) {
        fprintf(stderr, "[BUNDLE] No embedded bundle, or extraction failed\n");
        return 1;
    }
    printf("%s\n", root);
    return 0;
}

bool bfe_bundle_prepare(const char *argv0, char *root_out, size_t root_size,
                        bool *arc_mode, bool *had_bundle) {
    if (had_bundle) *had_bundle = false;
    BfeBundleInfo info;
    if (!bfe_bundle_probe(argv0, &info)) return false;
    if (had_bundle) *had_bundle = true;
    char root[PATH_MAX];
    if (!bundle_extract_to(argv0, NULL, root, sizeof(root))) return false;
    if (root_out && root_size) snprintf(root_out, root_size, "%s", root);
    if (arc_mode) *arc_mode = (info.flags & BFE_BUNDLE_FLAG_ARC) != 0;
    return true;
}

static bool bundle_nonempty_regular(const char *path) {
    int mode = bfe_file_mode(path);
    if (mode <= 0 || (mode & 0170000) != 0100000) return false;
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    if (fseek(file, 0, SEEK_END) != 0) { fclose(file); return false; }
    long size = ftell(file);
    fclose(file);
    return size > 0;
}

static bool bundle_run_bsf(const char *bsf, const char *source,
                           const char *out, const char *stop_at) {
    (void)stop_at;
#ifdef _WIN32
    const char *argv[] = {
        bsf, "--elf", "--target", "x86_64-windows-win64",
        source, out, NULL
    };
#else
    const char *argv[] = { bsf, "--elf", source, out, NULL };
#endif
    if (!bfe_exec_wait(bsf, argv)) return false;
    return bundle_nonempty_regular(out);
}

void bfe_export_reset(void) {
    bundle_list_free(&export_list);
    if (export_runtime_temp[0]) {
        bfe_remove_file(export_runtime_temp);
        export_runtime_temp[0] = '\0';
    }
}

bool bfe_export_bundle_begin(void) {
    bfe_export_reset();
    return true;
}

bool bfe_export_bundle_add_file(const char *name, const char *source,
                                unsigned int mode) {
    if (!name || !*name || !source || !*source) return false;
    return bundle_list_add(&export_list, source, name, mode);
}

bool bfe_export_bundle_add_data(const char *name, const char *data,
                                unsigned int mode) {
    if (!name || !*name || !data) return false;
    return bundle_list_add_data(&export_list, name, data, mode);
}

size_t bfe_export_bundle_count(void) {
    return export_list.count;
}

bool bfe_export_self_path(char *out, size_t out_size) {
    if (!out || out_size == 0) return false;
    out[0] = '\0';
    return bundle_self_exe(NULL, out, out_size);
}

bool bfe_export_host_capable(const char *path) {
    if (!path || !*path) return false;
    return bundle_path_has_marker(path);
}

int bfe_export_file_mode(const char *path) {
    if (!path || !*path) return 0;
    return bfe_file_mode(path);
}

bool bfe_export_file_realpath(const char *path, char *out, size_t out_size) {
    if (!path || !*path || !out || out_size == 0) return false;
    return bfe_path_realpath(path, out, out_size);
}

bool bfe_export_build_runtime(const char *bluestone, char *out, size_t out_size) {
    if (!bluestone || !*bluestone || !out || out_size == 0) return false;
#ifdef _WIN32
    const char *suffix = ".exe";
#else
    const char *suffix = ".elf";
#endif
    if (!bfe_make_temp_path("bfe-export-runtime", suffix,
                            export_runtime_temp, sizeof(export_runtime_temp)))
        return false;
    if (!bundle_run_bsf(bluestone, "beal/runtime/runtime_native.beal",
                        export_runtime_temp, NULL)) {
        bfe_remove_file(export_runtime_temp);
        export_runtime_temp[0] = '\0';
        return false;
    }
    snprintf(out, out_size, "%s", export_runtime_temp);
    return true;
}

bool bfe_export_bundle_write(const char *host_path, const char *out_path,
                             bool arc_mode) {
    if (!host_path || !*host_path || !out_path || !*out_path) return false;
    char out_dir[PATH_MAX];
    bfe_path_dirname(out_path, out_dir, sizeof(out_dir), ".");
    if (!bfe_mkdir_p(out_dir, 0755)) {
        fprintf(stderr, "[EXPORT] Could not create output directory: %s\n", out_dir);
        return false;
    }
    size_t host_size = 0;
    char *host_data = (char *)bfe_file_read_all(host_path, &host_size);
    if (!host_data) {
        fprintf(stderr, "[EXPORT] Could not read host executable: %s\n", host_path);
        return false;
    }
    size_t host_copy_size = host_size;
    if (host_size >= BFE_BUNDLE_FOOTER_SIZE &&
        memcmp(host_data + host_size - BFE_BUNDLE_FOOTER_SIZE,
               BFE_BUNDLE_MAGIC, 8) == 0) {
        uint64_t doff = bundle_read_u64(
            (const unsigned char *)host_data + host_size -
            BFE_BUNDLE_FOOTER_SIZE + 16);
        if (doff > 0 && doff < (uint64_t)host_size)
            host_copy_size = (size_t)doff;
    }
    char tmp_out[PATH_MAX];
    snprintf(tmp_out, sizeof(tmp_out), "%s.tmp.%ld", out_path, bfe_process_id());
    FILE *out = fopen(tmp_out, "wb");
    if (!out) {
        fprintf(stderr, "[EXPORT] Could not write output: %s\n", tmp_out);
        free(host_data);
        return false;
    }
    bool write_ok = fwrite(host_data, 1, host_copy_size, out) == host_copy_size;
    free(host_data);
    uint64_t data_offset = write_ok ? (uint64_t)ftell(out) : 0;
    unsigned char *table = NULL;
    size_t table_size = 0, table_cap = 0;
    for (size_t i = 0; i < export_list.count && write_ok; i++) {
        BundleEntry *e = &export_list.items[i];
        char *data = NULL;
        size_t size = 0;
        bool free_data = false;
        if (e->data) {
            data = e->data;
            size = e->data_size;
        } else {
            if (!e->source) { write_ok = false; break; }
            data = (char *)bfe_file_read_all(e->source, &size);
            if (!data) {
                fprintf(stderr, "[EXPORT] Could not read bundled file: %s\n",
                        e->source);
                write_ok = false;
                break;
            }
            free_data = true;
        }
        uint64_t offset = (uint64_t)ftell(out);
        if (fwrite(data, 1, size, out) != size) write_ok = false;
        if (free_data) free(data);
        size_t name_len = strlen(e->name);
        size_t need = table_size + BFE_BUNDLE_ENTRY_HEADER + name_len;
        if (need > table_cap) {
            size_t next = table_cap ? table_cap * 2 : 4096;
            while (next < need) next *= 2;
            unsigned char *nt = realloc(table, next);
            if (!nt) { write_ok = false; break; }
            table = nt;
            table_cap = next;
        }
        unsigned char *tp = table + table_size;
        bundle_write_u32(tp, (uint32_t)name_len);
        bundle_write_u32(tp + 4, e->mode);
        bundle_write_u64(tp + 8, offset);
        bundle_write_u64(tp + 16, (uint64_t)size);
        memcpy(tp + BFE_BUNDLE_ENTRY_HEADER, e->name, name_len);
        table_size = need;
    }
    uint64_t table_offset = write_ok ? (uint64_t)ftell(out) : 0;
    if (write_ok && table_size && fwrite(table, 1, table_size, out) != table_size)
        write_ok = false;
    free(table);
    unsigned char footer[BFE_BUNDLE_FOOTER_SIZE];
    memset(footer, 0, sizeof(footer));
    memcpy(footer, BFE_BUNDLE_MAGIC, 8);
    bundle_write_u32(footer + 8, BFE_BUNDLE_VERSION);
    bundle_write_u32(footer + 12, arc_mode ? BFE_BUNDLE_FLAG_ARC : 0u);
    bundle_write_u64(footer + 16, data_offset);
    bundle_write_u64(footer + 24, table_offset);
    bundle_write_u64(footer + 32, (uint64_t)table_size);
    if (write_ok && fwrite(footer, 1, sizeof(footer), out) != sizeof(footer))
        write_ok = false;
    if (fclose(out) != 0) write_ok = false;
    if (!write_ok) {
        bfe_remove_file(tmp_out);
        fprintf(stderr, "[EXPORT] Failed while writing %s\n", out_path);
        return false;
    }
#ifndef _WIN32
    chmod(tmp_out, 0755);
#endif
    if (!bfe_rename_replace(tmp_out, out_path)) {
        bfe_remove_file(tmp_out);
        fprintf(stderr, "[EXPORT] Could not finalize %s: %s\n",
                out_path, strerror(errno));
        return false;
    }
    return true;
}
