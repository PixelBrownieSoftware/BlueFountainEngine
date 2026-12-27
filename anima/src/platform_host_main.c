/*
 * BlueFountainEngine headless platform host.
 *
 * A small grey-box host for Blue Stone Forge BFEP payload bundles on Linux
 * x86-64.  It verifies the BFEP envelope (header SHA-256, payload SHA-256,
 * target, capability mask and host id), maps the payload's single executable
 * PT_LOAD segment, and calls its entry point with the host boot descriptor.
 * Payload programs are freestanding and use direct Linux syscalls; simple
 * platform-host services (exit status) are routed through a small dispatch
 * function.  Engine renderer/audio/input host bindings are intentionally not
 * part of this minimal compiler host yet.
 */
#define _GNU_SOURCE
#include "file_util.h"
#include <errno.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#ifndef BFE_PLATFORM_HOST_VERSION
#define BFE_PLATFORM_HOST_VERSION "0.0.0-dev"
#endif
#ifndef BFE_PLATFORM_HOST_TARGET
#define BFE_PLATFORM_HOST_TARGET "unknown-target"
#endif
#ifndef BFE_PLATFORM_HOST_BACKEND
#define BFE_PLATFORM_HOST_BACKEND "HEADLESS"
#endif
#ifndef BFE_PLATFORM_HOST_ABI
#define BFE_PLATFORM_HOST_ABI 1
#endif
#ifndef BFE_PLATFORM_HOST_CAPABILITIES
#define BFE_PLATFORM_HOST_CAPABILITIES 63u
#endif

#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif

typedef struct {
    uint64_t host_call;
    uint64_t argc;
    uint64_t argv;
    uint64_t envp;
} HostBoot;

static jmp_buf g_exit_env;
static int g_exit_status = 1;

static uint64_t host_dispatch(uint64_t op, uint64_t *args, uint64_t argc) {
    (void)args;
    (void)argc;
    if (op == 100) {
        g_exit_status = 0;
        longjmp(g_exit_env, 1);
    }
    if (op == 101) {
        g_exit_status = 1;
        longjmp(g_exit_env, 1);
    }
    /* Unsupported host services return nil-ish zero. */
    return 0;
}

/*
 * Call the payload entry point with the values the generated prologue checks:
 * r10 = 0x5245464e41544956 and r11 = ~r10.  rdi holds &HostBoot.
 */
static void call_payload(void *entry, HostBoot *boot) {
    __asm__ volatile(
        "xor %%rdx, %%rdx\n"
        :
        :
        : "memory");
    __asm__ volatile(
        "mov %0, %%rdi\n"
        "mov %1, %%rax\n"
        "movabs $0x5245464e41544956, %%r10\n"
        "movabs $0xadbab9b1beabb6a9, %%r11\n"
        "call *%%rax\n"
        :
        : "r"(boot), "r"(entry)
        : "rax", "rcx", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11",
          "memory");
}

