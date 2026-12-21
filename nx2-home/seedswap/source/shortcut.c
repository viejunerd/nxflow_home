// SPDX-License-Identifier: GPL-2.0-only
// Added for nx2-flow: a HOME menu title made of one of its launchers, and installed (shortcut.h).
//
// The package is made by ImDella's SW2 NRO Forwarder (forwarder/nsp) and installed by SeedSwap's own home_install: here is
// only what joins the two. The title opens nx2-flow itself, with the game to start as its argument.
#include "shortcut.h"
#include "../../forwarder/nsp/nsp_core.h"

#include "stb_cfg.h"
#include "vendor/stb_image_write.h"
#include "tr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const uint8_t shortcut_loader[], shortcut_loader_end[];

#define SC_DONOR SHORTCUT_DIR "/donor.ini"
#define SC_WORK "/switch/nx2-icons/new.nsp"
#define SC_WORK_NPDM "/switch/nx2-icons/new.npdm"

bool shortcut_id_ok(const char *id) {
    return strlen(id) == 16 && strspn(id, "0123456789abcdef") == 16;
}

static void sc_path(const char *id, const char *ext, char *out, size_t n) {
    snprintf(out, n, SHORTCUT_DIR "/%s%s", id, ext);
}

static const char *const sc_places[] = {"sd", "usb", "pc", "none"};

// One of sc_places, kept in SHORTCUT_DIR/<id><ext>: its number, or -1.
static int sc_place_file(const char *id, const char *ext) {
    char p[96];
    sc_path(id, ext, p, sizeof(p));
    char *t = read_text(VFS_SD, p, 64);
    int at = -1;
    if (t) {
        t[strcspn(t, "\r\n")] = 0;
        for (int k = 0; k < 4 && at < 0; k++)
            if (!strcmp(t, sc_places[k])) at = k;
    }
    free(t);
    return at;
}

bool shortcut_badges = true;

// The corner: a rounded square of the place's colour, edged in white, with the place drawn in white. Drawn in a square of 100
// units, each pixel from 16 samples. 1: the edge or the drawing; 2: the square's colour; 0: none. The colour lets the game's
// picture show through (BADGE_ALPHA); the edge and the drawing are whole, to be seen on any picture.
enum { BADGE_LOOK = 2 };  // (the look drawn: 1, 0.9.1-home.2's, a third of the icon and its colour whole; 2, smaller and see-through)
#define BADGE_ALPHA 0.62f
static bool in_box(float x, float y, float x0, float y0, float x1, float y1, float r) {
    if (x < x0 || x > x1 || y < y0 || y > y1) return false;
    float cx = x < x0 + r ? x0 + r : x > x1 - r ? x1 - r : x, cy = y < y0 + r ? y0 + r : y > y1 - r ? y1 - r : y;
    return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
}

static bool in_poly(float x, float y, const float *p, int n) {
    bool in = false;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        float xi = p[2 * i], yi = p[2 * i + 1], xj = p[2 * j], yj = p[2 * j + 1];
        if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) in = !in;
    }
    return in;
}

static int badge_at(int place, float x, float y) {
    if (!in_box(x, y, 0, 0, 100, 100, 26)) return 0;
    if (!in_box(x, y, 6, 6, 94, 94, 21)) return 1;
    if (place == 0) { // a microSD card: its outline, with the step on its right, and its contacts
        static const float card[] = {30, 18, 60, 18, 60, 36, 70, 46, 70, 82, 30, 82};
        if (!in_poly(x, y, card, 6)) return 2;
        for (int k = 0; k < 4; k++)
            if (in_box(x, y, 35 + k * 6.5f, 23, 39 + k * 6.5f, 36, 1)) return 2;
        return 1;
    }
    if (place == 1) { // a USB stick: its plug, open, with its two windows, and its body
        if (in_box(x, y, 30, 40, 70, 84, 9)) return 1;
        if (in_box(x, y, 36, 14, 64, 42, 3)) {
            if (in_box(x, y, 41, 19, 59, 42, 1)) return in_box(x, y, 44, 24, 49, 30, 1) || in_box(x, y, 52, 24, 57, 30, 1) ? 1 : 2;
            return 1;
        }
        return 2;
    }
    // a PC: its screen and its stand
    if (in_box(x, y, 16, 22, 84, 68, 7)) return in_box(x, y, 23, 29, 77, 61, 3) ? 2 : 1;
    if (in_box(x, y, 45, 67, 55, 78, 0) || in_box(x, y, 32, 76, 68, 83, 3)) return 1;
    return 2;
}

