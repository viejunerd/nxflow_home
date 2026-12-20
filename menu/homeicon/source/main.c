// SPDX-License-Identifier: GPL-2.0-or-later
//
// nx2-flow's launcher of one game: the program behind a game's icon on the HOME menu.
//
// nx2-flow holds this program and writes a copy of it for a game (menu/source/homeicon.h) with the game's id put in
// kTarget and the game's name and icon as its own. Run, by a HOME menu forwarder or by the homebrew menu, it starts
// nx2-flow with "start=<id>", and nx2-flow starts that game as if A had been pressed on it: how the game starts, its
// options and where its file is are nx2-flow's to know, so that the icon still works when any of them changes.
//
// It draws nothing, unless nx2-flow isn't on the card.

#include <stdio.h>
#include <sys/stat.h>

#include <switch.h>

#ifdef __SWITCH2__
#define NX2_FLOW "sdmc:/switch/nx2-flow/nx2-flow.nro"
#else
#define NX2_FLOW "sdmc:/switch/nxflow/nxflow.nro"
#endif

// The mark nx2-flow looks for, and the id it writes after it (homeicon.cpp has the same two sizes). Volatile: what is
// here as this is compiled isn't what is here as it runs. With no id it opens nx2-flow on its shelf.
static const volatile struct {
    char mark[16];
    char id[64];
} kTarget __attribute__((used, aligned(16))) = {
    {'N', 'X', '2', 'F', 'L', 'O', 'W', '-', 'H', 'O', 'M', 'E', '-', 'I', 'D', ':'},
    {0},
};

static void SayNoMenu(void) {
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    printf("\n  This icon starts a game through nx2-flow, which isn't at\n\n  " NX2_FLOW "\n\n");
    printf("  Put it there from a computer.\n\n  Press any button to close.\n");
    consoleUpdate(NULL);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad)) {
            break;
        }
        consoleUpdate(NULL);
    }
    consoleExit(NULL);
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    char id[sizeof kTarget.id];
    for (size_t k = 0; k < sizeof id; ++k) {
        id[k] = kTarget.id[k];
    }
    id[sizeof id - 1] = '\0';
    struct stat st;
    if (stat(NX2_FLOW, &st) != 0 || !S_ISREG(st.st_mode)) {
        SayNoMenu();
        return 0;
    }
    char args[256];
    if (id[0]) {
        snprintf(args, sizeof args, "\"" NX2_FLOW "\" \"start=%s\"", id);
    } else {
        snprintf(args, sizeof args, "\"" NX2_FLOW "\"");
    }
    envSetNextLoad(NX2_FLOW, args);
    return 0;
}
