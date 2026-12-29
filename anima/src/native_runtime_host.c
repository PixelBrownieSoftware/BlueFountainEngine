#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include "native_runtime_host.h"
#include "platform_compat.h"
#include <stdio.h>

#if (defined(__linux__) && (defined(__x86_64__) || defined(__aarch64__))) || \
    (defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__)))
#include "game_context.h"
#include "platform_module.h"
#include "input_manager.h"
#include "renderer_2d.h"
#include "vector_raster.h"
#include "renderer_3d.h"
#include "sound.h"
#include "vessel.h"
#include "user_data.h"
#include "monocypher.h"
#include "project_export.h"
#include "file_util.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef BFE_HAVE_SDL3
#include <SDL3/SDL.h>
#endif

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#include <process.h>
#else
#include <dirent.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <unistd.h>
#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif
#endif

#ifdef _WIN32
#ifdef PATH_MAX
#undef PATH_MAX
#endif
#define PATH_MAX BFE_PATH_MAX
#elif !defined(PATH_MAX)
#define PATH_MAX BFE_PATH_MAX
#endif

enum {
    NH_OP_RUNNING = 1, NH_OP_REQUEST_QUIT = 2, NH_OP_POLL_EVENTS = 3,
    NH_OP_WAIT_EVENTS = 4, NH_OP_PLATFORM_NAME = 8, NH_OP_RENDER_AVAILABLE = 9,
    NH_OP_RENDER_FRAME_BEGIN = 10, NH_OP_RENDER_MODULES = 11,
    NH_OP_RENDER_FRAME_END = 12, NH_OP_DISPLAY_WIDTH = 13,
    NH_OP_DISPLAY_HEIGHT = 14, NH_OP_DISPLAY_SET_SIZE = 15,
    NH_OP_DRAW_CLEAR = 16, NH_OP_DRAW_RECT = 17, NH_OP_DRAW_LINE = 18,
    NH_OP_DRAW_TEXT = 19, NH_OP_DRAW_PUSH_CLIP = 20, NH_OP_DRAW_POP_CLIP = 21,
    NH_OP_DRAW_PUSH_TRANSFORM = 22, NH_OP_DRAW_POP_TRANSFORM = 23,
    NH_OP_MEASURE_WIDTH = 24, NH_OP_MEASURE_HEIGHT = 25,
    NH_OP_RENDERER_MOUSE_X = 26, NH_OP_RENDERER_MOUSE_Y = 27,
    NH_OP_MOUSE_X = 28, NH_OP_MOUSE_Y = 29, NH_OP_MOUSE_WHEEL_Y = 30,
    NH_OP_KEY_HELD = 31, NH_OP_KEY_PRESSED = 32, NH_OP_KEY_RELEASED = 33,
    NH_OP_KEY_REPEATED = 34, NH_OP_MOUSE_BUTTON_HELD = 35,
    NH_OP_MOUSE_BUTTON_PRESSED = 36, NH_OP_MOUSE_BUTTON_RELEASED = 37,
    NH_OP_INPUT_EVENTS_BEGIN = 38, NH_OP_INPUT_EVENT_TYPE = 39,
    NH_OP_INPUT_EVENT_A = 40, NH_OP_INPUT_EVENT_B = 41,
    NH_OP_INPUT_EVENT_C = 42, NH_OP_INPUT_EVENT_TEXT = 43,
    NH_OP_INPUT_TEXT = 44, NH_OP_INPUT_TEXT_MODE = 45,
    NH_OP_CLIPBOARD_GET = 46, NH_OP_CLIPBOARD_SET = 47,
    NH_OP_DISPLAY_CURSOR = 48, NH_OP_LOAD_TEXTURE = 49, NH_OP_FREE_TEXTURE = 50,
    NH_OP_DRAW_TEXTURE = 51, NH_OP_DRAW_TEXTURE_REGION = 52,
    NH_OP_GRADIENT_ATLAS = 53, NH_OP_IMAGE_WIDTH = 54, NH_OP_IMAGE_HEIGHT = 55,
    NH_OP_IMAGE_PIXEL_R = 56, NH_OP_IMAGE_PIXEL_G = 57,
    NH_OP_IMAGE_PIXEL_B = 58, NH_OP_IMAGE_PIXEL_A = 59,
    NH_OP_PLATFORM_INIT = 60, NH_OP_PALETTE_CLEAR = 61,
    NH_OP_PALETTE_ADD = 62, NH_OP_LOAD_PALETTE_TEXTURE = 63,
    NH_OP_VESSEL_CONFIGURE = 64, NH_OP_VESSEL_SAVE = 65,
    NH_OP_VESSEL_LOAD = 66, NH_OP_VESSEL_LOAD_DATA = 67,
    NH_OP_VESSEL_PATH = 68, NH_OP_VESSEL_DIRECTORY = 69,
    NH_OP_FILE_APPEND = 70,
    NH_OP_USER_DATA_BASE = 72, NH_OP_LOAD_MODULE = 73,
    NH_OP_GAMEPAD_CONNECTED = 74, NH_OP_GAMEPAD_BUTTON_HELD = 75,
    NH_OP_GAMEPAD_BUTTON_PRESSED = 76, NH_OP_GAMEPAD_BUTTON_RELEASED = 77,
    NH_OP_GAMEPAD_AXIS = 78, NH_OP_GAMEPAD_AXIS_PREVIOUS = 79,
    NH_OP_MATH_SIN = 83,
    NH_OP_MATH_COS = 84, NH_OP_MATH_TAN = 85, NH_OP_MATH_ATAN2 = 86,
    NH_OP_MATH_POW = 87, NH_OP_CONSOLE_WRITE = 88,
    NH_OP_CONSOLE_READ_LINE = 89, NH_OP_INPUT_OVERFLOWS = 90,
    NH_OP_FILE_MTIME = 91, NH_OP_RENDERER_LOAD_VECTOR = 92,
    NH_OP_FILE_MODE = 93, NH_OP_FILE_REALPATH = 94,
    NH_OP_EXPORT_DIR_OPEN = 95, NH_OP_EXPORT_DIR_NAME = 96,
    NH_OP_BUNDLE_HOST_CAPABLE = 97,
    NH_OP_SOUND_AVAILABLE = 120,
    NH_OP_SOUND_INIT = 121, NH_OP_SOUND_SHUTDOWN = 122,
    NH_OP_SOUND_LOAD = 123, NH_OP_SOUND_FREE = 124,
    NH_OP_SOUND_PLAY = 125, NH_OP_SOUND_PLAY_VOICE = 126,
    NH_OP_SOUND_VOICE_STOP = 127, NH_OP_SOUND_VOICE_PAUSE = 128,
    NH_OP_SOUND_VOICE_ACTIVE = 129, NH_OP_SOUND_VOICE_VOLUME = 130,
    NH_OP_SOUND_VOICE_PITCH = 131, NH_OP_SOUND_VOICE_PAN = 132,
    NH_OP_SOUND_VOICE_POSITION = 133, NH_OP_SOUND_VOICE_SPATIAL = 134,
    NH_OP_SOUND_VOICE_FADE = 135, NH_OP_SOUND_ACTIVE_VOICES = 136,
    NH_OP_SOUND_SET_LISTENER = 137, NH_OP_SOUND_STOP = 138,
    NH_OP_SOUND_STOP_ALL = 139, NH_OP_SOUND_SAMPLE_RATE = 140,
    NH_OP_SOUND_SET_MASTER_VOLUME = 141, NH_OP_SOUND_MASTER_VOLUME = 142,
    NH_OP_SOUND_SET_CHANNEL_VOLUME = 143, NH_OP_SOUND_CHANNEL_VOLUME = 144,
    NH_OP_SOUND_SET_HANDLE_CHANNEL = 145, NH_OP_SOUND_GET_HANDLE_CHANNEL = 146,
    NH_OP_DRAW_TEXT_OUTLINED = 220,
    NH_OP_BATCH_BEGIN = 222, NH_OP_BATCH_RECT = 223, NH_OP_BATCH_LINE = 224,
    NH_OP_BATCH_TEXT = 225, NH_OP_BATCH_TEXTURE = 226,
    NH_OP_BATCH_TEXTURE_REGION = 227, NH_OP_BATCH_FLUSH = 228,
    NH_OP_RENDERER_INIT = 147, NH_OP_RENDERER_SHUTDOWN = 148,
    NH_OP_RENDERER_BEGIN_FRAME = 149, NH_OP_RENDERER_END_FRAME = 150,
    NH_OP_RENDERER_PRESENT = 151, NH_OP_RENDERER_SET_FONT = 152,
    NH_OP_RENDERER_PUSH_DEFAULT_FONT = 153, NH_OP_RENDERER_POP_FONT = 154,
    NH_OP_RENDERER_WINDOW_MODE = 155, NH_OP_RENDERER_SET_WINDOW_MODE = 156,
    NH_OP_RENDERER_SET_VSYNC = 157, NH_OP_RENDERER_VSYNC = 158,
    NH_OP_RENDERER_CENTER_WINDOW = 159,
    NH_OP_R3D_STAGE_RESET = 160, NH_OP_R3D_STAGE_APPEND16 = 161,
    NH_OP_R3D_CREATE_MESH = 162, NH_OP_R3D_DRAW_MODEL_BATCH = 163,
    NH_OP_R3D_DRAW_MODEL_BATCH_OFFSET = 164,
    NH_OP_R3D_VISIBILITY_STAT = 165,
    NH_OP_R3D_DRAW_MODEL_TEXTURED_BATCH = 167,
    NH_OP_R3D_SET_SHADER_UNIFORM = 169, NH_OP_R3D_LOAD_MODEL = 170,
    NH_OP_R3D_FREE_MODEL = 171, NH_OP_R3D_SET_VIEWPORT = 172,
    NH_OP_R3D_BEGIN = 173, NH_OP_R3D_SET_LIGHT = 174,
    NH_OP_R3D_SET_AMBIENT = 175, NH_OP_R3D_DRAW_MODEL = 176,
    NH_OP_R3D_DRAW_MODEL_TEXTURED = 177, NH_OP_R3D_LOAD_TEXTURE = 180,
    NH_OP_R3D_FREE_TEXTURE = 181, NH_OP_R3D_SET_SHADER_MODE = 182,
    NH_OP_R3D_LOAD_SHADER = 183, NH_OP_R3D_RELOAD_SHADERS = 184,
    NH_OP_R3D_SHADER_LOADED = 185, NH_OP_R3D_SET_SHADER_INVERT = 186,
    NH_OP_R3D_SET_SHADER_SCROLL = 187, NH_OP_R3D_SET_SKY = 188,
    NH_OP_R3D_CLEAR_SKY = 189, NH_OP_R3D_SET_FOG = 190,
    NH_OP_R3D_CLEAR_FOG = 191, NH_OP_R3D_SET_DRAW_DISTANCE = 192,
    NH_OP_R3D_SET_SHADOWS = 193, NH_OP_R3D_SET_SHADOW_RANGE = 194,
    NH_OP_R3D_SET_IGNORE_UNLIT = 195, NH_OP_R3D_SET_CLEAR = 196,
    NH_OP_R3D_SET_MODEL_ANIMATION_INDEX = 197, NH_OP_R3D_END = 198,
    NH_OP_R3D_SET_CUSTOM_SHADER = 199,
    NH_OP_R3D_SET_OCCLUSION_CULLING = 200,
    NH_OP_R3D_SET_OCCLUSION_CHUNK_SIZE = 201,
    NH_OP_R3D_SET_OCCLUSION_QUERY_CAP = 202,
    NH_OP_R3D_BATCH_CACHE_CREATE = 206,
    NH_OP_R3D_BATCH_CACHE_UPDATE = 207,
    NH_OP_R3D_BATCH_CACHE_DRAW = 208,
    NH_OP_R3D_BATCH_CACHE_FREE = 209,
    NH_OP_R3D_SET_BUILTIN_SHADER_SOURCE = 249,
    NH_OP_TOUCH_COUNT = 250, NH_OP_TOUCH_ACTIVE = 251,
    NH_OP_TOUCH_X = 252, NH_OP_TOUCH_Y = 253,
    NH_OP_TOUCH_PRESSURE = 254, NH_OP_SLEEP_US = 255,
    NH_OP_PUMP_EVENTS = 256,
    NH_OP_VESSEL_EXISTS = 218, NH_OP_VESSEL_DELETE = 219,
    NH_OP_USABLE_RECT_X = 210, NH_OP_USABLE_RECT_Y = 211,
    NH_OP_USABLE_RECT_W = 212, NH_OP_USABLE_RECT_H = 213,
    NH_OP_MODEL_BOUND = 214, NH_OP_MODEL_ANIM_COUNT = 215,
    NH_OP_MODEL_ANIM_NAME = 216, NH_OP_MODEL_ANIM_DURATION = 217,
    NH_OP_RESET_FONT = 221,
    NH_OP_PROFILE_OPEN = 230, NH_OP_PROFILE_APPEND = 231,
    NH_OP_PROFILE_APPEND_MAP = 232, NH_OP_PROFILE_CLOSE = 233,
    NH_OP_EXPORT_SELF_PATH = 240, NH_OP_EXPORT_RUNTIME_PATH = 241,
    NH_OP_EXPORT_BUNDLE_BEGIN = 242, NH_OP_EXPORT_BUNDLE_ADD_FILE = 243,
    NH_OP_EXPORT_BUNDLE_ADD_DATA = 244, NH_OP_EXPORT_BUNDLE_WRITE = 245,
    NH_OP_EXPORT_BUILD_RUNTIME = 246, NH_OP_EXPORT_BUNDLE_COUNT = 247,
    NH_OP_EXPORT_WINDOWED_SELF = 248,
    NH_OP_NOW_US = 203, NH_OP_STDERR = 204, NH_OP_STDOUT = 205,
    NH_OP_MOUSE_DELTA_X = 257, NH_OP_MOUSE_DELTA_Y = 258,
    NH_OP_MOUSE_CLEAR_DELTA = 259, NH_OP_MOUSE_CAPTURE = 260,
    NH_OP_R3D_BATCH_CACHE_DRAW_OFFSET = 261,
    NH_OP_DRAW_TRIANGLE = 262,
    NH_OP_R3D_DRAW_PLAN_CREATE = 263,
    NH_OP_R3D_DRAW_PLAN_DRAW = 264,
    NH_OP_R3D_DRAW_PLAN_FREE = 265,
    NH_OP_R3D_SET_MODEL_ANIMATION_NAME = 266,
    NH_OP_R3D_BATCH_CACHE_OPAQUE = 267
};

#define NH_OP_EXIT_OK 100
#define NH_OP_EXIT_FAIL 101
#define NH_STRING_BUFFER_SIZE 65536
#define NH_MAGIC1 UINT64_C(0x5245464e41544956)
#define NH_MAGIC2 (~NH_MAGIC1)

