// An NCZ: an NCA as the nsz tool keeps it in an NSZ or an XCZ, read as the NCA it was, any piece of it at any time. Nothing is
// unpacked or written: the game loader (nsp.c) and the menu (extract.cpp) read an NSZ with it as they read an NSP.
//
// What it holds (https://github.com/nicoboss/nsz): the NCA's first 0x4000 bytes as they were; "NCZSECTN" and its sections (where,
// how long, how they were encrypted, with which key and counter); then all the rest of the NCA, decrypted, in Zstandard:
//   - in blocks: "NCZBLOCK", the blocks' size, their count and each one's kept size, then each block by itself. Any place of the NCA
//     is one block away: this is what is read here as the game runs (nsz_direct);
//   - or solid: one stream from its start to its end. A place is reached only by unpacking all that is before it, so a game can't
//     be run from one: the menu writes it again in blocks, once (menu/source/nsz_blocks.cpp). Here it is read forwards only.
// What is given is the NCA's own bytes, encrypted again as they were: its reader decrypts them as it does any NCA's.
//
// C, every function static: each file that takes it in has its own. Before it: u8, u32, u64, <zstd.h>, and, unless NSZ_PLAIN_ONLY,
// libnx's aes128Ctr*. NSZ_ALLOC(size) and NSZ_FREE(p): its memory. Reads are one at a time (its caller's lock); a read allocates
// nothing for one in blocks.
#pragma once
#include <string.h>

#ifndef NSZ_ALLOC
#include <stdlib.h>
#define NSZ_ALLOC(n) malloc(n)
#define NSZ_FREE(p) free(p)
#endif
#if defined(__GNUC__)
#define NSZ_FN static __attribute__((unused))
#else
#define NSZ_FN static
#endif

#define NSZ_HEAD 0x4000u
#define NSZ_MOST_SLOTS 32
#define NSZ_MOST_BLOCK (4u << 20)  // (larger blocks are read forwards only, as solid ones: each read would unpack too much)
#define NSZ_IN (256u << 10)
#define NSZ_BACK (1u << 20)

typedef int (*NszRead)(void *ctx, u64 at, void *to, u64 size);  // (of the container: 0 when all of it was read)

typedef struct {
    u64 at, end;
    u8 crypt, key[16], ctr[8];
} NszSec;

typedef struct {
    NszRead read;
    void *ctx;
    u64 base, kept, size;  // (where it is in its container, how long there, and the NCA's own size)
    u64 body;              // (where its blocks, or its stream, begin: from base)
    NszSec *sec;
    u32 nsec;
    int blocks;
    u32 block, nblocks;
    u64 *at;  // (each block's place, and the end of the last)
    // forwards only: the stream, and the last of what came out of it
    ZSTD_DCtx *s;
    u8 *in, *out;
    u64 in_at, out_at;  // (the next to read of the container; the NCA's place of out[0])
    size_t in_n, in_pos, out_n;
} Ncz;

typedef struct {
    ZSTD_DCtx *d;
    u8 *in, *mem;
    u32 block, n, clock;
    struct {
        const Ncz *of;
        u32 k, used;
    } slot[NSZ_MOST_SLOTS];
} NszCache;

NSZ_FN int nsz_raw(const Ncz *z, u64 at, void *to, u64 n) { return at > z->kept || n > z->kept - at || z->read(z->ctx, z->base + at, to, n) ? -1 : 0; }
NSZ_FN u32 nsz_u32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
NSZ_FN u64 nsz_u64(const u8 *p) { return (u64)nsz_u32(p) | (u64)nsz_u32(p + 4) << 32; }

NSZ_FN void nsz_close(Ncz *z) {
    if (z->sec) NSZ_FREE(z->sec);
    if (z->at) NSZ_FREE(z->at);
    if (z->in) NSZ_FREE(z->in);
    if (z->out) NSZ_FREE(z->out);
    if (z->s) ZSTD_freeDCtx(z->s);
    memset(z, 0, sizeof *z);
}

