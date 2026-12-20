// SPDX-License-Identifier: GPL-2.0-only
    .section .rodata.shortcut_loader, "a"
    .balign 16
    .global shortcut_loader
shortcut_loader:
    .incbin "forwarder/loader_main"
    .global shortcut_loader_end
shortcut_loader_end:
