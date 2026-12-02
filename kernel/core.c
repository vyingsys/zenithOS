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
#include <zos/ioapic.h>
#include <zos/mm/init.h>

static uint8_t* g_kernel_stack[KERNEL_STACK_SIZE] __attribute__((aligned(16)));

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
    if(!mm_init(info, boot_info_slot())) panic("mm: init failure");
    int err = acpi_init(boot_info()->RsdpAddress);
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
        printf("\n@f[IOAPIC]: Could not init!");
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