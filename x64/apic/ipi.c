/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdint.h>
#include <zos/lapic.h>
#include <zos/irq.h>
#include <zos/x64/percpu.h>
#include <zos/x64/smp.h>
#include <zos/x64/vectors.h>
#include <zos/sys/bug.h>
#include <zos/sys/error.h>
#include <zos/compile/initcall.h>
#include <zos/fb.h>
#include <zos/panic.h>
#include <zos/spinlock.h>
#include <zos/tsc.h>
#include <zos/ipi.h>
#include <zos/mm/buddy.h>
#include <zos/compile/limits.h>
#include <zos/string.h>

#define CSD_SYNC (1ULL << 1)

typedef struct ipi_queue {
    csd_t* head;
    #ifdef IPI_TEST
        uint64_t irq_runs;
        uint64_t empty_runs;
        uint64_t batch_total;
        uint64_t batch_max;
        uint64_t ipis_sent;
    #endif
} __attribute__((aligned(64))) ipi_queue_t;
_Static_assert(sizeof(ipi_queue_t) == 64, "ipi_queue_t is not of size 64 bytes");

static ipi_queue_t* queues;

typedef struct cfd {
    csd_t* csd;
    cpumask_t cpumask;
    cpumask_t cpumask_ipi;
} __attribute__((aligned(64))) cfd_t;

static cfd_t* cfd;

static bool csd_trylock(csd_t* csd) {
    uint64_t old = __atomic_fetch_or(&csd->flags, CSD_BUSY, __ATOMIC_ACQUIRE);
    return !(old & CSD_BUSY);
}

static void csd_unlock(csd_t* csd) {
    __atomic_fetch_and(&csd->flags, ~CSD_BUSY, __ATOMIC_RELEASE);
}

static void csd_wait(csd_t* csd, uint32_t dest_id) {
    uint64_t deadline = timeout_ms(5000);
    while(__atomic_load_n(&csd->flags, __ATOMIC_ACQUIRE) & CSD_BUSY) {
        if(rdtsc() >= deadline) {
            printf("\n@f[IPI]: IPI completion timeout - %u -> %u\n Flags: %x", get_percpu()->cpu_id, dest_id, csd->flags);
            panic("ipi: csd wait for too long");
        }
        __builtin_ia32_pause();
    }
}

static void csd_lock(csd_t* csd, uint32_t dest_id) {
    csd_wait(csd, dest_id);
    bool locked = csd_trylock(csd);
    BUG_ON(!locked);
}

static bool ipi_push(percpu_t* dest, csd_t* csd) {
    csd_t* head = __atomic_load_n(&dest->ipi_queue->head, __ATOMIC_ACQUIRE);
    do {
        __atomic_store_n(&csd->next, head, __ATOMIC_RELAXED);
    } while(!__atomic_compare_exchange_n(&dest->ipi_queue->head, &head, csd, false, __ATOMIC_RELEASE, __ATOMIC_RELAXED));
    if(head == NULL) {
        return true;
    }
    return head == NULL;
}

static void ipi_send(percpu_t* dest) {
    int ret = -EIO;
    uint8_t i = 0;
    #ifdef IPI_TEST
        __atomic_fetch_add(&dest->ipi_queue->ipis_sent, 1, __ATOMIC_RELAXED);
    #endif
    for(; (i < 7) && (ret != 0); i++) {
        ret = lapic_send_ipi(IPI_TARGET_ONE, dest->apic_id, IPI_MODE_FIXED, VEC_IPI_CALL);
    }
    if(ret != 0) {
        #ifdef IPI_TEST
            if(ret != 0) __atomic_fetch_sub(&dest->ipi_queue->ipis_sent, 1, __ATOMIC_RELAXED);
        #endif
        printf("\n@f[IPI]: Could not send IPI - %u -> %u\n ret: %d\n Attempt: %u", get_percpu()->cpu_id, dest->cpu_id, (int64_t)ret, i);
        panic("ipi: fail on send");
    }
}