typedef struct {
    uint8_t *d;
    size_t n, cap;
    bool failed;
} JpegOut;

static void jpeg_out(void *ctx, void *data, int size) {
    JpegOut *o = ctx;
    if (o->failed) return;
    if (o->n + (size_t)size > o->cap) {
        size_t cap = (o->n + (size_t)size) * 2;
        uint8_t *d = realloc(o->d, cap);
        if (!d) {
            o->failed = true;
            return;
        }
        o->d = d;
        o->cap = cap;
    }
    memcpy(o->d + o->n, data, (size_t)size);
    o->n += (size_t)size;
}

bool shortcut_badge(uint8_t **jpeg, size_t *n, int place) {
    static const uint8_t colour[3][3] = {{40, 150, 90}, {36, 108, 226}, {124, 78, 206}};
    int w = 0, h = 0, c = 0;
    if (place < 0 || place > 2 || !*jpeg || !*n) return false;
    uint8_t *src = stbi_load_from_memory(*jpeg, (int)*n, &w, &h, &c, 3);
    if (!src || w < 1 || h < 1) {
        stbi_image_free(src);
        return false;
    }
    enum { N = 256, B = 66, M = 10 };  // (the icon, the corner's square and its margin, in pixels)
    uint8_t *px = malloc(N * N * 3);
    if (!px) {
        stbi_image_free(src);
        return false;
    }
    // (the picture to 256 x 256, the middle of its longer side kept, each pixel the average of what it covers)
    int side = w < h ? w : h, ox = (w - side) / 2, oy = (h - side) / 2;
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            int x0 = ox + x * side / N, x1 = ox + (x + 1) * side / N, y0 = oy + y * side / N, y1 = oy + (y + 1) * side / N;
            if (x1 <= x0) x1 = x0 + 1;
            if (y1 <= y0) y1 = y0 + 1;
            unsigned sum[3] = {0}, k = 0;
            for (int v = y0; v < y1; v++)
                for (int u = x0; u < x1; u++, k++)
                    for (int ch = 0; ch < 3; ch++) sum[ch] += src[((size_t)v * w + u) * 3 + ch];
            for (int ch = 0; ch < 3; ch++) px[(y * N + x) * 3 + ch] = (uint8_t)(sum[ch] / k);
        }
    stbi_image_free(src);
    for (int y = 0; y < B; y++)
        for (int x = 0; x < B; x++) {
            float cov[3] = {0};
            for (int sy = 0; sy < 4; sy++)
                for (int sx = 0; sx < 4; sx++)
                    cov[badge_at(place, (x + (sx + 0.5f) / 4) * 100.0f / B, (y + (sy + 0.5f) / 4) * 100.0f / B)] += 1.0f / 16;
            uint8_t *p = px + ((size_t)(N - M - B + y) * N + (N - M - B + x)) * 3;
            for (int ch = 0; ch < 3; ch++)
                p[ch] = (uint8_t)(p[ch] * cov[0] + 255 * cov[1] + (colour[place][ch] * BADGE_ALPHA + p[ch] * (1 - BADGE_ALPHA)) * cov[2] + 0.5f);
        }
    JpegOut o = {0};
    bool ok = stbi_write_jpg_to_func(jpeg_out, &o, N, N, 3, px, 92) && !o.failed && o.n;
    free(px);
    if (!ok) {
        free(o.d);
        return false;
    }
    free(*jpeg);
    *jpeg = o.d;
    *n = o.n;
    return true;
}

static uint64_t sc_recorded(const char *id) {
    char p[96], v[24] = "";
    sc_path(id, ".ini", p, sizeof(p));
    char *t = read_text(VFS_SD, p, 4096);
    uint64_t app = t && ini_get(t, "home", v, sizeof(v)) ? strtoull(v, NULL, 16) : 0;
    free(t);
    return (app >> 56) == 0x04 && !(app & 0xfff) ? app : 0;
}

