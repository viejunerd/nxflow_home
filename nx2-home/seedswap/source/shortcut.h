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
    bool on_home;
    bool ticked;
} Shortcut;

int shortcut_list(Shortcut **out);
bool shortcut_icon(const Shortcut *s, uint8_t **out, size_t *n);
bool shortcut_id_ok(const char *id);

const char *shortcut_keys(void);
// The Switch 2 game whose permissions the icons take: the player's own choice, kept in SHORTCUT_DIR/donor.ini.
int shortcut_donors(const Library *L, AppEntry **out);
uint64_t shortcut_donor(const Library *L, char *name, size_t n);
bool shortcut_donor_choose(Library *L, const AppEntry *app, char *err, size_t errn);

uint64_t shortcut_app_id(const char *id, unsigned salt, uint64_t lo, uint64_t hi);
bool shortcut_put(const Library *L, Shortcut *s, const char *menu, ProgressFn cb, char *err, size_t errn);
bool shortcut_take_off(Shortcut *s, char *err, size_t errn);

int shortcut_run(const char *ids, const char *menu);
