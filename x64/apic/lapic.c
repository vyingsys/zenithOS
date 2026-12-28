/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <x64/sys/msr.h>
#include <zos/fb.h>
#include <zos/acpi.h>
#include <zos/lapic.h>
#include <zos/paging/mmio.h>
#include <zos/compile/limits.h>
#include <zos/hpet.h>
#include <zos/irq.h>
#include <zos/sys/error.h>
#include <zos/x64/percpu.h>
#include <zos/panic.h>
#include <zos/compile/initcall.h>
#include <zos/x64/cpuid.h>
#include <zos/x64/vectors.h>
#include <zos/spinlock.h>

#define APIC_BASE_X2APIC (1ULL << 10)
#define APIC_BASE_ADDR_MASK 0x000FFFFFFFFFF000ULL

#define LAPIC_REG_ID 0x020
#define LAPIC_REG_VERSION 0x030
#define LAPIC_TPR 0x080
#define LAPIC_REG_EOI   0x0B0
#define LAPIC_SVR 0x0F0
#define LAPIC_SVR_ENABLE (1U << 8)

#define LAPIC_LVT_TIMER 0x320
#define LAPIC_LVT_THERMAL 0x330
#define LAPIC_LVT_PERFORMANCE 0x340

#define LAPIC_LVT_LINT0 0x350
#define LAPIC_LVT_LINT1 0x360
#define LAPIC_LVT_NMI (4U << 8)
#define LAPIC_LVT_ACTIVE_LOW (1U << 13)

#define LAPIC_LVT_ERROR 0x370
#define LAPIC_LVT_MASKED (1U << 16)

#define X2APIC_MSR_BASE 0x800

#define APIC_BASE_ENABLE (1ULL << 11)

#define LAPIC_TIMER_INITIAL   0x380
#define LAPIC_TIMER_CURRENT   0x390
#define LAPIC_TIMER_DIVIDE    0x3E0
#define LAPIC_TIMER_DIV_16    0x3

#define LAPIC_TIMER_PERIODIC   (1U << 17)

#define LAPIC_ICR_LOW 0x300
#define LAPIC_ICR_HIGH 0x310
#define LAPIC_ICR_PENDING (1U << 12)

typedef enum { LAPIC_XAPIC, LAPIC_X2APIC } lapic_mode_t;
static lapic_mode_t lapic_mode;
static volatile uint32_t* lapic_base;
static uint32_t lapic_ticks_per_ms;

static uint32_t lapic_read(uint32_t reg) {
    if(lapic_mode == LAPIC_XAPIC) {
        return lapic_base[reg / 4];
    } else return rdmsr(X2APIC_MSR_BASE + (reg >> 4));
}

static void lapic_write(uint32_t reg, uint32_t val) {
    if(lapic_mode == LAPIC_XAPIC) {
        lapic_base[reg / 4] = val;
    } else wrmsr(X2APIC_MSR_BASE + (reg >> 4), val);
}

static void lapic_setup_nmi(void) {
    const acpi_madt_info_t* madt = acpi_get_madt_info();
    if(madt == NULL) return;
    uint32_t local_id = lapic_get_id();
    uint32_t my_uid = ACPI_UID_ALL;
    for(uint32_t i = 0; i < madt->cpu_count; i++) {
        if(madt->cpus[i].apic_id == local_id) {
            my_uid = madt->cpus[i].uid;
        }
    }
    for(uint32_t j = 0; j < madt->nmi_count; j++) {
        if(madt->nmis[j].uid == my_uid || madt->nmis[j].uid == ACPI_UID_ALL) {
            uint32_t reg;
            switch(madt->nmis[j].lint) {
                case 0: {
                    reg = LAPIC_LVT_LINT0;
                    break;
                }
                case 1: {
                    reg = LAPIC_LVT_LINT1;
                    break;
                }
                default: {
                    continue;
                }
            }
            uint32_t val = LAPIC_LVT_NMI;
            if((madt->nmis[j].flags & 3) == 3) {
                val |= LAPIC_LVT_ACTIVE_LOW;
            }
            lapic_write(reg, val);
        }
    }
}

uint32_t lapic_get_id(void) {
    if(lapic_mode == LAPIC_XAPIC) {
        return lapic_read(LAPIC_REG_ID) >> 24; 
    } else return lapic_read(LAPIC_REG_ID);
}