typedef struct { uint64_t host_call, argc, argv, envp; } NativeRuntimeBoot;
typedef struct { uint64_t ptr, len; } NativeHostString;

typedef struct {
    GameContext *ctx;
    Renderer2D *renderer;
    Renderer3D *renderer3d;
    bool headless;
    bool modules_loaded;
    bool running;
    int exit_status;
    jmp_buf exit_env;
    InputEvent events[INPUT_EVENT_CAPACITY];
    uint32_t event_count;
    char string_buffer[NH_STRING_BUFFER_SIZE];
    NativeHostString string_result;
    char vessel_load_buffer[NH_STRING_BUFFER_SIZE];
    int usable[4];
    float bounds[6];
    float palette_from[64][3], palette_to[64][3];
    unsigned palette_count;
    uint8_t pixel[4];
    float *stage;
    size_t stage_count;
    size_t stage_capacity;
    char runtime_image_path[PATH_MAX];
    char **export_dir_names;
    size_t export_dir_count;
} NativeRuntimeHost;

static NativeRuntimeHost *g_host = NULL;

#if defined(_WIN32)
/* Windows x64 ABI: rcx=boot, rdx=magic1, r8=magic2. The Blue Stone Forge
 * Windows runtime entry checks these magic values and adopts the supplied
 * host callback, argv and environment; the normal PE entry path is used for
 * standalone runtime-image launches. */
typedef long (*BfeNativeEntryWin)(NativeRuntimeBoot *boot,
                                  uint64_t magic1, uint64_t magic2);
static long bfe_native_call(void *entry, NativeRuntimeBoot *boot) {
    return ((BfeNativeEntryWin)entry)(boot, NH_MAGIC1, NH_MAGIC2);
}
#else
extern long bfe_native_call(void *entry, NativeRuntimeBoot *boot);
#if defined(__x86_64__)
__asm__(
    ".text\n"
    ".globl bfe_native_call\n"
    ".type bfe_native_call,@function\n"
    "bfe_native_call:\n"
    "push %rbp\n"
    "push %rbx\n"
    "push %r12\n"
    "push %r13\n"
    "push %r14\n"
    "push %r15\n"
    "mov %rdi, %rax\n"
    "mov %rsi, %rdi\n"
    "movabs $0x5245464e41544956, %r10\n"
    "movabs $0xadbab9b1beabb6a9, %r11\n"
    "call *%rax\n"
    "pop %r15\n"
    "pop %r14\n"
    "pop %r13\n"
    "pop %r12\n"
    "pop %rbx\n"
    "pop %rbp\n"
    "ret\n"
    ".size bfe_native_call, .-bfe_native_call\n");
#elif defined(__aarch64__)
/* AArch64 AAPCS64 native-host bridge: x0=boot, x10/x11=magic values, matching
 * the BSF AArch64 runtime entry handshake. The host callback itself keeps the
 * normal AArch64 C ABI (op in x0, args in x1, arg count in x2). */
__asm__(
    ".text\n"
    ".globl bfe_native_call\n"
    ".type bfe_native_call, %function\n"
    "bfe_native_call:\n"
    "stp x29, x30, [sp, #-16]!\n"
    "mov x29, sp\n"
    "stp x19, x20, [sp, #-16]!\n"
    "stp x21, x22, [sp, #-16]!\n"
    "stp x23, x24, [sp, #-16]!\n"
    "stp x25, x26, [sp, #-16]!\n"
    "stp x27, x28, [sp, #-16]!\n"
    "mov x9, x0\n"
    "mov x0, x1\n"
    "movz x10, #0x4956\n"
    "movk x10, #0x4154, lsl #16\n"
    "movk x10, #0x464e, lsl #32\n"
    "movk x10, #0x5245, lsl #48\n"
    "movz x11, #0xb6a9\n"
    "movk x11, #0xbeab, lsl #16\n"
    "movk x11, #0xb9b1, lsl #32\n"
    "movk x11, #0xadba, lsl #48\n"
    "blr x9\n"
    "ldp x27, x28, [sp], #16\n"
    "ldp x25, x26, [sp], #16\n"
    "ldp x23, x24, [sp], #16\n"
    "ldp x21, x22, [sp], #16\n"
    "ldp x19, x20, [sp], #16\n"
    "ldp x29, x30, [sp], #16\n"
    "ret\n"
    ".size bfe_native_call, .-bfe_native_call\n");
#endif
#endif

static uint64_t nh_double_bits(double value) { uint64_t bits; memcpy(&bits, &value, 8); return bits; }
static double nh_arg_double(const uint64_t *args, uint64_t argc, uint64_t i) {
    if (i >= argc) return 0.0;
    double value; memcpy(&value, &args[i], 8); return value;
}
static int nh_arg_int(const uint64_t *args, uint64_t argc, uint64_t i) {
    return (int)nh_arg_double(args, argc, i);
}
static bool nh_arg_bool(const uint64_t *args, uint64_t argc, uint64_t i) {
    return nh_arg_double(args, argc, i) != 0.0;
}
static const char *nh_arg_string(const uint64_t *args, uint64_t argc, uint64_t i) {
    if (i >= argc) return "";
    return (const char *)(uintptr_t)args[i];
}
static uint64_t nh_set_string(const char *text, size_t len) {
    NativeRuntimeHost *h = g_host;
    if (!h || !text) return 0;
    if (len >= sizeof(h->string_buffer)) len = sizeof(h->string_buffer) - 1;
    if (len && text != h->string_buffer) memmove(h->string_buffer, text, len);
    h->string_buffer[len] = '\0';
    h->string_result.ptr = (uint64_t)(uintptr_t)h->string_buffer;
    h->string_result.len = len;
    return (uint64_t)(uintptr_t)&h->string_result;
}
static uint64_t nh_set_string_cstr(const char *text) {
    return text ? nh_set_string(text, strlen(text)) : 0;
}

/* ---- native performance log sink (policy/formatting lives in BEAL) ---- */
typedef struct {
    FILE *file;
    FILE *project_map;
    bool active;
    char log_path[PATH_MAX];
    char map_path[PATH_MAX];
    char session[128];
} NativeProfileSink;

static NativeProfileSink nh_profile_sink;

static void nh_profile_close_files(void) {
    if (nh_profile_sink.file) fclose(nh_profile_sink.file);
    if (nh_profile_sink.project_map) fclose(nh_profile_sink.project_map);
    nh_profile_sink.file = NULL;
    nh_profile_sink.project_map = NULL;
    nh_profile_sink.active = false;
}

static void nh_exit_with_status(NativeRuntimeHost *h, int status) {
    if (h) h->exit_status = status;
#ifdef _WIN32
    /* Do not longjmp through the mapped runtime image: Windows unwind walks
     * the stack and the freestanding image has no SEH unwind metadata. */
    fflush(stdout);
    fflush(stderr);
    nh_profile_close_files();
    ExitProcess((UINT)(status == 0 ? 0 : 1));
#else
    longjmp(h->exit_env, 1);
#endif
}

static const char *nh_profile_open_main(const char *path) {
    nh_profile_close_files();
    memset(&nh_profile_sink, 0, sizeof(nh_profile_sink));
    if (!path || !*path || strlen(path) >= sizeof(nh_profile_sink.log_path)) {
        fprintf(stderr, "[PROFILE] Cannot open log '%s': invalid path\n",
                path ? path : "");
        return NULL;
    }
    snprintf(nh_profile_sink.log_path, sizeof(nh_profile_sink.log_path), "%s", path);
    nh_profile_sink.file = fopen(path, "a");
    if (!nh_profile_sink.file) {
        fprintf(stderr, "[PROFILE] Cannot open log '%s': %s\n", path, strerror(errno));
        return NULL;
    }
    struct timespec wall;
#ifdef _WIN32
    {
        FILETIME file_time;
        GetSystemTimeAsFileTime(&file_time);
        uint64_t ticks = ((uint64_t)file_time.dwHighDateTime << 32) |
                         (uint64_t)file_time.dwLowDateTime;
        wall.tv_sec = (time_t)(ticks / 10000000ULL - 11644473600ULL);
        wall.tv_nsec = (long)((ticks % 10000000ULL) * 100ULL);
    }
#else
    if (clock_gettime(CLOCK_REALTIME, &wall) != 0) {
        fprintf(stderr, "[PROFILE] Cannot identify profiling session: %s\n",
                strerror(errno));
        nh_profile_close_files();
        return NULL;
    }
#endif
    snprintf(nh_profile_sink.session, sizeof(nh_profile_sink.session),
             "%jd-%ld-%jd", (intmax_t)wall.tv_sec, wall.tv_nsec,
             (intmax_t)bfe_process_id());
    nh_profile_sink.active = true;
    fprintf(stderr, "[PROFILE] Logging to %s\n", path);
    return nh_profile_sink.session;
}

static bool nh_profile_open_map(void) {
    if (nh_profile_sink.project_map) return true;
    int written = snprintf(nh_profile_sink.map_path, sizeof(nh_profile_sink.map_path),
                           "%s.projects.log", nh_profile_sink.log_path);
    if (written <= 0 || (size_t)written >= sizeof(nh_profile_sink.map_path)) {
        fprintf(stderr, "[PROFILE] Project map path is too long\n");
        nh_profile_close_files();
        return false;
    }
#ifdef _WIN32
    int fd = _open(nh_profile_sink.map_path,
                   _O_WRONLY | _O_CREAT | _O_APPEND | _O_BINARY,
                   _S_IREAD | _S_IWRITE);
#else
    int fd = open(nh_profile_sink.map_path,
                  O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW | O_NONBLOCK, 0600);
#endif
    if (fd < 0) {
        fprintf(stderr, "[PROFILE] Cannot open project map '%s': %s\n",
                nh_profile_sink.map_path, strerror(errno));
        nh_profile_close_files();
        return false;
    }
#ifndef _WIN32
    struct stat info;
    if (fstat(fd, &info) != 0) {
        fprintf(stderr, "[PROFILE] Cannot inspect project map '%s': %s\n",
                nh_profile_sink.map_path, strerror(errno));
        close(fd);
        nh_profile_close_files();
        return false;
    }
    if (!S_ISREG(info.st_mode) || info.st_uid != geteuid() ||
        (info.st_mode & (S_IRWXG | S_IRWXO))) {
        fprintf(stderr,
                "[PROFILE] Project map '%s' must be owned by this user with no group/other access\n",
                nh_profile_sink.map_path);
        close(fd);
        nh_profile_close_files();
        return false;
    }
#endif
#ifdef _WIN32
    nh_profile_sink.project_map = _fdopen(fd, "a");
#else
    nh_profile_sink.project_map = fdopen(fd, "a");
#endif
    if (!nh_profile_sink.project_map) {
        fprintf(stderr, "[PROFILE] Cannot open project map stream '%s': %s\n",
                nh_profile_sink.map_path, strerror(errno));
#ifdef _WIN32
        _close(fd);
#else
        close(fd);
#endif
        nh_profile_close_files();
        return false;
    }
    fprintf(stderr, "[PROFILE] Private project map: %s\n", nh_profile_sink.map_path);
    return true;
}

static int nh_profile_append_main(const char *line) {
    if (!nh_profile_sink.active || !nh_profile_sink.file) return 0;
    int written = fprintf(nh_profile_sink.file, "%s\n", line ? line : "");
    if (written < 0 || fflush(nh_profile_sink.file) != 0) {
        fprintf(stderr, "[PROFILE] Could not write performance log: %s\n",
                strerror(errno));
        nh_profile_close_files();
        return 0;
    }
    return 1;
}

static int nh_profile_append_map(const char *line) {
    if (!nh_profile_sink.active) return 2;
    if (!nh_profile_sink.project_map && !nh_profile_open_map()) return 0;
    int written = fprintf(nh_profile_sink.project_map, "%s\n", line ? line : "");
    if (written < 0 || fflush(nh_profile_sink.project_map) != 0) {
        fprintf(stderr, "[PROFILE] Could not write private project map: %s\n",
                strerror(errno));
        nh_profile_close_files();
        return 2;
    }
    return 1;
}

static SoundBackend *nh_sound_backend(GameContext *ctx) {
    return ctx ? (SoundBackend *)platform_module_backend_by_name(ctx, "sound") : NULL;
}

static bool nh_stage_reserve(NativeRuntimeHost *h, size_t extra) {
    if (!h) return false;
    if (h->stage_count + extra <= h->stage_capacity) return true;
    size_t next = h->stage_capacity ? h->stage_capacity * 2 : 256;
    while (next < h->stage_count + extra) next *= 2;
    float *grown = realloc(h->stage, next * sizeof(float));
    if (!grown) return false;
    h->stage = grown;
    h->stage_capacity = next;
    return true;
}

static Renderer3D *nh_r3d(NativeRuntimeHost *h) {
    return h ? h->renderer3d : NULL;
}

static bool nh_load_module(NativeRuntimeHost *h, const char *name);
static bool nh_init_platform(NativeRuntimeHost *h, const uint64_t *args, uint64_t argc);

static void nh_export_dir_clear(NativeRuntimeHost *h) {
    if (!h) return;
    for (size_t i = 0; i < h->export_dir_count; i++) free(h->export_dir_names[i]);
    free(h->export_dir_names);
    h->export_dir_names = NULL;
    h->export_dir_count = 0;
}