// The NCZ at `base` of a container, `kept` bytes long there. 0, or -1 when it isn't one or is damaged (nothing is kept then).
NSZ_FN int nsz_open(Ncz *z, NszRead read, void *ctx, u64 base, u64 kept) {
    memset(z, 0, sizeof *z);
    z->read = read, z->ctx = ctx, z->base = base, z->kept = kept;
    u8 h[24];
    if (nsz_raw(z, NSZ_HEAD, h, 16) || memcmp(h, "NCZSECTN", 8)) return -1;
    const u64 count = nsz_u64(h + 8);
    if (!count || count > (1u << 20) || !(z->sec = (NszSec *)NSZ_ALLOC(sizeof(NszSec) * (size_t)count))) return -1;
    u64 last = NSZ_HEAD;
    u8 page[0x40 * 16];
    for (u64 k = 0; k < count; k++) {
        if (!(k & 15) && nsz_raw(z, NSZ_HEAD + 16 + 0x40 * k, page, 0x40 * (count - k < 16 ? count - k : 16))) return nsz_close(z), -1;
        const u8 *t = page + 0x40 * (k & 15);
        const u64 at = nsz_u64(t), size = nsz_u64(t + 8), how = nsz_u64(t + 16);
        if (size > (1ull << 48) || at > (1ull << 48) || how > 6 || how == 2) return nsz_close(z), -1;
        if (at + size <= NSZ_HEAD || !size) continue;  // (all of it in what is kept as it was)
        // (one after the other; before the first, plain bytes: a hole after it is damage, as the tool leaves none)
        if (z->nsec ? at != last : 0) return nsz_close(z), -1;
        NszSec *s = &z->sec[z->nsec++];
        s->at = at < NSZ_HEAD ? NSZ_HEAD : at, s->end = last = at + size, s->crypt = how >= 3;
        memcpy(s->key, t + 32, 16), memcpy(s->ctr, t + 48, 8);
    }
    if (!z->nsec) return nsz_close(z), -1;
    z->size = last;
    z->body = NSZ_HEAD + 16 + 0x40 * count;
    if (nsz_raw(z, z->body, h, 24) || memcmp(h, "NCZBLOCK", 8)) return 0;  // (solid)
    const u32 bits = h[11];
    z->nblocks = nsz_u32(h + 12);
    const u64 total = nsz_u64(h + 16);
    if (bits < 14 || bits > 31 || total != z->size - NSZ_HEAD || z->nblocks != (total + (1ull << bits) - 1) >> bits) return nsz_close(z), -1;
    z->blocks = 1, z->block = 1u << bits;
    if (!(z->at = (u64 *)NSZ_ALLOC(8 * ((size_t)z->nblocks + 1)))) return nsz_close(z), -1;
    // (the kept sizes, read into the end of the table they become: 4 bytes each, before the 8 of its place are written)
    u8 *sizes = (u8 *)z->at + 8 * ((size_t)z->nblocks + 1) - 4 * (size_t)z->nblocks;
    if (nsz_raw(z, z->body + 24, sizes, 4 * (u64)z->nblocks)) return nsz_close(z), -1;
    u64 place = z->body + 24 + 4 * (u64)z->nblocks;
    for (u32 k = 0; k < z->nblocks; k++) {
        const u32 n = nsz_u32(sizes + 4 * (size_t)k);
        z->at[k] = place, place += n;
        if (!n || n > z->block) return nsz_close(z), -1;
    }
    z->at[z->nblocks] = place;
    return place <= kept ? 0 : (nsz_close(z), -1);
}

// Whether any place of it is a block away: what a game can be run from
NSZ_FN int nsz_direct(const Ncz *z) { return z->blocks && z->block <= NSZ_MOST_BLOCK; }