void lapic_eoi(void) {
    lapic_write(LAPIC_REG_EOI, 0);
}

#ifdef IPI_TEST
    uint8_t lapic_fault_budget[MAX_SUPPORTED_CPUS];   /* each entry written only by its own CPU */
#endif

int lapic_send_ipi(ipi_target_t target, uint32_t apic_id, ipi_mode_t mode, uint8_t vector) {
    #ifdef IPI_TEST
        if(target == IPI_TARGET_ONE && mode == IPI_MODE_FIXED) {
            uint8_t* b = &lapic_fault_budget[get_percpu()->cpu_id];
            uint8_t v = __atomic_load_n(b, __ATOMIC_RELAXED);
            while(v != 0) {
                if(__atomic_compare_exchange_n(b, &v, (uint8_t)(v - 1), false, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
                    return -EIO;
                }
            }
        }
    #endif
    if(target == IPI_TARGET_ONE) {
        if(lapic_mode == LAPIC_XAPIC) {
            if(apic_id >= 0xFF) return -EINVAL;
        } else {
            if(apic_id == 0xFFFFFFFF) return -EINVAL;
        }
    }
    if(mode == IPI_MODE_FIXED) {
        if(!vec_is_fixed(vector)) return -EINVAL;
    }
    uint8_t delivery_mode = 0;
    switch(mode) {
        case IPI_MODE_FIXED: {
            delivery_mode = 0b000;
            break;
        }
        case IPI_MODE_NMI: {
            delivery_mode = 0b100;
            break;
        }
        case IPI_MODE_INIT: {
            delivery_mode = 0b101;
            break;
        }
        case IPI_MODE_STARTUP: {
            delivery_mode = 0b110;
            break;
        }
        default: {
            return -EINVAL;
        }
    }
    uint8_t shorthand = 0;
    switch(target) {
        case IPI_TARGET_ONE: {
            shorthand = 0b00;
            break;
        }
        case IPI_TARGET_ALL_BUT_SELF: {
            shorthand = 0b11;
            break;
        }
        default: {
            return -EINVAL;
        }
    }
    uint32_t cmd = 0;
    cmd = vector | (delivery_mode << 8) | (1U << 14) | (shorthand << 18);
    if(lapic_mode == LAPIC_XAPIC) {
        uint64_t rflags = irqsave();
        uint32_t it = 0;
        while(lapic_read(LAPIC_ICR_LOW) & LAPIC_ICR_PENDING) {
            if(++it >= 0xFFFFF) {
                irqrestore(rflags);
                return -ETIMEDOUT;
            }
            __asm__ volatile("pause");
        }
        lapic_write(LAPIC_ICR_HIGH, (target == IPI_TARGET_ALL_BUT_SELF) ? 0 : (apic_id << 24));
        lapic_write(LAPIC_ICR_LOW, cmd);
        irqrestore(rflags);
    } else {
        __asm__ volatile("mfence; lfence" ::: "memory");
        wrmsr(X2APIC_MSR_BASE + (LAPIC_ICR_LOW >> 4), ((uint64_t)apic_id << 32) | cmd);
    }
    return 0;
}

static void lapic_timer_calibrate(void) {
    lapic_write(LAPIC_TIMER_DIVIDE, LAPIC_TIMER_DIV_16);
    lapic_write(LAPIC_LVT_TIMER, lapic_read(LAPIC_LVT_TIMER) | LAPIC_LVT_MASKED);
    lapic_write(LAPIC_TIMER_INITIAL, 0xFFFFFFFF);
    hpet_wait_us(10000);
    uint32_t elapsed = 0xFFFFFFFF - lapic_read(LAPIC_TIMER_CURRENT);
    lapic_write(LAPIC_TIMER_INITIAL, 0);
    lapic_ticks_per_ms = elapsed / 10;
    printf("\n@s[LAPIC]: Calibrated using 10000 microseconds -> %u ticks per ms", lapic_ticks_per_ms);
}

static void lapic_timer_handler(struct interrupt_frame* frame, void* ctx) {
    (void)frame; (void)ctx;
    __atomic_fetch_add(&get_percpu()->ticks, 1, __ATOMIC_RELAXED);
}
static const irq_desc_t timer_desc = {
    .fn = lapic_timer_handler,
    .ctx = NULL,
    .name = "lapic-timer"
};

static void lapic_timer_register(void) {
    int ret = irq_register(VEC_LAPIC_TIMER, &timer_desc);
    if(ret != 0) {
        panic("lapic: could not install timer handler");
    }
}

void lapic_timer_local_start(uint32_t hz) {
    if(hz == 0) panic("lapic: called timer with hz 0");
    uint64_t count = (uint64_t)lapic_ticks_per_ms * 1000 / hz;
    if(count == 0) panic("lapic: timer is not calibrated");
    lapic_write(LAPIC_TIMER_DIVIDE, LAPIC_TIMER_DIV_16);
    lapic_write(LAPIC_LVT_TIMER, VEC_LAPIC_TIMER | LAPIC_TIMER_PERIODIC);
    lapic_write(LAPIC_TIMER_INITIAL, count);
}

static bool lapic_init(void) {
    const cpu_features_t* features = cpu_features();
    if(!features->xapic) return false;
    bool x2apic_cap = features->x2apic;
    uint64_t apic_base = rdmsr(MSR_IA32_APIC_BASE);
    if(x2apic_cap || (apic_base & APIC_BASE_X2APIC)) {
        lapic_mode = LAPIC_X2APIC;
    } else {
        lapic_mode = LAPIC_XAPIC;
    }
    if(lapic_mode == LAPIC_XAPIC) {
        uint64_t phys = apic_base & APIC_BASE_ADDR_MASK;
        lapic_base = ioremap(phys, PAGE_SIZE);
        if(lapic_base == NULL) return false;
    }
    printf("\n@s[LAPIC]: Chose %s Mode", (lapic_mode == LAPIC_XAPIC) ? "xAPIC" : "x2APIC");
    return true;
}

void lapic_local_init(void) {
    uint64_t apic_base = rdmsr(MSR_IA32_APIC_BASE);
    apic_base |= APIC_BASE_ENABLE;
    wrmsr(MSR_IA32_APIC_BASE, apic_base);
    if(lapic_mode == LAPIC_X2APIC) {
        apic_base |= APIC_BASE_X2APIC;
        wrmsr(MSR_IA32_APIC_BASE, apic_base);
    }
    uint8_t max_lvt = (lapic_read(LAPIC_REG_VERSION) >> 16) & 0xFF;
    lapic_write(LAPIC_TPR, 0);
    lapic_write(LAPIC_LVT_TIMER, lapic_read(LAPIC_LVT_TIMER) | LAPIC_LVT_MASKED);
    lapic_write(LAPIC_LVT_LINT0, lapic_read(LAPIC_LVT_LINT0) | LAPIC_LVT_MASKED);
    lapic_write(LAPIC_LVT_LINT1, lapic_read(LAPIC_LVT_LINT1) | LAPIC_LVT_MASKED);
    if(max_lvt >= 4) {
        lapic_write(LAPIC_LVT_PERFORMANCE, lapic_read(LAPIC_LVT_PERFORMANCE) | LAPIC_LVT_MASKED);
    }
    if(max_lvt >= 5) {
        lapic_write(LAPIC_LVT_THERMAL, lapic_read(LAPIC_LVT_THERMAL) | LAPIC_LVT_MASKED);
    }
    lapic_write(LAPIC_LVT_ERROR, lapic_read(LAPIC_LVT_ERROR) | LAPIC_LVT_MASKED);
    lapic_write(LAPIC_SVR, (lapic_read(LAPIC_SVR) & ~0xFFU) | LAPIC_SVR_ENABLE | VEC_SPURIOUS);
    lapic_setup_nmi();
}

static int lapic_start(void) {
    if(!lapic_init()) return -EIO;
    lapic_local_init();
    return 0;
}
postcore_initcall(lapic_start);

static int lapic_timer_setup(void) {
    if(!hpet_available()) return -EIO;
    lapic_timer_calibrate();
    lapic_timer_register();
    lapic_timer_local_start(1000);
    __asm__ volatile("sti");
    return 0;
}
arch_initcall(lapic_timer_setup);

void sleep_ms(uint32_t ms) {
    percpu_t* cpu = get_percpu();
    uint64_t target = cpu->ticks + ms;
    while(cpu->ticks < target) {
        __asm__ volatile("sti; hlt");
    }
}