static void ipi_enqueue(percpu_t* dest, csd_t* csd) {
    if(ipi_push(dest, csd)) ipi_send(dest);
}

int ipi_call(uint32_t dest_id, void (*func)(void* arg), void* arg) {
    BUG_ON(!(read_rflags() & RFLAGS_IF));
    BUG_ON(dest_id >= nr_cpu_ids);
    BUG_ON(func == NULL);
    percpu_t* dest = smp_get_percpu(dest_id);
    if(!cpu_is_online(dest)) {
        return -ENODEV;
    }
    /* disable_preempt */
    percpu_t* self = get_percpu();
    if(dest_id == self->cpu_id) {
        uint64_t rflags = irqsave();
        func(arg);
        irqrestore(rflags);
        /* enable_preempt */
        return 0;
    }
    csd_t csd = {
        .func = func,
        .arg = arg,
        .flags = CSD_BUSY | CSD_SYNC
    };
    ipi_enqueue(dest, &csd);
    csd_wait(&csd, dest->cpu_id);
    /* TODO: enable_preempt() */
    return 0;
}

int ipi_call_async(uint32_t dest_id, csd_t* csd, void (*func)(void* arg), void* arg) {
    BUG_ON(dest_id >= nr_cpu_ids);
    BUG_ON(csd == NULL);
    BUG_ON(func == NULL);
    percpu_t* dest = smp_get_percpu(dest_id);
    if(!cpu_is_online(dest)) {
        return -ENODEV;
    }
    /* disable_preempt */
    percpu_t* self = get_percpu();
    if(!csd_trylock(csd)) {
        /* enable_preempt */
        return -EBUSY;
    }
    if(dest_id == self->cpu_id) {
        csd_unlock(csd);
        uint64_t rflags = irqsave();
        func(arg);
        irqrestore(rflags);
        /* enable_preempt */
        return 0;
    }
    csd->func = func;
    csd->arg = arg;
    ipi_enqueue(dest, csd);
    /* enable_preempt */
    return 0;
}

void ipi_call_many(const cpumask_t* mask, void (*func)(void* arg), void* arg, bool wait) {
    BUG_ON(!(read_rflags() & RFLAGS_IF));
    BUG_ON(mask == NULL);
    BUG_ON(func == NULL);
    /* disable_preempt */
    percpu_t* self = get_percpu();
    cfd_t* data = &cfd[self->cpu_id];
    cpumask_and(&data->cpumask, mask, &cpu_online_mask);
    __cpumask_clear_cpu(self->cpu_id, &data->cpumask);
    cpumask_zero(&data->cpumask_ipi);
    int cpu;
    for_each_cpu(cpu, &data->cpumask) {
        csd_t* csd = &data->csd[cpu];
        csd_lock(csd, cpu);
        csd->func = func;
        csd->arg = arg;
        __atomic_store_n(&csd->flags, CSD_BUSY | (wait ? CSD_SYNC : 0), __ATOMIC_RELAXED);
        percpu_t* dest = smp_get_percpu(cpu);
        if(ipi_push(dest, csd)) {
            __cpumask_set_cpu(cpu, &data->cpumask_ipi);
        }
    }
    for_each_cpu(cpu, &data->cpumask_ipi) {
        percpu_t* dest = smp_get_percpu(cpu);
        ipi_send(dest);
    }
    if(wait) {
        for_each_cpu(cpu, &data->cpumask) {
            csd_wait(&data->csd[cpu], cpu);
        }
    }
    /* enable_preempt */
}

void ipi_on_each_cpu(void (*func)(void* arg), void* arg, bool wait) {
    BUG_ON(!(read_rflags() & RFLAGS_IF));
    BUG_ON(func == NULL);
    /* disable_preempt */
    ipi_call_many(&cpu_online_mask, func, arg, wait);
    uint64_t rflags = irqsave();
    func(arg);
    irqrestore(rflags);
    /* enable_preempt */
}