static uint64_t nh_dispatch(uint64_t op, const uint64_t *args, uint64_t argc) {
    NativeRuntimeHost *h = g_host;
    if (!h) return 0;
    if (op == NH_OP_STDOUT) {
        const char *cli_env = getenv("BFE_NATIVE_CLI");
        FILE *out = (cli_env && strcmp(cli_env, "1") == 0) ? stderr : stdout;
        fprintf(out, "%s\n", nh_arg_string(args, argc, 0));
        fflush(out);
        return 0;
    }
    if (op == NH_OP_STDERR) {
        fprintf(stderr, "%s\n", nh_arg_string(args, argc, 0));
        return 0;
    }
    if (op == NH_OP_NOW_US) {
        return nh_double_bits(bfe_monotonic_us());
    }
    if (op == NH_OP_RESET_FONT) {
        if (h->renderer) renderer_2d_reset_font(h->renderer);
        return 1;
    }
    GameContext *ctx = h->ctx;
    switch (op) {
        case NH_OP_RUNNING: return h->running ? 1 : 0;
        case NH_OP_REQUEST_QUIT: h->running = false; return 1;
        case NH_OP_POLL_EVENTS:
            return input_poll_update(&ctx->input) ? 1 : 0;
        case NH_OP_WAIT_EVENTS: {
            int timeout = nh_arg_int(args, argc, 0);
            if (timeout < 0) timeout = 0;
            if (timeout > 600000) timeout = 600000;
            return input_wait_update(&ctx->input, (uint32_t)timeout) ? 1 : 0;
        }
        case NH_OP_PLATFORM_NAME: return nh_set_string_cstr("native");
        case NH_OP_RENDER_AVAILABLE: return h->renderer ? 1 : 0;
        case NH_OP_RENDER_FRAME_BEGIN:
            for (int i = 0; i < ctx->module_count; i++)
                if (ctx->modules[i].module && ctx->modules[i].module->frame_begin)
                    ctx->modules[i].module->frame_begin(ctx->modules[i].backend);
            return 1;
        case NH_OP_RENDER_MODULES:
            for (int i = 0; i < ctx->module_count; i++)
                if (ctx->modules[i].module && ctx->modules[i].module->render)
                    ctx->modules[i].module->render(ctx->modules[i].backend);
            return 1;
        case NH_OP_RENDER_FRAME_END:
            for (int i = 0; i < ctx->module_count; i++)
                if (ctx->modules[i].module && ctx->modules[i].module->frame_end)
                    ctx->modules[i].module->frame_end(ctx->modules[i].backend);
            return 1;
        case NH_OP_DISPLAY_WIDTH: {
            int w = 0, h0 = 0; if (h->renderer) renderer_2d_size(h->renderer, &w, &h0);
            return (uint64_t)w;
        }
        case NH_OP_DISPLAY_HEIGHT: {
            int w = 0, h0 = 0; if (h->renderer) renderer_2d_size(h->renderer, &w, &h0);
            return (uint64_t)h0;
        }
        case NH_OP_DISPLAY_SET_SIZE:
            return (h->renderer && renderer_2d_set_size(h->renderer,
                    nh_arg_int(args, argc, 0), nh_arg_int(args, argc, 1))) ? 1 : 0;
        case NH_OP_DRAW_CLEAR:
            return (h->renderer && renderer_2d_clear(h->renderer,
                (uint8_t)nh_arg_int(args, argc, 0), (uint8_t)nh_arg_int(args, argc, 1),
                (uint8_t)nh_arg_int(args, argc, 2), (uint8_t)nh_arg_int(args, argc, 3))) ? 1 : 0;
        case NH_OP_DRAW_RECT:
            return (h->renderer && renderer_2d_draw_rect(h->renderer,
                (float)nh_arg_double(args, argc, 0), (float)nh_arg_double(args, argc, 1),
                (float)nh_arg_double(args, argc, 2), (float)nh_arg_double(args, argc, 3),
                (uint8_t)nh_arg_int(args, argc, 4), (uint8_t)nh_arg_int(args, argc, 5),
                (uint8_t)nh_arg_int(args, argc, 6), (uint8_t)nh_arg_int(args, argc, 7),
                nh_arg_bool(args, argc, 8))) ? 1 : 0;
        case NH_OP_DRAW_LINE:
            return (h->renderer && renderer_2d_draw_line(h->renderer,
                (float)nh_arg_double(args, argc, 0), (float)nh_arg_double(args, argc, 1),
                (float)nh_arg_double(args, argc, 2), (float)nh_arg_double(args, argc, 3),
                (float)nh_arg_double(args, argc, 8),
                (uint8_t)nh_arg_int(args, argc, 4), (uint8_t)nh_arg_int(args, argc, 5),
                (uint8_t)nh_arg_int(args, argc, 6), (uint8_t)nh_arg_int(args, argc, 7))) ? 1 : 0;
        case NH_OP_DRAW_TRIANGLE: {
            if (!h->renderer) return 0;
            Renderer2DVertex v[3];
            int idx[3] = {0, 1, 2};
            uint8_t r = (uint8_t)nh_arg_int(args, argc, 6);
            uint8_t g = (uint8_t)nh_arg_int(args, argc, 7);
            uint8_t b = (uint8_t)nh_arg_int(args, argc, 8);
            uint8_t a = (uint8_t)nh_arg_int(args, argc, 9);
            for (int i = 0; i < 3; i++) {
                v[i].x = (float)nh_arg_double(args, argc, i * 2);
                v[i].y = (float)nh_arg_double(args, argc, i * 2 + 1);
                v[i].u = 0.0f; v[i].v = 0.0f;
                v[i].r = r; v[i].g = g; v[i].b = b; v[i].a = a;
            }
            return renderer_2d_draw_triangles(h->renderer,
                RENDERER2D_TEXTURE_INVALID, v, 3, idx, 3) ? 1 : 0;
        }
        case NH_OP_DRAW_TEXT: {
            if (!h->renderer) return 0;
            Renderer2DTexture font = renderer_2d_font_texture(h->renderer);
            return (font != RENDERER2D_TEXTURE_INVALID &&
                renderer_2d_draw_text(h->renderer, font, nh_arg_string(args, argc, 0),
                    (float)nh_arg_double(args, argc, 1), (float)nh_arg_double(args, argc, 2),
                    (uint8_t)nh_arg_int(args, argc, 3), (uint8_t)nh_arg_int(args, argc, 4),
                    (uint8_t)nh_arg_int(args, argc, 5), (uint8_t)nh_arg_int(args, argc, 6),
                    (float)nh_arg_double(args, argc, 7))) ? 1 : 0;
        }
        case NH_OP_DRAW_TEXT_OUTLINED: {
            if (!h->renderer) return 0;
            Renderer2DTexture font = renderer_2d_font_texture(h->renderer);
            return (font != RENDERER2D_TEXTURE_INVALID &&
                renderer_2d_draw_text_outlined(h->renderer, font,
                    nh_arg_string(args, argc, 0),
                    (float)nh_arg_double(args, argc, 1),
                    (float)nh_arg_double(args, argc, 2),
                    (uint8_t)nh_arg_int(args, argc, 3),
                    (uint8_t)nh_arg_int(args, argc, 4),
                    (uint8_t)nh_arg_int(args, argc, 5),
                    (uint8_t)nh_arg_int(args, argc, 6),
                    (uint8_t)nh_arg_int(args, argc, 7),
                    (uint8_t)nh_arg_int(args, argc, 8),
                    (uint8_t)nh_arg_int(args, argc, 9),
                    (uint8_t)nh_arg_int(args, argc, 10),
                    (float)nh_arg_double(args, argc, 11),
                    (float)nh_arg_double(args, argc, 12))) ? 1 : 0;
        }
        case NH_OP_BATCH_BEGIN:
            return (h->renderer && renderer_2d_batch_begin(h->renderer)) ? 1 : 0;
        case NH_OP_BATCH_RECT:
            return (h->renderer && renderer_2d_batch_rect(h->renderer,
                (float)nh_arg_double(args, argc, 0), (float)nh_arg_double(args, argc, 1),
                (float)nh_arg_double(args, argc, 2), (float)nh_arg_double(args, argc, 3),
                (uint8_t)nh_arg_int(args, argc, 4), (uint8_t)nh_arg_int(args, argc, 5),
                (uint8_t)nh_arg_int(args, argc, 6), (uint8_t)nh_arg_int(args, argc, 7),
                nh_arg_bool(args, argc, 8))) ? 1 : 0;
        case NH_OP_BATCH_LINE:
            return (h->renderer && renderer_2d_batch_line(h->renderer,
                (float)nh_arg_double(args, argc, 0), (float)nh_arg_double(args, argc, 1),
                (float)nh_arg_double(args, argc, 2), (float)nh_arg_double(args, argc, 3),
                (uint8_t)nh_arg_int(args, argc, 4), (uint8_t)nh_arg_int(args, argc, 5),
                (uint8_t)nh_arg_int(args, argc, 6), (uint8_t)nh_arg_int(args, argc, 7),
                (float)nh_arg_double(args, argc, 8))) ? 1 : 0;
        case NH_OP_BATCH_TEXT: {
            if (!h->renderer) return 0;
            Renderer2DTexture font = renderer_2d_font_texture(h->renderer);
            return (font != RENDERER2D_TEXTURE_INVALID &&
                renderer_2d_batch_text(h->renderer, font,
                    nh_arg_string(args, argc, 0),
                    (float)nh_arg_double(args, argc, 1),
                    (float)nh_arg_double(args, argc, 2),
                    (uint8_t)nh_arg_int(args, argc, 3),
                    (uint8_t)nh_arg_int(args, argc, 4),
                    (uint8_t)nh_arg_int(args, argc, 5),
                    (uint8_t)nh_arg_int(args, argc, 6),
                    (float)nh_arg_double(args, argc, 7))) ? 1 : 0;
        }
        case NH_OP_BATCH_TEXTURE:
            return (h->renderer && renderer_2d_batch_texture(h->renderer,
                (Renderer2DTexture)nh_arg_int(args, argc, 0),
                (float)nh_arg_double(args, argc, 1),
                (float)nh_arg_double(args, argc, 2),
                (float)nh_arg_double(args, argc, 3),
                (float)nh_arg_double(args, argc, 4),
                (float)nh_arg_double(args, argc, 5),
                (float)nh_arg_double(args, argc, 6),
                (float)nh_arg_double(args, argc, 7))) ? 1 : 0;
        case NH_OP_BATCH_TEXTURE_REGION:
            return (h->renderer && renderer_2d_batch_texture_region(h->renderer,
                (Renderer2DTexture)nh_arg_int(args, argc, 0),
                (float)nh_arg_double(args, argc, 1),
                (float)nh_arg_double(args, argc, 2),
                (float)nh_arg_double(args, argc, 3),
                (float)nh_arg_double(args, argc, 4),
                (float)nh_arg_double(args, argc, 5),
                (float)nh_arg_double(args, argc, 6),
                (float)nh_arg_double(args, argc, 7),
                (float)nh_arg_double(args, argc, 8),
                nh_arg_bool(args, argc, 9),
                nh_arg_bool(args, argc, 10),
                (float)nh_arg_double(args, argc, 11))) ? 1 : 0;
        case NH_OP_BATCH_FLUSH:
            return (h->renderer && renderer_2d_batch_flush(h->renderer)) ? 1 : 0;
        case NH_OP_MEASURE_WIDTH:
        case NH_OP_MEASURE_HEIGHT: {
            float w = 0, h0 = 0;
            if (h->renderer) renderer_2d_measure_text(h->renderer,
                nh_arg_string(args, argc, 0), (float)nh_arg_double(args, argc, 1), &w, &h0);
            return nh_double_bits((double)(op == NH_OP_MEASURE_WIDTH ? w : h0));
        }
        case NH_OP_RENDERER_MOUSE_X:
        case NH_OP_RENDERER_MOUSE_Y: {
            int mx = 0, my = 0;
            if (h->renderer) renderer_2d_mouse_pos(h->renderer, &mx, &my);
            return (uint64_t)(op == NH_OP_RENDERER_MOUSE_X ? mx : my);
        }
        case NH_OP_MOUSE_X: return (uint64_t)(int64_t)input_mouse_x(&ctx->input);
        case NH_OP_MOUSE_Y: return (uint64_t)(int64_t)input_mouse_y(&ctx->input);
        case NH_OP_MOUSE_DELTA_X: return (uint64_t)(int64_t)input_mouse_delta_x(&ctx->input);
        case NH_OP_MOUSE_DELTA_Y: return (uint64_t)(int64_t)input_mouse_delta_y(&ctx->input);
        case NH_OP_MOUSE_CLEAR_DELTA:
            input_mouse_clear_delta(&ctx->input);
            return 1;
        case NH_OP_MOUSE_CAPTURE:
            return (h->renderer && renderer_2d_set_mouse_capture(h->renderer,
                       nh_arg_int(args, argc, 0) != 0)) ? 1 : 0;
        case NH_OP_MOUSE_WHEEL_Y: return (uint64_t)(int64_t)ctx->input.mouse.wheel_y;
        case NH_OP_KEY_HELD: return input_key_held(&ctx->input, (KeyCode)nh_arg_int(args, argc, 0)) ? 1 : 0;
        case NH_OP_KEY_PRESSED: return input_key_pressed(&ctx->input, (KeyCode)nh_arg_int(args, argc, 0)) ? 1 : 0;
        case NH_OP_KEY_RELEASED: return input_key_released(&ctx->input, (KeyCode)nh_arg_int(args, argc, 0)) ? 1 : 0;
        case NH_OP_KEY_REPEATED: {
            int code = nh_arg_int(args, argc, 0);
            return (code >= 0 && code < KEY_COUNT && ctx->input.keys_repeated[code]) ? 1 : 0;
        }
        case NH_OP_MOUSE_BUTTON_HELD:
            return input_mouse_button_held(&ctx->input, (MouseButton)nh_arg_int(args, argc, 0)) ? 1 : 0;
        case NH_OP_MOUSE_BUTTON_PRESSED:
            return input_mouse_button_pressed(&ctx->input, (MouseButton)nh_arg_int(args, argc, 0)) ? 1 : 0;
        case NH_OP_MOUSE_BUTTON_RELEASED:
            return input_mouse_button_released(&ctx->input, (MouseButton)nh_arg_int(args, argc, 0)) ? 1 : 0;
        case NH_OP_TOUCH_COUNT:
            return (uint64_t)input_touch_count(&ctx->input);
        case NH_OP_TOUCH_ACTIVE:
            return input_touch_active(&ctx->input, (uint32_t)nh_arg_int(args, argc, 0)) ? 1 : 0;
        case NH_OP_TOUCH_X:
            return (uint64_t)(int64_t)input_touch_x(&ctx->input, (uint32_t)nh_arg_int(args, argc, 0));
        case NH_OP_TOUCH_Y:
            return (uint64_t)(int64_t)input_touch_y(&ctx->input, (uint32_t)nh_arg_int(args, argc, 0));
        case NH_OP_TOUCH_PRESSURE:
            return nh_double_bits((double)input_touch_pressure(&ctx->input,
                (uint32_t)nh_arg_int(args, argc, 0)));
        case NH_OP_SLEEP_US: {
            double us = nh_arg_double(args, argc, 0);
            if (us > 0.0) {
#ifdef BFE_HAVE_SDL3
                SDL_DelayNS((Uint64)(us * 1000.0));
#elif defined(_WIN32)
                double ms = us / 1000.0;
                if (ms < 1.0) ms = 1.0;
                Sleep((DWORD)ms);
#else
                struct timespec ts;
                ts.tv_sec = (time_t)(us / 1000000.0);
                ts.tv_nsec = (long)((us - (double)ts.tv_sec * 1000000.0) * 1000.0);
                if (ts.tv_nsec < 0) ts.tv_nsec = 0;
                if (ts.tv_nsec >= 1000000000L) ts.tv_nsec = 999999999L;
                nanosleep(&ts, NULL);
#endif
            }
            return 0;
        }
        case NH_OP_PUMP_EVENTS:
#ifdef BFE_HAVE_SDL3
            if (SDL_WasInit(SDL_INIT_VIDEO)) SDL_PumpEvents();
#endif
            return 0;
        case NH_OP_INPUT_EVENTS_BEGIN:
            h->event_count = input_take_events(&ctx->input, h->events, INPUT_EVENT_CAPACITY);
            return (uint64_t)h->event_count;
        case NH_OP_INPUT_EVENT_TYPE: {
            int idx = nh_arg_int(args, argc, 0);
            if (idx < 0 || (uint32_t)idx >= h->event_count) return 0;
            return (uint64_t)h->events[idx].type;
        }
        case NH_OP_INPUT_EVENT_A:
        case NH_OP_INPUT_EVENT_B:
        case NH_OP_INPUT_EVENT_C: {
            int idx = nh_arg_int(args, argc, 0);
            if (idx < 0 || (uint32_t)idx >= h->event_count) return 0;
            int value = op == NH_OP_INPUT_EVENT_A ? h->events[idx].a :
                        op == NH_OP_INPUT_EVENT_B ? h->events[idx].b : h->events[idx].c;
            return (uint64_t)(int64_t)value;
        }
        case NH_OP_INPUT_EVENT_TEXT: {
            int idx = nh_arg_int(args, argc, 0);
            if (idx < 0 || (uint32_t)idx >= h->event_count) return 0;
            return nh_set_string_cstr(h->events[idx].text);
        }
        case NH_OP_USER_DATA_BASE: {
            char base[PATH_MAX];
            if (user_data_platform_base(base, sizeof(base)))
                return nh_set_string_cstr(base);
            return 0;
        }
        case NH_OP_GAMEPAD_CONNECTED:
            return input_gamepad_connected(&ctx->input,
                (uint32_t)nh_arg_int(args, argc, 0)) ? 1 : 0;
        case NH_OP_GAMEPAD_BUTTON_HELD:
            return input_gamepad_button_held(&ctx->input,
                (uint32_t)nh_arg_int(args, argc, 0),
                (GamepadButton)nh_arg_int(args, argc, 1)) ? 1 : 0;
        case NH_OP_GAMEPAD_BUTTON_PRESSED:
            return input_gamepad_button_pressed(&ctx->input,
                (uint32_t)nh_arg_int(args, argc, 0),
                (GamepadButton)nh_arg_int(args, argc, 1)) ? 1 : 0;
        case NH_OP_GAMEPAD_BUTTON_RELEASED:
            return input_gamepad_button_released(&ctx->input,
                (uint32_t)nh_arg_int(args, argc, 0),
                (GamepadButton)nh_arg_int(args, argc, 1)) ? 1 : 0;
        case NH_OP_GAMEPAD_AXIS:
            return nh_double_bits((double)input_gamepad_axis(&ctx->input,
                (uint32_t)nh_arg_int(args, argc, 0),
                (GamepadAxis)nh_arg_int(args, argc, 1)));
        case NH_OP_GAMEPAD_AXIS_PREVIOUS:
            return nh_double_bits((double)input_gamepad_axis_previous(&ctx->input,
                (uint32_t)nh_arg_int(args, argc, 0),
                (GamepadAxis)nh_arg_int(args, argc, 1)));
        case NH_OP_MATH_SIN:
            return nh_double_bits(sin(nh_arg_double(args, argc, 0)));
        case NH_OP_MATH_COS:
            return nh_double_bits(cos(nh_arg_double(args, argc, 0)));
        case NH_OP_MATH_TAN:
            return nh_double_bits(tan(nh_arg_double(args, argc, 0)));
        case NH_OP_MATH_ATAN2:
            return nh_double_bits(atan2(nh_arg_double(args, argc, 0),
                                       nh_arg_double(args, argc, 1)));
        case NH_OP_MATH_POW:
            return nh_double_bits(pow(nh_arg_double(args, argc, 0),
                                      nh_arg_double(args, argc, 1)));
        case NH_OP_CONSOLE_WRITE: {
            const char *text = nh_arg_string(args, argc, 0);
            size_t length = strlen(text);
            if (length > 0 && fwrite(text, 1, length, stdout) != length)
                return 0;
            return fflush(stdout) == 0 ? 1 : 0;
        }
        case NH_OP_INPUT_OVERFLOWS:
            return nh_double_bits((double)(ctx->input.event_overflow_count +
                                           ctx->input.text_input_overflow_count));
        case NH_OP_FILE_MTIME: {
            const char *path = nh_arg_string(args, argc, 0);
            double mtime = 0.0;
            if (!path || !*path || !bfe_file_mtime_seconds(path, &mtime))
                return nh_double_bits(-1.0);
            return nh_double_bits(mtime);
        }
        case NH_OP_FILE_MODE:
            return (uint64_t)(int64_t)bfe_export_file_mode(
                nh_arg_string(args, argc, 0));
        case NH_OP_FILE_REALPATH: {
            char path[PATH_MAX];
            if (bfe_export_file_realpath(nh_arg_string(args, argc, 0),
                                         path, sizeof(path)))
                return nh_set_string_cstr(path);
            return 0;
        }
        case NH_OP_EXPORT_DIR_OPEN: {
            nh_export_dir_clear(h);
            const char *path = nh_arg_string(args, argc, 0);
            char **names = NULL;
            size_t count = 0;
            if (!bfe_dir_list(path, &names, &count)) return 0;
            h->export_dir_names = names;
            h->export_dir_count = count;
            return (uint64_t)(count + 1);
        }
        case NH_OP_EXPORT_DIR_NAME: {
            int idx = nh_arg_int(args, argc, 0);
            if (idx < 0 || (size_t)idx >= h->export_dir_count) return 0;
            return nh_set_string_cstr(h->export_dir_names[idx]);
        }
        case NH_OP_BUNDLE_HOST_CAPABLE:
            return bfe_export_host_capable(nh_arg_string(args, argc, 0)) ? 1 : 0;
        case NH_OP_EXPORT_SELF_PATH: {
            char path[PATH_MAX];
            if (bfe_export_self_path(path, sizeof(path)))
                return nh_set_string_cstr(path);
            return 0;
        }
        case NH_OP_EXPORT_RUNTIME_PATH:
            return h->runtime_image_path[0] ?
                nh_set_string_cstr(h->runtime_image_path) : 0;
        case NH_OP_EXPORT_BUNDLE_BEGIN:
            return bfe_export_bundle_begin() ? 1 : 0;
        case NH_OP_EXPORT_BUNDLE_ADD_FILE:
            return bfe_export_bundle_add_file(
                nh_arg_string(args, argc, 0), nh_arg_string(args, argc, 1),
                (unsigned)nh_arg_int(args, argc, 2)) ? 1 : 0;
        case NH_OP_EXPORT_BUNDLE_ADD_DATA:
            return bfe_export_bundle_add_data(
                nh_arg_string(args, argc, 0), nh_arg_string(args, argc, 1),
                (unsigned)nh_arg_int(args, argc, 2)) ? 1 : 0;
        case NH_OP_EXPORT_BUNDLE_WRITE:
            return bfe_export_bundle_write(
                nh_arg_string(args, argc, 0), nh_arg_string(args, argc, 1),
                nh_arg_bool(args, argc, 2)) ? 1 : 0;
        case NH_OP_EXPORT_BUILD_RUNTIME: {
            char path[PATH_MAX];
            if (bfe_export_build_runtime(nh_arg_string(args, argc, 0),
                                         path, sizeof(path)))
                return nh_set_string_cstr(path);
            return 0;
        }
        case NH_OP_EXPORT_BUNDLE_COUNT:
            return (uint64_t)bfe_export_bundle_count();
        case NH_OP_EXPORT_WINDOWED_SELF:
#ifdef BFE_HAVE_SDL3
            return 1;
#else
            return 0;
#endif
        case NH_OP_CONSOLE_READ_LINE: {
            const char *prompt = nh_arg_string(args, argc, 0);
            if (prompt && *prompt) {
                if (fputs(prompt, stdout) == EOF || fflush(stdout) != 0)
                    return 0;
            }
            size_t length = 0;
            bool saw_input = false;
            bool failed = false;
            int byte;
            while ((byte = fgetc(stdin)) != EOF) {
                saw_input = true;
                if (byte == '\n') break;
                if (byte == '\0') { failed = true; break; }
                if (length + 1 >= sizeof(h->string_buffer)) {
                    failed = true;
                    break;
                }
                h->string_buffer[length++] = (char)byte;
            }
            if (ferror(stdin)) failed = true;
            if (failed || !saw_input) return 0;
            if (length > 0 && h->string_buffer[length - 1] == '\r') length--;
            h->string_buffer[length] = '\0';
            h->string_result.ptr = (uint64_t)(uintptr_t)h->string_buffer;
            h->string_result.len = length;
            return (uint64_t)(uintptr_t)&h->string_result;
        }
        case NH_OP_SOUND_AVAILABLE:
            return sound_available() ? 1 : 0;
        case NH_OP_SOUND_INIT: {
            SoundBackend *snd = nh_sound_backend(ctx);
            if (!snd) return 0;
            return sound_init(snd, nh_arg_int(args, argc, 0),
                              nh_arg_int(args, argc, 1),
                              nh_arg_int(args, argc, 2)) ? 1 : 0;
        }
        case NH_OP_SOUND_SHUTDOWN: {
            SoundBackend *snd = nh_sound_backend(ctx);
            if (snd) sound_shutdown(snd);
            return 1;
        }
        case NH_OP_SOUND_LOAD: {
            SoundBackend *snd = nh_sound_backend(ctx);
            if (!snd) return 0;
            return (uint64_t)sound_load(snd, nh_arg_string(args, argc, 0));
        }
        case NH_OP_SOUND_FREE: {
            SoundBackend *snd = nh_sound_backend(ctx);
            if (snd) sound_free(snd, (SoundHandle)nh_arg_int(args, argc, 0));
            return 1;
        }
        case NH_OP_SOUND_PLAY: {
            SoundBackend *snd = nh_sound_backend(ctx);
            if (!snd) return 0;
            return sound_play(snd, (SoundHandle)nh_arg_int(args, argc, 0),
                              (uint8_t)nh_arg_int(args, argc, 1),
                              nh_arg_int(args, argc, 2)) ? 1 : 0;
        }
        case NH_OP_SOUND_PLAY_VOICE: {
            SoundBackend *snd = nh_sound_backend(ctx);
            if (!snd) return 0;
            return (uint64_t)sound_play_voice(snd,
                (SoundHandle)nh_arg_int(args, argc, 0),
                (uint8_t)nh_arg_int(args, argc, 1),
                nh_arg_int(args, argc, 2));
        }
        case NH_OP_SOUND_VOICE_STOP: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (snd && sound_voice_stop(snd, (SoundVoiceId)nh_arg_int(args, argc, 0))) ? 1 : 0;
        }
        case NH_OP_SOUND_VOICE_PAUSE: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (snd && sound_voice_pause(snd, (SoundVoiceId)nh_arg_int(args, argc, 0),
                                             nh_arg_bool(args, argc, 1))) ? 1 : 0;
        }
        case NH_OP_SOUND_VOICE_ACTIVE: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (snd && sound_voice_is_active(snd, (SoundVoiceId)nh_arg_int(args, argc, 0))) ? 1 : 0;
        }
        case NH_OP_SOUND_VOICE_VOLUME: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (snd && sound_voice_set_volume(snd, (SoundVoiceId)nh_arg_int(args, argc, 0),
                                                  (float)nh_arg_double(args, argc, 1))) ? 1 : 0;
        }
        case NH_OP_SOUND_VOICE_PITCH: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (snd && sound_voice_set_pitch(snd, (SoundVoiceId)nh_arg_int(args, argc, 0),
                                                 (float)nh_arg_double(args, argc, 1))) ? 1 : 0;
        }
        case NH_OP_SOUND_VOICE_PAN: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (snd && sound_voice_set_pan(snd, (SoundVoiceId)nh_arg_int(args, argc, 0),
                                               (float)nh_arg_double(args, argc, 1))) ? 1 : 0;
        }
        case NH_OP_SOUND_VOICE_POSITION: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (snd && sound_voice_set_position(snd, (SoundVoiceId)nh_arg_int(args, argc, 0),
                (float)nh_arg_double(args, argc, 1), (float)nh_arg_double(args, argc, 2),
                (float)nh_arg_double(args, argc, 3))) ? 1 : 0;
        }
        case NH_OP_SOUND_VOICE_SPATIAL: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (snd && sound_voice_set_spatial(snd, (SoundVoiceId)nh_arg_int(args, argc, 0),
                (float)nh_arg_double(args, argc, 1), (float)nh_arg_double(args, argc, 2),
                (float)nh_arg_double(args, argc, 3), (float)nh_arg_double(args, argc, 4),
                (float)nh_arg_double(args, argc, 5), (float)nh_arg_double(args, argc, 6))) ? 1 : 0;
        }
        case NH_OP_SOUND_VOICE_FADE: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (snd && sound_voice_fade(snd, (SoundVoiceId)nh_arg_int(args, argc, 0),
                (float)nh_arg_double(args, argc, 1), (float)nh_arg_double(args, argc, 2))) ? 1 : 0;
        }
        case NH_OP_SOUND_ACTIVE_VOICES: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (uint64_t)(snd ? sound_active_voices(snd) : 0);
        }
        case NH_OP_SOUND_SET_LISTENER: {
            SoundBackend *snd = nh_sound_backend(ctx);
            if (!snd) return 0;
            sound_set_listener(snd,
                (float)nh_arg_double(args, argc, 0), (float)nh_arg_double(args, argc, 1),
                (float)nh_arg_double(args, argc, 2), (float)nh_arg_double(args, argc, 3),
                (float)nh_arg_double(args, argc, 4), (float)nh_arg_double(args, argc, 5));
            return 1;
        }
        case NH_OP_SOUND_STOP: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (snd && sound_stop(snd, (SoundHandle)nh_arg_int(args, argc, 0))) ? 1 : 0;
        }
        case NH_OP_SOUND_STOP_ALL: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (snd && sound_stop_all(snd)) ? 1 : 0;
        }
        case NH_OP_SOUND_SAMPLE_RATE: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (uint64_t)(snd ? sound_sample_rate(snd) : 0);
        }
        case NH_OP_SOUND_SET_MASTER_VOLUME: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (snd && sound_set_master_volume(snd, (float)nh_arg_double(args, argc, 0))) ? 1 : 0;
        }
        case NH_OP_SOUND_MASTER_VOLUME: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return nh_double_bits(snd ? (double)sound_master_volume(snd) : 0.0);
        }
        case NH_OP_SOUND_SET_CHANNEL_VOLUME: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (snd && sound_set_channel_volume(snd, nh_arg_int(args, argc, 0),
                (float)nh_arg_double(args, argc, 1))) ? 1 : 0;
        }
        case NH_OP_SOUND_CHANNEL_VOLUME: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return nh_double_bits(snd ? (double)sound_channel_volume(snd,
                nh_arg_int(args, argc, 0)) : 0.0);
        }
        case NH_OP_SOUND_SET_HANDLE_CHANNEL: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (snd && sound_set_handle_channel(snd,
                (SoundHandle)nh_arg_int(args, argc, 0),
                nh_arg_int(args, argc, 1))) ? 1 : 0;
        }
        case NH_OP_SOUND_GET_HANDLE_CHANNEL: {
            SoundBackend *snd = nh_sound_backend(ctx);
            return (uint64_t)(snd ? sound_get_handle_channel(snd,
                (SoundHandle)nh_arg_int(args, argc, 0)) : 0);
        }
        case NH_OP_RENDERER_INIT: {
            if (!h->renderer) return 0;
            return renderer_2d_init(h->renderer, nh_arg_int(args, argc, 0),
                                    nh_arg_int(args, argc, 1),
                                    nh_arg_string(args, argc, 2)) ? 1 : 0;
        }
        case NH_OP_RENDERER_SHUTDOWN:
            if (h->renderer) renderer_2d_shutdown(h->renderer);
            return 1;
        case NH_OP_RENDERER_BEGIN_FRAME:
            return (h->renderer && renderer_2d_begin_frame(h->renderer)) ? 1 : 0;
        case NH_OP_RENDERER_END_FRAME:
            return (h->renderer && renderer_2d_end_frame(h->renderer)) ? 1 : 0;
        case NH_OP_RENDERER_PRESENT:
            return (h->renderer && renderer_2d_present(h->renderer)) ? 1 : 0;
        case NH_OP_RENDERER_SET_FONT:
            return (h->renderer && renderer_2d_set_font(h->renderer,
                nh_arg_string(args, argc, 0))) ? 1 : 0;
        case NH_OP_RENDERER_PUSH_DEFAULT_FONT:
            return (h->renderer && renderer_2d_push_default_font(h->renderer)) ? 1 : 0;
        case NH_OP_RENDERER_POP_FONT:
            return (h->renderer && renderer_2d_pop_font(h->renderer)) ? 1 : 0;
        case NH_OP_RENDERER_WINDOW_MODE:
            return h->renderer ? (uint64_t)renderer_2d_window_mode(h->renderer) : 0;
        case NH_OP_RENDERER_SET_WINDOW_MODE: {
            int mode = nh_arg_int(args, argc, 0);
            if (!h->renderer || mode < 0 || mode >= RENDERER2D_WINDOW_MODE_COUNT) return 0;
            return renderer_2d_set_window_mode(h->renderer,
                (Renderer2DWindowMode)mode) ? 1 : 0;
        }
        case NH_OP_RENDERER_SET_VSYNC: {
            if (!h->renderer) return 0;
            return renderer_2d_set_vsync(h->renderer,
                nh_arg_bool(args, argc, 0)) ? 1 : 0;
        }
        case NH_OP_RENDERER_VSYNC:
            return (h->renderer && renderer_2d_vsync(h->renderer)) ? 1 : 0;
        case NH_OP_RENDERER_CENTER_WINDOW:
            return (h->renderer && renderer_2d_center_window(h->renderer)) ? 1 : 0;
        case NH_OP_R3D_STAGE_RESET:
            h->stage_count = 0;
            return 1;
        case NH_OP_R3D_STAGE_APPEND16: {
            int count = nh_arg_int(args, argc, 0);
            if (count < 0 || count > 16) return 0;
            if (!nh_stage_reserve(h, (size_t)count)) return 0;
            for (int i = 0; i < count; i++)
                h->stage[h->stage_count++] = (float)nh_arg_double(args, argc, (uint64_t)(1 + i));
            return 1;
        }
        case NH_OP_R3D_CREATE_MESH: {
            Renderer3D *r = nh_r3d(h);
            int vf = nh_arg_int(args, argc, 0);
            int ic = nh_arg_int(args, argc, 1);
            if (!r || vf < 8 || (vf % 8) != 0 || ic <= 0 || (ic % 3) != 0) return 0;
            if (h->stage_count != (size_t)vf + (size_t)ic) return 0;
            uint32_t vertex_count = (uint32_t)(vf / 8);
            uint32_t *indices = malloc((size_t)ic * sizeof(uint32_t));
            if (!indices) return 0;
            for (int i = 0; i < ic; i++) {
                float value = h->stage[vf + i];
                if (value < 0.0f || value != (float)(uint32_t)value ||
                    (uint32_t)value >= vertex_count) {
                    free(indices);
                    return 0;
                }
                indices[i] = (uint32_t)value;
            }
            int id = renderer_3d_create_mesh(r, h->stage, vertex_count,
                                             indices, (uint32_t)ic);
            free(indices);
            h->stage_count = 0;
            return id > 0 ? (uint64_t)id : 0;
        }
        case NH_OP_R3D_DRAW_MODEL_BATCH: {
            Renderer3D *r = nh_r3d(h);
            if (!r || (h->stage_count % 13) != 0) return 0;
            int records = (int)(h->stage_count / 13);
            if (records > 0) renderer_3d_draw_model_batch(r, nh_arg_int(args, argc, 0),
                                                           h->stage, records);
            return (uint64_t)records;
        }
        case NH_OP_R3D_DRAW_MODEL_BATCH_OFFSET: {
            Renderer3D *r = nh_r3d(h);
            if (!r || (h->stage_count % 13) != 0) return 0;
            int records = (int)(h->stage_count / 13);
            float offset[3] = {(float)nh_arg_double(args, argc, 1),
                               (float)nh_arg_double(args, argc, 2),
                               (float)nh_arg_double(args, argc, 3)};
            if (records > 0) renderer_3d_draw_model_batch_offset(r,
                nh_arg_int(args, argc, 0), h->stage, records, offset);
            return (uint64_t)records;
        }
        case NH_OP_R3D_DRAW_MODEL_TEXTURED_BATCH: {
            Renderer3D *r = nh_r3d(h);
            if (!r || (h->stage_count % 13) != 0) return 0;
            int records = (int)(h->stage_count / 13);
            float offset[3] = {(float)nh_arg_double(args, argc, 2),
                               (float)nh_arg_double(args, argc, 3),
                               (float)nh_arg_double(args, argc, 4)};
            bool force_triplanar = nh_arg_bool(args, argc, 5);
            if (records > 0 && !renderer_3d_draw_model_textured_batch(r,
                    nh_arg_int(args, argc, 0), nh_arg_int(args, argc, 1),
                    h->stage, records, offset, force_triplanar)) return 0;
            return (uint64_t)records;
        }
        case NH_OP_R3D_BATCH_CACHE_CREATE: {
            Renderer3D *r = nh_r3d(h);
            if (!r || h->stage_count == 0 || (h->stage_count % 13) != 0) {
                if (r) h->stage_count = 0;
                return 0;
            }
            int records = (int)(h->stage_count / 13);
            int cache_id = renderer_3d_batch_cache_create(r);
            if (cache_id <= 0) { h->stage_count = 0; return 0; }
            float offset[3] = {(float)nh_arg_double(args, argc, 1),
                               (float)nh_arg_double(args, argc, 2),
                               (float)nh_arg_double(args, argc, 3)};
            bool ok = renderer_3d_batch_cache_update(r, cache_id,
                nh_arg_int(args, argc, 0), h->stage, records, offset);
            h->stage_count = 0;
            if (!ok) {
                renderer_3d_batch_cache_free(r, cache_id);
                return 0;
            }
            return (uint64_t)cache_id;
        }
        case NH_OP_R3D_BATCH_CACHE_UPDATE: {
            Renderer3D *r = nh_r3d(h);
            if (!r || h->stage_count == 0 || (h->stage_count % 13) != 0) {
                if (r) h->stage_count = 0;
                return 0;
            }
            int records = (int)(h->stage_count / 13);
            float offset[3] = {(float)nh_arg_double(args, argc, 2),
                               (float)nh_arg_double(args, argc, 3),
                               (float)nh_arg_double(args, argc, 4)};
            bool ok = renderer_3d_batch_cache_update(r,
                nh_arg_int(args, argc, 0), nh_arg_int(args, argc, 1),
                h->stage, records, offset);
            h->stage_count = 0;
            return ok ? 1 : 0;
        }
        case NH_OP_R3D_BATCH_CACHE_DRAW: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            return renderer_3d_batch_cache_draw(r,
                nh_arg_int(args, argc, 0), nh_arg_int(args, argc, 1),
                nh_arg_bool(args, argc, 2)) ? 1 : 0;
        }
        case NH_OP_R3D_BATCH_CACHE_DRAW_OFFSET: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            float offset[3] = {(float)nh_arg_double(args, argc, 3),
                               (float)nh_arg_double(args, argc, 4),
                               (float)nh_arg_double(args, argc, 5)};
            return renderer_3d_batch_cache_draw_offset(r,
                nh_arg_int(args, argc, 0), nh_arg_int(args, argc, 1),
                nh_arg_bool(args, argc, 2), offset) ? 1 : 0;
        }
        case NH_OP_R3D_BATCH_CACHE_FREE: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            return renderer_3d_batch_cache_free(r,
                nh_arg_int(args, argc, 0)) ? 1 : 0;
        }
        case NH_OP_R3D_DRAW_PLAN_CREATE: {
            Renderer3D *r = nh_r3d(h);
            if (!r || h->stage_count == 0 || (h->stage_count % 3) != 0) {
                if (r) h->stage_count = 0;
                return 0;
            }
            int entry_count = (int)(h->stage_count / 3);
            int *entries = malloc((size_t)entry_count * 3 * sizeof(int));
            if (!entries) {
                h->stage_count = 0;
                return 0;
            }
            for (int i = 0; i < entry_count * 3; i++)
                entries[i] = (int)h->stage[i];
            int plan_id = renderer_3d_draw_plan_create(r, entries, entry_count);
            free(entries);
            h->stage_count = 0;
            return plan_id > 0 ? (uint64_t)plan_id : 0;
        }
        case NH_OP_R3D_DRAW_PLAN_DRAW: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            float offset[3] = {(float)nh_arg_double(args, argc, 1),
                               (float)nh_arg_double(args, argc, 2),
                               (float)nh_arg_double(args, argc, 3)};
            return renderer_3d_draw_plan_draw(r,
                nh_arg_int(args, argc, 0), offset) ? 1 : 0;
        }
        case NH_OP_R3D_DRAW_PLAN_FREE: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            return renderer_3d_draw_plan_free(r,
                nh_arg_int(args, argc, 0)) ? 1 : 0;
        }
        case NH_OP_R3D_BATCH_CACHE_OPAQUE: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            return renderer_3d_batch_cache_opaque(r,
                nh_arg_int(args, argc, 0), nh_arg_int(args, argc, 1)) ? 1 : 0;
        }
        case NH_OP_R3D_SET_SHADER_UNIFORM: {
            Renderer3D *r = nh_r3d(h);
            int count = nh_arg_int(args, argc, 2);
            if (!r || count < 1 || count > 16 || h->stage_count != (size_t)count) return 0;
            return renderer_3d_set_shader_uniform(r,
                nh_arg_string(args, argc, 0), nh_arg_string(args, argc, 1),
                h->stage, count) ? 1 : 0;
        }
        case NH_OP_R3D_LOAD_MODEL:
            return nh_r3d(h) ? (uint64_t)renderer_3d_load_model(nh_r3d(h),
                nh_arg_string(args, argc, 0)) : 0;
        case NH_OP_R3D_FREE_MODEL: {
            Renderer3D *r = nh_r3d(h);
            int id = nh_arg_int(args, argc, 0);
            if (r && id > 0) { renderer_3d_free_model(r, id); return 1; }
            return 0;
        }
        case NH_OP_R3D_SET_VIEWPORT: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            renderer_3d_set_viewport(r, nh_arg_int(args, argc, 0), nh_arg_int(args, argc, 1),
                                     nh_arg_int(args, argc, 2), nh_arg_int(args, argc, 3));
            return 1;
        }
        case NH_OP_R3D_BEGIN: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            float eye[3] = {(float)nh_arg_double(args, argc, 0),
                            (float)nh_arg_double(args, argc, 1),
                            (float)nh_arg_double(args, argc, 2)};
            float target[3] = {(float)nh_arg_double(args, argc, 3),
                               (float)nh_arg_double(args, argc, 4),
                               (float)nh_arg_double(args, argc, 5)};
            float up[3] = {(float)nh_arg_double(args, argc, 6),
                           (float)nh_arg_double(args, argc, 7),
                           (float)nh_arg_double(args, argc, 8)};
            renderer_3d_begin(r, eye, target, up,
                (float)nh_arg_double(args, argc, 9),
                (float)nh_arg_double(args, argc, 10),
                (float)nh_arg_double(args, argc, 11));
            return 1;
        }
        case NH_OP_R3D_SET_LIGHT: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            float dir[3] = {(float)nh_arg_double(args, argc, 0),
                            (float)nh_arg_double(args, argc, 1),
                            (float)nh_arg_double(args, argc, 2)};
            float color[3] = {(float)nh_arg_double(args, argc, 3),
                              (float)nh_arg_double(args, argc, 4),
                              (float)nh_arg_double(args, argc, 5)};
            renderer_3d_set_light(r, dir, color);
            return 1;
        }
        case NH_OP_R3D_SET_AMBIENT: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            float color[3] = {(float)nh_arg_double(args, argc, 0),
                              (float)nh_arg_double(args, argc, 1),
                              (float)nh_arg_double(args, argc, 2)};
            renderer_3d_set_ambient(r, color);
            return 1;
        }
        case NH_OP_R3D_DRAW_MODEL: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            float pos[3] = {(float)nh_arg_double(args, argc, 1),
                            (float)nh_arg_double(args, argc, 2),
                            (float)nh_arg_double(args, argc, 3)};
            float scale[3] = {(float)nh_arg_double(args, argc, 4),
                              (float)nh_arg_double(args, argc, 5),
                              (float)nh_arg_double(args, argc, 6)};
            float rot[3] = {(float)nh_arg_double(args, argc, 7),
                            (float)nh_arg_double(args, argc, 8),
                            (float)nh_arg_double(args, argc, 9)};
            float tint[4] = {(float)nh_arg_double(args, argc, 10),
                             (float)nh_arg_double(args, argc, 11),
                             (float)nh_arg_double(args, argc, 12),
                             (float)nh_arg_double(args, argc, 13)};
            renderer_3d_draw_model(r, nh_arg_int(args, argc, 0), pos, rot, scale, tint);
            return 1;
        }
        case NH_OP_R3D_DRAW_MODEL_TEXTURED: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            float pos[3] = {(float)nh_arg_double(args, argc, 2),
                            (float)nh_arg_double(args, argc, 3),
                            (float)nh_arg_double(args, argc, 4)};
            float scale[3] = {(float)nh_arg_double(args, argc, 5),
                              (float)nh_arg_double(args, argc, 6),
                              (float)nh_arg_double(args, argc, 7)};
            float rot[3] = {(float)nh_arg_double(args, argc, 8),
                            (float)nh_arg_double(args, argc, 9),
                            (float)nh_arg_double(args, argc, 10)};
            float tint[4] = {(float)nh_arg_double(args, argc, 11),
                             (float)nh_arg_double(args, argc, 12),
                             (float)nh_arg_double(args, argc, 13),
                             (float)nh_arg_double(args, argc, 14)};
            return renderer_3d_draw_model_textured(r, nh_arg_int(args, argc, 0),
                nh_arg_int(args, argc, 1), pos, rot, scale, tint,
                nh_arg_bool(args, argc, 15)) ? 1 : 0;
        }
        case NH_OP_R3D_LOAD_TEXTURE:
            return nh_r3d(h) ? (uint64_t)renderer_3d_load_texture(nh_r3d(h),
                nh_arg_string(args, argc, 0)) : 0;
        case NH_OP_R3D_FREE_TEXTURE: {
            Renderer3D *r = nh_r3d(h);
            int id = nh_arg_int(args, argc, 0);
            if (r && id > 0) { renderer_3d_free_texture(r, id); return 1; }
            return 0;
        }
        case NH_OP_R3D_SET_SHADER_MODE:
            if (!nh_r3d(h)) return 0;
            renderer_3d_set_shader_mode(nh_r3d(h), nh_arg_int(args, argc, 0));
            return 1;
        case NH_OP_R3D_SET_CUSTOM_SHADER:
            return (nh_r3d(h) && renderer_3d_set_custom_shader(nh_r3d(h),
                nh_arg_string(args, argc, 0))) ? 1 : 0;
        case NH_OP_R3D_SET_BUILTIN_SHADER_SOURCE: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 1; /* headless: no 3D module backend */
            return renderer_3d_set_builtin_shader_source(r,
                nh_arg_int(args, argc, 0), nh_arg_string(args, argc, 1),
                nh_arg_string(args, argc, 2)) ? 1 : 0;
        }
        case NH_OP_R3D_LOAD_SHADER:
            return (nh_r3d(h) && renderer_3d_load_shader(nh_r3d(h),
                nh_arg_string(args, argc, 0), nh_arg_string(args, argc, 1),
                nh_arg_string(args, argc, 2))) ? 1 : 0;
        case NH_OP_R3D_RELOAD_SHADERS:
            return (nh_r3d(h) && renderer_3d_reload_shaders(nh_r3d(h))) ? 1 : 0;
        case NH_OP_R3D_SHADER_LOADED:
            return (nh_r3d(h) && renderer_3d_has_shader(nh_r3d(h),
                nh_arg_string(args, argc, 0))) ? 1 : 0;
        case NH_OP_R3D_SET_SHADER_INVERT:
            if (!nh_r3d(h)) return 0;
            renderer_3d_set_shader_invert(nh_r3d(h),
                (float)nh_arg_double(args, argc, 0));
            return 1;
        case NH_OP_R3D_SET_SHADER_SCROLL:
            if (!nh_r3d(h)) return 0;
            renderer_3d_set_shader_scroll(nh_r3d(h),
                (float)nh_arg_double(args, argc, 0),
                (float)nh_arg_double(args, argc, 1));
            return 1;
        case NH_OP_R3D_SET_SKY: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            float top[3] = {(float)nh_arg_double(args, argc, 0),
                            (float)nh_arg_double(args, argc, 1),
                            (float)nh_arg_double(args, argc, 2)};
            float horizon[3] = {(float)nh_arg_double(args, argc, 3),
                                (float)nh_arg_double(args, argc, 4),
                                (float)nh_arg_double(args, argc, 5)};
            float ground_horizon[3] = {(float)nh_arg_double(args, argc, 6),
                                       (float)nh_arg_double(args, argc, 7),
                                       (float)nh_arg_double(args, argc, 8)};
            float ground_bottom[3] = {(float)nh_arg_double(args, argc, 9),
                                      (float)nh_arg_double(args, argc, 10),
                                      (float)nh_arg_double(args, argc, 11)};
            renderer_3d_set_sky(r, top, horizon, ground_horizon, ground_bottom,
                (float)nh_arg_double(args, argc, 12),
                (float)nh_arg_double(args, argc, 13),
                (float)nh_arg_double(args, argc, 14));
            return 1;
        }
        case NH_OP_R3D_CLEAR_SKY:
            if (!nh_r3d(h)) return 0;
            renderer_3d_clear_sky(nh_r3d(h));
            return 1;
        case NH_OP_R3D_SET_FOG: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            float color[3] = {(float)nh_arg_double(args, argc, 0),
                              (float)nh_arg_double(args, argc, 1),
                              (float)nh_arg_double(args, argc, 2)};
            renderer_3d_set_fog(r, color,
                (float)nh_arg_double(args, argc, 3),
                (float)nh_arg_double(args, argc, 4));
            return 1;
        }
        case NH_OP_R3D_CLEAR_FOG:
            if (!nh_r3d(h)) return 0;
            renderer_3d_clear_fog(nh_r3d(h));
            return 1;
        case NH_OP_R3D_SET_DRAW_DISTANCE:
            if (!nh_r3d(h)) return 0;
            renderer_3d_set_draw_distance(nh_r3d(h),
                (float)nh_arg_double(args, argc, 0));
            return 1;
        case NH_OP_R3D_SET_SHADOWS:
            if (!nh_r3d(h)) return 0;
            renderer_3d_set_shadows(nh_r3d(h), nh_arg_bool(args, argc, 0));
            return 1;
        case NH_OP_R3D_SET_SHADOW_RANGE:
            if (!nh_r3d(h)) return 0;
            renderer_3d_set_shadow_range(nh_r3d(h),
                (float)nh_arg_double(args, argc, 0));
            return 1;
        case NH_OP_R3D_SET_IGNORE_UNLIT:
            if (!nh_r3d(h)) return 0;
            renderer_3d_set_ignore_unlit(nh_r3d(h), nh_arg_bool(args, argc, 0));
            return 1;
        case NH_OP_R3D_SET_OCCLUSION_CULLING:
            if (!nh_r3d(h)) return 0;
            renderer_3d_set_occlusion_culling(nh_r3d(h),
                nh_arg_bool(args, argc, 0));
            return 1;
        case NH_OP_R3D_SET_OCCLUSION_CHUNK_SIZE:
            if (!nh_r3d(h)) return 0;
            renderer_3d_set_occlusion_chunk_size(nh_r3d(h),
                (float)nh_arg_double(args, argc, 0));
            return 1;
        case NH_OP_R3D_SET_OCCLUSION_QUERY_CAP:
            if (!nh_r3d(h)) return 0;
            renderer_3d_set_occlusion_query_cap(nh_r3d(h),
                nh_arg_int(args, argc, 0));
            return 1;
        case NH_OP_R3D_VISIBILITY_STAT: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            return (uint64_t)(int64_t)renderer_3d_get_visibility_stat(
                r, nh_arg_int(args, argc, 0));
        }
        case NH_OP_R3D_SET_CLEAR:
            if (!nh_r3d(h)) return 0;
            renderer_3d_set_clear_color(nh_r3d(h),
                (float)nh_arg_double(args, argc, 0),
                (float)nh_arg_double(args, argc, 1),
                (float)nh_arg_double(args, argc, 2),
                (float)nh_arg_double(args, argc, 3));
            return 1;
        case NH_OP_R3D_SET_MODEL_ANIMATION_INDEX: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            return renderer_3d_set_model_animation_index(r,
                nh_arg_int(args, argc, 0), nh_arg_int(args, argc, 1),
                (float)nh_arg_double(args, argc, 2)) ? 1 : 0;
        }
        case NH_OP_R3D_SET_MODEL_ANIMATION_NAME: {
            Renderer3D *r = nh_r3d(h);
            if (!r) return 0;
            const char *name = nh_arg_string(args, argc, 1);
            return renderer_3d_set_model_animation(r,
                nh_arg_int(args, argc, 0), name ? name : "",
                (float)nh_arg_double(args, argc, 2)) ? 1 : 0;
        }
        case NH_OP_R3D_END:
            if (!nh_r3d(h)) return 0;
            renderer_3d_end(nh_r3d(h));
            return 1;
        case NH_OP_INPUT_TEXT: return nh_set_string_cstr(ctx->input.text_input);
        case NH_OP_INPUT_TEXT_MODE:
            if (!h->renderer) return 0;
            return renderer_2d_set_text_input(h->renderer,
                       nh_arg_int(args, argc, 0) != 0) ? 1 : 0;
        case NH_OP_CLIPBOARD_GET:
