// SPDX-License-Identifier: GPL-2.0-only
    .section .rodata.icon_loader, "a"
    .balign 16
    .global icon_loader
icon_loader:
    .incbin "build/loader_main"
    .global icon_loader_end
icon_loader_end:
