// SPDX-License-Identifier: GPL-2.0-only
#include "compat_game.h"
#include "gfx.h"
#include "model.h"
#include "platform.h"
#include "shortcut.h"
#include "tr.h"
#include "ui.h"
#include "util.h"

#include <stdio.h>
#include <string.h>

// Started by nx2-flow ("icons=<id>,<id>" "menu=/switch/.../nx2-flow.nro"): only the screen of its icons, then back to it.
// With no such argument this is SeedSwap, as it was.
static int icons(const char *ids, const char *menu) {
    static char back[512];
    if (!strncmp(menu, "sdmc:", 5)) menu += 5;
    snprintf(back, sizeof(back), "%s", menu);
    app_log("nx2-flow's icons (SeedSwap %s): %s, menu %s", SEEDSWAP_VERSION, ids[0] ? ids : "the list", back);
    shortcut_run(ids, back);
    if (!plat_run_next(back)) app_log("ERROR icons: %s couldn't be started again", back);
    app_log("nx2-flow's icons closed");
    plat_exit();
    return 0;
}

int main(int argc, char **argv) {
    const char *ids = NULL, *menu = "/switch/nx2-flow/nx2-flow.nro";
    for (int i = 1; i < argc; i++) {
        if (argv[i] && !strncmp(argv[i], "icons=", 6)) ids = argv[i] + 6;
        if (argv[i] && !strncmp(argv[i], "menu=", 5) && argv[i][5]) menu = argv[i] + 5;
        if (argv[i] && !strcmp(argv[i], "badges=off")) shortcut_badges = false;
        if (argv[i] && !strncmp(argv[i], "marks=", 6)) shortcut_marks = shortcut_marks_of(argv[i] + 6);
        if (argv[i] && !strcmp(argv[i], "lang=es")) tr_spanish = true;
    }
    if (!plat_init()) return 1;
    ss_paths_init();
    if (ids) return icons(ids, menu);
    app_log("SeedSwap %s started", SEEDSWAP_VERSION);
    app_log("files in SD:%s, config.ini and log.txt in SD:%s", SS_ROOT, SS_CONFIG);
    lib_log_error_reports();
    char err[200];
    compat_ensure_patcher(true, err, sizeof(err));
    ui_init();
    while (plat_loop()) {
        if (!ui_input(plat_buttons_down())) break;
        Canvas *c = plat_frame_begin();
        gfx_begin(c);
        ui_draw();
        plat_frame_end();
    }
    ui_exit();
    app_log("SeedSwap closed");
    plat_exit();
    return 0;
}
