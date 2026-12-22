// SPDX-License-Identifier: GPL-2.0-or-later

// The language a game started through LayeredFS is told. Its process is the title's it runs in place of, so the console answers its
// question (nn::oe::GetDesiredLanguage) with its own language only as far as THAT title has it. The question is asked by a function
// of the game's own sdk module: a patch of a few bytes, by the module's build id (kaiHEN's exefs_patches), makes that function
// answer the language chosen. The game's files aren't changed: the patch goes with the others when everything is put back.
#pragma once

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zstd.h>

int64_t nx2_zbic_to_zstd(const uint8_t *data, uint64_t size, uint8_t *out, uint64_t room);  // (../loader/runtime/zbic.c)

#define LANG_ASKED "_ZN2nn2oe18GetDesiredLanguageEv"
#define LANG_WORDS 6u  // (what is written over the function: bti c, four moves, ret)

static uint32_t lang_r32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static uint64_t lang_r64(const uint8_t *p) { return (uint64_t)lang_r32(p) | (uint64_t)lang_r32(p + 4) << 32; }

// The function's place in an NSO file's code, or -1 with `why`. Only its read-only part, which has the names, is unpacked.
static int64_t lang_find(FILE *f, uint8_t h[0x100], const char **why) {
    *why = "it isn't a module this reads";
    if (fseek(f, 0, SEEK_SET) || fread(h, 1, 0x100, f) != 0x100 || memcmp(h, "NSO0", 4)) return -1;
    const uint32_t flags = lang_r32(h + 0x0C), text = lang_r32(h + 0x18), at = lang_r32(h + 0x20), size = lang_r32(h + 0x28);
    const uint32_t kept = flags & 2 ? lang_r32(h + 0x64) : size;
    const uint32_t str = lang_r32(h + 0x90), str_size = lang_r32(h + 0x94), sym = lang_r32(h + 0x98), sym_size = lang_r32(h + 0x9C);
    if (!size || size > (64u << 20) || !kept || kept > (64u << 20)) return -1;
    if (!str_size || !sym_size || str > size || str_size > size - str || sym > size || sym_size > size - sym) {
        *why = "it doesn't list its functions";
        return -1;
    }
    int64_t found = -1;
    uint8_t *in = malloc(kept), *out = NULL, *ro = NULL;
    if (!in) *why = "not enough memory";
    else if (fseek(f, (long)at, SEEK_SET) || fread(in, 1, kept, f) != kept) *why = "it can't be read whole";
    else if (!(flags & 2)) ro = in;
    else if (!(out = malloc(size))) *why = "not enough memory";
    else if ((flags & 0x80) && kept >= 4 && !memcmp(in, "ZBIC", 4)) {
        const uint64_t room = (uint64_t)kept + kept / 4 + (1u << 16);
        uint8_t *frame = malloc(room);
        const int64_t n = frame ? nx2_zbic_to_zstd(in, kept, frame, room) : -1;
        if (n > 0 && ZSTD_decompress(out, size, frame, (size_t)n) == size) ro = out;
        else *why = "it can't be unpacked";
        free(frame);
    } else if (lz4_block(in, kept, out, size) == size) ro = out;
    else *why = "it can't be unpacked";
    if (ro) {
        *why = "it hasn't the function that asks the language";
        const size_t n = sizeof LANG_ASKED;  // (its end's 0 too)
        for (uint32_t k = 0; k + 24 <= sym_size; k += 24) {
            const uint8_t *s = ro + sym + k;
            const uint32_t name = lang_r32(s);
            if (name > str_size || n > str_size - name || memcmp(ro + str + name, LANG_ASKED, n)) continue;
            const uint64_t value = lang_r64(s + 8), bytes = lang_r64(s + 16);
            if (!value) continue;  // (asked of another module)
            if ((s[4] & 15) != 2 || (value & 3) || bytes < 4 * LANG_WORDS || value > text || bytes > text - value) {
                *why = "the function that asks the language isn't as known";
                break;
            }
            found = (int64_t)value;
            break;
        }
        for (uint32_t k = 0; found >= 0 && k + 24 <= sym_size; k += 24) {  // (nothing else begins in what is written over)
            const uint64_t v = lang_r64(ro + sym + k + 8);
            if (v > (uint64_t)found && v < (uint64_t)found + 4 * LANG_WORDS && (ro[sym + k + 4] & 15) == 2)
                found = -1, *why = "the function that asks the language isn't as known";
        }
    }
    free(in), free(out);
    return found;
}

// The patch, as `<build id>.ips` in `dir`, for the sdk module at `sdk`. 0: written; -1: not, and `why`.
static int lang_patch(const char *sdk, const char *lang, const char *dir, const char **why) {
    const size_t len = strlen(lang);
    *why = "the language isn't a console's code";
    if (!len || len > 7) return -1;
    FILE *f = fopen(sdk, "rb");
    *why = "the game's folder has no sdk module";
    if (!f) return -1;
    uint8_t h[0x100];
    const int64_t at = lang_find(f, h, why);
    fclose(f);
    if (at < 0) return -1;
    uint64_t code = 0;
    memcpy(&code, lang, len);  // (nn::settings::LanguageCode: its letters, given back in x0)
    uint32_t w[LANG_WORDS] = {0xD503245Fu, 0, 0, 0, 0, 0xD65F03C0u};
    for (uint32_t k = 0; k < 4; k++) w[1 + k] = (k ? 0xF2800000u : 0xD2800000u) | k << 21 | (uint32_t)(code >> (16 * k) & 0xFFFF) << 5;
    // (an IPS: its places count the file's header; IPS32 past what three bytes say, or where they would read as its end, "EOF")
    const uint32_t to = (uint32_t)at + 0x100;
    const int wide = to > 0xFFFFFFu || to == 0x454F46u;
    uint8_t p[64];
    size_t n = 0;
    memcpy(p, wide ? "IPS32" : "PATCH", 5), n = 5;
    if (wide) p[n++] = (uint8_t)(to >> 24);
    p[n++] = (uint8_t)(to >> 16), p[n++] = (uint8_t)(to >> 8), p[n++] = (uint8_t)to;
    p[n++] = 0, p[n++] = 4 * LANG_WORDS;
    for (uint32_t k = 0; k < LANG_WORDS; k++)
        for (int b = 0; b < 4; b++) p[n++] = (uint8_t)(w[k] >> (8 * b));
    memcpy(p + n, wide ? "EEOF" : "EOF", wide ? 4 : 3), n += wide ? 4 : 3;
    // (its name: the build id without the zeros it ends in, as Atmosphère writes it)
    int id = 32;
    while (id > 1 && !h[0x40 + id - 1]) id--;
    char path[400], hex[65];
    for (int k = 0; k < id; k++) snprintf(hex + 2 * k, 3, "%02X", h[0x40 + k]);
    snprintf(path, sizeof path, "%s/%s.ips", dir, hex);
    *why = "the patch couldn't be written";
    f = fopen(path, "rb");
    if (f) {
        fclose(f);
        *why = "a patch of the user's own for the same module is there";
        return -1;
    }
    f = fopen(path, "wb");
    if (!f) return -1;
    const int ok = fwrite(p, 1, n, f) == n;
    if (fclose(f) || !ok) {
        remove(path);
        return -1;
    }
    return 0;
}
