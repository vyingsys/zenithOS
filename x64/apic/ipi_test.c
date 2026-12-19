/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * ipi_test.c - stress test for ipi_call() and ipi_call_async(), driven by the BSP.
 * Build only with -DIPI_TEST.
 * The BSP publishes a round (cmd.gen) with a common TSC start time. Idle APs
 * notice it from their `sti; hlt` loop, spin until start_tsc and then every
 * sender fires together. Nobody calls printf during a round: each CPU only
 * writes its own cpu_stat_t, the BSP prints once everybody is done.
 * Accounting is exact: tx[src][dst] (written by src) must equal rx[dst][src]
 * (written by dst, from the handler). The payload lives on the sender's stack,
 * carries a checksum and is poisoned once the call is over, so a late or
 * duplicated execution shows up as bad_payload or as a count mismatch.
 *
 * Every round uses one call kind: SYNC (ipi_call), ASYNC (ipi_call_async) or
 * MIX (random choice per call, so both kinds share the same queues).
 *
 * ASYNC is different from SYNC in one important way: the handler releases
 * CSD_BUSY *before* running the callback. BUSY going low therefore means
 * "the csd can be reused", NOT "the callback has finished" and not even
 * "the callback has started". The sender keeps ASYNC_DEPTH slots {csd, payload}
 * on its own stack; the callback sets payload.done as its very last action and
 * the sender reaps a slot (waits for done, checks that BUSY is gone, poisons
 * csd and payload) before reusing it and before leaving run_sender().
 */
#ifdef IPI_TEST

#include <stdint.h>
#include <stdbool.h>
#include <zos/ipi.h>
#include <zos/irq.h>
#include <zos/fb.h>
#include <zos/panic.h>
#include <zos/string.h>
#include <zos/tsc.h>
#include <zos/sys/error.h>
#include <zos/compile/limits.h>
#include <zos/x64/percpu.h>
#include <zos/x64/smp.h>
#include <zos/x64/rflags.h>

#define SOAK_PASSES 200
#define TARGET_NONE 0xFFFFFFFFU
#define ASYNC_DEPTH 8 /* async calls a single sender keeps in flight */
#define PLAN_COUNT (sizeof(plan) / sizeof(plan[0]))

extern uint8_t lapic_fault_budget[MAX_SUPPORTED_CPUS];

typedef enum {
    MODE_A2O,
    MODE_A2A
} test_mode;

typedef enum {
    TGT_BSP,
    TGT_AP_FIRST,
    TGT_AP_LAST
} test_target;

typedef enum {
    CALL_SYNC,
    CALL_ASYNC,
    CALL_MIX
} call_kind;

static const char* const kind_str[] = { "sync", "async", "mix" };

typedef struct {
    const char* name;
    test_mode mode;
    test_target tgt; /* A2O only */
    call_kind kind;
    uint32_t iters; /* calls per sender */
    uint32_t jitter_mask; /* max pause loops between calls (see run_sender) */
    uint32_t fault_max; /* lapic_send_ipi fails rng % (fault_max + 1) times per call */
    uint32_t hold_us; /* A2O: target keeps IF=0 for this long, repeatedly */
} round_cfg_t;

typedef struct {
    uint32_t src;
    uint32_t dst;
    uint64_t seq;
    uint64_t check;
    uint64_t t_done; /* async only: TSC when the callback finished */
    uint32_t done; /* async only: set by the callback as its last action */
} payload_t;

typedef struct {
    csd_t csd;
    payload_t p;
    uint64_t t0; /* TSC at submission */
    bool inflight;
} async_slot_t;

typedef struct {
    uint32_t tx[MAX_SUPPORTED_CPUS]; /* ok calls sent per dst (main context) */
    uint32_t rx[MAX_SUPPORTED_CPUS]; /* calls executed per src (handler context) */
    uint32_t calls;
    uint32_t async_calls; /* subset of calls */
    uint32_t errs;
    int32_t last_err;
    uint32_t bad_payload; /* handler context only */
    uint32_t wrong_cpu; /* handler context only */
    uint32_t if_set; /* handler context only */
    uint32_t bad_csd; /* async: BUSY still set when the callback had already run */
    uint64_t lat_sum;
    uint64_t lat_max;
    uint32_t done_gen;
} __attribute__((aligned(64))) cpu_stat_t;