static int by_name(const void *a, const void *b) {
    const Shortcut *x = a, *y = b;
    int c = strcasecmp(x->name, y->name);
    return c ? c : strcmp(x->id, y->id);
}

int shortcut_list(Shortcut **out) {
    VfsEntry *e = NULL;
    int count = 0, n = 0, cap = 0;
    *out = NULL;
    if (vfs_list(VFS_SD, SHORTCUT_DIR, &e, &count)) return 0;
    for (int i = 0; i < count; i++) {
        char id[17];
        if (e[i].is_dir || strlen(e[i].name) != 20 || strcmp(e[i].name + 16, ".nro")) continue;
        snprintf(id, sizeof(id), "%.16s", e[i].name);
        if (!shortcut_id_ok(id)) continue;
        char p[96], fs[700], err[200];
        NspNroMeta m;
        sc_path(id, ".nro", p, sizeof(p));
        plat_sd_path(p, fs, sizeof(fs));
        if (!nsp_parse_nro_file(fs, p, &m, NULL, NULL, err, sizeof(err))) {
            app_log("icons: %s left out: %s", p, err);
            continue;
        }
        if (!grow(out, &cap, n + 1, sizeof(Shortcut))) break;
        Shortcut *s = &(*out)[n++];
        memset(s, 0, sizeof(*s));
        memcpy(s->id, id, sizeof(id));
        snprintf(s->name, sizeof(s->name), "%s", m.name);
        snprintf(s->publisher, sizeof(s->publisher), "%s", m.author);
        snprintf(s->version, sizeof(s->version), "%s", m.version);
        s->app = sc_recorded(id);
        if (!s->app) s->app = shortcut_app_id(id, 0, NSP_SW2_PID_MIN, NSP_SW2_PID_MAX); // (its record lost)
        s->on_home = home_is_ours(s->app);
        s->place = sc_place_file(id, ".from");
        if (s->place > 2) s->place = -1;
        s->badge = sc_place_file(id, ".badge");
        s->moved = s->on_home && shortcut_badges && s->badge >= 0 && s->badge <= 2 && s->place >= 0 && s->place != s->badge;
    }
    free(e);
    if (n > 1) qsort(*out, (size_t)n, sizeof(Shortcut), by_name);
    return n;
}

bool shortcut_icon(const Shortcut *s, uint8_t **out, size_t *n) {
    char p[96], fs[700], err[200];
    NspNroMeta m;
    *out = NULL;
    *n = 0;
    sc_path(s->id, ".nro", p, sizeof(p));
    plat_sd_path(p, fs, sizeof(fs));
    return nsp_parse_nro_file(fs, p, &m, out, n, err, sizeof(err)) && *out && *n;
}

const char *shortcut_keys(void) {
    static char path[SS_PATH_MAX + 12];
    char own[SS_PATH_MAX + 12];
    snprintf(own, sizeof(own), "%s/prod.keys", SS_ROOT);
    const char *at[] = {"/switch/prod.keys", own};
    path[0] = 0;
    for (int i = 0; i < 2 && !path[0]; i++) {
        bool d = false;
        if (vfs_stat(VFS_SD, at[i], &d, NULL) == 0 && !d) snprintf(path, sizeof(path), "%s", at[i]);
    }
    return path;
}

// A Switch 2 game whose permissions are known and sound, and isn't itself something put on HOME by this program.
static bool donor_ok(const Host *h, uint8_t **npdm, size_t *n) {
    char err[200];
    if ((h->id >> 56) != 0x04 || home_is_ours(h->id)) return false;
    if (!hosts_npdm(h, npdm, n, err, sizeof(err))) return false;
    NspNpdmInfo in;
    if (nsp_inspect_npdm(*npdm, *n, &in, err, sizeof(err)) && npdm_acid_key_bits(*npdm, *n) == 3072) return true;
    app_log("icons: host %s not used: %s", h->hex, err);
    free(*npdm);
    *npdm = NULL;
    return false;
}

static bool host_ok(const Host *h) {
    uint8_t *d = NULL;
    size_t n = 0;
    bool ok = donor_ok(h, &d, &n);
    free(d);
    return ok;
}

