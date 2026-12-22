// SPDX-License-Identifier: GPL-2.0-only
// Added for nx2-flow: the screen its games' icons are put on the HOME menu from (shortcut.h).
//
// nx2-flow starts this program with the games asked for ("icons=<id>,<id>") and its own path ("menu=/switch/..."), and is
// started again when this one is left. What is about to happen, and to which game, is always asked here first.
#include "gfx.h"
#include "klfs.h"
#include "shortcut.h"
#include "tr.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define C_TOP HEX(0x1d2022)
#define C_BOTTOM HEX(0x17191a)
#define C_ROW RGBA(255, 255, 255, 18)
#define C_ROW_SEL HEX(0x2f3a37)
#define C_LINE HEX(0x3a3e40)
#define C_DLG HEX(0x26292b)
#define C_ACCENT HEX(0x3ddc97)
#define C_ON_ACCENT HEX(0x0b2a1d)
#define C_TEXT HEX(0xffffff)
#define C_DIM HEX(0xa4a4a6)
#define C_FAINT HEX(0x76767a)
#define C_WARN HEX(0xffb84a)
#define C_BAD HEX(0xff6b6b)

#define ROWS 7
#define ROW_H 74
#define LIST_X 44
#define LIST_Y 112
#define LIST_W 690
#define SIDE_X 766
#define SIDE_W 470
#define DONOR_ROWS 6

typedef enum { D_NONE, D_MESSAGE, D_PUT, D_REMOVE, D_DONOR, D_PROGRESS } Dialog;

static struct {
    Library lib;
    Shortcut *list;
    Image *pic;
    bool *pic_tried;
    int count, sel, top;
    Dialog dlg;
    char title[128], body[1200];
    Color color;
    float prog;
    char prog_text[200];
    uint64_t prog_last;
    AppEntry *apps;
    int app_count, app_sel, app_top;
    uint64_t donor;
    char donor_name[64];
    bool put_after_donor;
    bool leave_after;
    bool alone; // (one icon taken off for nx2-flow: its message only, no list behind)
    bool keys, klfs;
    const char *menu;
} S;

static int text_h(int font, int w, const char *s) {
    gfx_clip((Rect){0, 0, 0, 0});
    int h = gfx_text_wrap(font, 0, 0, w, 0, 0, s);
    gfx_unclip();
    return h;
}

static int glyph(int x, int y, const char *b) {
    int tw = gfx_text_width(FONT_BODY_BOLD, b), w = tw + 14 < 34 ? 30 : tw + 18;
    gfx_round((Rect){x, y, w, 30}, w == 30 ? 15 : 8, C_TEXT);
    gfx_text(FONT_BODY_BOLD, x + (w - tw) / 2, y + (30 - gfx_line_height(FONT_BODY_BOLD)) / 2 - 1, C_BOTTOM, b);
    return w;
}

static int hint_w(const char *b, const char *label) {
    int tw = gfx_text_width(FONT_BODY_BOLD, b);
    return (tw + 14 < 34 ? 30 : tw + 18) + 10 + gfx_text_width(FONT_BODY, label);
}

static int hint(int right, int y, const char *b, const char *label) {
    int x = right - hint_w(b, label), w = glyph(x, y, b);
    gfx_text(FONT_BODY, x + w + 10, y + (30 - gfx_line_height(FONT_BODY)) / 2, C_TEXT, label);
    return x - 28;
}

static void row_box(Rect r, bool sel) {
    gfx_round(r, 14, sel ? C_ROW_SEL : C_ROW);
    if (sel) gfx_round_outline(r, 14, 3, C_ACCENT);
}

static int ticked(void) {
    int n = 0;
    for (int i = 0; i < S.count; i++) n += S.list[i].ticked;
    return n;
}

static void need_pic(int i) {
    if (S.pic_tried[i]) return;
    S.pic_tried[i] = true;
    uint8_t *d = NULL;
    size_t n = 0;
    Image full = {0};
    if (shortcut_icon(&S.list[i], &d, &n) && img_decode_jpeg(d, (int)n, &full)) img_scale(&full, 54, 54, &S.pic[i]);
    img_free(&full);
    free(d);
}