typedef struct {
    uint32_t gen;
    test_mode mode;
    call_kind kind;
    uint32_t target;
    uint32_t iters;
    uint32_t jitter_mask;
    uint32_t fault_max;
    uint64_t start_tsc;
    uint64_t hold_cycles;
    uint64_t open_cycles;
    uint32_t n_active;
    uint32_t active[MAX_SUPPORTED_CPUS];
} __attribute__((aligned(64))) cmd_t;

typedef struct {
    uint32_t senders_done;
} __attribute__((aligned(64))) round_sync_t;

typedef struct {
    uint64_t remote;
    uint64_t total_calls;
    uint64_t async_calls;
    uint64_t lat_sum;
    uint64_t lat_max;
    uint32_t lat_cpu;
    uint32_t mismatches;
    uint32_t errs;
    int32_t last_err;
    uint32_t bad_payload;
    uint32_t wrong_cpu;
    uint32_t if_set;
    uint32_t bad_csd;
    uint32_t bad_calls;
} round_result_t;

static cpu_stat_t stats[MAX_SUPPORTED_CPUS];
static cmd_t cmd;
static round_sync_t round_sync;
static uint32_t last_gen[MAX_SUPPORTED_CPUS] __attribute__((aligned(64)));

static uint32_t active[MAX_SUPPORTED_CPUS];
static uint32_t n_active;
static uint64_t tsc_per_ms;
static bool soak_quiet;

static const round_cfg_t plan[] = {
    /* name              mode      target        kind        iters  jitter  fault  hold_us */
    { "a2o bsp tight",   MODE_A2O, TGT_BSP,      CALL_SYNC,  20000, 0,      0,     0   },
    { "a2o ap tight",    MODE_A2O, TGT_AP_FIRST, CALL_SYNC,  20000, 0,      0,     0   },
    { "a2o ap jitter",   MODE_A2O, TGT_AP_LAST,  CALL_SYNC,  20000, 0x3FF,  0,     0   },
    { "a2o ap hold",     MODE_A2O, TGT_AP_FIRST, CALL_SYNC,  5000,  0,      0,     300 },
    { "a2o bsp hold",    MODE_A2O, TGT_BSP,      CALL_SYNC,  5000,  0,      0,     300 },
    { "a2a tight",       MODE_A2A, TGT_BSP,      CALL_SYNC,  20000, 0,      0,     0   },
    { "a2a jitter",      MODE_A2A, TGT_BSP,      CALL_SYNC,  20000, 0x3FF,  0,     0   },
    { "a2o fault",       MODE_A2O, TGT_AP_FIRST, CALL_SYNC,  5000,  0,      6,     0   },
    { "a2a fault+jit",   MODE_A2A, TGT_BSP,      CALL_SYNC,  5000,  0x3F,   6,     0   },
    { "a2o bsp async",   MODE_A2O, TGT_BSP,      CALL_ASYNC, 20000, 0,      0,     0   },
    { "a2o ap async",    MODE_A2O, TGT_AP_FIRST, CALL_ASYNC, 20000, 0,      0,     0   },
    { "a2o async jit",   MODE_A2O, TGT_AP_LAST,  CALL_ASYNC, 20000, 0x3FF,  0,     0   },
    { "a2o async hold",  MODE_A2O, TGT_AP_FIRST, CALL_ASYNC, 5000,  0,      0,     300 },
    { "a2a async",       MODE_A2A, TGT_BSP,      CALL_ASYNC, 20000, 0,      0,     0   },
    { "a2a async jit",   MODE_A2A, TGT_BSP,      CALL_ASYNC, 20000, 0x3FF,  0,     0   },
    { "a2o async fault", MODE_A2O, TGT_AP_FIRST, CALL_ASYNC, 5000,  0,      6,     0   },
    { "a2o mix hold",    MODE_A2O, TGT_BSP,      CALL_MIX,   5000,  0,      0,     300 },
    { "a2a mix fl+jit",  MODE_A2A, TGT_BSP,      CALL_MIX,   5000,  0x3F,   6,     0   },
};