static uint16_t host_u16le(const unsigned char *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t host_u32le(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t host_u64le(const unsigned char *p) {
    return (uint64_t)host_u32le(p) | ((uint64_t)host_u32le(p + 4) << 32);
}

static uint32_t rotr32(uint32_t x, unsigned n) {
    return (x >> n) | (x << (32u - n));
}

static void sha256_block(uint32_t state[8], const unsigned char block[64]) {
    static const uint32_t k[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
        0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
        0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
        0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
        0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
        0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
        0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
        0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
        0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
    };
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24) |
               ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) |
               (uint32_t)block[i * 4 + 3];
    }
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^
                      (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^
                      (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (int i = 0; i < 64; i++) {
        uint32_t s1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t t1 = h + s1 + ch + k[i] + w[i];
        uint32_t s0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = s0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;
}

static void host_sha256(const unsigned char *data, size_t length,
                        unsigned char out[32]) {
    uint32_t state[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };
    size_t offset = 0;
    while (length - offset >= 64) {
        sha256_block(state, data + offset);
        offset += 64;
    }
    unsigned char tail[128];
    memset(tail, 0, sizeof(tail));
    size_t remain = length - offset;
    if (remain > 0) memcpy(tail, data + offset, remain);
    tail[remain] = 0x80;
    size_t total = (remain < 56) ? 64 : 128;
    uint64_t bits = (uint64_t)length * 8u;
    for (int i = 0; i < 8; i++)
        tail[total - 1 - (size_t)i] = (unsigned char)(bits >> (i * 8));
    sha256_block(state, tail);
    if (total == 128) sha256_block(state, tail + 64);
    for (int i = 0; i < 8; i++) {
        out[i * 4] = (unsigned char)(state[i] >> 24);
        out[i * 4 + 1] = (unsigned char)(state[i] >> 16);
        out[i * 4 + 2] = (unsigned char)(state[i] >> 8);
        out[i * 4 + 3] = (unsigned char)state[i];
    }
}

static bool unpack_bfep(const unsigned char *data, size_t size,
                        const char *path, unsigned char **out_payload,
                        size_t *out_length) {
    if (size < 64 || memcmp(data, "BFEP", 4) != 0) {
        fprintf(stderr, "[HOST] Invalid BFEP payload envelope: %s\n", path);
        return false;
    }
    uint16_t format = host_u16le(data + 4);
    uint16_t min_abi = host_u16le(data + 6);
    uint16_t max_abi = host_u16le(data + 8);
    uint16_t flags = host_u16le(data + 10);
    uint32_t caps = host_u32le(data + 12);
    uint64_t payload_len64 = host_u64le(data + 16);
    uint16_t target_len = host_u16le(data + 24);
    uint16_t host_id_len = host_u16le(data + 26);
    uint32_t reserved = host_u32le(data + 28);
    size_t host_hash_bytes = (flags & 1u) ? 32u : 0u;
    if (format != 1 || min_abi > BFE_PLATFORM_HOST_ABI ||
        max_abi < BFE_PLATFORM_HOST_ABI || reserved != 0 ||
        (flags & ~1u) != 0 || target_len > 4096 || host_id_len > 4096) {
        fprintf(stderr, "[HOST] Unsupported BFEP payload header: %s\n", path);
        return false;
    }
    size_t header_size = 32u + (size_t)target_len + (size_t)host_id_len +
                         32u + host_hash_bytes + 32u;
    if (header_size > size ||
        payload_len64 > (uint64_t)(size - header_size)) {
        fprintf(stderr, "[HOST] Truncated BFEP payload envelope: %s\n", path);
        return false;
    }
    size_t payload_len = (size_t)payload_len64;
    const unsigned char *target = data + 32;
    const unsigned char *host_id = target + target_len;
    const unsigned char *payload_sha = host_id + host_id_len;
    const unsigned char *header_sha = payload_sha + 32u + host_hash_bytes;
    unsigned char digest[32];
    host_sha256(data, header_size - 32u, digest);
    if (memcmp(digest, header_sha, 32) != 0) {
        fprintf(stderr, "[HOST] BFEP header checksum mismatch: %s\n", path);
        return false;
    }
    const unsigned char *payload = data + header_size;
    host_sha256(payload, payload_len, digest);
    if (memcmp(digest, payload_sha, 32) != 0) {
        fprintf(stderr, "[HOST] BFEP payload checksum mismatch: %s\n", path);
        return false;
    }
    const char *expected_target = BFE_PLATFORM_HOST_TARGET;
    if (expected_target && *expected_target) {
        size_t expected_len = strlen(expected_target);
        if ((size_t)target_len != expected_len ||
            memcmp(target, expected_target, expected_len) != 0) {
            fprintf(stderr, "[HOST] BFEP target mismatch: %s\n", path);
            return false;
        }
    }
    if (((uint32_t)BFE_PLATFORM_HOST_CAPABILITIES & caps) != caps) {
        fprintf(stderr, "[HOST] BFEP capabilities not supported: %s\n", path);
        return false;
    }
    if (host_hash_bytes && host_id_len > 0) {
        static const char host_name[] = "blue-fountain-platform-host";
        if ((size_t)host_id_len != sizeof(host_name) - 1 ||
            memcmp(host_id, host_name, sizeof(host_name) - 1) != 0) {
            fprintf(stderr, "[HOST] BFEP host id mismatch: %s\n", path);
            return false;
        }
    }
    unsigned char *copy = malloc(payload_len ? payload_len : 1);
    if (!copy) return false;
    if (payload_len) memcpy(copy, payload, payload_len);
    *out_payload = copy;
    *out_length = payload_len;
    return true;
}

static bool locate_payload(char *out, size_t out_size, const char *argv0) {
    const char *env = getenv("BFE_PAYLOAD");
    if (env && *env) {
        if (snprintf(out, out_size, "%s", env) >= (int)out_size) return false;
        return access(out, R_OK) == 0;
    }
    if (argv0 && *argv0) {
        const char *slash = strrchr(argv0, '/');
        if (slash && slash != argv0) {
            size_t dir_len = (size_t)(slash - argv0);
            if (dir_len + strlen("/payload.bfep") < out_size) {
                memcpy(out, argv0, dir_len);
                strcpy(out + dir_len, "/payload.bfep");
                if (access(out, R_OK) == 0) return true;
            }
        }
    }
    if (snprintf(out, out_size, "payload.bfep") < (int)out_size &&
        access(out, R_OK) == 0)
        return true;
    return false;
}

static void host_usage(const char *argv0) {
    printf("Blue Fountain platform host %s (%s)\n",
           BFE_PLATFORM_HOST_VERSION, BFE_PLATFORM_HOST_TARGET);
    printf("Usage: %s [--host-info] [--help]\n", argv0);
}

int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            host_usage(argv[0]);
            return 0;
        }
        if (strcmp(argv[i], "--host-info") == 0) {
            printf("id=blue-fountain-platform-host\n");
            printf("version=%s\n", BFE_PLATFORM_HOST_VERSION);
            printf("target=%s\n", BFE_PLATFORM_HOST_TARGET);
            printf("backend=%s\n", BFE_PLATFORM_HOST_BACKEND);
            printf("abi=%d\n", BFE_PLATFORM_HOST_ABI);
            printf("capabilities=%d\n", BFE_PLATFORM_HOST_CAPABILITIES);
            return 0;
        }
    }
    if (sizeof(void *) != 8) {
        fprintf(stderr, "[HOST] 64-bit host required\n");
        return 1;
    }
    setvbuf(stdout, NULL, _IONBF, 0);
    char payload_path[2048];
    if (!locate_payload(payload_path, sizeof(payload_path),
                        argc > 0 ? argv[0] : NULL)) {
        fprintf(stderr, "[HOST] Could not find payload.bfep\n");
        return 1;
    }
    size_t file_size = 0;
    unsigned char *file_data = bfe_file_read_all(payload_path, &file_size);
    if (!file_data) {
        fprintf(stderr, "[HOST] Could not read payload envelope: %s\n", payload_path);
        return 1;
    }
    unsigned char *payload = NULL;
    size_t payload_size = 0;
    if (!unpack_bfep(file_data, file_size, payload_path, &payload, &payload_size)) {
        free(file_data);
        return 1;
    }
    free(file_data);
    if (payload_size < 120 ||
        payload[0] != 0x7f || payload[1] != 'E' || payload[2] != 'L' ||
        payload[3] != 'F' || payload[4] != 2 || payload[5] != 1 ||
        payload[18] != 62) {
        fprintf(stderr, "[HOST] Invalid native payload ELF image: %s\n", payload_path);
        free(payload);
        return 1;
    }
    uint64_t entry = 0, phoff = 0, vaddr = 0, p_offset = 0, filesz = 0, memsz = 0;
    uint16_t phentsize = 0, phnum = 0;
    memcpy(&entry, payload + 24, 8);
    memcpy(&phoff, payload + 32, 8);
    memcpy(&phentsize, payload + 54, 2);
    memcpy(&phnum, payload + 56, 2);
    if (phnum != 1 || phoff + phentsize > payload_size) {
        fprintf(stderr, "[HOST] Unsupported native payload ELF layout\n");
        free(payload);
        return 1;
    }
    const unsigned char *ph = payload + phoff;
    uint32_t p_type = 0, p_flags = 0;
    memcpy(&p_type, ph + 0, 4);
    memcpy(&p_flags, ph + 4, 4);
    memcpy(&p_offset, ph + 8, 8);
    memcpy(&vaddr, ph + 16, 8);
    memcpy(&filesz, ph + 32, 8);
    memcpy(&memsz, ph + 40, 8);
    if (p_type != 1 || !(p_flags & 1) || vaddr == 0 || memsz < filesz ||
        p_offset + filesz > payload_size || entry < vaddr ||
        entry >= vaddr + memsz) {
        fprintf(stderr, "[HOST] Invalid native payload program header\n");
        free(payload);
        return 1;
    }
    void *mapped = mmap((void *)(uintptr_t)vaddr, (size_t)memsz,
                        PROT_READ | PROT_WRITE | PROT_EXEC,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE,
                        -1, 0);
    if (mapped == MAP_FAILED) {
        fprintf(stderr, "[HOST] Could not map payload at 0x%llx: %s\n",
                (unsigned long long)vaddr, strerror(errno));
        free(payload);
        return 1;
    }
    memcpy(mapped, payload + p_offset, (size_t)filesz);
    free(payload);

    extern char **environ;
    HostBoot boot;
    boot.host_call = (uint64_t)(uintptr_t)&host_dispatch;
    boot.argc = (uint64_t)argc;
    boot.argv = (uint64_t)(uintptr_t)argv;
    boot.envp = (uint64_t)(uintptr_t)environ;
    g_exit_status = 0;
    if (setjmp(g_exit_env) == 0) {
        call_payload((void *)(uintptr_t)entry, &boot);
    }
    fflush(stdout);
    return g_exit_status;
}