// Every Switch 2 game on the console that can be chosen: those whose permissions are known already, then the others.
int shortcut_donors(const Library *L, AppEntry **out) {
    int n = 0, cap = 0;
    *out = NULL;
    for (int i = 0; i < L->hs.count; i++) {
        const Host *h = &L->hs.list[i];
        if (!host_ok(h) || !grow(out, &cap, n + 1, sizeof(AppEntry))) continue;
        AppEntry *e = &(*out)[n++];
        memset(e, 0, sizeof(*e));
        e->id = h->id;
        snprintf(e->name, sizeof(e->name), "%s", h->name);
    }
    AppEntry *more = NULL;
    int k = lib_host_candidates(L, &more);
    for (int i = 0; i < k; i++)
        if ((more[i].id >> 56) == 0x04 && !home_is_ours(more[i].id) && grow(out, &cap, n + 1, sizeof(AppEntry)))
            (*out)[n++] = more[i];
    free(more);
    return n;
}

uint64_t shortcut_donor(const Library *L, char *name, size_t n) {
    char v[24] = "";
    char *t = read_text(VFS_SD, SC_DONOR, 4096);
    uint64_t id = t && ini_get(t, "donor", v, sizeof(v)) ? strtoull(v, NULL, 16) : 0;
    free(t);
    int i = id ? hosts_find(&L->hs, id) : -1;
    if (i < 0 || !host_ok(&L->hs.list[i])) return 0;
    if (name) snprintf(name, n, "%s", L->hs.list[i].name);
    return id;
}

bool shortcut_donor_choose(Library *L, const AppEntry *app, char *err, size_t errn) {
    char e2[200], text[64];
    AppEntry a = *app;
    uint64_t was = L->hs.count ? L->hs.list[L->host].id : 0;
    int i = hosts_find(&L->hs, a.id);
    if (i < 0) {
        if (!lib_host_add(L, a.id, a.name, err, errn)) return false;
        i = hosts_find(&L->hs, a.id);
        bool ok = i >= 0 && host_ok(&L->hs.list[i]);
        if (!ok) lib_host_remove(L, a.id, e2, sizeof(e2));
        int back = was ? hosts_find(&L->hs, was) : -1;
        if (back >= 0) lib_set_host(L, back);
        if (!ok) {
            snprintf(err, errn, _("%s's permissions couldn't be read. A game card has to be in the console, and an archived game "
                     "has to be downloaded again. Otherwise, choose another game."), a.name[0] ? a.name : _("The game"));
            return false;
        }
    }
    mkdirs(VFS_SD, SHORTCUT_DIR);
    snprintf(text, sizeof(text), "donor=%016llx\n", (unsigned long long)a.id);
    if (!write_text(VFS_SD, SC_DONOR, text)) {
        snprintf(err, errn, _("The SD card can't be written (%s)."), vfs_last_error());
        return false;
    }
    return true;
}

// The title an icon gets: always the same for a game, so that making it again replaces it. `salt` moves on to another when
// the one before is somebody else's.
uint64_t shortcut_app_id(const char *id, unsigned salt, uint64_t lo, uint64_t hi) {
    char text[64];
    uint64_t h = 0xcbf29ce484222325ull;
    int n = snprintf(text, sizeof(text), "nx2-flow icon %s %u", id, salt);
    for (int i = 0; i < n; i++) h = (h ^ (uint8_t)text[i]) * 0x100000001b3ull;
    h ^= h >> 29;
    uint64_t app = NSP_SW2_PREF_MIN | (h & 0xffffffff000ull);
    if (app >= lo && app <= hi) return app;
    if (lo < NSP_SW2_PID_MIN) lo = NSP_SW2_PID_MIN;
    if (hi > NSP_SW2_PID_MAX) hi = NSP_SW2_PID_MAX;
    lo = (lo + 0xfff) & ~0xfffull;
    hi &= ~0xfffull;
    return lo <= hi ? lo + (h % (((hi - lo) >> 12) + 1) << 12) : 0;
}

typedef struct { ProgressFn cb; } Step;

static void build_step(void *ctx, int pct, const char *stage) {
    Step *s = ctx;
    (void)stage;
    if (s->cb) s->cb(0.2f * (float)pct / 100.0f, _("Making the icon's title"));
}

