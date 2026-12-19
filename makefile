# SPDX-License-Identifier: GPL-2.0-only
.DEFAULT_GOAL := all
MAKEFLAGS += -j$(shell nproc)
BUILD_DIR = build
ISO_DIR   = iso

CC  = gcc
LD  = ld
ASM = nasm

include mk/optlib.mk
include mk/options.mk
include mk/boot.mk
include mk/kernel.mk
include mk/run.mk

.PHONY: all clean

all: $(EFI_TARGET) $(KERNEL_TARGET)
	@$(MAKE) --no-print-directory report

report:
	@echo "Compiled with: "
	@$(foreach s,$(OPTIONS),printf '%-14s: %-7s\n' $(s) $($(s));)

clean:
	rm -rf $(BUILD_DIR) $(ISO_DIR) $(ISO_FILE) .config.stamp
