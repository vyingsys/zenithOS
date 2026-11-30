/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef FATAL_MSG_EXC_PANIC_DUMP_H
#define FATAL_MSG_EXC_PANIC_DUMP_H

#include "frame.h"

void dump_frame(const interrupt_frame* frame);

#endif /* FATAL_MSG_EXC_PANIC_DUMP_H */