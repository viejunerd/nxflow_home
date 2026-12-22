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

// The corner: the place (0 the microSD card, 1 a USB drive, 2 a PC) in the style chosen in nx2-flow ("marks=<key>"), a picture
// of MARK_SIZE pixels with its see-through parts, from marks.h (made by nx2-flow's tools/make_marks.py).
#include "marks.h"
int shortcut_marks = 0;

int shortcut_marks_of(const char *key) {
    for (int k = 0; k < MARK_STYLES; k++)
        if (!strcmp(key, mark_keys[k])) return k;
    return 0;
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
    int w = 0, h = 0, c = 0, mw = 0, mh = 0, mc = 0;
    if (place < 0 || place > 2 || !*jpeg || !*n) return false;
    const int style = shortcut_marks >= 0 && shortcut_marks < MARK_STYLES ? shortcut_marks : 0;
    uint8_t *mark = stbi_load_from_memory(mark_png[style * 3 + place].png, (int)mark_png[style * 3 + place].size, &mw, &mh, &mc, 4);
    if (!mark || mw != MARK_SIZE || mh != MARK_SIZE) {
        stbi_image_free(mark);
        return false;
    }
    uint8_t *src = stbi_load_from_memory(*jpeg, (int)*n, &w, &h, &c, 3);
    if (!src || w < 1 || h < 1) {
        stbi_image_free(src);
        stbi_image_free(mark);
        return false;
    }
    enum { N = 256, B = MARK_SIZE, M = MARK_MARGIN };  // (the icon, the corner and its margin, in pixels)
    uint8_t *px = malloc(N * N * 3);
    if (!px) {
        stbi_image_free(src);
        stbi_image_free(mark);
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
    // (the corner over it, by its own see-through)
    for (int y = 0; y < B; y++)
        for (int x = 0; x < B; x++) {
            const uint8_t *m = mark + ((size_t)y * B + x) * 4;
            uint8_t *p = px + ((size_t)(N - M - B + y) * N + (N - M - B + x)) * 3;
            for (int ch = 0; ch < 3; ch++) p[ch] = (uint8_t)((m[ch] * m[3] + p[ch] * (255 - m[3]) + 127) / 255);
        }
    stbi_image_free(mark);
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

static uint32_t sc_le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

// The languages in a launcher's control data (after its program: "ASET", with where the control data is at 0x18); 0: none said.
static uint32_t sc_languages(const char *nro) {
    uint8_t h[0x20], a[0x28], v[4];
    uint32_t langs = 0;
    FILE *f = fopen(nro, "rb");
    if (!f) return 0;
    if (fread(h, 1, sizeof(h), f) == sizeof(h) && !memcmp(h + 0x10, "NRO0", 4)) {
        long end = (long)sc_le32(h + 0x18);
        if (!fseek(f, end, SEEK_SET) && fread(a, 1, sizeof(a), f) == sizeof(a) && !memcmp(a, "ASET", 4) &&
            sc_le32(a + 0x20) >= 0x3030 && !fseek(f, end + (long)sc_le32(a + 0x18) + 0x302c, SEEK_SET) && fread(v, 1, 4, f) == 4)
            langs = sc_le32(v);
    }
    fclose(f);
    return langs;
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
        s->languages = sc_languages(fs);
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

// Every Switch 2 game on the console that can be chosen: those SeedSwap has as hosts already (also the ones whose permissions
// aren't known yet: choosing one asks for them again), then the others. The one this runs over goes first.
int shortcut_donors(const Library *L, AppEntry **out) {
    int n = 0, cap = 0;
    *out = NULL;
    AppEntry *all = NULL;
    int na = apps_list(&all);
    for (int i = 0; i < L->hs.count; i++) {
        const Host *h = &L->hs.list[i];
        if ((h->id >> 56) != 0x04 || home_is_ours(h->id)) continue;
        bool there = false;
        for (int k = 0; k < na && !there; k++) there = all[k].id == h->id;
        if ((!there && !host_ok(h)) || !grow(out, &cap, n + 1, sizeof(AppEntry))) continue;
        AppEntry *e = &(*out)[n++];
        memset(e, 0, sizeof(*e));
        e->id = h->id;
        snprintf(e->name, sizeof(e->name), "%s", h->name);
    }
    free(all);
    AppEntry *more = NULL;
    int k = lib_host_candidates(L, &more);
    for (int i = 0; i < k; i++)
        if ((more[i].id >> 56) == 0x04 && !home_is_ours(more[i].id) && grow(out, &cap, n + 1, sizeof(AppEntry)))
            (*out)[n++] = more[i];
    free(more);
    uint64_t running = plat_running_program();
    for (int i = 1; i < n; i++)
        if ((*out)[i].id == running) {
            AppEntry e = (*out)[i];
            memmove(*out + 1, *out, (size_t)i * sizeof(AppEntry));
            (*out)[0] = e;
        }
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

static bool donor_write(uint64_t id, char *err, size_t errn) {
    char text[64];
    mkdirs(VFS_SD, SHORTCUT_DIR);
    snprintf(text, sizeof(text), "donor=%016llx\n", (unsigned long long)id);
    if (write_text(VFS_SD, SC_DONOR, text)) return true;
    snprintf(err, errn, _("The SD card can't be written (%s)."), vfs_last_error());
    return false;
}

bool shortcut_donor_choose(Library *L, const AppEntry *app, char *err, size_t errn) {
    char e2[200], why[120];
    AppEntry a = *app;
    uint64_t was = L->hs.count ? L->hs.list[L->host].id : 0;
    int i = hosts_find(&L->hs, a.id);
    bool added = i < 0;
    if (!added && host_ok(&L->hs.list[i])) return donor_write(a.id, err, errn);
    if (added) {
        if (!lib_host_add(L, a.id, a.name, err, errn)) return false;
    } else { // (a host with no data, or with data that aren't good: read again)
        hosts_mark_stale(a.id);
        lib_load(L);
    }
    snprintf(why, sizeof(why), "%s", hosts_import_why());
    i = hosts_find(&L->hs, a.id);
    bool ok = i >= 0 && host_ok(&L->hs.list[i]);
    if (!ok && added) lib_host_remove(L, a.id, e2, sizeof(e2));
    int back = was ? hosts_find(&L->hs, was) : -1;
    if (back >= 0) lib_set_host(L, back);
    if (ok) return donor_write(a.id, err, errn);
    const char *name = a.name[0] ? a.name : _("The game");
    app_log("icons: the permissions of %s (%016llx) couldn't be read (%s)", name, (unsigned long long)a.id,
            why[0] ? why : "no reason given");
    // fs 6400-6449, permission denied: a program changed the process of the Loader session they all share (nx2-flow itself did,
    // up to 0.9.1-home.6). It stays so until the console restarts, whichever game is chosen.
    unsigned long rc = strtoul(why, NULL, 16);
    if (!strncmp(why, "0x", 2) && (rc & 0x1ff) == 2 && ((rc >> 9) & 0x1fff) >= 6400 && ((rc >> 9) & 0x1fff) < 6450) {
        snprintf(err, errn, _("The console refuses to read any game's permissions until it restarts (%s). Turn it off and on again, start "
                 "kaiHEN and come back here."), why);
        return false;
    }
    snprintf(err, errn, _("%s's permissions couldn't be read (%s). A game card has to be in the console, and an archived game "
             "has to be downloaded again. Otherwise, choose another game."), name, why[0] ? why : "?");
    return false;
}

// With none chosen: the game this runs over, when it is one that can be.
bool shortcut_donor_running(Library *L) {
    char err[400];
    AppEntry *apps = NULL;
    uint64_t running = plat_running_program();
    int n = running ? shortcut_donors(L, &apps) : 0;
    bool ok = false;
    for (int i = 0; i < n && !ok; i++)
        if (apps[i].id == running) ok = shortcut_donor_choose(L, &apps[i], err, sizeof(err));
    free(apps);
    return ok;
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
        // (the game's languages: started through LayeredFS it runs in the icon's place, and the console answers it with its own
        // language only if the icon's title lists it. Not known: all those with a name in the title)
        .languages = s->languages & 0xffff ? s->languages : 0xffff,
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
        snprintf(text, sizeof(text), "%s\nlook=%s\ndrawn=" MARK_DRAWN "\n", sc_places[badge], mark_keys[shortcut_marks >= 0 && shortcut_marks < MARK_STYLES ? shortcut_marks : 0]);  // (its style: nx2-flow offers to redo the others)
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

void shortcut_forget(const char *id) {
    static const char *const EXTS[] = {".ini", ".badge", ".from", ".later", ".nro"};
    if (!shortcut_id_ok(id)) return;
    for (size_t i = 0; i < sizeof(EXTS) / sizeof(EXTS[0]); i++) {
        char p[96];
        sc_path(id, EXTS[i], p, sizeof(p));
        if (vfs_stat(VFS_SD, p, NULL, NULL) == 0 && vfs_delete(VFS_SD, p)) app_log("ERROR icons: %s stays", p);
    }
}

bool shortcut_find(const char *id, Shortcut *out) {
    memset(out, 0, sizeof(*out));
    if (!shortcut_id_ok(id)) return false;
    char p[96], fs[700], err[200];
    NspNroMeta m;
    snprintf(out->id, sizeof(out->id), "%s", id);
    snprintf(out->name, sizeof(out->name), "%s", id);
    sc_path(id, ".nro", p, sizeof(p));
    plat_sd_path(p, fs, sizeof(fs));
    if (nsp_parse_nro_file(fs, p, &m, NULL, NULL, err, sizeof(err))) snprintf(out->name, sizeof(out->name), "%s", m.name);
    out->app = sc_recorded(id);
    out->on_home = out->app && home_is_ours(out->app);
    return out->app != 0;
}
