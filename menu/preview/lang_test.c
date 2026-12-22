// The language patch (source/lfs/lfs_lang.h) on made-up sdk modules, applied by the game loader's own IPS reader.
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static size_t lz4_block(const unsigned char *in, size_t n, unsigned char *out, size_t room);
#include "lfs/lfs_lang.h"
#include "ips.h"

// (this test's: one block of literals only)
static size_t lz4_block(const unsigned char *in, size_t n, unsigned char *out, size_t room) {
    size_t i = 1, len = in[0] >> 4;
    if (len == 15) do len += in[i]; while (in[i++] == 255);
    if (len != n - i || len > room) return 0;
    memcpy(out, in + i, len);
    return len;
}
// (ZBIC's place taken by a plain Zstandard frame after its four letters: zbic.c itself is the game loader's)
int64_t nx2_zbic_to_zstd(const uint8_t *data, uint64_t size, uint8_t *out, uint64_t room) {
    if (size - 4 > room) return -1;
    memcpy(out, data + 4, size - 4);
    return (int64_t)size - 4;
}

static int failed, checked;
static void check(int ok, const char *what) {
    checked++;
    if (!ok) failed++, printf("FAILED: %s\n", what);
}
static void w32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void w64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }

#define TEXT 0x2000u
#define RO 0x1000u
enum { PLAIN, LZ4, ZBIC };
static void sdk_made(const char *path, int packed, uint64_t value, uint64_t size, uint32_t text) {
    static uint8_t h[0x100], ro[RO], out[2 * RO];
    memset(h, 0, sizeof h), memset(ro, 0, sizeof ro);
    const char other[] = "_ZN2nn2oe10InitializeEv";
    memcpy(ro + 0x101, other, sizeof other), memcpy(ro + 0x140, LANG_ASKED, sizeof LANG_ASKED);
    w32(ro + 0x418, 1), ro[0x41C] = 0x12, w64(ro + 0x420, 0x40), w64(ro + 0x428, 0x40);
    w32(ro + 0x430, 0x40), ro[0x434] = 0x12, w64(ro + 0x438, value), w64(ro + 0x440, size);
    size_t n = RO;
    memcpy(out, ro, RO);
    uint32_t flags = 0;
    if (packed == LZ4) {
        n = 0, out[n++] = 0xF0;
        size_t left = RO - 15;
        for (; left >= 255; left -= 255) out[n++] = 255;
        out[n++] = (uint8_t)left;
        memcpy(out + n, ro, RO), n += RO, flags = 2;
    } else if (packed == ZBIC) {
        // (a Zstandard frame of one block kept as it is: its size in four bytes, no window)
        memcpy(out, "ZBIC", 4), w32(out + 4, 0xFD2FB528u), out[8] = 0xA0, w32(out + 9, RO), w32(out + 13, RO << 3 | 1);
        memcpy(out + 16, ro, RO), n = 16 + RO, flags = 0x82;
    }
    memcpy(h, "NSO0", 4), w32(h + 0x0C, flags);
    w32(h + 0x10, 0x100), w32(h + 0x14, 0), w32(h + 0x18, text);
    w32(h + 0x20, 0x100), w32(h + 0x24, text), w32(h + 0x28, RO), w32(h + 0x64, (uint32_t)n);
    for (int k = 0; k < 20; k++) h[0x40 + k] = (uint8_t)(0xA0 + k);
    w32(h + 0x90, 0x100), w32(h + 0x94, 0x200), w32(h + 0x98, 0x400), w32(h + 0x9C, 24 * 3);
    FILE *f = fopen(path, "wb");
    fwrite(h, 1, sizeof h, f), fwrite(out, 1, n, f), fclose(f);
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    char sdk[300], ips[400];
    snprintf(sdk, sizeof sdk, "%s/sdk", argv[1]);
    snprintf(ips, sizeof ips, "%s/A0A1A2A3A4A5A6A7A8A9AAABACADAEAFB0B1B2B3.ips", argv[1]);
    const char *why;
    static const char *const langs[] = {"es", "es-419", "zh-Hans"};
    // (the last: past what an IPS's three bytes say; the one before: where they would read as its end)
    static const uint32_t places[] = {0x800, 0x454F46 - 0x100 + 2, 0x1200000};
    for (int packed = PLAIN; packed <= ZBIC; packed++)
        for (int l = 0; l < 3; l++)
            for (int p = 0; p < 3; p++) {
                const uint32_t at = places[p], text = at + TEXT;
                sdk_made(sdk, packed, at, 0x60, text);
                remove(ips);
                check(!lang_patch(sdk, langs[l], argv[1], &why), "patch written");
                static uint8_t file[256];
                FILE *f = fopen(ips, "rb");
                const size_t n = f ? fread(file, 1, sizeof file, f) : 0;
                if (f) fclose(f);
                uint8_t *image = calloc(1, text);
                const Nx2IpsSegment seg = {0, text};
                Nx2IpsResult r;
                check(nx2_ips_apply_buffer(image, text, &seg, 1, file, n, &r) == NX2_IPS_OK && r.hunks == 1 && r.bytes == 24, "patch read back");
                uint64_t x0 = 0;
                for (int k = 1; k <= 4; k++) {
                    const uint32_t w = lang_r32(image + at + 4 * k), hw = w >> 21 & 3;
                    check((w & 31) == 0 && w >> 23 == (k == 1 ? 0x1A5 : 0x1E5), "a move into x0");
                    x0 = k == 1 ? (uint64_t)(w >> 5 & 0xFFFF) : (x0 & ~(0xFFFFull << (16 * hw))) | (uint64_t)(w >> 5 & 0xFFFF) << (16 * hw);
                }
                char said[9] = {0};
                memcpy(said, &x0, 8);
                check(!strcmp(said, langs[l]) && lang_r32(image + at + 20) == 0xD65F03C0u, "the language answered");
                free(image);
            }
    check(lang_patch(sdk, "es", argv[1], &why) == -1, "a patch already there is left");
    remove(ips);
    sdk_made(sdk, PLAIN, 0x800, 16, TEXT);
    check(lang_patch(sdk, "es", argv[1], &why) == -1, "a function too short");
    sdk_made(sdk, PLAIN, 0, 0, TEXT);
    check(lang_patch(sdk, "es", argv[1], &why) == -1, "not defined there");
    sdk_made(sdk, PLAIN, TEXT, 0x60, TEXT);
    check(lang_patch(sdk, "es", argv[1], &why) == -1, "outside the code");
    sdk_made(sdk, PLAIN, 0x30, 0x60, TEXT);
    check(lang_patch(sdk, "es", argv[1], &why) == -1, "another function begins in it");
    check(lang_patch(sdk, "", argv[1], &why) == -1 && lang_patch(sdk, "too-long", argv[1], &why) == -1, "not a language");
    FILE *f = fopen(ips, "rb");
    check(!f, "nothing written when refused");
    if (f) fclose(f);
    printf("%d checked, %d failed\n", checked, failed);
    return failed != 0;
}
