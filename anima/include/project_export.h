#pragma once
#ifndef PROJECT_EXPORT_H
#define PROJECT_EXPORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Embedded bundle container reader/writer and export primitives.
 *
 * The bundle is appended after a host ELF image (uncompressed, inspectable)
 * and contains the Blue Stone Forge runtime image, BEAL engine sources and the
 * project folder. Export policy lives in BEAL
 * (`beal/runtime/export_native.beal`); C provides the binary format,
 * probe/extract/list helpers and low-level POSIX/process primitives.
 */

typedef struct {
    char self_path[4096];
    uint32_t flags;
    uint64_t data_offset;
    uint64_t table_offset;
    uint64_t table_size;
    uint64_t file_size;
} BfeBundleInfo;

#define BFE_BUNDLE_FLAG_ARC 1u

/* Host marker embedded in bundle-aware engine executables. */
#define BFE_BUNDLE_HOST_MARKER "BFE_BUNDLE_HOST_V2"

bool bfe_bundle_probe(const char *argv0, BfeBundleInfo *info);
int bfe_bundle_list(const char *argv0);
int bfe_bundle_extract(const char *argv0, const char *destination);
/* Extract the embedded bundle (if present) and return its root directory.
 * Returns false if no bundle is embedded; sets *had_bundle accordingly. */
bool bfe_bundle_prepare(const char *argv0, char *root_out, size_t root_size,
                        bool *arc_mode, bool *had_bundle);

/* Low-level export primitives used by the BEAL export policy module. */
void bfe_export_reset(void);
bool bfe_export_bundle_begin(void);
bool bfe_export_bundle_add_file(const char *name, const char *source, unsigned int mode);
bool bfe_export_bundle_add_data(const char *name, const char *data, unsigned int mode);
size_t bfe_export_bundle_count(void);
bool bfe_export_bundle_write(const char *host_path, const char *out_path, bool arc_mode);
bool bfe_export_self_path(char *out, size_t out_size);
bool bfe_export_host_capable(const char *path);
int bfe_export_file_mode(const char *path);
bool bfe_export_file_realpath(const char *path, char *out, size_t out_size);
bool bfe_export_build_runtime(const char *bluestone, char *out, size_t out_size);

#endif
