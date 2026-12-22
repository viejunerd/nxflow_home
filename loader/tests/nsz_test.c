// The game loader's reader (runtime/nsp.c) over a folder's game, its update and DLC beside it: everything it gives, hashed. Run over
// the same game as NSPs and as NSZs (make_nsz.py), it must say the same.
//   gcc -O2 -w -I../runtime -I. -I../third_party/zstd -o nsz_test nsz_test.c <zstd's common/*.c and decompress/*.c> -DZSTD_DISABLE_ASM
//   NXKEYS=prod.keys ./nsz_test game.nsz
#define NX2_NSP_PC
#include "../runtime/nsp.c"

static u64 hash = 0xcbf29ce484222325ull;
static void add(const u8 *p, u64 n) { for (u64 k = 0; k < n; k++) hash = (hash ^ p[k]) * 0x100000001b3ull; }

int main(int argc, char **argv) {
    u8 *toc;
    u64 toc_size, size;
    u32 packages;
    if (argc < 2 || nx2_nsp_build(argv[1], getenv("NXKEYS"), &toc, &toc_size, &packages, &size)) return puts("FAILED"), 1;
    u32 np;
    memcpy(&np, toc + 4, 4);
    for (u32 k = 0; k < np; k++) memset(toc + 0x30 + 0x40 * k + 0x20, 0, 12);  // (where its facts are: they hold the file's name)
    add(toc, toc_size);
    fprintf(stderr, "toc %016llx\n", (unsigned long long)hash);
    for (u64 k = 0; k + 4 <= facts_len; k++)  // (the files' own names are in the facts)
        if (!memcmp(facts + k, ".nsz", 4)) facts[k + 3] = 'p';
    for (u64 at = 0; at + 8 <= facts_len;) {  // (each: its kind, its size, itself; without what a part's name has after ".nsp")
        u32 n;
        memcpy(&n, facts + at + 4, 4);
        u32 kept = n;
        for (u32 k = 0; facts[at] == 8 && k + 4 <= n; k++)
            if (!memcmp(facts + at + 8 + k, ".nsp", 4)) kept = k + 4;
        add(facts + at, 4), add(facts + at + 8, kept), at += 8 + n;
    }
    static u8 buf[3 << 20];
    u64 bytes = 0, bad = 0;
    for (u32 s = 1; s < nstreams; s++) {
        const Sec *q = streams[s];
        const u64 all = q->packed ? q->usize : q->patch ? q->psize - q->data_off : q->data_size, base = (u64)s << STREAM_SHIFT;
        for (u64 at = 0; at < all; at += sizeof buf) {
            const u64 n = all - at < sizeof buf ? all - at : sizeof buf;
            if (nx2_nsp_read(base + at, buf, n)) bad++;
            add(buf, n), bytes += n;
        }
        u32 r = 12345;
        for (int k = 0; k < 4000; k++) {  // (as a game reads: here and there, of any size)
            r = r * 1103515245u + 12345u;
            const u64 at = (u64)(r >> 4) * 64 % all;
            r = r * 1103515245u + 12345u;
            u64 n = 1 + (r >> 8) % (k % 50 ? 9000 : 1500000);
            if (n > all - at) n = all - at;
            if (nx2_nsp_read(base + at, buf, n)) bad++;
            add(buf, n);
        }
        fprintf(stderr, "stream %u: %llu bytes, %016llx\n", s, (unsigned long long)all, (unsigned long long)hash);
    }
    printf("%u packages, %u streams, %llu bytes, %llu bad reads, %016llx\n", packages, nstreams - 1, (unsigned long long)bytes, (unsigned long long)bad,
           (unsigned long long)hash);
    return bad != 0;
}