#ifdef BFE_HAVE_SDL3
            { char *text = SDL_GetClipboardText(); if (!text) return 0;
              uint64_t out = nh_set_string_cstr(text); SDL_free(text); return out; }
#else
            return 0;
#endif
        case NH_OP_CLIPBOARD_SET:
#ifdef BFE_HAVE_SDL3
            return SDL_SetClipboardText(nh_arg_string(args, argc, 0)) ? 1 : 0;
#else
            return 0;
#endif
        case NH_OP_DISPLAY_CURSOR: {
            Renderer2DCursor cursor = (Renderer2DCursor)nh_arg_int(args, argc, 0);
            return (h->renderer && renderer_2d_set_cursor(h->renderer, cursor)) ? 1 : 0;
        }
        case NH_OP_LOAD_TEXTURE: {
            Renderer2DTexture t = h->renderer ? renderer_2d_load_texture(h->renderer, nh_arg_string(args, argc, 0)) : 0;
            return (uint64_t)t;
        }
        case NH_OP_FREE_TEXTURE:
            if (h->renderer) renderer_2d_free_texture(h->renderer, (Renderer2DTexture)nh_arg_int(args, argc, 0));
            return 0;
        case NH_OP_DRAW_TEXTURE:
            return (h->renderer && renderer_2d_draw_texture(h->renderer,
                (Renderer2DTexture)nh_arg_int(args, argc, 0),
                (float)nh_arg_double(args, argc, 1), (float)nh_arg_double(args, argc, 2),
                (float)nh_arg_double(args, argc, 3), (float)nh_arg_double(args, argc, 4),
                (float)nh_arg_double(args, argc, 5), (float)nh_arg_double(args, argc, 6),
                (float)nh_arg_double(args, argc, 7))) ? 1 : 0;
        case NH_OP_DRAW_TEXTURE_REGION:
            return (h->renderer && renderer_2d_draw_texture_region_rotated(h->renderer,
                (Renderer2DTexture)nh_arg_int(args, argc, 0),
                (float)nh_arg_double(args, argc, 1), (float)nh_arg_double(args, argc, 2),
                (float)nh_arg_double(args, argc, 3), (float)nh_arg_double(args, argc, 4),
                (float)nh_arg_double(args, argc, 5), (float)nh_arg_double(args, argc, 6),
                (float)nh_arg_double(args, argc, 7), (float)nh_arg_double(args, argc, 8),
                nh_arg_bool(args, argc, 9), nh_arg_bool(args, argc, 10),
                (float)nh_arg_double(args, argc, 11))) ? 1 : 0;
        case NH_OP_GRADIENT_ATLAS:
            return h->renderer ? (uint64_t)renderer_2d_gradient_atlas(h->renderer) : 0;
        case NH_OP_IMAGE_WIDTH:
        case NH_OP_IMAGE_HEIGHT: {
            int w = 0, h0 = 0;
            if (!renderer_2d_image_size(nh_arg_string(args, argc, 0), &w, &h0)) return 0;
            return (uint64_t)(op == NH_OP_IMAGE_WIDTH ? w : h0);
        }
        case NH_OP_IMAGE_PIXEL_R:
        case NH_OP_IMAGE_PIXEL_G:
        case NH_OP_IMAGE_PIXEL_B:
        case NH_OP_IMAGE_PIXEL_A: {
            const char *path = nh_arg_string(args, argc, 0);
            int x = nh_arg_int(args, argc, 1), y = nh_arg_int(args, argc, 2);
            if (!renderer_2d_image_pixel(path, x, y, h->pixel)) return 0;
            int idx = op == NH_OP_IMAGE_PIXEL_R ? 0 : op == NH_OP_IMAGE_PIXEL_G ? 1 :
                      op == NH_OP_IMAGE_PIXEL_B ? 2 : 3;
            return (uint64_t)h->pixel[idx];
        }
        case NH_OP_PALETTE_CLEAR: h->palette_count = 0; return 0;
        case NH_OP_PALETTE_ADD:
            if (h->palette_count < 64) {
                unsigned i = h->palette_count++;
                for (int c = 0; c < 3; c++) {
                    h->palette_from[i][c] = (float)nh_arg_int(args, argc, c);
                    h->palette_to[i][c] = (float)nh_arg_int(args, argc, 3 + c);
                }
            }
            return 0;
        case NH_OP_LOAD_PALETTE_TEXTURE: {
            Renderer2DColorSwap swaps[64];
            for (unsigned i = 0; i < h->palette_count; i++) {
                for (int c = 0; c < 3; c++) {
                    swaps[i].from[c] = (uint8_t)h->palette_from[i][c];
                    swaps[i].to[c] = (uint8_t)h->palette_to[i][c];
                }
            }
            Renderer2DTexture t = h->renderer ? renderer_2d_load_palette_texture(
                h->renderer, nh_arg_string(args, argc, 0), swaps, h->palette_count) : 0;
            return (uint64_t)t;
        }
        case NH_OP_RENDERER_LOAD_VECTOR: {
            int width = nh_arg_int(args, argc, 0);
            int height = nh_arg_int(args, argc, 1);
            float scale_x = (float)nh_arg_double(args, argc, 2);
            float scale_y = (float)nh_arg_double(args, argc, 3);
            bool use_palette = nh_arg_bool(args, argc, 4);
            Renderer2DColorSwap swaps[64];
            unsigned swap_count = 0;
            if (use_palette) {
                swap_count = h->palette_count;
                for (unsigned i = 0; i < swap_count; i++) {
                    for (int c = 0; c < 3; c++) {
                        swaps[i].from[c] = (uint8_t)h->palette_from[i][c];
                        swaps[i].to[c] = (uint8_t)h->palette_to[i][c];
                    }
                }
            }
            uint8_t *pixels = NULL;
            bool rasterized = vector_rasterize_rgba(h->stage, h->stage_count,
                width, height, scale_x, scale_y, &pixels);
            Renderer2DTexture t = 0;
            if (rasterized && h->renderer)
                t = renderer_2d_load_rgba_texture(h->renderer, pixels,
                    width, height, use_palette ? swaps : NULL, swap_count);
            free(pixels);
            h->stage_count = 0;
            return (uint64_t)t;
        }
        case NH_OP_VESSEL_CONFIGURE: {
            const char *id = nh_arg_string(args, argc, 0);
            snprintf(ctx->project_id, sizeof(ctx->project_id), "%s", id ? id : "");
            ctx->project_save_schema = nh_arg_int(args, argc, 1);
            if (ctx->project_save_schema <= 0) ctx->project_save_schema = 1;
            return 0;
        }
        case NH_OP_VESSEL_SAVE:
            return vessel_save_data(ctx, nh_arg_string(args, argc, 0),
                                    nh_arg_string(args, argc, 1),
                                    strlen(nh_arg_string(args, argc, 1))) ? 1 : 0;
        case NH_OP_VESSEL_LOAD: {
            char *plain = NULL;
            size_t length = 0;
            bool missing = false;
            int rc = vessel_load_data(ctx, nh_arg_string(args, argc, 0),
                                      &plain, &length, &missing);
            if (rc > 0 && missing) return 0;
            if (rc != 0) return 2;
            snprintf(h->vessel_load_buffer, sizeof(h->vessel_load_buffer), "%s",
                     plain ? plain : "");
            if (plain) {
                crypto_wipe(plain, length);
                free(plain);
            }
            return 1;
        }
        case NH_OP_VESSEL_LOAD_DATA:
            return nh_set_string_cstr(h->vessel_load_buffer);
        case NH_OP_VESSEL_PATH: {
            char path[PATH_MAX];
            if (!vessel_slot_path(ctx, nh_arg_string(args, argc, 0),
                                  path, sizeof(path)))
                return 0;
            return nh_set_string_cstr(path);
        }
        case NH_OP_VESSEL_DIRECTORY: {
            char dir[PATH_MAX];
            if (!vessel_save_directory(ctx, dir, sizeof(dir))) return 0;
            return nh_set_string_cstr(dir);
        }
        case NH_OP_VESSEL_EXISTS:
            return vessel_slot_exists(ctx, nh_arg_string(args, argc, 0)) ? 1 : 0;
        case NH_OP_VESSEL_DELETE:
            return vessel_slot_delete(ctx, nh_arg_string(args, argc, 0)) ? 1 : 0;
        case NH_OP_FILE_APPEND: {
            const char *path = nh_arg_string(args, argc, 0);
            const char *text = nh_arg_string(args, argc, 1);
            FILE *f = fopen(path, "ab");
            if (!f) return 0;
            size_t len = strlen(text);
            bool ok = fwrite(text, 1, len, f) == len;
            fclose(f);
            return ok ? 1 : 0;
        }
        case NH_OP_LOAD_MODULE:
            return nh_load_module(h, nh_arg_string(args, argc, 0)) ? 1 : 0;
        case NH_OP_PLATFORM_INIT:
            return nh_init_platform(h, args, argc) ? 1 : 0;
        case NH_OP_PROFILE_OPEN: {
            const char *session = nh_profile_open_main(nh_arg_string(args, argc, 0));
            return session ? nh_set_string_cstr(session) : 0;
        }
        case NH_OP_PROFILE_APPEND:
            return (uint64_t)(int64_t)nh_profile_append_main(nh_arg_string(args, argc, 0));
        case NH_OP_PROFILE_APPEND_MAP:
            return (uint64_t)(int64_t)nh_profile_append_map(nh_arg_string(args, argc, 0));
        case NH_OP_PROFILE_CLOSE:
            nh_profile_close_files();
            return 1;
        case NH_OP_USABLE_RECT_X:
        case NH_OP_USABLE_RECT_Y:
        case NH_OP_USABLE_RECT_W:
        case NH_OP_USABLE_RECT_H: {
            int b[4] = {0,0,0,0};
            if (h->renderer) renderer_2d_display_usable_bounds(h->renderer, b);
            memcpy(h->usable, b, sizeof(b));
            int idx = op == NH_OP_USABLE_RECT_X ? 0 : op == NH_OP_USABLE_RECT_Y ? 1 :
                      op == NH_OP_USABLE_RECT_W ? 2 : 3;
            return (uint64_t)(int64_t)h->usable[idx];
        }
        case NH_OP_MODEL_BOUND: {
            int id = nh_arg_int(args, argc, 0), comp = nh_arg_int(args, argc, 1);
            float bounds[6] = {0,0,0,0,0,0};
            if (h->renderer3d) renderer_3d_model_bounds(h->renderer3d, id, bounds);
            memcpy(h->bounds, bounds, sizeof(bounds));
            if (comp < 0 || comp >= 6) comp = 0;
            return nh_double_bits((double)h->bounds[comp]);
        }
        case NH_OP_MODEL_ANIM_COUNT:
            return h->renderer3d ?
                (uint64_t)renderer_3d_model_animation_count(h->renderer3d, nh_arg_int(args, argc, 0)) : 0;
        case NH_OP_MODEL_ANIM_NAME: {
            const char *name = h->renderer3d ?
                renderer_3d_model_animation_name(h->renderer3d, nh_arg_int(args, argc, 0),
                                                 nh_arg_int(args, argc, 1)) : NULL;
            return name ? nh_set_string_cstr(name) : 0;
        }
        case NH_OP_MODEL_ANIM_DURATION:
            return nh_double_bits(h->renderer3d ?
                (double)renderer_3d_model_animation_duration(h->renderer3d,
                    nh_arg_int(args, argc, 0), nh_arg_int(args, argc, 1)) : 0.0);
        case NH_OP_EXIT_OK: nh_exit_with_status(h, 0); return 0;
        case NH_OP_EXIT_FAIL: nh_exit_with_status(h, 1); return 0;
        default: return 0;
    }
}