static void draw_list(void) {
    if (!S.count) {
        gfx_text(FONT_TITLE, LIST_X, LIST_Y + 20, C_TEXT, _("No icons made yet"));
        gfx_text_wrap(FONT_BODY, LIST_X, LIST_Y + 70, LIST_W, 6, C_DIM,
                      _("In nx2-flow, open a game's options and choose Library, HOME icon. The games it makes an icon for are "
                      "listed here."));
        return;
    }
    int seen = -1;
    for (int i = S.top; i < S.count && i < S.top + ROWS; i++)
        if (!S.pic_tried[i] && seen < 0) need_pic(seen = i); // (one a frame)
    for (int i = S.top; i < S.count && i < S.top + ROWS; i++) {
        const Shortcut *s = &S.list[i];
        Rect r = {LIST_X, LIST_Y + (i - S.top) * ROW_H, LIST_W, ROW_H - 8};
        row_box(r, i == S.sel && S.dlg == D_NONE);
        Rect box = {r.x + 16, r.y + 20, 26, 26};
        if (s->ticked) {
            gfx_round(box, 7, C_ACCENT);
            gfx_circle(box.x + 13, box.y + 13, 5, C_ON_ACCENT);
        } else gfx_round_outline(box, 7, 2, C_FAINT);
        Rect pic = {r.x + 58, r.y + 6, 54, 54};
        if (S.pic[i].px) gfx_image(&S.pic[i], pic, 10, 255);
        else gfx_round(pic, 10, C_LINE);
        int tx = pic.x + 70, tw = LIST_W - 70 - 58 - (s->moved ? 210 : 130);
        gfx_text_ellipsis(FONT_BODY_BOLD, tx, r.y + 9, tw, C_TEXT, s->name);
        gfx_text_ellipsis(FONT_SMALL, tx, r.y + 36, tw, C_DIM, s->publisher);
        if (s->on_home) { // (moved: its game is elsewhere now, and A puts it there again with the place it is in)
            const char *chip = s->moved ? _("Moved: A reinstalls") : _("On HOME");
            int w = gfx_text_width(FONT_SMALL, chip) + 22;
            gfx_round((Rect){r.x + r.w - w - 14, r.y + 19, w, 28}, 14, s->moved ? C_WARN : C_ACCENT);
            gfx_text(FONT_SMALL, r.x + r.w - w - 3, r.y + 21, C_ON_ACCENT, chip);
        }
    }
    if (S.count > ROWS) {
        int h = ROWS * ROW_H - 8, bar = h * ROWS / S.count;
        if (bar < 30) bar = 30;
        gfx_round((Rect){LIST_X + LIST_W + 8, LIST_Y + (h - bar) * S.top / (S.count - ROWS), 6, bar}, 3, C_FAINT);
    }
}

static int check(int y, bool ok, const char *what, const char *more) {
    gfx_circle(SIDE_X + 9, y + 14, 7, ok ? C_ACCENT : C_WARN);
    gfx_text(FONT_BODY_BOLD, SIDE_X + 30, y, C_TEXT, what);
    return y + 28 + gfx_text_wrap(FONT_SMALL, SIDE_X + 30, y + 28, SIDE_W - 30, 4, ok ? C_DIM : C_WARN, more) + 14;
}

static void draw_side(void) {
    char t[200];
    int y = LIST_Y;
    y = check(y, S.klfs, "kaiHEN", S.klfs ? _("Its LayeredFS is on.") : _("Its LayeredFS isn't on (kaiHEN 20261201.1 or newer)."));
    y = check(y, S.keys, "prod.keys", S.keys ? _("On the SD card.") : _("Not on the SD card. Put your own console's at SD:/switch/prod.keys."));
    if (S.donor) snprintf(t, sizeof(t), _("%s. Y: choose another."), S.donor_name);
    else snprintf(t, sizeof(t), _("Not chosen. Y: choose one of yours."));
    y = check(y, S.donor != 0, _("Switch 2 game for the permissions"), t);
    gfx_fill((Rect){SIDE_X, y + 2, SIDE_W, 1}, C_LINE);
    y += 16;
    y += gfx_text_wrap(FONT_SMALL, SIDE_X, y, SIDE_W, 8, C_WARN,
                       _("Installing titles that aren't Nintendo's can get a console banned. Stay offline, and have a backup. It is "
                       "experimental: an icon may not open.")) + 12;
    gfx_text_wrap(FONT_SMALL, SIDE_X, y, SIDE_W, 5, C_FAINT,
                  _("After the console restarts, start kaiHEN before opening an icon."));
}

