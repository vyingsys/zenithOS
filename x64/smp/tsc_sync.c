#include <zos/ipi.h>
#include <zos/x64/percpu.h>
#include <zos/x64/cpuid.h>
#include <zos/x64/msr.h>
#include <zos/cpumask.h>
#include <zos/spinlock.h>
#include <zos/fb.h>
#include <zos/panic.h>
#include <zos/tsc.h>
#include <stdint.h>

static uint8_t question = 0;

#define AP_READY (1U << 0)
#define BSP_QUESTION (1U << 1)
#define AP_ANSWER (1U << 2)

static uint64_t t0 = 0;
static uint64_t t_ap = 0;
static uint64_t t1 = 0;

typedef struct {
    int64_t best_off;
    uint64_t best_uncert;
} tsc_info_t;

static void tsc_sync_fix(void* info) {
    tsc_info_t* tsc = (tsc_info_t*)info;
    int64_t adjust = rdmsr(MSR_IA32_TSC_ADJUST);
    adjust -= tsc->best_off;
    wrmsr(MSR_IA32_TSC_ADJUST, adjust);
}

static void tsc_sync_worker(void* arg) {
    (void)arg;
    __atomic_fetch_or(&question, AP_READY, __ATOMIC_RELEASE);
    uint64_t deadline = timeout_ms(5000);
    while(!(__atomic_load_n(&question, __ATOMIC_ACQUIRE) & BSP_QUESTION)) {
        if(rdtsc() > deadline) {
            panic("tsc: bsp hang on question");
        }
    }
    t_ap = rdtsc();
    __atomic_fetch_or(&question, AP_ANSWER, __ATOMIC_RELEASE);
}

static tsc_info_t tsc_sync_measure(uint32_t cpu) {
    tsc_info_t info = { .best_uncert = UINT64_MAX };
    for(uint32_t i = 0; i < 1000; i++) {
        csd_t csd = {0};
        if(ipi_call_async(cpu, &csd, tsc_sync_worker, NULL) < 0) {
            continue;
        }
        uint64_t deadline = timeout_ms(5000);
        while(!(__atomic_load_n(&question, __ATOMIC_ACQUIRE) & AP_READY)) {
            if(rdtsc() > deadline) {
                panic("tsc: ap hang on ready");
            }
        }
        uint64_t rflags = irqsave();
        t0 = rdtsc();
        __atomic_fetch_or(&question, BSP_QUESTION, __ATOMIC_RELEASE);
        deadline = timeout_ms(5000);
        while(!(__atomic_load_n(&question, __ATOMIC_ACQUIRE) & AP_ANSWER)) {
            if(rdtsc() > deadline) {
                panic("tsc: ap hang on answer");
            }
        }
        t1 = rdtsc();
        irqrestore(rflags);
        int64_t off = t_ap - (t0 + t1) / 2;
        uint64_t uncert = (t1 - t0) / 2;
        if(info.best_uncert > uncert) {
            info.best_off = off;
            info.best_uncert = uncert;
        }
        __atomic_store_n(&question, 0, __ATOMIC_RELEASE);
    }
    if(info.best_uncert == UINT64_MAX) panic("tsc: could not measure TSC drift: no valid measure!");
    return info;
}

void tsc_sync_check(void) {
    int cpu;
    for_each_cpu(cpu, &cpu_online_mask) {
        if(get_percpu()->cpu_id == (uint32_t)cpu) continue;
        tsc_info_t info = tsc_sync_measure((uint32_t)cpu);
        #ifdef TSC_LOG
            printf("\n@i[TSC]:@t [%u] Uncert: %x | Off: %d", cpu, info.best_uncert, info.best_off);
        #endif
        if(__builtin_llabs(info.best_off) > info.best_uncert) {
            const cpu_features_t* features = cpu_features();
            if(!features->tsc_adjust) {
                panic("cpu: missing TSC_ADJUST cpu capability");
            }
            if(ipi_call((uint32_t)cpu, tsc_sync_fix, &info) < 0) {
                panic("tsc: could not send sync ipi");
            }
            info = tsc_sync_measure((uint32_t)cpu);
            printf("\n@w[TSC]:@t After sync: [%u] Uncert: %x | Off: %d", cpu, info.best_uncert, info.best_off);
            if(__builtin_llabs(info.best_off) > info.best_uncert) {
                panic("tsc: could not adjust tsc");
            }
        }
    }
}