static ProgressFn g_install_cb;
static bool install_step(float frac, const char *text) {
    return g_install_cb ? g_install_cb(frac < 0 ? frac : 0.2f + 0.8f * frac, text) : true;
}

static bool pick_app(Shortcut *s, uint64_t donor, uint64_t lo, uint64_t hi, char *err, size_t errn) {
    if (s->app && s->on_home && s->app >= lo && s->app <= hi) return true;
    if (home_open(HOME_NAND)) {
        snprintf(err, errn, _("System memory can't be opened for installing (%s)."), home_last_error());
        return false;
    }
    uint64_t found = 0;
    int there = 0;
    for (unsigned salt = 0; salt < 16 && !found && there >= 0; salt++) {
        uint64_t app = shortcut_app_id(s->id, salt, lo, hi);
        if (!app || app == (donor & ~0xfffull)) continue;
        there = home_is_ours(app) ? 0 : home_record_exists(app); // (ours already: this icon's own, made again)
        if (there == 0) found = app;
    }
    if (there < 0) snprintf(err, errn, _("The installed games can't be listed (%s)."), home_last_error());
    else if (!found) snprintf(err, errn, _("No free title id was found for this icon."));
    home_close();
    if (!found) return false;
    s->app = found;
    return true;
}

bool shortcut_put(const Library *L, Shortcut *s, const char *menu, ProgressFn cb, char *err, size_t errn) {
    const char *keys = shortcut_keys();
    char hex[17], menu_at[NSP_FWD_PATH_CAP], argv[NSP_FWD_ARGV_CAP], npdm_fs[700], nsp_fs[700], p[96];
    uint8_t *npdm = NULL, *icon = NULL;
    size_t npdm_n = 0, icon_n = 0;
    uint64_t donor = 0, before = s->on_home ? s->app : 0;
    bool ok = false;
    if (!keys[0]) {
        snprintf(err, errn, _("prod.keys isn't on the SD card (SD:/switch/prod.keys)."));
        return false;
    }
    if (strlen(menu) >= sizeof(menu_at) - 8 || strchr(menu, '"')) {
        snprintf(err, errn, _("nx2-flow's own path can't be used (%s)."), menu);
        return false;
    }
    if (!home_patches_ready(err, errn)) return false;
    donor = shortcut_donor(L, NULL, 0);
    int at = donor ? hosts_find(&L->hs, donor) : -1;
    if (at >= 0 && donor_ok(&L->hs.list[at], &npdm, &npdm_n))
        app_log("icons: %s (%s) with the permissions of %s", s->name, s->id, L->hs.list[at].name);
    NspNpdmInfo in;
    if (!npdm) {
        snprintf(err, errn, _("Choose first the Switch 2 game the icons take their permissions from."));
        return false;
    }
    if (!nsp_inspect_npdm(npdm, npdm_n, &in, err, errn) || !pick_app(s, donor, in.pid_min, in.pid_max, err, errn)) {
        free(npdm);
        return false;
    }
    snprintf(hex, sizeof(hex), "%016llx", (unsigned long long)s->app);
    snprintf(menu_at, sizeof(menu_at), "sdmc:%s", menu);
    snprintf(argv, sizeof(argv), "\"%s\" \"start=%s\"", menu_at, s->id);
    plat_sd_path(SC_WORK, nsp_fs, sizeof(nsp_fs));
    plat_sd_path(SC_WORK_NPDM, npdm_fs, sizeof(npdm_fs));
    shortcut_icon(s, &icon, &icon_n);
    int badge = shortcut_badges && s->place >= 0 && s->place <= 2 ? s->place : 3;
    if (badge < 3 && !shortcut_badge(&icon, &icon_n, badge)) {
        app_log("icons: %s: its place couldn't be drawn on its picture", s->id);
        badge = 3;
    }
#ifndef __SWITCH__
    if (icon && getenv("SEEDSWAP_OUT")) { // (the PC's tests: the picture put in the title, to look at)
        char at[700];
        snprintf(at, sizeof(at), "%s/icon-%s.jpg", getenv("SEEDSWAP_OUT"), s->id);
        FILE *f = fopen(at, "wb");
        if (f) {
            fwrite(icon, 1, icon_n, f);
            fclose(f);
        }
    }
#endif
    VfsFile *f = NULL;
    vfs_delete(VFS_SD, SC_WORK_NPDM);
    bool wrote = vfs_create(VFS_SD, SC_WORK_NPDM, (int64_t)npdm_n) == 0 && (f = vfs_open(VFS_SD, SC_WORK_NPDM, true)) != NULL &&
                 vfs_write(f, 0, npdm, npdm_n) == 0 && vfs_flush(f) == 0;
    if (f) vfs_close(f);
    free(npdm);
    if (!wrote) {
        snprintf(err, errn, _("The SD card can't be written (%s)."), vfs_last_error());
        goto done;
    }
    Step st = {cb};
    NspBuildConfig c = {
        .loader_bytes = shortcut_loader, .loader_size = (size_t)(shortcut_loader_end - shortcut_loader),
        .npdm_path = npdm_fs, .out_path = nsp_fs, .name = s->name, .author = s->publisher, .version = s->version,
        .title_id_hex = hex, .icon_bytes = icon, .icon_size = icon_n, .nro_path = menu_at, .nro_argv = argv,
        .return_to_menu = false, .no_user_select = false, .verify = true, .progress_cb = build_step, .progress_ctx = &st,
    };
    char e2[200] = "";
    bool built = nsp_build_to_file(&c, NULL, e2, sizeof(e2));
    if (!built && icon) {
        app_log("icons: %s: %s; made again with the standard picture", s->id, e2);
        c.icon_bytes = NULL;
        c.icon_size = 0;
        built = nsp_build_to_file(&c, NULL, e2, sizeof(e2));
    }
    if (!built) {
        snprintf(err, errn, _("The icon's title couldn't be made: %s"), e2);
        goto done;
    }
    HomeTarget t;
    HomeInstall res;
    memset(&t, 0, sizeof(t));
    t.where = HOME_NAND;
    t.files = HOME_FILES_DUMP;
    g_install_cb = cb;
    home_prefer_donor(donor);
    ok = home_install(SC_WORK, NULL, keys, &t, NULL, 0, install_step, &res, err, errn);
    home_prefer_donor(0);
    g_install_cb = NULL;
    if (ok) {
        char text[64];
        snprintf(text, sizeof(text), "home=%s\n", hex);
        sc_path(s->id, ".ini", p, sizeof(p));
        if (!write_text(VFS_SD, p, text)) app_log("ERROR icons: %s can't be written", p);
        snprintf(text, sizeof(text), "%s\nlook=%d\n", sc_places[badge], BADGE_LOOK);  // (the look: nx2-flow offers to redo older ones)
        sc_path(s->id, ".badge", p, sizeof(p));
        if (!write_text(VFS_SD, p, text)) app_log("ERROR icons: %s can't be written", p);
        sc_path(s->id, ".later", p, sizeof(p));
        vfs_delete(VFS_SD, p);
        app_log("icons: %s shows %s", s->id, badge < 3 ? sc_places[badge] : "no place");
        s->badge = badge;
        s->moved = false;
        s->on_home = true;
        if (before && before != s->app && !home_remove(before, e2, sizeof(e2)))
            app_log("ERROR icons: the earlier title %016llx stays: %s", (unsigned long long)before, e2);
    } else {
        s->on_home = home_is_ours(s->app);
    }
done:
    free(icon);
    vfs_delete(VFS_SD, SC_WORK);
    vfs_delete(VFS_SD, SC_WORK_NPDM);
    return ok;
}

bool shortcut_take_off(Shortcut *s, char *err, size_t errn) {
    char p[96];
    if (!s->on_home || !home_is_ours(s->app)) {
        snprintf(err, errn, _("It isn't on the HOME menu."));
        return false;
    }
    if (!home_remove(s->app, err, errn)) return false;
    sc_path(s->id, ".ini", p, sizeof(p));
    vfs_delete(VFS_SD, p);
    sc_path(s->id, ".badge", p, sizeof(p));
    vfs_delete(VFS_SD, p);
    s->app = 0;
    s->on_home = false;
    return true;
}
