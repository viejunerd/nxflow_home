// SPDX-License-Identifier: GPL-2.0-only
// Added for nx2-flow: its games' icons on the HOME menu, with no other program needed.
#pragma once
#include "home.h"
#include "model.h"

#define SHORTCUT_DIR "/switch/nx2-icons"

// One launcher nx2-flow made (SHORTCUT_DIR/<title id>.nro), and the HOME menu title made of it, if there is one.
typedef struct {
    char id[17];
    char name[128];
    char publisher[128];
    char version[16];
    uint64_t app;
    uint32_t languages; // the game's, as nx2-flow wrote them in its launcher (control.nacp's SupportedLanguageFlag); 0: not known
    int place;   // where its game is, as nx2-flow found it last (SHORTCUT_DIR/<id>.from): 0 the SD card, 1 a USB drive, 2 a PC; -1
    int badge;   // the place its icon on HOME shows (<id>.badge, written here): the same, 3 none; -1 not known
    bool on_home;
    bool moved;  // on HOME with a place shown, and its game elsewhere now
    bool ticked;
} Shortcut;

// Whether the icons show where their games are, in a corner of their picture ("badges=off": not).
extern bool shortcut_badges;
// The style of that corner ("marks=<key>": its number in marks.h's mark_keys, 0 the default), and a key's number.
extern int shortcut_marks;
int shortcut_marks_of(const char *key);
// The icon's picture with that corner drawn on it, as a JPEG of 256 x 256: false when it can't be read (left as it was).
bool shortcut_badge(uint8_t **jpeg, size_t *n, int place);

int shortcut_list(Shortcut **out);
bool shortcut_icon(const Shortcut *s, uint8_t **out, size_t *n);
bool shortcut_id_ok(const char *id);

const char *shortcut_keys(void);
// The Switch 2 game whose permissions the icons take: the player's own choice, kept in SHORTCUT_DIR/donor.ini.
int shortcut_donors(const Library *L, AppEntry **out);
uint64_t shortcut_donor(const Library *L, char *name, size_t n);
bool shortcut_donor_choose(Library *L, const AppEntry *app, char *err, size_t errn);
bool shortcut_donor_running(Library *L);

uint64_t shortcut_app_id(const char *id, unsigned salt, uint64_t lo, uint64_t hi);
bool shortcut_put(const Library *L, Shortcut *s, const char *menu, ProgressFn cb, char *err, size_t errn);
bool shortcut_take_off(Shortcut *s, char *err, size_t errn);
// Every file of a launcher whose icon is off HOME: its game is gone (SHORTCUT_DIR/<id>.*).
void shortcut_forget(const char *id);
// One launcher, by its game's id, even with its .nro lost or damaged: false when it has no title recorded.
bool shortcut_find(const char *id, Shortcut *out);

int shortcut_run(const char *ids, const char *menu);
// Takes one icon off (nx2-flow deleted its game and asked already), says how it went and leaves.
int shortcut_run_remove(const char *id, const char *menu);