NSZ_FN void nsz_cache_free(NszCache *c) {
    if (c->d) ZSTD_freeDCtx(c->d);
    if (c->in) NSZ_FREE(c->in);
    if (c->mem) NSZ_FREE(c->mem);
    memset(c, 0, sizeof *c);
}
// Room for the last blocks read, about `room` bytes of them (4 at the least): made for the largest of the files to be read, before.
NSZ_FN int nsz_cache_fit(NszCache *c, const Ncz *z, u32 room) {
    if (!nsz_direct(z) || c->block >= z->block) return 0;
    nsz_cache_free(c);
    u32 n = room / z->block;
    n = n < 4 ? 4 : n > NSZ_MOST_SLOTS ? NSZ_MOST_SLOTS : n;
    c->d = ZSTD_createDCtx(), c->in = (u8 *)NSZ_ALLOC(z->block), c->mem = (u8 *)NSZ_ALLOC((size_t)n * z->block);
    if (!c->d || !c->in || !c->mem) return nsz_cache_free(c), -1;
    c->block = z->block, c->n = n;
    return 0;
}
// (an NCZ closed: another may be opened where it was)
NSZ_FN void nsz_cache_drop(NszCache *c, const Ncz *z) {
    for (u32 k = 0; k < c->n; k++)
        if (c->slot[k].of == z) c->slot[k].of = NULL, c->slot[k].used = 0;
}

// a block, unpacked: where it is in the cache, or NULL
NSZ_FN const u8 *nsz_block(const Ncz *z, NszCache *c, u32 k, u32 *size) {
    const u64 from = (u64)k * z->block, total = z->size - NSZ_HEAD;
    const u32 want = total - from < z->block ? (u32)(total - from) : z->block;
    *size = want;
    u32 oldest = 0;
    for (u32 s = 0; s < c->n; s++) {
        if (c->slot[s].of == z && c->slot[s].k == k) return c->slot[s].used = ++c->clock, c->mem + (size_t)s * c->block;
        if (c->slot[s].used < c->slot[oldest].used) oldest = s;
    }
    if (!c->n || z->block > c->block) return NULL;
    u8 *out = c->mem + (size_t)oldest * c->block;
    const u32 kept = (u32)(z->at[k + 1] - z->at[k]);
    c->slot[oldest].of = NULL;
    if (kept >= want) {  // (one that didn't get smaller is kept as it was)
        if (kept != want || nsz_raw(z, z->at[k], out, want)) return NULL;
    } else if (nsz_raw(z, z->at[k], c->in, kept) || ZSTD_decompressDCtx(c->d, out, want, c->in, kept) != want) {
        return NULL;
    }
    c->slot[oldest].of = z, c->slot[oldest].k = k, c->slot[oldest].used = ++c->clock;
    return out;
}

// n bytes at `at` of one read forwards only: a place before the last ones read begins it all again
NSZ_FN int nsz_forward(Ncz *z, u64 at, u8 *to, u64 n) {
    if (z->blocks) return -1;
    if (!z->s) {
        z->s = ZSTD_createDCtx(), z->in = (u8 *)NSZ_ALLOC(NSZ_IN), z->out = (u8 *)NSZ_ALLOC(2 * NSZ_BACK);
        if (!z->s || !z->in || !z->out) return -1;
        z->out_at = ~0ull;
    }
    while (n) {
        if (z->out_at == ~0ull || at < z->out_at) {
            ZSTD_DCtx_reset(z->s, ZSTD_reset_session_only);
            z->in_at = z->body, z->in_n = z->in_pos = z->out_n = 0, z->out_at = NSZ_HEAD;
        }
        if (at < z->out_at + z->out_n) {
            const u64 there = z->out_at + z->out_n - at, take = n < there ? n : there;
            memcpy(to, z->out + (at - z->out_at), (size_t)take);
            at += take, to += take, n -= take;
            continue;
        }
        if (z->out_n == 2 * NSZ_BACK) memmove(z->out, z->out + NSZ_BACK, NSZ_BACK), z->out_at += NSZ_BACK, z->out_n = NSZ_BACK;
        if (z->in_pos == z->in_n) {
            const u64 left = z->kept - z->in_at;
            if (!left) return z->out_at = ~0ull, -1;
            z->in_n = left < NSZ_IN ? (size_t)left : NSZ_IN, z->in_pos = 0;
            if (nsz_raw(z, z->in_at, z->in, z->in_n)) return z->out_at = ~0ull, -1;
            z->in_at += z->in_n;
        }
        ZSTD_inBuffer in = {z->in, z->in_n, z->in_pos};
        ZSTD_outBuffer out = {z->out, 2 * NSZ_BACK, z->out_n};
        if (ZSTD_isError(ZSTD_decompressStream(z->s, &out, &in))) return z->out_at = ~0ull, -1;
        z->in_pos = in.pos, z->out_n = out.pos;
    }
    return 0;
}