static uint32_t clamp_u32(uint64_t v) {
    if(v > 0xFFFFFFFFULL) return 0xFFFFFFFFU;
    return (uint32_t)v;
}

static uint64_t rng_next(uint64_t* s) {
    uint64_t x = *s;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    *s = x;
    return x;
}

static uint64_t payload_check(const volatile payload_t* p) {
    return (p->seq * 0x9E3779B97F4A7C15ULL) ^ (((uint64_t)p->src << 32) | p->dst) ^ 0xA5A5A5A5DEADBEEFULL;
}

static void poison_payload(payload_t* p) {
    volatile payload_t* vp = p;
    vp->check = 0xDEADDEADDEADDEADULL;
    vp->src = 0xFFFFFFFFU;
    vp->dst = 0xFFFFFFFFU;
}

static void spin_until(uint64_t tsc) {
    while(rdtsc() < tsc) __builtin_ia32_pause();
}

/*
 * Runs in IPI handler context on the destination (IF=0 as well on a self-call).
 * Same function for sync and async: for async it runs after CSD_BUSY was released.
 */
static void test_fn(void* arg) {
    const volatile payload_t* p = arg;
    uint32_t me = get_percpu()->cpu_id;
    cpu_stat_t* st = &stats[me];
    if(read_rflags() & RFLAGS_IF) st->if_set++;
    if(p->check != payload_check(p)) st->bad_payload++;
    if(p->dst != me) st->wrong_cpu++;
    if(p->src < MAX_SUPPORTED_CPUS) {
        st->rx[p->src]++;
    } else st->bad_payload++;
}

/* Async callback: test_fn + completion signal. `done` must stay the very last access to p. */
static void test_fn_async(void* arg) {
    payload_t* p = arg;
    test_fn(p);
    p->t_done = rdtsc();
    __atomic_store_n(&p->done, 1, __ATOMIC_RELEASE);
}

/*
 * Waits until the async call in `s` has run (if there is one), then checks and
 * poisons everything it left on the stack. After this the slot can be reused.
 */
static void async_reap(cpu_stat_t* st, async_slot_t* s) {
    if(!s->inflight) return;
    if(!__atomic_load_n(&s->p.done, __ATOMIC_ACQUIRE)) {
        uint64_t deadline = timeout_ms(5000);
        do {
            if(rdtsc() >= deadline) {
                printf("\n@f[IPI-T]: async callback never ran - %u -> %u seq %u\n Flags: %x",
                       s->p.src, s->p.dst, (uint32_t)s->p.seq, (uint32_t)s->csd.flags);
                panic("ipi-test: async completion timeout");
            }
            __builtin_ia32_pause();
        } while(!__atomic_load_n(&s->p.done, __ATOMIC_ACQUIRE));
    }

    uint64_t dt = 0;
    if(s->p.t_done > s->t0) dt = s->p.t_done - s->t0;
    st->lat_sum += dt;
    if(dt > st->lat_max) st->lat_max = dt;

    /* done is set after the handler released the csd: BUSY must be low by now */
    if(__atomic_load_n(&s->csd.flags, __ATOMIC_ACQUIRE) & CSD_BUSY) st->bad_csd++;

    /* Poison: a stale or duplicated use of the csd/payload will blow up loudly */
    volatile csd_t* vc = &s->csd;
    vc->next = (csd_t*)0xDEADDEADDEADDEADULL;
    vc->func = (void (*)(void*))0xDEADDEADDEADDEADULL;
    vc->arg = (void*)0xDEADDEADDEADDEADULL;
    poison_payload(&s->p);
    s->inflight = false;
}

/* A2O target: only serves IPIs, optionally closing and reopening IF to let the queue build up. */
static void run_target(void) {
    uint32_t senders = cmd.n_active - 1;
    while(__atomic_load_n(&round_sync.senders_done, __ATOMIC_ACQUIRE) < senders) {
        if(cmd.hold_cycles == 0) {
            __builtin_ia32_pause();
            continue;
        }
        __asm__ volatile("cli");
        spin_until(rdtsc() + cmd.hold_cycles);
        __asm__ volatile("sti");
        spin_until(rdtsc() + cmd.open_cycles);
    }
}