static void draw_dialog(void) {
    if (S.dlg == D_NONE) return;
    gfx_fill((Rect){0, 0, SCREEN_W, SCREEN_H}, RGBA(0, 0, 0, 165));
    int w = 820, pad = 36, shown = S.app_count < DONOR_ROWS ? S.app_count : DONOR_ROWS;
    int note = S.dlg == D_DONOR ? text_h(FONT_SMALL, w - 2 * pad, S.body) : 0;
    int body = S.dlg == D_PROGRESS ? 76 : S.dlg == D_DONOR ? note + 16 + shown * 58 : text_h(FONT_BODY, w - 2 * pad, S.body);
    int h = pad + 52 + body + (S.dlg == D_PROGRESS ? 20 : 84);
    Rect r = {(SCREEN_W - w) / 2, (SCREEN_H - h) / 2, w, h};
    gfx_round(r, 20, C_DLG);
    gfx_text_ellipsis(FONT_TITLE, r.x + pad, r.y + pad - 4, w - 2 * pad, S.color, S.title);
    int y = r.y + pad + 48;
    if (S.dlg == D_PROGRESS) {
        Rect bar = {r.x + pad, y + 8, w - 2 * pad, 14};
        gfx_round(bar, 7, C_ROW);
        if (S.prog > 0.02f) gfx_round((Rect){bar.x, bar.y, (int)((float)bar.w * (S.prog > 1 ? 1 : S.prog)), bar.h}, 7, C_ACCENT);
        gfx_text_ellipsis(FONT_SMALL, bar.x, y + 32, bar.w, C_DIM, S.prog_text);
        gfx_text(FONT_SMALL, bar.x, y + 58, C_FAINT, _("Don't turn off the console."));
        return;
    }
    int by = r.y + h - 54, x = r.x + w - pad;
    if (S.dlg == D_DONOR) {
        gfx_text_wrap(FONT_SMALL, r.x + pad, y, w - 2 * pad, 0, C_DIM, S.body);
        y += note + 16;
        for (int i = S.app_top; i < S.app_count && i < S.app_top + DONOR_ROWS; i++, y += 58) {
            Rect row = {r.x + pad, y, w - 2 * pad, 50};
            char id[20];
            row_box(row, i == S.app_sel);
            snprintf(id, sizeof(id), "%016llX", (unsigned long long)S.apps[i].id);
            int iw = gfx_text_width(FONT_SMALL, id);
            gfx_text_ellipsis(FONT_BODY_BOLD, row.x + 18, row.y + 12, row.w - iw - 60, C_TEXT,
                              S.apps[i].name[0] ? S.apps[i].name : _("Unnamed game"));
            gfx_text(FONT_SMALL, row.x + row.w - iw - 18, row.y + 14, S.apps[i].id == S.donor ? C_ACCENT : C_FAINT, id);
        }
        x = hint(x, by, "A", _("Use this game"));
        hint(x, by, "B", _("Back"));
        return;
    }
    gfx_text_wrap(FONT_BODY, r.x + pad, y, w - 2 * pad, 0, C_TEXT, S.body);
    if (S.dlg == D_MESSAGE) hint(x, by, "A", S.leave_after ? _("Back to nx2-flow") : _("OK"));
    else {
        x = hint(x, by, "A", S.dlg == D_PUT ? _("Put on HOME") : _("Take off HOME"));
        if (S.dlg == D_PUT) x = hint(x, by, "Y", _("Another Switch 2 game"));
        hint(x, by, "B", _("Cancel"));
    }
}

static void draw(void) {
    Canvas *c = plat_frame_begin();
    char t[64];
    gfx_begin(c);
    gfx_clear_gradient(C_TOP, C_BOTTOM);
    gfx_text(FONT_HEAD, LIST_X, 34, C_TEXT, _("Icons on the HOME menu"));
    if (S.alone) {
        draw_dialog();
        plat_frame_end();
        return;
    }
    int n = ticked();
    if (n) snprintf(t, sizeof(t), _("%d of %d chosen"), n, S.count);
    else snprintf(t, sizeof(t), _("%d made by nx2-flow"), S.count);
    gfx_text(FONT_BODY, SCREEN_W - 44 - gfx_text_width(FONT_BODY, t), 42, C_DIM, t);
    gfx_fill((Rect){30, 92, 1220, 1}, C_LINE);
    draw_list();
    draw_side();
    gfx_fill((Rect){30, 648, 1220, 1}, C_LINE);
    int x = SCREEN_W - 44;
    if (S.count) {
        x = hint(x, 670, "A", _("Put on HOME"));
        x = hint(x, 670, "X", _("Tick"));
        x = hint(x, 670, "L", n == S.count ? _("None") : _("All"));
    }
    x = hint(x, 670, "Y", _("Switch 2 game"));
    if (S.count && S.list[S.sel].on_home) x = hint(x, 670, "-", _("Take off"));
    hint(x, 670, "B", "nx2-flow");
    draw_dialog();
    plat_frame_end();
}

