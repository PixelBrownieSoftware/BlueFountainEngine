#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#ifndef _WIN32
#include <unistd.h>
#endif

#include "platform_compat.h"
#include "native_runtime_host.h"
#include "project_export.h"

#ifdef BFE_HAVE_SDL3
#include <SDL3/SDL_main.h>
#endif

#ifdef _WIN32
#ifdef PATH_MAX
#undef PATH_MAX
#endif
#define PATH_MAX BFE_PATH_MAX
#elif !defined(PATH_MAX)
#define PATH_MAX BFE_PATH_MAX
#endif

/* MAIN.C - BlueFountainEngine entry point.
 *
 * All game/runtime behavior lives in BEAL and executes inside the embedded
 * Blue Stone Forge native runtime image. The C host owns only CLI parsing,
 * platform/engine services and the native-runtime bridge. */

static bool parse_u32(const char *text, uint32_t *value) {
    if (!text || !*text || !value) return false;
    for (const char *p = text; *p; p++)
        if (*p < '0' || *p > '9') return false;
    errno = 0;
    char *end = NULL;
    unsigned long number = strtoul(text, &end, 10);
    if (errno == ERANGE || !end || *end || number > UINT32_MAX) return false;
    *value = (uint32_t)number;
    return true;
}

int main(int argc, char *argv[]) {
    const char *game_file = "examples/launcher.beal";
    bool headless = false, headless_explicit = false;
    bool cli_mode = false, file_given = false, headless_options = false;
    bool ticks_given = false, duration_given = false;
    bool build_mode = false, bundle_list = false;
    const char *project_arg = NULL;
    const char *build_output = NULL, *build_mode_arg = NULL;
    const char *build_host = NULL, *build_runtime = NULL, *build_bsf = NULL;
    const char *bundle_extract_dest = NULL;
    uint32_t ticks = 1, seed = 1, step_us = 16667, duration_us = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--headless") == 0) {
            headless = true;
            headless_explicit = true;
        } else if (strcmp(argv[i], "--cli") == 0 || strcmp(argv[i], "--arc") == 0) {
            cli_mode = true;
        } else if (strcmp(argv[i], "--build") == 0 || strcmp(argv[i], "--export") == 0) {
            build_mode = true;
        } else if (strcmp(argv[i], "--mode") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "[GAME] --mode expects windowed or arc\n");
                return 1;
            }
            build_mode_arg = argv[++i];
        } else if (strcmp(argv[i], "--output") == 0 || strcmp(argv[i], "-o") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "[GAME] --output expects a file or directory path\n");
                return 1;
            }
            build_output = argv[++i];
        } else if (strcmp(argv[i], "--host") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "[GAME] --host expects a host executable path\n");
                return 1;
            }
            build_host = argv[++i];
        } else if (strcmp(argv[i], "--runtime-image") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "[GAME] --runtime-image expects an ELF path\n");
                return 1;
            }
            build_runtime = argv[++i];
        } else if (strcmp(argv[i], "--bsf") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "[GAME] --bsf expects a Blue Stone Forge compiler path\n");
                return 1;
            }
            build_bsf = argv[++i];
        } else if (strcmp(argv[i], "--bundle-list") == 0) {
            bundle_list = true;
        } else if (strcmp(argv[i], "--bundle-extract") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "[GAME] --bundle-extract expects a destination directory\n");
                return 1;
            }
            bundle_extract_dest = argv[++i];
        } else if (strcmp(argv[i], "--ticks") == 0 || strcmp(argv[i], "--seed") == 0 ||
                   strcmp(argv[i], "--step-us") == 0 || strcmp(argv[i], "--duration-us") == 0) {
            bool is_ticks = strcmp(argv[i], "--ticks") == 0;
            bool is_step = strcmp(argv[i], "--step-us") == 0;
            bool is_duration = strcmp(argv[i], "--duration-us") == 0;
            uint32_t *target = is_ticks ? &ticks : is_step ? &step_us :
                               is_duration ? &duration_us : &seed;
            if (i + 1 >= argc || !parse_u32(argv[++i], target)) {
                fprintf(stderr, "[GAME] Tick, seed, step and duration values must be unsigned 32-bit integers\n");
                return 1;
            }
            if (is_ticks) ticks_given = true;
            if (is_duration) duration_given = true;
            headless_options = true;
        } else if (strcmp(argv[i], "--native-runtime") == 0) {
            /* Accepted for compatibility; the native runtime is the only path. */
        } else if (strcmp(argv[i], "--project") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "[GAME] --project expects a project folder or manifest.beal path\n");
                return 1;
            }
            project_arg = argv[++i];
        } else if (argv[i][0] != '-' && !file_given) {
            game_file = argv[i];
            file_given = true;
        } else {
            fprintf(stderr, "Usage: %s [--headless [--ticks N | --duration-us N] [--step-us N] [--seed N]] [--cli|--arc] [--project DIR|manifest.beal] [file.beal]\n"
                            "       %s --build --project DIR|manifest.beal|file.beal [--mode windowed|arc] [--output FILE|DIR]\n"
                            "       %s --bundle-list | --bundle-extract DIR\n",
                    argv[0], argv[0], argv[0]);
            return 1;
        }
    }
    if (bundle_list) return bfe_bundle_list(argv[0]);
    if (bundle_extract_dest) return bfe_bundle_extract(argv[0], bundle_extract_dest);
    if (build_mode) {
        if (!native_runtime_supported()) {
            fprintf(stderr, "[NATIVE] Native runtime host is not available on this platform\n");
            return 1;
        }
        const char *project = project_arg ? project_arg : (file_given ? game_file : NULL);
        bfe_env_set("BFE_NATIVE_EXPORT", "1");
        bfe_env_set("BFE_NATIVE_EXPORT_PROJECT", project ? project : "");
        bfe_env_set("BFE_NATIVE_EXPORT_MODE", build_mode_arg ? build_mode_arg : "");
        bfe_env_set("BFE_NATIVE_EXPORT_DEFAULT_ARC", cli_mode ? "1" : "0");
        bfe_env_set("BFE_NATIVE_EXPORT_OUTPUT", build_output ? build_output : "");
        bfe_env_set("BFE_NATIVE_EXPORT_HOST", build_host ? build_host : "");
        bfe_env_set("BFE_NATIVE_EXPORT_RUNTIME", build_runtime ? build_runtime : "");
        bfe_env_set("BFE_NATIVE_EXPORT_BSF", build_bsf ? build_bsf : "");
        return native_runtime_host_run("beal/runtime/export_native.beal", argv[0]) ? 0 : 1;
    }
    char bundle_root[PATH_MAX];
    char resolved_project_arg[PATH_MAX], resolved_game_file[PATH_MAX];
    BfeBundleInfo bundle_info;
    bool embedded_bundle = bfe_bundle_probe(argv[0], &bundle_info);
    if (embedded_bundle) {
        if (project_arg) {
            if (bfe_path_realpath(project_arg, resolved_project_arg,
                                  sizeof(resolved_project_arg)))
                project_arg = resolved_project_arg;
            else
                fprintf(stderr, "[BUNDLE] Warning: explicit project path not found before chdir: %s\n", project_arg);
        }
        if (file_given) {
            if (bfe_path_realpath(game_file, resolved_game_file,
                                  sizeof(resolved_game_file)))
                game_file = resolved_game_file;
        }
        bool prepared = false;
        bool bundle_arc = false;
        bool had_bundle = false;
        prepared = bfe_bundle_prepare(argv[0], bundle_root, sizeof(bundle_root),
                                      &bundle_arc, &had_bundle);
        if (!prepared) {
            fprintf(stderr, "[BUNDLE] Could not unpack embedded project bundle\n");
            return 1;
        }
        if (!bfe_chdir(bundle_root)) {
            fprintf(stderr, "[BUNDLE] Could not enter extracted bundle directory: %s\n", bundle_root);
            return 1;
        }
        if (!project_arg) {
            project_arg = "project/manifest.beal";
            if (!file_given) game_file = "project/manifest.beal";
        } else if (!file_given) {
            game_file = project_arg;
        }
        char runtime_path[PATH_MAX + 64];
        snprintf(runtime_path, sizeof(runtime_path),
                 "%s/runtime/bluestone-runtime-native", bundle_root);
        bfe_env_set("BFE_NATIVE_RUNTIME", runtime_path);
        if (bundle_arc && !headless_explicit) cli_mode = true;
    }
    if (!headless && headless_options) {
        fprintf(stderr, "[GAME] Simulation options require --headless\n");
        return 1;
    }
    if (cli_mode && (headless || headless_options)) {
        fprintf(stderr, "[GAME] --cli/--arc cannot be combined with --headless or simulation options\n");
        return 1;
    }

    const char *project_spec = NULL;
    char resolved_project[PATH_MAX];
    if (project_arg) {
        project_spec = project_arg;
        if (bfe_path_realpath(project_arg, resolved_project,
                              sizeof(resolved_project)))
            project_spec = resolved_project;
        if (!file_given) game_file = project_spec;
    }
    if (headless && (step_us == 0 || step_us > 1000000)) {
        fprintf(stderr, "[GAME] --step-us must be between 1 and 1000000\n");
        return 1;
    }
    if (duration_given) {
        if (ticks_given || duration_us % step_us != 0) {
            fprintf(stderr, "[GAME] --duration-us requires whole steps and cannot be combined with --ticks\n");
            return 1;
        }
        ticks = duration_us / step_us;
    }

    if (!native_runtime_supported()) {
        fprintf(stderr, "[NATIVE] Native runtime host is not available on this platform\n");
        return 1;
    }
    char envbuf[64];
    bfe_env_set("BFE_NATIVE_HEADLESS", headless ? "1" : "0");
    bfe_env_set("BFE_NATIVE_CLI", cli_mode ? "1" : "0");
    bfe_env_set("BFE_NATIVE_COMPILE", headless ? "1" : "0");
    snprintf(envbuf, sizeof(envbuf), "%u", ticks); bfe_env_set("BFE_NATIVE_TICKS", envbuf);
    snprintf(envbuf, sizeof(envbuf), "%u", step_us); bfe_env_set("BFE_NATIVE_STEP_US", envbuf);
    snprintf(envbuf, sizeof(envbuf), "%u", seed); bfe_env_set("BFE_NATIVE_SEED", envbuf);
    if (project_spec)
        bfe_env_set("BFE_NATIVE_PROJECT_MANIFEST", project_spec);
    else
        bfe_env_unset("BFE_NATIVE_PROJECT_MANIFEST");
    FILE *banner_out = cli_mode ? stderr : stdout;
    fprintf(banner_out, "[GAME] BlueFountainEngine v0.5.0 (%s BEAL runtime)\n",
            cli_mode ? "ARC console" : headless ? "native headless" : "native");
    fprintf(banner_out, "[GAME] Game file: %s\n\n", game_file);
    fflush(banner_out);
    bool ok = native_runtime_host_run(game_file, argv[0]);
    return ok ? 0 : 1;
}