static void run_sender(uint32_t me, uint64_t rng) {
    cpu_stat_t* st = &stats[me];
    uint32_t n = cmd.n_active;

    /* Every third CPU gets no jitter, the others a different (smaller) one each */
    uint32_t jmask = 0;
    if(me % 3 != 0) jmask = cmd.jitter_mask >> (me % 4);

    /* csd + payload of the async calls in flight: on this CPU's stack, like a real caller */
    async_slot_t slots[ASYNC_DEPTH];
    for(uint32_t s = 0; s < ASYNC_DEPTH; s++) {
        slots[s].csd = (csd_t)CSD_INIT;
        slots[s].inflight = false;
    }

    for(uint32_t i = 0; i < cmd.iters; i++) {
        uint32_t dst = cmd.target;
        if(cmd.mode == MODE_A2A) dst = cmd.active[rng_next(&rng) % n];

        bool use_async = (cmd.kind == CALL_ASYNC);
        if(cmd.kind == CALL_MIX) use_async = (rng_next(&rng) & 1) != 0;

        async_slot_t* slot = &slots[i % ASYNC_DEPTH];
        payload_t local;
        payload_t* p = &local;
        if(use_async) {
            /* the slot's previous call must be over before its csd/payload are rewritten */
            async_reap(st, slot);
            p = &slot->p;
        }
        *p = (payload_t){
            .src = me,
            .dst = dst,
            .seq = i
        };
        p->check = payload_check(p);

        for(uint64_t k = rng_next(&rng) & jmask; k != 0; k--) {
            __builtin_ia32_pause();
        }
        if(cmd.fault_max != 0) {
            lapic_fault_budget[me] = (uint8_t)(rng_next(&rng) % (cmd.fault_max + 1));
        }

        if(use_async) {
            /* No wait here: the call returns as soon as the csd is queued (or run, on a self-call) */
            slot->t0 = rdtsc();
            int ret = ipi_call_async(dst, &slot->csd, test_fn_async, p);

            st->calls++;
            st->async_calls++;
            if(ret != 0) {
                /* Not queued, so no callback will ever set done: the slot stays free */
                st->errs++;
                st->last_err = ret;
            } else {
                st->tx[dst]++;
                slot->inflight = true;
            }
        } else {
            uint64_t t0 = rdtsc();
            int ret = ipi_call(dst, test_fn, p);
            uint64_t dt = rdtsc() - t0;

            /* Poison: a late or duplicated execution will see a bad checksum */
            poison_payload(p);

            st->calls++;
            st->lat_sum += dt;
            if(dt > st->lat_max) st->lat_max = dt;
            if(ret != 0) {
                st->errs++;
                st->last_err = ret;
            } else st->tx[dst]++;
        }
    }
    /* The stack frame (csd included) must not die while a call is still queued */
    for(uint32_t s = 0; s < ASYNC_DEPTH; s++) {
        async_reap(st, &slots[s]);
    }
    lapic_fault_budget[me] = 0;
}

static void do_round(uint32_t me) {
    uint32_t gen = __atomic_load_n(&cmd.gen, __ATOMIC_ACQUIRE);
    uint64_t rng = ((uint64_t)(me + 1) * 0x9E3779B97F4A7C15ULL) ^ ((uint64_t)gen << 20) ^ 0x1234567ULL;
    if(rng == 0) rng = 1;

    __asm__ volatile("sti");
    spin_until(cmd.start_tsc);

    if(cmd.mode == MODE_A2O && me == cmd.target) {
        run_target();
    } else {
        run_sender(me, rng);
        if(cmd.mode == MODE_A2O) {
            __atomic_fetch_add(&round_sync.senders_done, 1, __ATOMIC_ACQ_REL);
        }
    }
    __atomic_store_n(&stats[me].done_gen, gen, __ATOMIC_RELEASE);
}

/* Called from ap_main's idle loop. */
void ipi_test_ap_poll(percpu_t* cpu) {
    uint32_t gen = __atomic_load_n(&cmd.gen, __ATOMIC_ACQUIRE);
    if(gen == last_gen[cpu->cpu_id]) return;
    last_gen[cpu->cpu_id] = gen;
    do_round(cpu->cpu_id);
}

