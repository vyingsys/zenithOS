# SPDX-License-Identifier: GPL-2.0-only
EFI_TARGET    = $(ISO_DIR)/EFI/BOOT/BOOTX64.EFI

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

BOOT_C_SRCS := $(shell find boot -name '*.c')
BOOT_OBJS   := $(patsubst %.c, $(BUILD_DIR)/%.o, $(BOOT_C_SRCS))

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

$(BOOT_OBJS): $(BUILD_DIR)/%.o: %.c
	@mkdir -p $(@D)
	@echo "[CC EFI]  $<"
	@$(CC) $(EFI_CFLAGS) -c $< -o $@

EFI_CFLAGS += -MMD -MP
-include $(BOOT_OBJS:.o=.d)
