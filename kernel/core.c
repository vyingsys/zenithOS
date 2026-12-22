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
#include <zos/compile/initcall.h>
#ifdef IPI_TEST
    #include <zos/ipi.h>
#endif

static uint8_t g_kernel_stack[KERNEL_STACK_SIZE] __attribute__((aligned(16)));

void kmain(BootInfo* info) {
    fb_init(info);
    clear_screen();
    printf("@s[zOS]: Booting...");
    printf("\n@s[zOS]: Reported Kernel Data:\n [PhysBase]: %x\n [Size]: %x", info->KernelPhysBase, info->KernelSize);

    percpu_t* bsp = smp_get_percpu(0);
    bsp->self = bsp;
    bsp->cpu_id = 0;
    bsp->kernel_rsp = (uint64_t)(g_kernel_stack + KERNEL_STACK_SIZE) & ~0xFULL;
    __atomic_store_n(&bsp->online, 1, __ATOMIC_RELEASE);
    
    interrupts_init(bsp);
    early_mm_init(info, boot_info_slot());
    int n = early_parse_cpu_nr(boot_info()->RsdpAddress);
    if(n <= 0) {
        printf("\n@f[ACPI]: Early ACPI Parse failed! Fallback to 1 CPU");
        n = 1;
    } else if(n > MAX_SUPPORTED_CPUS) {
        printf("\n@w[ACPI]: Found %d, but kernel was compiled to support %u - Capping!", n, MAX_SUPPORTED_CPUS);
        n = MAX_SUPPORTED_CPUS;
    }
    nr_cpu_ids = n;
    printf("\n@s[ACPI]: Early scan: %d CPU(s)", n);
    if(!mm_init(boot_info())) panic("mm: init failure");
    smp_percpu_init();
    do_initcalls();
    extern int smp_init(void);
    smp_init();
    #ifdef IPI_TEST
        ipi_selftest();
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