// n bytes at `at` of the NCA, those after its first 0x4000 as they are kept: decrypted. 0 when they were read.
NSZ_FN int nsz_plain(Ncz *z, NszCache *c, u64 at, void *to, u64 n) {
    u8 *out = (u8 *)to;
    if (at > z->size || n > z->size - at) return -1;
    if (at < NSZ_HEAD && n) {
        const u64 take = n < NSZ_HEAD - at ? n : NSZ_HEAD - at;
        if (nsz_raw(z, at, out, take)) return -1;
        at += take, out += take, n -= take;
    }
    if (n && !nsz_direct(z)) return nsz_forward(z, at, out, n);
    while (n) {
        const u64 in = at - NSZ_HEAD;
        const u32 inside = (u32)(in & (z->block - 1));
        u32 size;
        const u8 *b = nsz_block(z, c, (u32)(in / z->block), &size);
        if (!b || inside >= size) return -1;
        const u64 take = n < size - inside ? n : size - inside;
        memcpy(out, b + inside, (size_t)take);
        at += take, out += take, n -= take;
    }
    return 0;
}

#ifndef NSZ_PLAIN_ONLY
// n bytes at `at` of the NCA, as they were in it
NSZ_FN int nsz_read(Ncz *z, NszCache *c, u64 at, void *to, u64 n) {
    if (nsz_plain(z, c, at, to, n)) return -1;
    const u64 stop = at + n;
    u8 *out = (u8 *)to;
    if (at < NSZ_HEAD) out += (n < NSZ_HEAD - at ? n : NSZ_HEAD - at), at = NSZ_HEAD;
    if (at >= stop) return 0;
    u32 lo = 0, hi = z->nsec;  // (the first section that ends after `at`)
    while (lo < hi) {
        const u32 mid = lo + (hi - lo) / 2;
        if (z->sec[mid].end <= at) lo = mid + 1;
        else hi = mid;
    }
    for (; lo < z->nsec && at < stop; lo++) {
        const NszSec *s = &z->sec[lo];
        if (s->at >= stop) break;
        if (s->at > at) out += s->at - at, at = s->at;  // (before the first: plain)
        const u64 end = s->end < stop ? s->end : stop;
        if (s->crypt) {
            u8 ctr[16];
            memcpy(ctr, s->ctr, 8);
            for (int k = 0; k < 8; k++) ctr[8 + k] = (u8)((at >> 4) >> (56 - 8 * k));
            Aes128CtrContext a;
            aes128CtrContextCreate(&a, s->key, ctr);
            const u32 skip = (u32)(at & 15);
            u64 left = end - at;
            u8 *p = out;
            if (skip) {  // (from inside one of the cipher's own blocks of 16)
                u8 pad[16] = {0};
                const u64 head = left < 16 - skip ? left : 16 - skip;
                aes128CtrCrypt(&a, pad, pad, 16);
                for (u64 k = 0; k < head; k++) p[k] ^= pad[skip + k];
                p += head, left -= head;
            }
            if (left) aes128CtrCrypt(&a, p, p, (size_t)left);
        }
        out += end - at, at = end;
    }
    return 0;
}
#endif
