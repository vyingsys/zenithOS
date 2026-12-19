; SPDX-License-Identifier: CC0-1.0
global lidt
lidt:
    lidt [rdi]
    ret
