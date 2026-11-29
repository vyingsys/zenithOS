// SPDX-License-Identifier: GPL-2.0-only
#include <stdint.h>
#include <zos/compile/limits.h>
#include <zos/x64/percpu.h>

static percpu_t cpus[MAX_SUPPORTED_CPUS];
percpu_t* smp_get_percpu(uint32_t id) {
    return &cpus[id];
}