static bool nh_locate_runtime(char *out, size_t out_size, const char *argv0) {
    const char *env = getenv("BFE_NATIVE_RUNTIME");
    if (env && *env) { snprintf(out, out_size, "%s", env); return true; }
    char dir[PATH_MAX];
#ifdef _WIN32
    char module_path[PATH_MAX];
    if (GetModuleFileNameA(NULL, module_path, (DWORD)sizeof(module_path)) > 0) {
        snprintf(dir, sizeof(dir), "%s", module_path);
        char *slash = strrchr(dir, '\\');
        char *slash2 = strrchr(dir, '/');
        if (slash2 > slash) slash = slash2;
        if (slash) *slash = '\0'; else strcpy(dir, ".");
    } else {
        snprintf(dir, sizeof(dir), "%s", argv0 ? argv0 : ".");
        char *slash = strrchr(dir, '\\');
        char *slash2 = strrchr(dir, '/');
        if (slash2 > slash) slash = slash2;
        if (slash) *slash = '\0'; else strcpy(dir, ".");
    }
#else
    snprintf(dir, sizeof(dir), "%s", argv0 ? argv0 : ".");
    char *slash = strrchr(dir, '/');
    if (slash) *slash = '\0'; else strcpy(dir, ".");
#endif
    const char *cands[] = {
#ifdef _WIN32
        "bluestone-runtime-native.exe",
        "../bin/bluestone-runtime-native.exe",
        "bin/bluestone-runtime-native.exe",
        "bluestone-runtime-native",
        "../bin/bluestone-runtime-native",
        "bin/bluestone-runtime-native"
#else
        "bluestone-runtime-native",
        "../bin/bluestone-runtime-native",
        "bin/bluestone-runtime-native"
#endif
    };
    for (size_t i = 0; i < sizeof(cands)/sizeof(cands[0]); i++) {
        char path[PATH_MAX];
        snprintf(path, sizeof(path), "%s/%s", dir, cands[i]);
        if (bfe_path_readable(path)) {
            snprintf(out, out_size, "%s", path);
            return true;
        }
    }
#ifdef _WIN32
    const char *fallbacks[] = {
        "build/windows-msvc/bin/bluestone-runtime-native.exe",
        "build/windows-release/bin/bluestone-runtime-native.exe",
        "build/windows-debug/bin/bluestone-runtime-native.exe",
        "build/bin/bluestone-runtime-native.exe",
        "bluestone-runtime-native.exe"
    };
#else
    const char *fallbacks[] = {
        "build/linux-headless-release/bin/bluestone-runtime-native",
        "build/bin/bluestone-runtime-native"
    };
#endif
    for (size_t i = 0; i < sizeof(fallbacks)/sizeof(fallbacks[0]); i++) {
        if (bfe_path_readable(fallbacks[i])) {
            snprintf(out, out_size, "%s", fallbacks[i]);
            return true;
        }
    }
    return false;
}

