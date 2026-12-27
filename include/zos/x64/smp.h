/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef X64_SMP_H
#define X64_SMP_H

#include <stdint.h>
#include <zos/bootInfo.h>

extern uint32_t nr_cpu_ids;

struct percpu_t;
struct percpu_t* smp_get_percpu(uint32_t id);
void smp_setup(void);
int smp_init(const BootInfo* info);

#endif