static bool progress(float frac, const char *text) {
    uint64_t now = plat_ms();
    if (frac >= 0) S.prog = frac;
    snprintf(S.prog_text, sizeof(S.prog_text), "%s", text ? text : "");
    if (S.prog_last && now - S.prog_last < 150 && frac < 1.f) return true;
    S.prog_last = now;
    draw();
    return true;
}

static void begin(const char *title, const char *text) {
    S.dlg = D_PROGRESS;
    S.color = C_TEXT;
    S.prog = 0;
    S.prog_last = 0;
    snprintf(S.title, sizeof(S.title), "%s", title);
    progress(0, text);
}

static void __attribute__((format(printf, 3, 4))) say(Color c, const char *title, const char *fmt, ...) {
    va_list ap;
    S.dlg = D_MESSAGE;
    S.color = c;
    snprintf(S.title, sizeof(S.title), "%s", title);
    va_start(ap, fmt);
    vsnprintf(S.body, sizeof(S.body), fmt, ap);
    va_end(ap);
}

static void reload(void) {
    char at[17] = "";
    if (S.count) snprintf(at, sizeof(at), "%s", S.list[S.sel].id);
    for (int i = 0; i < S.count; i++) img_free(&S.pic[i]);
    free(S.pic);
    free(S.pic_tried);
    free(S.list);
    S.count = shortcut_list(&S.list);
    S.pic = calloc((size_t)S.count + 1, sizeof(Image));
    S.pic_tried = calloc((size_t)S.count + 1, sizeof(bool));
    if (!S.pic || !S.pic_tried) S.count = 0;
    S.sel = 0;
    for (int i = 0; i < S.count; i++)
        if (!strcmp(S.list[i].id, at)) S.sel = i;
    S.keys = shortcut_keys()[0] != 0;
    S.klfs = klfs_level() >= 1;
    S.donor = shortcut_donor(&S.lib, S.donor_name, sizeof(S.donor_name));
}

static void follow(int sel, int rows, int count, int *top) {
    if (sel < *top) *top = sel;
    if (sel >= *top + rows) *top = sel - rows + 1;
    if (*top > count - rows) *top = count - rows;
    if (*top < 0) *top = 0;
}

static void open_donors(bool then_put) {
    begin(_("Switch 2 games"), _("Looking for the Switch 2 games on this console"));
    free(S.apps);
    S.app_count = shortcut_donors(&S.lib, &S.apps);
    S.put_after_donor = then_put;
    S.app_sel = S.app_top = 0;
    if (!S.app_count) {
        S.put_after_donor = false;
        say(C_WARN, _("No Switch 2 game found"), _("An icon takes its permissions from a Switch 2 game of yours, and none is installed on "
            "this console. Any will do, also a free demo. A game card has to be in the console."));
        return;
    }
    for (int i = 0; i < S.app_count; i++)
        if (S.apps[i].id == S.donor) S.app_sel = i;
    follow(S.app_sel, DONOR_ROWS, S.app_count, &S.app_top);
    S.dlg = D_DONOR;
    S.color = C_TEXT;
    snprintf(S.title, sizeof(S.title), _("Choose a Switch 2 game"));
    snprintf(S.body, sizeof(S.body), _("The icons take their permissions and memory from a Switch 2 game installed on this console. "
             "Choose the one you open the homebrew menu with, if it runs your games well. Nothing of it is changed."));
}

