; SPDX-License-Identifier: GPL-2.0-only
global lidt
lidt:
    lidt [rdi]
    ret