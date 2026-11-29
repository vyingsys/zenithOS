/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef RING3_H
#define RING3_H

#include <stdint.h>

void jump_to_ring3(uint64_t rip, uint64_t rsp);

#endif