static bool nh_load_module(NativeRuntimeHost *h, const char *name) {
    if (!h || !h->ctx || !name || !*name) return false;
    GameContext *ctx = h->ctx;
    for (int i = 0; i < ctx->module_count; i++) {
        if (ctx->modules[i].module && ctx->modules[i].module->name &&
            strcmp(ctx->modules[i].module->name, name) == 0)
            return true;
    }
    for (size_t i = 0; i < platform_module_count(); i++) {
        const PlatformModule *mod = platform_module_at(i);
        if (!mod || !mod->name || strcmp(mod->name, name) != 0) continue;
        if (h->headless && (strcmp(mod->name, "renderer") == 0 ||
                            strcmp(mod->name, "renderer3d") == 0 ||
                            strcmp(mod->name, "sound") == 0))
            return true;
        void *backend = mod->create();
        if (!backend) return false;
        if (ctx->module_count >= 16) { mod->destroy(&backend); return false; }
        ctx->modules[ctx->module_count].backend = backend;
        ctx->modules[ctx->module_count].module = mod;
        ctx->module_count++;
        if (strcmp(mod->name, "renderer") == 0) h->renderer = backend;
        if (strcmp(mod->name, "renderer3d") == 0) h->renderer3d = backend;
        const char *cli_env = getenv("BFE_NATIVE_CLI");
        FILE *out = (cli_env && strcmp(cli_env, "1") == 0) ? stderr : stdout;
        fprintf(out, "[NATIVE] Module loaded: %s\n", mod->name);
        fflush(out);
        return true;
    }
    return true;
}

