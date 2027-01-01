/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MSR_H
#define MSR_H

#include <stdint.h>
#include <zos/x64/msr.h>

struct percpu_t;
void msr_init(struct percpu_t* cpu);

#endif