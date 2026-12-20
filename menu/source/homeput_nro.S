// SPDX-License-Identifier: GPL-2.0-or-later
//
// The program that puts the games' icons on the HOME menu (menu/homeput), whole, as a file for homeicon.cpp to write on the card.

    .section .rodata.homeput_nro, "a"
    .balign 16
    .global kHomePutNro
    .global kHomePutNroEnd
kHomePutNro:
    .incbin "homeput/nx2-home.nro"
kHomePutNroEnd:
    .byte 0
