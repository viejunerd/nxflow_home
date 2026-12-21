// SPDX-License-Identifier: GPL-2.0-only
// The icons' screens in Spanish, when nx2-flow's menu is ("lang=es" among the arguments it starts this with): each English
// text in _() is looked up in tr.c's table; one it hasn't got is shown as it is.
#pragma once
#include <stdbool.h>

extern bool tr_spanish;
const char *tr_text(const char *en);

#define _(s) tr_text(s)
