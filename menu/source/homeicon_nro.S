// SPDX-License-Identifier: GPL-2.0-or-later
//
// The launcher behind a game's HOME icon (menu/homeicon, built before this), built into nx2-flow: homeicon.cpp writes copies.

    .section .rodata.homeicon_nro, "a"
    .balign 16
    .global kHomeIconNro
    .global kHomeIconNroEnd
kHomeIconNro:
    .incbin HOMEICON_NRO /* (the Makefile names it: the Switch 2's, or the Switch 1's) */
kHomeIconNroEnd:
    .byte 0
