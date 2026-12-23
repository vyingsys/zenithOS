# SPDX-License-Identifier: GPL-2.0-only
ISO_FILE = boot.iso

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
		-cpu max,phys-bits=39 \
		-smp 4 \
		-machine q35 \
		-m 4G \
		-drive if=pflash,format=raw,readonly=on,file=/usr/share/edk2/x64/OVMF_CODE.4m.fd \
		-drive if=pflash,format=raw,file=iso/qemu/OVMF_VARS.fd \
		-drive file=fat:rw:iso/esp,format=raw,if=ide \
		-serial stdio

.PHONY: iso flash