static void ipi_handler(struct interrupt_frame* frame, void* ctx) {
    (void)frame;
    (void)ctx;
    percpu_t* cpu = get_percpu();
    ipi_queue_t* list = cpu->ipi_queue;
    /* ipi_init should've populated the queue */
    BUG_ON(list == NULL);
    csd_t* head = __atomic_exchange_n(&list->head, NULL, __ATOMIC_ACQUIRE);
    #ifdef IPI_TEST
        uint64_t n = 0;
    #endif
        csd_t* prev = NULL;
        csd_t* curr = head;
        csd_t* next = NULL;
        while(curr != NULL) {
    #ifdef IPI_TEST
            n++;
    #endif
            next = curr->next;
            curr->next = prev;
            prev = curr;
            curr = next;
        }
    #ifdef IPI_TEST
        list->irq_runs++;
        if(n == 0) list->empty_runs++;
        list->batch_total += n;
        if(n > list->batch_max) list->batch_max = n;
    #endif
    while(prev != NULL) {
        curr = prev->next;
        uint64_t flags = __atomic_load_n(&prev->flags, __ATOMIC_ACQUIRE);
        if(flags & CSD_SYNC) {
            prev->func(prev->arg);
            csd_unlock(prev);
        } else {
            /* ASYNC */
            void* arg = prev->arg;
            void (*func)(void* arg) = prev->func;
            csd_unlock(prev);
            func(arg);
        }
        prev = curr;
    }
}
static const irq_desc_t ipi_desc = {
    .fn = ipi_handler,
    .ctx = NULL,
    .name = "IPI Handler"
};

static void* ipi_zalloc(uint64_t size) {
    uint8_t order = get_order(size);
    void* p = buddy_alloc(order, ZONE_NORMAL);
    if(p != NULL) memset(p, 0, size);
    return p;
}

static bool initialised = false;
static int ipi_init(void) {
    if(__atomic_load_n(&initialised, __ATOMIC_ACQUIRE)) return -EBUSY;
    void* arr = ipi_zalloc(nr_cpu_ids * sizeof(cfd_t));
    if(arr == NULL) {
        printf("\n@f[IPI]: Can not allocate CFD(s)!");
        return -ENOMEM;
    }
    cfd = arr;
    arr = ipi_zalloc(nr_cpu_ids * sizeof(ipi_queue_t));
    if(arr == NULL) {
        printf("\n@f[IPI]: Can not allocate queues!");
        return -ENOMEM;
    }
    queues = arr;
    for(uint32_t i = 0; i < nr_cpu_ids; i++) {
        void* cfd_cpu = ipi_zalloc(nr_cpu_ids * sizeof(csd_t));
        if(cfd_cpu == NULL) {
            printf("\n@f[IPI]: Can not allocate CPU CFD(s)!");
            return -ENOMEM;
        }
        cfd[i].csd = cfd_cpu;
        smp_get_percpu(i)->ipi_queue = &queues[i];
    }
    int ret = irq_register(VEC_IPI_CALL, &ipi_desc);
    if(ret != 0) return ret;
    __atomic_store_n(&initialised, true, __ATOMIC_RELEASE);
    return 0;
}
postcore_initcall(ipi_init);

bool ipi_ready(void) {
    return __atomic_load_n(&initialised, __ATOMIC_ACQUIRE);
}

#ifdef IPI_TEST
    void ipi_stats_get(uint32_t cpu, ipi_stats_t* o) {
        BUG_ON(cpu >= nr_cpu_ids);
        ipi_queue_t* q = &queues[cpu];
        o->irq_runs = q->irq_runs;   o->empty_runs = q->empty_runs;
        o->batch_total = q->batch_total; o->batch_max = q->batch_max;
        o->ipis_sent = q->ipis_sent;
    }
    void ipi_stats_reset(uint32_t cpu) {
        BUG_ON(cpu >= nr_cpu_ids);
        ipi_queue_t* q = &queues[cpu];
        q->irq_runs = q->empty_runs = q->batch_total = q->batch_max = q->ipis_sent = 0;
    }
#endif
