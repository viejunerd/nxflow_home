// SPDX-License-Identifier: GPL-2.0-or-later
//
// The files nx2-flow writes on the card as it opens (bundled.cpp), whole. The Makefile names the game loader's.

    .section .rodata.bundled_files, "a"

.macro bundled name, file
    .balign 16
    .global \name
    .global \name\()End
\name:
    .incbin "\file"
\name\()End:
    .byte 0
.endm

    bundled kBundledGame, GAME_NRO
    bundled kBundledStandin, "standin.nso"
    bundled kBundledLicenses, "bundled/licenses.txt"
    bundled kBundledToronja, "../docs/plugins/toronja.ini"
    bundled kBundled3dsNx, "../docs/plugins/3ds-nx.ini"
    bundled kBundledDolphin, "../docs/plugins/dolphin.ini"
