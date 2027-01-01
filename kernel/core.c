/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <zos/compile/limits.h>
#include <zos/bootInfo.h>
#include <zos/fb.h>
#include <zos/rtc.h>
#include <zos/x64/percpu.h>
#include <zos/x64/smp.h>
#include <zos/int.h>
#include <zos/panic.h>
#include <zos/string.h>
#include <zos/spinlock_types.h>
#include <zos/paging/mmio.h>
#include <zos/acpi.h>
#include <zos/lapic.h>
#include <zos/hpet.h>
#include <zos/tsc.h>
#include <zos/ioapic.h>
#include <zos/mm/init.h>
#include <zos/compile/initcall.h>
#ifdef BUDDY_STRESS_TEST
    #include <zos/mm/buddy.h>
#endif
#ifdef SLUB_STRESS_TEST
    #include <zos/mm/slub.h>
#endif

static uint8_t g_kernel_stack[KERNEL_STACK_SIZE] __attribute__((aligned(16)));

void kmain(BootInfo* info) {
    fb_init(info);
    clear_screen();
    percpu_t* bsp = smp_get_percpu(0);
    bsp->self = bsp;
    bsp->cpu_id = 0;
    bsp->kernel_rsp = (uint64_t)(g_kernel_stack + KERNEL_STACK_SIZE) & ~0xFULL;
    cpu_set_online(bsp);
    
    interrupts_init(bsp);
    printf("@s[zOS]: Booting...");
    printf("\n@s[zOS]: Reported Kernel Data:\n [PhysBase]: %x\n [Size]: %x", info->KernelPhysBase, info->KernelSize);

    early_mm_init(info, boot_info_slot());
    early_acpi_parse(boot_info()->RsdpAddress);
    if(!mm_init(boot_info())) panic("mm: init failure");
    acpi_init(boot_info()->RsdpAddress);
    if(hpet_init() < 0) panic("hpet: missing hpet");
    calibrate_tsc();
    smp_setup();
    do_initcalls();
    if(smp_init(boot_info()) < 0) panic("smp: init failure");
    #ifdef BUDDY_STRESS_TEST
        buddy_smp_test();
    #endif
    #ifdef SLUB_STRESS_TEST
        slub_smp_test();
    #endif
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