static uint32_t pick_target(const round_cfg_t* c) {
    if(c->mode != MODE_A2O) return TARGET_NONE;
    switch(c->tgt) {
        case TGT_BSP: {
            return active[0];
        }
        case TGT_AP_FIRST: {
            return active[1];
        }
        default: {
            return active[n_active - 1];
        }
    }
}

static void start_round(const round_cfg_t* c, uint32_t target, uint32_t gen) {
    for(uint32_t i = 0; i < n_active; i++) {
        memset(&stats[active[i]], 0, sizeof(cpu_stat_t));
        ipi_stats_reset(active[i]);
        lapic_fault_budget[active[i]] = 0;
    }
    __atomic_store_n(&round_sync.senders_done, 0, __ATOMIC_RELAXED);

    cmd.mode = c->mode;
    cmd.kind = c->kind;
    cmd.target = target;
    cmd.iters = c->iters;
    cmd.jitter_mask = c->jitter_mask;
    /* ipi_enqueue tries 7 times: more than 6 injected failures per call would panic */
    cmd.fault_max = (c->fault_max > 6) ? 6 : c->fault_max;
    cmd.hold_cycles = tsc_per_ms * c->hold_us / 1000;
    cmd.open_cycles = tsc_per_ms * 50 / 1000;
    cmd.n_active = n_active;
    for(uint32_t i = 0; i < n_active; i++) {
        cmd.active[i] = active[i];
    }
    cmd.start_tsc = timeout_ms(20);
    __atomic_store_n(&cmd.gen, gen, __ATOMIC_RELEASE);
}

static bool wait_round_done(uint32_t idx, const round_cfg_t* c, uint32_t gen) {
    uint64_t deadline = timeout_ms(60000);
    while(1) {
        bool all_done = true;
        for(uint32_t i = 0; i < n_active; i++) {
            if(__atomic_load_n(&stats[active[i]].done_gen, __ATOMIC_ACQUIRE) != gen) {
                all_done = false;
            }
        }
        if(all_done) return true;
        if(rdtsc() >= deadline) {
            printf("\n@f[IPI-T] #%u %s: round timeout, stuck CPUs:", idx, c->name);
            for(uint32_t i = 0; i < n_active; i++) {
                if(stats[active[i]].done_gen != gen) printf(" %u", active[i]);
            }
            return false;
        }
        __builtin_ia32_pause();
    }
}

static void verify_round(const round_cfg_t* c, uint32_t target, round_result_t* r) {
    uint32_t shown = 0;
    memset(r, 0, sizeof(round_result_t));
    for(uint32_t si = 0; si < n_active; si++) {
        uint32_t s = active[si];
        cpu_stat_t* st = &stats[s];
        bool is_target = (c->mode == MODE_A2O) && (s == target);
        uint32_t expected = is_target ? 0 : c->iters;

        if(st->calls != expected) r->bad_calls++;
        r->total_calls += st->calls;
        r->async_calls += st->async_calls;
        r->lat_sum += st->lat_sum;
        r->errs += st->errs;
        if(st->errs != 0) r->last_err = st->last_err;
        r->bad_payload += st->bad_payload;
        r->wrong_cpu += st->wrong_cpu;
        r->if_set += st->if_set;
        r->bad_csd += st->bad_csd;
        if(st->lat_max > r->lat_max) {
            r->lat_max = st->lat_max;
            r->lat_cpu = s;
        }

        for(uint32_t di = 0; di < n_active; di++) {
            uint32_t d = active[di];
            uint32_t tx = st->tx[d];
            uint32_t rx = stats[d].rx[s];
            if(tx != rx) {
                r->mismatches++;
                if(shown < 8) {
                    printf("\n   mismatch %u->%u: tx=%u rx=%u", s, d, tx, rx);
                    shown++;
                }
            }
            if(s != d) r->remote += tx;
        }
    }
}