static bool nh_init_platform(NativeRuntimeHost *h, const uint64_t *args, uint64_t argc) {
    if (!h || !h->ctx) return false;
    GameContext *ctx = h->ctx;
    if (h->renderer) {
        int width = nh_arg_int(args, argc, 0);
        int height = nh_arg_int(args, argc, 1);
        const char *title = nh_arg_string(args, argc, 2);
        bool fullscreen = nh_arg_int(args, argc, 3) != 0;
        bool vsync = nh_arg_int(args, argc, 4) != 0;
        if (width <= 0) width = 1280;
        if (height <= 0) height = 720;
        if (!title || !*title) title = "BlueFountain";
        if (!renderer_2d_init(h->renderer, width, height, title)) return false;
        if (fullscreen)
            renderer_2d_set_window_mode(h->renderer, RENDERER2D_WINDOW_FULLSCREEN);
        renderer_2d_set_vsync(h->renderer, vsync);
    }
    for (int i = 0; i < ctx->module_count; i++) {
        const PlatformModule *mod = ctx->modules[i].module;
        void *backend = ctx->modules[i].backend;
        if (!mod || !mod->init || !backend) continue;
        if (strcmp(mod->name, "renderer") == 0) continue;
        if (!mod->init(backend, ctx)) {
            /* Optional platform modules (e.g. audio with no device) must not
               abort startup; the old host logged and continued. */
            fprintf(stderr, "[NATIVE] Module '%s': init() failed\n", mod->name);
        }
    }
    h->modules_loaded = true;
    return true;
}

bool native_runtime_supported(void) { return true; }

static void nh_raise_stack_limit(void) {
#ifndef _WIN32
    struct rlimit rl;
    if (getrlimit(RLIMIT_STACK, &rl) != 0) return;
    rlim_t want = (rlim_t)256 * 1024 * 1024;
    if (rl.rlim_max != RLIM_INFINITY && want > rl.rlim_max) want = rl.rlim_max;
    if (rl.rlim_cur == RLIM_INFINITY || rl.rlim_cur >= want) return;
    rl.rlim_cur = want;
    (void)setrlimit(RLIMIT_STACK, &rl);
#endif
}

typedef struct {
    void *mapped;
    size_t mapped_size;
    void *entry;
} NhRuntimeImage;

#ifdef _WIN32
static bool nh_pe_rva_in_bounds(uint32_t rva, size_t need, size_t image_size) {
    return (uint64_t)rva + (uint64_t)need <= (uint64_t)image_size;
}

