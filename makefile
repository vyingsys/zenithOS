# SPDX-License-Identifier: GPL-2.0-only
MAKEFLAGS += -j$(shell nproc)
BUILD_DIR = build
ISO_DIR   = iso

EFI_TARGET    = $(ISO_DIR)/EFI/BOOT/BOOTX64.EFI
KERNEL_TARGET = $(ISO_DIR)/kernel.elf

CC  = gcc
LD  = ld
ASM = nasm

EFI_INCDIR = /usr/include/efi
EFI_LIBDIR = /usr/lib
EFI_ARCH   = x86_64
EFI_CFLAGS = -I$(EFI_INCDIR) -I$(EFI_INCDIR)/$(EFI_ARCH) -I$(EFI_INCDIR)/protocol -Iinclude -I. \
             -fno-stack-protector -fpic -fshort-wchar -mno-red-zone \
             -ffreestanding -Wall -DEFI_FUNCTION_WRAPPER -DGNU_EFI_USE_MS_ABI

EFI_LDFLAGS = -nostdlib -shared -Bsymbolic \
              -L$(EFI_LIBDIR) -T $(EFI_LIBDIR)/elf_$(EFI_ARCH)_efi.lds \
              $(EFI_LIBDIR)/crt0-efi-$(EFI_ARCH).o
EFI_LIBS    = -lefi -lgnuefi

# =-= Bootloader Source Files (EFI) =-=
BOOT_C_SRCS := $(shell find boot -name '*.c')
BOOT_OBJS   := $(patsubst %.c, $(BUILD_DIR)/%.o, $(BOOT_C_SRCS))

# =-= Kernel Source Files =-=
KERNEL_C_SRCS   := $(shell find . -type f -name '*.c' -not -path "./boot/*" -not -path "./build/*" -not -path "./iso/*")
KERNEL_S_SRCS   := $(shell find . -type f -name '*.s' -not -path "./boot/*" -not -path "./build/*" -not -path "./iso/*" 2>/dev/null)
KERNEL_ASM_SRCS := $(shell find . -type f -name '*.asm' -not -path "./boot/*" -not -path "./build/*" -not -path "./iso/*" -not -path "./x64/smp/asm/trampoline.asm")

TRAMPOLINE_BIN = $(BUILD_DIR)/x64/smp/asm/trampoline.bin
TRAMPOLINE_OBJ = $(BUILD_DIR)/x64/smp/asm/trampoline_bin.o

# Removes the initial ./ found by find to correctly map in the build pathss
KERNEL_C_OBJS   := $(patsubst ./%.c, $(BUILD_DIR)/%.o, $(KERNEL_C_SRCS))
KERNEL_S_OBJS   := $(patsubst ./%.s, $(BUILD_DIR)/%.o, $(KERNEL_S_SRCS))
KERNEL_ASM_OBJS := $(patsubst ./%.asm, $(BUILD_DIR)/%.o, $(KERNEL_ASM_SRCS))

KERNEL_OBJS := $(KERNEL_C_OBJS) $(KERNEL_S_OBJS) $(KERNEL_ASM_OBJS) $(TRAMPOLINE_OBJ)

KERNEL_CFLAGS = -ffreestanding -mno-red-zone -fno-stack-protector -fno-pic \
                -Wall -Wextra -Iinclude -I. -Ix64 -g -mcmodel=kernel -mno-sse -mno-sse2 \
                -mno-mmx -mno-sse3 -mno-ssse3 -mno-sse4 -mno-sse4.1 -mno-sse4.2 \
                -mno-avx -mno-avx2 -mgeneral-regs-only -fno-builtin \
				-fno-pie -fno-asynchronous-unwind-tables \
				-fno-strict-aliasing -fno-omit-frame-pointer
KERNEL_LDFLAGS = -nostdlib -T linker.ld -z max-page-size=0x1000 -z norelro

ISO_FILE = boot.iso

# BUILD VARIABLES
CONF ?= build.conf
OPTIONS := FONT HFMT MAX_CPUS FPA_SELFTEST

conf_get  = $(shell sed -n 's/^[[:space:]]*$(1)[[:space:]]*=[[:space:]]*\([^#[:space:]]*\).*/\1/p' $(CONF) 2>/dev/null | tail -n 1)
conf_load = $(if $(2),$(eval $(1) := $(2)))
$(foreach o,$(OPTIONS),$(call conf_load,$(o),$(call conf_get,$(o))))
CONF_KEYS := $(shell sed -n 's/^[[:space:]]*\([^#=[:space:]][^=[:space:]]*\)[[:space:]]*=.*/\1/p' $(CONF) 2>/dev/null)
$(foreach k,$(filter-out $(OPTIONS),$(CONF_KEYS)),$(warning $(CONF): unknown option '$(k)', ignored))