static void ask_put(void) {
    char err[300];
    if (!S.count) return;
    if (!S.keys) {
        say(C_WARN, _("prod.keys is needed"), _("An icon is installed with the header key of your console's keys file. Put your own console's "
            "at SD:/switch/prod.keys and come back here."));
        return;
    }
    if (!S.klfs) {
        say(C_WARN, _("kaiHEN's LayeredFS is needed"), _("Icons need kaiHEN 20261201.1 or newer with its LayeredFS on, and it isn't on now. Turn it on in "
            "kaiHEN and come back here."));
        return;
    }
    if (!home_patches_ready(err, sizeof(err))) {
        say(C_WARN, _("One step first"), _("%s\n\nThen start kaiHEN, open nx2-flow and come back here: this is only needed once. Nothing "
            "was put on HOME yet."), err);
        return;
    }
    if (!S.donor) {
        begin(_("Switch 2 games"), _("Reading the game's permissions"));
        if (shortcut_donor_running(&S.lib)) S.donor = shortcut_donor(&S.lib, S.donor_name, sizeof(S.donor_name));
        S.dlg = D_NONE;
    }
    if (!S.donor) {
        open_donors(true);
        return;
    }
    int n = ticked(), again = 0;
    for (int i = 0; i < S.count; i++) again += (n ? S.list[i].ticked : i == S.sel) && S.list[i].on_home;
    S.dlg = D_PUT;
    S.color = C_TEXT;
    if (n > 1) snprintf(S.title, sizeof(S.title), _("Put %d icons on HOME?"), n);
    else {
        int k = S.sel;
        for (int i = 0; n && i < S.count; i++) if (S.list[i].ticked) k = i;
        snprintf(S.title, sizeof(S.title), _("Put %s on HOME?"), S.list[k].name);
    }
    snprintf(S.body, sizeof(S.body), _("Permissions from: %s.\n\nEach icon is a small title installed in system memory that opens "
             "nx2-flow and starts its game; the game isn't copied.%s kaiHEN's signature patches are turned on for them.\n\nInstalling "
             "titles that aren't Nintendo's can get this console banned. Stay offline."), S.donor_name,
             again ? _(" Those on HOME already are made again.") : "");
}

static void put(void) {
    char err[400] = "", first[400] = "", head[200];
    int n = ticked(), done = 0, bad = 0, k = 0;
    if (!n) S.list[S.sel].ticked = true, n = 1;
    plat_keep_awake(true);
    const char *name = "";
    for (int i = 0; i < S.count; i++) {
        if (!S.list[i].ticked) continue;
        k++;
        if (n > 1) snprintf(head, sizeof(head), _("Icon %d of %d: %s"), k, n, S.list[i].name);
        else snprintf(head, sizeof(head), "%s", S.list[i].name);
        begin(head, _("Starting"));
        if (shortcut_put(&S.lib, &S.list[i], S.menu, progress, err, sizeof(err))) {
            done++;
            name = S.list[i].name;
            S.list[i].ticked = false;
        } else {
            app_log("ERROR icons: %s: %s", S.list[i].name, err);
            if (!bad++) snprintf(first, sizeof(first), "%s: %s", S.list[i].name, err);
        }
    }
    plat_keep_awake(false);
    if (bad) {
        S.leave_after = false;
        say(C_BAD, done ? _("Not all the icons are on HOME") : n > 1 ? _("The icons aren't on HOME") : _("The icon isn't on HOME"),
            _("%s\n\n%d put on HOME, %d not. SD:%s has the details."), first, done, bad, LOG_PATH);
    } else if (n > 1) {
        say(C_ACCENT, _("On the HOME menu"), _("%d icons are on the HOME menu. Press HOME to see them: to open one, close this game first."),
            done);
    } else {
        say(C_ACCENT, _("On the HOME menu"), _("%s is on the HOME menu. Press HOME to see it: to open it, close this game first."), name);
    }
}

static void take_off(void) {
    char err[400];
    Shortcut *s = &S.list[S.sel];
    begin(_("Taking it off the HOME menu"), s->name);
    if (shortcut_take_off(s, err, sizeof(err)))
        say(C_ACCENT, _("Taken off the HOME menu"), _("%s is no longer on the HOME menu. The game is still in nx2-flow."), s->name);
    else say(C_BAD, _("Still on the HOME menu"), "%s", err);
}

