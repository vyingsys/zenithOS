/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <zos/compile/limits.h>
#include <zos/bootInfo.h>
#include <efi/efiTypes.h>
#include <zos/fb.h>
#include <zos/rtc.h>
#include <zos/x64/percpu.h>
#include <zos/x64/smp.h>
#include <zos/int.h>
#include <zos/panic.h>
#include <zos/mm/efi_mmap.h>
#include <zos/string.h>
#include <zos/spinlock_types.h>
#include <zos/memblock.h>
#include <zos/mm/page.h>
#include <zos/mm/buddy.h>
#include <zos/mm/slub.h>
#include <zos/paging/mmio.h>
#include <zos/acpi.h>
#include <zos/lapic.h>
#include <zos/hpet.h>
#include <zos/ioapic.h>

static uint8_t* g_kernel_stack[KERNEL_STACK_SIZE] __attribute__((aligned(16)));
extern void early_page_init(BootInfo* info, BootInfo* vinfo);
extern void epa_destroy_identity(void);
extern void setup_buddy();
extern bool fpa_takeover(BootInfo* info);
static BootInfo g_info;

void kmain(BootInfo* info) {
    fb_init(info);
    clear_screen();
    printf("@s[zOS]: Booting...");
    printf("\n@s[zOS]: Reported Kernel Data:\n [PhysBase]: %x\n [Size]: %x", info->KernelPhysBase, info->KernelSize);

    percpu_t* bsp = smp_get_percpu(0);
    bsp->self = bsp;
    bsp->cpu_id = 0;
    bsp->kernel_rsp = (uint64_t)(g_kernel_stack + KERNEL_STACK_SIZE) & ~0xFULL;

    interrupts_init(bsp);
    setup_memblock(info);
    early_page_init(info, &g_info);
    info = &g_info;
    metadata_init(info);
    setup_buddy();
    epa_destroy_identity();
    if(slub_init_global() < 0) {
        printf("\n@f[SLUB]: Could not init!");
        panic("slub: init failure");
    }
    if(!fpa_takeover(info)) {
        printf("\n@f[FPA]: Could not init!");
        panic("fpa: init failure");
    }
    int err = acpi_init(info->RsdpAddress);
    if(err != 0) {
        printf("\n@f[ACPI]: Fail");
    } else printf("\n@s[ACPI]: Ok");
    if(!lapic_init()) {
        printf("\n@f[LAPIC]: Could not init!");
        panic("lapic: init failure");
    }
    lapic_local_init();
    if(!hpet_init()) {
        printf("\n@f[HPET]: Could not init!");
    }
    lapic_timer_calibrate();
    lapic_timer_start(1000);
    if(!ioapic_init()) {
        printf("\n@f[IOAPIC]: Could not inti!");
        panic("ioapic: init failure");
    }
    printf("\n@iGoing into hlt");
    while(1) __asm__ volatile("hlt");
}

void krnl_stack_change(BootInfo* info) {
    uint64_t new_rsp = (uint64_t)(g_kernel_stack + KERNEL_STACK_SIZE);
    new_rsp &= ~0xFULL;

    __asm__ volatile(
        "mov %0, %%rsp\n"
        "xor %%rbp, %%rbp\n"
        "call kmain\n"
        :
        : "r"(new_rsp), "D"(info)
        : "memory"
    );

    __builtin_unreachable();
}