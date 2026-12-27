# SPDX-License-Identifier: GPL-2.0-only
KERNEL_TARGET = $(ISO_DIR)/kernel.elf

KERNEL_C_SRCS   := $(shell find . -type f -name '*.c' -not -path "./boot/*" -not -path "./build/*" -not -path "./iso/*")
KERNEL_S_SRCS   := $(shell find . -type f -name '*.s' -not -path "./boot/*" -not -path "./build/*" -not -path "./iso/*" 2>/dev/null)
KERNEL_ASM_SRCS := $(shell find . -type f -name '*.asm' -not -path "./boot/*" -not -path "./build/*" -not -path "./iso/*" -not -path "./x64/smp/asm/trampoline.asm")

TRAMPOLINE_BIN = $(BUILD_DIR)/x64/smp/asm/trampoline.bin
TRAMPOLINE_OBJ = $(BUILD_DIR)/x64/smp/asm/trampoline_bin.o

KERNEL_C_OBJS   := $(patsubst ./%.c, $(BUILD_DIR)/%.o, $(KERNEL_C_SRCS))
KERNEL_S_OBJS   := $(patsubst ./%.s, $(BUILD_DIR)/%.o, $(KERNEL_S_SRCS))
KERNEL_ASM_OBJS := $(patsubst ./%.asm, $(BUILD_DIR)/%.o, $(KERNEL_ASM_SRCS))

KERNEL_OBJS := $(KERNEL_C_OBJS) $(KERNEL_S_OBJS) $(KERNEL_ASM_OBJS) $(TRAMPOLINE_OBJ)

KERNEL_CFLAGS = -ffreestanding -mno-red-zone -fno-stack-protector -fno-pic \
                -Wall -Wextra -Iinclude -I. -Ix64 -g -mcmodel=kernel -mno-sse -mno-sse2 \
                -mno-mmx -mno-sse3 -mno-ssse3 -mno-sse4 -mno-sse4.1 -mno-sse4.2 \
                -mno-avx -mno-avx2 -mgeneral-regs-only -fno-builtin \
				-fno-pie -fno-asynchronous-unwind-tables \
				-fno-strict-aliasing -fno-omit-frame-pointer \
				-fstack-clash-protection -Wframe-larger-than=2048\
				$(CONFIG_CFLAGS)
KERNEL_LDFLAGS = -nostdlib -T linker.ld -z max-page-size=0x1000 -z norelro --orphan-handling=warn

$(KERNEL_TARGET): $(KERNEL_OBJS)
	@mkdir -p $(@D)
	@echo "[LD]      $@"
	@$(LD) $(KERNEL_LDFLAGS) -o $@ $(KERNEL_OBJS)

$(KERNEL_C_OBJS): $(BUILD_DIR)/%.o: %.c
	@mkdir -p $(@D)
	@echo "[CC KRN]  $<"
	@$(CC) $(KERNEL_CFLAGS) -c $< -o $@

$(KERNEL_S_OBJS): $(BUILD_DIR)/%.o: %.s
	@mkdir -p $(@D)
	@echo "[ASM KRN] $<"
	@$(ASM) -f elf64 $< -o $@

$(KERNEL_ASM_OBJS): $(BUILD_DIR)/%.o: %.asm
	@mkdir -p $(@D)
	@echo "[NASM KRN] $<"
	@$(ASM) -f elf64 $< -o $@

$(TRAMPOLINE_BIN): x64/smp/asm/trampoline.asm
	@mkdir -p $(@D)
	@echo "[NASM TR] $<"
	@$(ASM) -f bin $< -o $@

$(TRAMPOLINE_OBJ): $(TRAMPOLINE_BIN)
	@mkdir -p $(@D)
	@echo "[OBJCOPY] $<"
	@objcopy -I binary -O elf64-x86-64 -B i386:x86-64 $< $@ \
	         --redefine-sym _binary_build_x64_smp_asm_trampoline_bin_start=_trampoline_bin_start \
	         --redefine-sym _binary_build_x64_smp_asm_trampoline_bin_end=_trampoline_bin_end \
	         --redefine-sym _binary_build_x64_smp_asm_trampoline_bin_size=_trampoline_bin_size

$(KERNEL_C_OBJS): .config.stamp

KERNEL_CFLAGS += -MMD -MP

-include $(KERNEL_C_OBJS:.o=.d)