// False: leave.
static bool input(uint64_t b) {
    int dy = (b & BTN_DOWN ? 1 : 0) - (b & BTN_UP ? 1 : 0);
    switch (S.dlg) {
    case D_MESSAGE:
        if (b & (BTN_A | BTN_B)) {
            if (S.leave_after) return false;
            S.dlg = D_NONE;
        }
        return true;
    case D_PUT:
        if (b & BTN_A) put();
        else if (b & BTN_Y) open_donors(true);
        else if (b & BTN_B) {
            S.dlg = D_NONE;
            S.leave_after = false;
        }
        return true;
    case D_REMOVE:
        if (b & BTN_A) take_off();
        else if (b & BTN_B) S.dlg = D_NONE;
        return true;
    case D_DONOR:
        if (dy) {
            S.app_sel = (S.app_sel + dy + S.app_count) % S.app_count;
            follow(S.app_sel, DONOR_ROWS, S.app_count, &S.app_top);
        }
        if (b & BTN_B) {
            S.dlg = D_NONE;
            if (S.put_after_donor && S.donor) ask_put();
            S.put_after_donor = false;
        } else if (b & BTN_A) {
            char err[400];
            AppEntry a = S.apps[S.app_sel];
            begin(_("Switch 2 games"), _("Reading the game's permissions"));
            if (!shortcut_donor_choose(&S.lib, &a, err, sizeof(err))) {
                say(C_WARN, _("That game can't be used"), "%s", err);
                S.leave_after = false;
                return true;
            }
            S.donor = shortcut_donor(&S.lib, S.donor_name, sizeof(S.donor_name));
            S.dlg = D_NONE;
            if (S.put_after_donor) ask_put();
            S.put_after_donor = false;
        }
        return true;
    default:
        break;
    }
    if (b & (BTN_B | BTN_PLUS)) return false;
    if (b & BTN_Y) open_donors(false);
    if (!S.count) return true;
    if (dy) S.sel = (S.sel + dy + S.count) % S.count;
    if (b & BTN_LEFT) S.sel = S.sel > ROWS ? S.sel - ROWS : 0;
    if (b & BTN_RIGHT) S.sel = S.sel + ROWS < S.count ? S.sel + ROWS : S.count - 1;
    follow(S.sel, ROWS, S.count, &S.top);
    if (b & BTN_X) S.list[S.sel].ticked = !S.list[S.sel].ticked;
    if (b & BTN_L) {
        bool all = ticked() != S.count;
        for (int i = 0; i < S.count; i++) S.list[i].ticked = all;
    }
    if (b & BTN_A) ask_put();
    else if ((b & BTN_MINUS) && S.list[S.sel].on_home) {
        S.dlg = D_REMOVE;
        S.color = C_TEXT;
        snprintf(S.title, sizeof(S.title), _("Take %s off HOME?"), S.list[S.sel].name);
        snprintf(S.body, sizeof(S.body), _("Its icon is uninstalled. The game, its options and its saves stay in nx2-flow."));
    }
    return true;
}

int shortcut_run(const char *ids, const char *menu) {
    memset(&S, 0, sizeof(S));
    S.menu = menu;
    plat_loop();
    begin(_("Icons on the HOME menu"), _("Reading the SD card"));
    lib_load(&S.lib);
    reload();
    S.dlg = D_NONE;
    int asked = 0;
    for (const char *p = ids; *p;) {
        size_t k = strcspn(p, ",");
        for (int i = 0; i < S.count; i++)
            if (k == 16 && !strncmp(S.list[i].id, p, 16)) {
                S.list[i].ticked = true;
                if (!asked++) S.sel = i;
            }
        p += k;
        if (*p == ',') p++;
    }
    follow(S.sel, ROWS, S.count, &S.top);
    if (asked) {
        S.leave_after = true; // (asked for by nx2-flow: back to it once done)
        ask_put();
    }
    while (plat_loop()) {
        if (!input(plat_buttons_down())) break;
        draw();
    }
    for (int i = 0; i < S.count; i++) img_free(&S.pic[i]);
    free(S.pic);
    free(S.pic_tried);
    free(S.list);
    free(S.apps);
    lib_free(&S.lib);
    return 0;
}

int shortcut_run_remove(const char *id, const char *menu) {
    char err[400] = "";
    Shortcut s;
    memset(&S, 0, sizeof(S));
    S.menu = menu;
    S.alone = true;
    S.leave_after = true;
    plat_loop();
    bool known = shortcut_find(id, &s);
    begin(_("Taking it off the HOME menu"), s.name);
    if (known && s.on_home && (plat_running_program() & ~0xfffull) == s.app) {
        // (the console has it open: nx2-flow was opened from this very icon)
        say(C_WARN, _("Still on the HOME menu"), _("The game is deleted, but nx2-flow is open from its icon now, and the console can't take off "
            "what is open. Close it, open nx2-flow another way and take it off there: any game's options, Library, HOME icons of all "
            "games, and the minus button on it."));
    } else if (!known || !s.on_home || shortcut_take_off(&s, err, sizeof(err))) {
        shortcut_forget(id); // (or it was off already: only its files were left)
        say(C_ACCENT, _("Game deleted"), _("%s is no longer on the card nor on the HOME menu."), s.name);
    } else {
        app_log("ERROR icons: %s: %s", s.name, err);
        say(C_BAD, _("Still on the HOME menu"), "%s", err);
    }
    while (plat_loop()) {
        if (!input(plat_buttons_down())) break;
        draw();
    }
    return 0;
}