static void collect_ipi_stats(ipi_stats_t* t) {
    memset(t, 0, sizeof(ipi_stats_t));
    for(uint32_t i = 0; i < n_active; i++) {
        ipi_stats_t x;
        ipi_stats_get(active[i], &x);
        t->irq_runs += x.irq_runs;
        t->empty_runs += x.empty_runs;
        t->batch_total += x.batch_total;
        t->ipis_sent += x.ipis_sent;
        if(x.batch_max > t->batch_max) t->batch_max = x.batch_max;
    }
}

static void report_round(uint32_t idx, const round_cfg_t* c, uint32_t target,
                         const round_result_t* r, const ipi_stats_t* t, bool ok) {
    uint32_t calls_per_irq = 0;
    if(t->irq_runs != 0) calls_per_irq = clamp_u32(r->remote * 100 / t->irq_runs);
    uint32_t lat_avg = 0;
    if(r->total_calls != 0) lat_avg = clamp_u32(r->lat_sum / r->total_calls);

    printf("\n@i[IPI-T] #%u %s:@t", idx, c->name);
    if(c->mode == MODE_A2O) {
        printf(" tgt=%u", target);
    } else printf(" tgt=all");
    printf(" %s it=%u jit=%x flt=%u hold=%uus", kind_str[c->kind], c->iters, c->jitter_mask, cmd.fault_max, c->hold_us);
    printf("\n   calls=%u async=%u remote=%u irq_runs=%u (empty %u) ipis_sent=%u maxbatch=%u calls/irq x100=%u",
           clamp_u32(r->total_calls), clamp_u32(r->async_calls), clamp_u32(r->remote), clamp_u32(t->irq_runs),
           clamp_u32(t->empty_runs), clamp_u32(t->ipis_sent), clamp_u32(t->batch_max), calls_per_irq);
    /* sync: call -> return; async: submit -> callback finished */
    printf("\n   lat avg=%u max=%u cycles (cpu %u)", lat_avg, clamp_u32(r->lat_max), r->lat_cpu);

    if(ok) {
        printf("\n@s   PASS");
    } else {
        printf("\n@f   FAIL:@t mism=%u errs=%u (last -%u) bad_payload=%u bad_csd=%u wrong_cpu=%u badcalls=%u",
               r->mismatches, r->errs, (uint32_t)(-r->last_err), r->bad_payload, r->bad_csd, r->wrong_cpu, r->bad_calls);
        printf("\n   batch_total=%u remote=%u irq<=sent:%u",
               clamp_u32(t->batch_total), clamp_u32(r->remote), (uint32_t)(t->irq_runs <= t->ipis_sent));
    }
    if(r->if_set != 0) {
        printf("\n@i   note:@t handler ran with IF=1 %u times", r->if_set);
    }
}

static bool run_round(uint32_t idx, const round_cfg_t* c) {
    static uint32_t gen = 0;
    uint32_t target = pick_target(c);
    uint32_t my_gen = ++gen;

    start_round(c, target, my_gen);
    do_round(0);
    if(!wait_round_done(idx, c, my_gen)) return false;

    round_result_t res;
    ipi_stats_t t;
    verify_round(c, target, &res);
    collect_ipi_stats(&t);

    /* every remote csd goes through the handler exactly once; a run needs at least one IPI */
    bool stats_ok = (t.batch_total == res.remote) && (t.irq_runs <= t.ipis_sent);

    /* the round must really have used the call kind the plan asks for */
    bool kind_ok = true;
    if(c->kind == CALL_SYNC) kind_ok = (res.async_calls == 0);
    if(c->kind == CALL_ASYNC) kind_ok = (res.async_calls == res.total_calls);
    if(c->kind == CALL_MIX) kind_ok = (res.async_calls != 0) && (res.async_calls != res.total_calls);

    bool ok = stats_ok && kind_ok && (res.mismatches == 0) && (res.errs == 0) && (res.bad_payload == 0)
              && (res.bad_csd == 0) && (res.wrong_cpu == 0) && (res.bad_calls == 0);

    if(!ok || !soak_quiet) report_round(idx, c, target, &res, &t, ok);
    return ok;
}