static bool nh_load_pe_runtime_image(const char *path, NhRuntimeImage *image) {
    size_t file_size = 0;
    unsigned char *data = bfe_file_read_all(path, &file_size);
    if (!data || file_size < sizeof(IMAGE_DOS_HEADER)) {
        fprintf(stderr, "[NATIVE] Could not read native runtime image: %s\n", path);
        free(data);
        return false;
    }
    IMAGE_DOS_HEADER dos;
    memcpy(&dos, data, sizeof(dos));
    if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0) {
        fprintf(stderr, "[NATIVE] Invalid native runtime PE image: %s\n", path);
        free(data);
        return false;
    }
    size_t pe_offset = (size_t)dos.e_lfanew;
    if (pe_offset + 4 + sizeof(IMAGE_FILE_HEADER) > file_size ||
        memcmp(data + pe_offset, "PE\0\0", 4) != 0) {
        fprintf(stderr, "[NATIVE] Invalid native runtime PE image: %s\n", path);
        free(data);
        return false;
    }
    IMAGE_FILE_HEADER file_header;
    memcpy(&file_header, data + pe_offset + 4, sizeof(file_header));
    size_t opt_offset = pe_offset + 4 + sizeof(file_header);
    if (opt_offset + sizeof(IMAGE_OPTIONAL_HEADER64) > file_size) {
        fprintf(stderr, "[NATIVE] Invalid native runtime PE image: %s\n", path);
        free(data);
        return false;
    }
    IMAGE_OPTIONAL_HEADER64 opt;
    memcpy(&opt, data + opt_offset, sizeof(opt));
    if (file_header.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        opt.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        opt.SizeOfImage == 0 || opt.SizeOfHeaders > file_size ||
        opt.AddressOfEntryPoint >= opt.SizeOfImage ||
        opt.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_BASERELOC) {
        fprintf(stderr, "[NATIVE] Invalid or unsupported native runtime PE image: %s\n",
                path);
        free(data);
        return false;
    }
    size_t sections_offset = opt_offset + file_header.SizeOfOptionalHeader;
    size_t section_count = (size_t)file_header.NumberOfSections;
    if (sections_offset + section_count * sizeof(IMAGE_SECTION_HEADER) > file_size) {
        fprintf(stderr, "[NATIVE] Invalid section table in runtime PE image: %s\n", path);
        free(data);
        return false;
    }
    const IMAGE_SECTION_HEADER *sections =
        (const IMAGE_SECTION_HEADER *)(data + sections_offset);
    void *base = VirtualAlloc(NULL, (SIZE_T)opt.SizeOfImage,
                              MEM_RESERVE | MEM_COMMIT,
                              PAGE_EXECUTE_READWRITE);
    if (!base) {
        fprintf(stderr, "[NATIVE] Could not map runtime PE image: error %lu\n",
                (unsigned long)GetLastError());
        free(data);
        return false;
    }
    bool ok = true;
    if (ok) memcpy(base, data, (size_t)opt.SizeOfHeaders);
    for (size_t i = 0; ok && i < section_count; i++) {
        const IMAGE_SECTION_HEADER *section = &sections[i];
        if (section->SizeOfRawData == 0 || section->PointerToRawData == 0) continue;
        if ((uint64_t)section->PointerToRawData + section->SizeOfRawData > file_size ||
            !nh_pe_rva_in_bounds(section->VirtualAddress, section->SizeOfRawData,
                                 opt.SizeOfImage)) {
            fprintf(stderr, "[NATIVE] Invalid section in runtime PE image: %s\n", path);
            ok = false;
            break;
        }
        memcpy((unsigned char *)base + section->VirtualAddress,
               data + section->PointerToRawData, section->SizeOfRawData);
    }
    if (ok) {
        IMAGE_DATA_DIRECTORY relocs = opt.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
        uint64_t preferred_base = (uint64_t)opt.ImageBase;
        uint64_t actual_base = (uint64_t)(uintptr_t)base;
        uint64_t delta = actual_base - preferred_base;
        if (relocs.VirtualAddress && relocs.Size) {
            uint32_t offset = 0;
            while (offset < relocs.Size) {
                if (!nh_pe_rva_in_bounds(relocs.VirtualAddress + offset,
                                         sizeof(IMAGE_BASE_RELOCATION),
                                         opt.SizeOfImage)) {
                    fprintf(stderr, "[NATIVE] Truncated relocation table in runtime PE image\n");
                    ok = false;
                    break;
                }
                IMAGE_BASE_RELOCATION block;
                memcpy(&block,
                       (unsigned char *)base + relocs.VirtualAddress + offset,
                       sizeof(block));
                if (block.SizeOfBlock < sizeof(IMAGE_BASE_RELOCATION) ||
                    block.SizeOfBlock > relocs.Size - offset) {
                    fprintf(stderr, "[NATIVE] Invalid relocation block in runtime PE image\n");
                    ok = false;
                    break;
                }
                size_t count = (block.SizeOfBlock - sizeof(block)) / sizeof(WORD);
                for (size_t index = 0; index < count; index++) {
                    uint16_t entry = 0;
                    memcpy(&entry,
                           (unsigned char *)base + relocs.VirtualAddress + offset +
                               sizeof(block) + index * sizeof(WORD),
                           sizeof(entry));
                    uint16_t type = (uint16_t)(entry >> 12);
                    uint16_t off = (uint16_t)(entry & 0x0fffu);
                    if (type == IMAGE_REL_BASED_ABSOLUTE) continue;
                    if (type != IMAGE_REL_BASED_DIR64) {
                        fprintf(stderr, "[NATIVE] Unsupported relocation type %u in runtime PE image\n",
                                (unsigned)type);
                        ok = false;
                        break;
                    }
                    uint32_t slot_rva = block.VirtualAddress + off;
                    if (!nh_pe_rva_in_bounds(slot_rva, sizeof(uint64_t),
                                             opt.SizeOfImage)) {
                        fprintf(stderr, "[NATIVE] Relocation outside runtime PE image\n");
                        ok = false;
                        break;
                    }
                    uint64_t value = 0;
                    memcpy(&value, (unsigned char *)base + slot_rva, sizeof(value));
                    value += delta;
                    memcpy((unsigned char *)base + slot_rva, &value, sizeof(value));
                }
                if (!ok) break;
                offset += block.SizeOfBlock;
            }
        } else if (delta != 0) {
            fprintf(stderr, "[NATIVE] Runtime PE image has no base relocations\n");
            ok = false;
        }
    }
    if (ok) {
        IMAGE_DATA_DIRECTORY imports = opt.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (imports.VirtualAddress && imports.Size) {
            for (uint32_t offset = 0;; offset += sizeof(IMAGE_IMPORT_DESCRIPTOR)) {
                if (!nh_pe_rva_in_bounds(imports.VirtualAddress + offset,
                                         sizeof(IMAGE_IMPORT_DESCRIPTOR),
                                         opt.SizeOfImage)) {
                    fprintf(stderr, "[NATIVE] Truncated import table in runtime PE image\n");
                    ok = false;
                    break;
                }
                IMAGE_IMPORT_DESCRIPTOR desc;
                memcpy(&desc, (unsigned char *)base + imports.VirtualAddress + offset,
                       sizeof(desc));
                if (desc.Name == 0 && desc.FirstThunk == 0) break;
                if (desc.Name == 0 || desc.FirstThunk == 0 ||
                    !nh_pe_rva_in_bounds(desc.Name, 1, opt.SizeOfImage)) {
                    fprintf(stderr, "[NATIVE] Invalid import descriptor in runtime PE image\n");
                    ok = false;
                    break;
                }
                const char *dll = (const char *)((unsigned char *)base + desc.Name);
                HMODULE lib = LoadLibraryA(dll);
                if (!lib) {
                    fprintf(stderr, "[NATIVE] Could not load runtime import library: %s\n", dll);
                    ok = false;
                    break;
                }
                uint32_t thunk_rva = desc.OriginalFirstThunk ?
                    desc.OriginalFirstThunk : desc.FirstThunk;
                for (size_t index = 0;; index++) {
                    if (!nh_pe_rva_in_bounds(thunk_rva + (uint32_t)(index * 8), 8,
                                             opt.SizeOfImage) ||
                        !nh_pe_rva_in_bounds(desc.FirstThunk + (uint32_t)(index * 8), 8,
                                             opt.SizeOfImage)) {
                        fprintf(stderr, "[NATIVE] Invalid import thunk in runtime PE image\n");
                        ok = false;
                        break;
                    }
                    uint64_t value = 0;
                    memcpy(&value, (unsigned char *)base + thunk_rva + index * 8, 8);
                    if (value == 0) break;
                    FARPROC proc = NULL;
                    if (value & IMAGE_ORDINAL_FLAG64) {
                        proc = GetProcAddress(lib, (LPCSTR)(uintptr_t)(value & 0xffffu));
                    } else {
                        uint32_t name_rva = (uint32_t)value;
                        if (!nh_pe_rva_in_bounds(name_rva, sizeof(WORD),
                                                 opt.SizeOfImage)) {
                            ok = false;
                            break;
                        }
                        const char *import_name = (const char *)
                            ((unsigned char *)base + name_rva + sizeof(WORD));
                        proc = GetProcAddress(lib, import_name);
                    }
                    if (!proc) {
                        fprintf(stderr, "[NATIVE] Unresolved runtime import in %s\n", dll);
                        ok = false;
                        break;
                    }
                    uint64_t address = (uint64_t)(uintptr_t)proc;
                    memcpy((unsigned char *)base + desc.FirstThunk + index * 8,
                           &address, 8);
                }
                if (!ok) break;
            }
        }
    }
    if (ok) {
        for (size_t i = 0; i < section_count; i++) {
            const IMAGE_SECTION_HEADER *section = &sections[i];
            if (section->VirtualAddress >= opt.SizeOfImage) continue;
            size_t length = section->Misc.VirtualSize;
            if (section->SizeOfRawData > length) length = section->SizeOfRawData;
            if (length == 0) continue;
            if (length > opt.SizeOfImage - section->VirtualAddress)
                length = opt.SizeOfImage - section->VirtualAddress;
            DWORD protect = PAGE_READONLY;
            if (section->Characteristics & IMAGE_SCN_MEM_EXECUTE) {
                protect = (section->Characteristics & IMAGE_SCN_MEM_WRITE) ?
                    PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ;
            } else if (section->Characteristics & IMAGE_SCN_MEM_WRITE) {
                protect = PAGE_READWRITE;
            }
            DWORD old_protect = 0;
            VirtualProtect((unsigned char *)base + section->VirtualAddress,
                           length, protect, &old_protect);
        }
    }
    free(data);
    if (!ok) {
        VirtualFree(base, 0, MEM_RELEASE);
        return false;
    }
    image->mapped = base;
    image->mapped_size = (size_t)opt.SizeOfImage;
    image->entry = (unsigned char *)base + opt.AddressOfEntryPoint;
    return true;
}
#else
static bool nh_load_elf_runtime_image(const char *path, NhRuntimeImage *out) {
    size_t image_size = 0;
    unsigned char *image = bfe_file_read_all(path, &image_size);
    if (!image || image_size == 0) {
        free(image);
        fprintf(stderr, "[NATIVE] Could not read native runtime image: %s\n", path);
        return false;
    }
#if defined(__aarch64__)
    const unsigned char expected_machine = 183; /* EM_AARCH64 */
#else
    const unsigned char expected_machine = 62;  /* EM_X86_64 */
#endif
    if (image_size < 120 || memcmp(image, "\x7f" "ELF", 4) != 0 ||
        image[4] != 2 || image[5] != 1 || image[18] != expected_machine ||
        image[19] != 0) {
        fprintf(stderr, "[NATIVE] Invalid native runtime ELF image: %s\n", path);
        free(image); return false;
    }
    uint64_t entry = 0, phoff = 0, vaddr = 0, p_offset = 0, filesz = 0, memsz = 0;
    uint16_t phentsize = 0, phnum = 0;
    memcpy(&entry, image + 24, 8); memcpy(&phoff, image + 32, 8);
    memcpy(&phentsize, image + 54, 2); memcpy(&phnum, image + 56, 2);
    if (phnum != 1 || phoff + phentsize > image_size) { free(image); return false; }
    const unsigned char *ph = image + phoff;
    uint32_t p_type = 0, p_flags = 0;
    memcpy(&p_type, ph, 4); memcpy(&p_flags, ph + 4, 4);
    memcpy(&p_offset, ph + 8, 8); memcpy(&vaddr, ph + 16, 8);
    memcpy(&filesz, ph + 32, 8); memcpy(&memsz, ph + 40, 8);
    if (p_type != 1 || !(p_flags & 1) || vaddr == 0 || memsz < filesz ||
        p_offset + filesz > image_size || entry < vaddr || entry >= vaddr + memsz) {
        free(image); return false;
    }
    void *mapped = mmap((void *)(uintptr_t)vaddr, (size_t)memsz,
        PROT_READ | PROT_WRITE | PROT_EXEC,
        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (mapped == MAP_FAILED) {
        fprintf(stderr, "[NATIVE] Could not map runtime at 0x%llx: %s\n",
                (unsigned long long)vaddr, strerror(errno));
        free(image); return false;
    }
    memcpy(mapped, image + p_offset, (size_t)filesz);
    free(image);
    out->mapped = mapped;
    out->mapped_size = (size_t)memsz;
    out->entry = (void *)(uintptr_t)entry;
    return true;
}
#endif

static bool nh_runtime_image_load(const char *path, NhRuntimeImage *image) {
    memset(image, 0, sizeof(*image));
#ifdef _WIN32
    return nh_load_pe_runtime_image(path, image);
#else
    return nh_load_elf_runtime_image(path, image);
#endif
}

static void nh_runtime_image_unload(NhRuntimeImage *image) {
    if (!image || !image->mapped) return;
#ifdef _WIN32
    VirtualFree(image->mapped, 0, MEM_RELEASE);
#else
    munmap(image->mapped, image->mapped_size);
#endif
    image->mapped = NULL;
    image->mapped_size = 0;
    image->entry = NULL;
}

bool native_runtime_host_run(const char *game_file, const char *argv0) {
    setvbuf(stdout, NULL, _IONBF, 0);
    nh_raise_stack_limit();
    char image_path[PATH_MAX];
    if (!nh_locate_runtime(image_path, sizeof(image_path), argv0)) {
        fprintf(stderr, "[NATIVE] Could not find bluestone-runtime-native image (set BFE_NATIVE_RUNTIME)\n");
        return false;
    }
    NhRuntimeImage image;
    if (!nh_runtime_image_load(image_path, &image)) return false;

    NativeRuntimeHost host; memset(&host, 0, sizeof(host));
    g_host = &host;
    GameContext *ctx = calloc(1, sizeof(*ctx));
    if (!ctx) {
        g_host = NULL;
        nh_runtime_image_unload(&image);
        return false;
    }
    host.ctx = ctx;
    snprintf(host.runtime_image_path, sizeof(host.runtime_image_path),
             "%s", image_path);
    input_init(&ctx->input);
    ctx->project_save_schema = 1;

    const char *headless_env = getenv("BFE_NATIVE_HEADLESS");
    bool headless = headless_env && strcmp(headless_env, "1") == 0;
    const char *cli_env = getenv("BFE_NATIVE_CLI");
    bool cli_mode = cli_env && strcmp(cli_env, "1") == 0;
    host.headless = headless || cli_mode;

    static char arg0[PATH_MAX];
    snprintf(arg0, sizeof(arg0), "%s", argv0 && *argv0 ? argv0 : "game");
    char *argv_native[3] = {
        arg0, (char *)(game_file ? game_file : "examples/launcher.beal"), NULL
    };
#ifdef _WIN32
    char **envp = _environ;
#else
    extern char **environ;
    char **envp = environ;
#endif
    NativeRuntimeBoot boot = { (uint64_t)(uintptr_t)&nh_dispatch, 2,
                               (uint64_t)(uintptr_t)argv_native,
                               (uint64_t)(uintptr_t)envp };
    host.running = true; host.exit_status = 0;
    int jumped = setjmp(host.exit_env);
    if (jumped == 0) {
        bfe_native_call(image.entry, &boot);
        host.exit_status = 0;
    }
    bool ok = host.exit_status == 0;
    nh_profile_close_files();
    input_shutdown(&ctx->input);
    for (int i = ctx->module_count - 1; i >= 0; i--) {
        if (ctx->modules[i].module && ctx->modules[i].module->shutdown)
            ctx->modules[i].module->shutdown(ctx->modules[i].backend, ctx);
        if (ctx->modules[i].module && ctx->modules[i].module->destroy)
            ctx->modules[i].module->destroy(&ctx->modules[i].backend);
    }
    nh_export_dir_clear(&host);
    bfe_export_reset();
    free(host.stage);
    free(ctx);
    g_host = NULL;
    nh_runtime_image_unload(&image);
    return ok;
}
#else
bool native_runtime_supported(void) { return false; }
bool native_runtime_host_run(const char *game_file, const char *argv0) {
    (void)game_file; (void)argv0;
    return false;
}
#endif
