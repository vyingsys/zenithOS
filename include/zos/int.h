/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef INT_INIT_H
#define INT_INIT_H

struct percpu_t;
void interrupts_init(struct percpu_t* cpu);
int interrupts_prepare_ap(struct percpu_t *cpu);
void interrupts_init_ap(struct percpu_t* cpu);

#endif