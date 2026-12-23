/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <zos/compile/limits.h>
#include <zos/x64/percpu.h>
#include <zos/fb.h>
#include <zos/paging/mmio.h>
#include <zos/sys/error.h>
#include <zos/string.h>
#include "../sys/msr.h"
#include <zos/acpi.h>
#include <zos/lapic.h>
#include <zos/mm/buddy.h>
#include <zos/tsc.h>
#include <zos/int.h>
#include "../paging/fpa/core.h"
#include <zos/paging/pat.h>
#include <zos/x64/smp.h>
#ifdef IPI_TEST
    #include <zos/ipi.h>
#endif

uint32_t nr_cpu_ids = 1;

static percpu_t bsp_cpu = {};
static percpu_t* ap_cpus = NULL;
percpu_t* smp_get_percpu(uint32_t id) {
    if(id == 0) return &bsp_cpu;
    if(id >= nr_cpu_ids || __atomic_load_n(&ap_cpus, __ATOMIC_ACQUIRE) == NULL) return NULL;
    return &ap_cpus[id - 1];
}

static void smp_percpu_init(void) {
    if(nr_cpu_ids == 1) return;
    uint64_t size = (nr_cpu_ids - 1) * sizeof(percpu_t);
    uint8_t order = 0;
    while((uint64_t)(PAGE_SIZE << order) < size) {
        order++;
    }
    void* arr = buddy_alloc(order, ZONE_NORMAL);
    if(arr == NULL) {
        printf("\n@w[SMP]: Could not allocate percpu array");
        nr_cpu_ids = 1;
        return;
    }
    memset(arr, 0, size);
    __atomic_store_n(&ap_cpus, arr, __ATOMIC_RELEASE);
    return;
}

void smp_setup(void) {
    smp_percpu_init();
    for(uint32_t id = 1; id < nr_cpu_ids; id++) {
        if(interrupts_prepare_ap(smp_get_percpu(id)) != 0) {
            printf("\n@w[SMP]: Could not prepare AP at id %u", id);
            nr_cpu_ids = id;
            return;
        }
    }
}

typedef struct {
    uint64_t cr3;
    uint64_t cr0;
    uint64_t cr4;
    uint64_t efer;
    uint64_t stack;
    uint64_t percpu;
    uint64_t entry;
    uint64_t status;
} trampoline_mailbox_t;

void ap_main(uint64_t percpu) {
    percpu_t* cpu = (percpu_t*)percpu;
    interrupts_init_ap(cpu);
    lapic_local_init();
    lapic_timer_local_start(1000);
    __atomic_store_n(&cpu->online, 1, __ATOMIC_RELEASE);
    printf("@s [%u]", cpu->cpu_id);
    #ifdef IPI_TEST
        while(1) {
            ipi_test_ap_poll(cpu);
            __asm__ volatile("sti; hlt");
        }
    #else
        while(1) __asm__ volatile("sti; hlt");
    #endif
}

int smp_init(void) {
    printf("\n@s[SMP]: Starting!");
    page_attribute_t attr = {};
    attr.read = true;
    attr.write = true;
    attr.exec = true;
    attr.cache = CACHE_WB;
    int ret = pt_map(get_fpa_root(), 0x8000, 0x8000, 0x1000, &attr);
    if(ret != 0) {
        printf("\n@f[SMP]: Could not map!");
        return -ENOMEM;
    }
    void* virt = (void*)0x8000;
    extern uint8_t _trampoline_bin_start[];
    extern uint8_t _trampoline_bin_end[];
    memcpy(virt, _trampoline_bin_start, _trampoline_bin_end - _trampoline_bin_start);
    size_t trampoline_size = _trampoline_bin_end - _trampoline_bin_start;
    trampoline_mailbox_t* mailbox = (trampoline_mailbox_t*)(virt + trampoline_size - sizeof(trampoline_mailbox_t));
    printf("\n@i  -> [INFO]@t: Preparing general mailbox...");
    uint64_t cr0, cr3, cr4;
    __asm__ volatile("mov %%cr0, %0" : "=r"(cr0));
    __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    mailbox->cr3 = cr3;
    mailbox->cr0 = cr0;
    mailbox->cr4 = cr4;
    uint64_t efer = rdmsr(MSR_IA32_EFER);
    mailbox->efer = efer;
    extern void ap_main(uint64_t percpu);
    mailbox->entry = (uint64_t)ap_main;

    percpu_t* self = smp_get_percpu(0);
    uint32_t self_id = lapic_get_id();
    self->apic_id = self_id;
    const acpi_madt_info_t* madt = acpi_get_madt_info();
    if(madt == NULL) return -ENOENT;
    uint16_t cpu_id = 1;
    printf("\n@i  -> [INFO]@t: Booting APs...");
    for(uint32_t i = 0; i < madt->cpu_count; i++) {
        const acpi_cpu_t* madt_cpu = &madt->cpus[i];
        if(!madt_cpu->enabled) continue;
        if(cpu_id >= nr_cpu_ids) break;
        if(madt_cpu->apic_id == self_id) continue;
        percpu_t* cpu = smp_get_percpu(cpu_id);
        cpu->self = cpu;
        cpu->cpu_id = cpu_id;
        cpu->apic_id = madt_cpu->apic_id;
        void* stack = buddy_alloc(4, ZONE_NORMAL);
        if(stack == NULL) {
            printf("\n@f[SMP]: Could not allocate stack for CPU %u", cpu_id);
            return -ENOMEM;
        }
        memset(stack, 0, 64 * 1024);
        uint64_t stack_top = (uint64_t)stack + 64 * 1024;
        cpu->kernel_rsp = stack_top;
        cpu->user_rsp_stack = 0;
        mailbox->stack = cpu->kernel_rsp;
        mailbox->percpu = (uint64_t)cpu;
        mailbox->status = 0;
        __asm__ volatile("sfence" ::: "memory");
        lapic_send_ipi(IPI_TARGET_ONE, madt_cpu->apic_id, IPI_MODE_INIT, 0);
        sleep_ms(10);
        lapic_send_ipi(IPI_TARGET_ONE, madt_cpu->apic_id, IPI_MODE_STARTUP, 0x08);
        sleep_ms(1);
        if(__atomic_load_n(&cpu->online, __ATOMIC_ACQUIRE) != 1) lapic_send_ipi(IPI_TARGET_ONE, madt_cpu->apic_id, IPI_MODE_STARTUP, 0x08);
        uint64_t deadline = timeout_ms(30);
        while(rdtsc() < deadline) {
            if(__atomic_load_n(&cpu->online, __ATOMIC_ACQUIRE) == 1) break;
            __asm__ volatile("pause");
        }
        if(__atomic_load_n(&cpu->online, __ATOMIC_ACQUIRE) != 1) printf("@f [%u]", cpu_id);
        cpu_id++;
    }
    return 0;
}