FONT ?= vga
ifeq ($(FONT),vga)
    KERNEL_CFLAGS += -DFONT_SELECTION=0
else ifeq ($(FONT),8x8)
    KERNEL_CFLAGS += -DFONT_SELECTION=1
else
    $(error FONT not valid: $(FONT). Use vga or 8x8)
endif

HFMT ?= A
ifneq ($(filter $(HFMT),A a),)
    KERNEL_CFLAGS += -DSTANDARD_HEX_FMT="'$(HFMT)'"
else
    $(error HFMT not valid: $(HFMT). Use A or a)
endif

MAX_CPUS ?= 16
$(intcmp $(MAX_CPUS),1,$(error MAX_CPUS must be in range 1..24))
$(intcmp $(MAX_CPUS),24,,,$(error MAX_CPUS must be in range 1..24))
KERNEL_CFLAGS += -DMAX_SUPPORTED_CPUS=$(MAX_CPUS)

FPA_SELFTEST ?= false
ifeq ($(FPA_SELFTEST),true)
    KERNEL_CFLAGS += -DFPA_SELFTEST
else ifneq ($(FPA_SELFTEST),false)
    $(error FPA_SELFTEST not valid: $(FPA_SELFTEST). Use true or false)
endif

CONFIG = $(FONT) $(HFMT) $(MAX_CPUS) $(FPA_SELFTEST)

# =-= Compilation Rules =-=
all: $(EFI_TARGET) $(KERNEL_TARGET)

iso: all
	@echo "[XORRISO] $(ISO_FILE)"
	@xorriso -as mkisofs -R -f -e EFI/BOOT/BOOTX64.EFI -no-emul-boot -o $(ISO_FILE) $(ISO_DIR)

flash: all
	@test "$$(lsblk -dno FSTYPE '$(USB)' 2>/dev/null)" = vfat || { echo "Usa: make flash USB=/dev/sdX1 (partizione FAT32)"; exit 1; }
	@dir=$$(mktemp -d) && sudo mount $(USB) $$dir && { sudo cp -r $(ISO_DIR)/. $$dir/; ret=$$?; sudo umount $$dir && rmdir $$dir; exit $$ret; }

qemu: all
	@mkdir -p iso/qemu
	@echo "[QEMU]: Copying EDK2 file from /usr/share/edk2/x64"
	@cp /usr/share/edk2/x64/OVMF_VARS.4m.fd iso/qemu/OVMF_VARS.fd
	@echo "[QEMU]: Preparing files"
	@mkdir -p iso/esp/EFI/BOOT
	@cp iso/EFI/BOOT/BOOTX64.EFI iso/esp/EFI/BOOT/BOOTX64.EFI
	@cp iso/kernel.elf iso/esp/kernel.elf
	@qemu-system-x86_64 \
		-machine q35 \
		-m 4G \
		-drive if=pflash,format=raw,readonly=on,file=/usr/share/edk2/x64/OVMF_CODE.4m.fd \
		-drive if=pflash,format=raw,file=iso/qemu/OVMF_VARS.fd \
		-drive file=fat:rw:iso/esp,format=raw,if=ide \
		-serial stdio

$(EFI_TARGET): $(BUILD_DIR)/boot/main.so
	@mkdir -p $(@D)
	@echo "[OBJCOPY] $@"
	@objcopy -j .text -j .sdata -j .data -j .rodata -j .dynamic -j .dynsym -j .rel \
	         -j .rela -j .reloc \
	         --input-target=elf64-x86-64 \
	         --output-target=efi-app-$(EFI_ARCH) $< $@

$(BUILD_DIR)/boot/main.so: $(BOOT_OBJS)
	@mkdir -p $(@D)
	@echo "[LD]      $@"
	@$(LD) $(EFI_LDFLAGS) $^ -o $@ $(EFI_LIBS)

$(KERNEL_TARGET): $(KERNEL_OBJS)
	@mkdir -p $(@D)
	@echo "[LD]      $@"
	@$(LD) $(KERNEL_LDFLAGS) -o $@ $(KERNEL_OBJS)

# --- Static Pattern Rules ---

$(BOOT_OBJS): $(BUILD_DIR)/%.o: %.c
	@mkdir -p $(@D)
	@echo "[CC EFI]  $<"
	@$(CC) $(EFI_CFLAGS) -c $< -o $@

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

.PHONY: FORCE
.config.stamp: FORCE
	@echo '$(CONFIG)' | cmp -s - $@ || echo '$(CONFIG)' > $@

$(KERNEL_C_OBJS): .config.stamp

KERNEL_CFLAGS += -MMD -MP
EFI_CFLAGS    += -MMD -MP
-include $(KERNEL_C_OBJS:.o=.d) $(BOOT_OBJS:.o=.d)

clean:
	rm -rf $(BUILD_DIR) $(ISO_DIR) $(ISO_FILE) .config.stamp

.PHONY: all iso flash clean