static bool test_enodev(void) {
    uint32_t checked = 0;
    uint32_t bad = 0;
    payload_t p = {
        .src = 0,
        .dst = 0,
        .seq = 0
    };
    for(uint32_t i = 0; i < MAX_SUPPORTED_CPUS; i++) {
        if(__atomic_load_n(&smp_get_percpu(i)->online, __ATOMIC_ACQUIRE) == 1) continue;
        csd_t csd = CSD_INIT;
        int ret = ipi_call(i, test_fn, &p);
        int aret = ipi_call_async(i, &csd, test_fn_async, &p);
        checked++;
        /* a refused async call must leave the csd untouched */
        if(ret != -ENODEV || aret != -ENODEV || csd.flags != 0) bad++;
    }
    if(bad != 0) {
        printf("\n@f[IPI-T] ENODEV: %u/%u offline ids did not return -ENODEV (sync+async)", bad, checked);
    } else printf("\n@s[IPI-T] ENODEV: %u offline ids ok (sync+async)", checked);
    return bad == 0;
}

/*
 * Async contract points the soak rounds cannot hit deterministically.
 * -EBUSY: after a successful call the csd is BUSY only until the handler picks it up,
 * so a race to see -EBUSY is timing dependent; here BUSY is forced by hand.
 */
static bool test_async_api(void) {
    uint32_t me = get_percpu()->cpu_id;
    uint32_t bad = 0;

    /* self-call: callback already executed when the call returns, csd never touched */
    payload_t p = {
        .src = me,
        .dst = me,
        .seq = 0
    };
    p.check = payload_check(&p);
    csd_t csd = CSD_INIT;
    int ret = ipi_call_async(me, &csd, test_fn_async, &p);
    if(ret != 0 || !__atomic_load_n(&p.done, __ATOMIC_ACQUIRE) || csd.flags != 0) {
        printf("\n@f[IPI-T] ASYNC self: ret=%d done=%u flags=%x", ret, p.done, (uint32_t)csd.flags);
        bad++;
    }

    /* busy csd on a remote target: -EBUSY, nothing written, nothing queued */
    csd_t busy = CSD_INIT;
    busy.flags = CSD_BUSY;
    ret = ipi_call_async(active[1], &busy, test_fn_async, &p);
    if(ret != -EBUSY || busy.flags != CSD_BUSY || busy.next != NULL || busy.func != NULL || busy.arg != NULL) {
        printf("\n@f[IPI-T] ASYNC busy: ret=%d flags=%x", ret, (uint32_t)busy.flags);
        bad++;
    }

    if(bad == 0) printf("\n@s[IPI-T] ASYNC api: self-call and -EBUSY ok");
    return bad == 0;
}

bool ipi_selftest(void) {
    n_active = 0;
    for(uint32_t i = 0; i < MAX_SUPPORTED_CPUS; i++) {
        if(__atomic_load_n(&smp_get_percpu(i)->online, __ATOMIC_ACQUIRE) == 1) {
            active[n_active++] = i;
        }
    }
    printf("\n@s[IPI-T]: Starting, %u CPUs online", n_active);
    if(n_active < 2 || active[0] != 0) {
        printf("\n@f[IPI-T]: need the BSP (id 0) plus at least one AP");
        return false;
    }

    /* timeout_ms() returns an absolute TSC deadline */
    tsc_per_ms = (timeout_ms(100) - rdtsc()) / 100;
    if(tsc_per_ms == 0) {
        printf("\n@f[IPI-T]: bad tsc calibration");
        return false;
    }

    bool ok = test_enodev();
    ok = test_async_api() && ok;
    soak_quiet = true;
    for(uint32_t pass = 1; ok && pass <= SOAK_PASSES; pass++) {
        for(uint32_t i = 0; i < PLAN_COUNT; i++) {
            if(run_round(i, &plan[i])) continue;
        ok = false;
            printf("\n@f[IPI-T]: failed in pass %u", pass);
            break;
        }
        if(ok && (pass % 5 == 0)) {
            clear_screen();
            printf("\n@s[IPI-T]: soak pass %u/%u ok", pass, SOAK_PASSES);
        }
    }

    if(ok) {
        printf("\n@s[IPI-T]: SOAK PASSED (%u passes)", SOAK_PASSES);
    } else printf("\n@f[IPI-T]: FAILURES (see above)");
    return ok;
}

#endif /* IPI_TEST */
