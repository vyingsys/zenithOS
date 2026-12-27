/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * ipi_test.c - stress test for everything ipi.c exports, driven by the BSP.
 * Build only with -DIPI_TEST.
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
#include <zos/lapic.h>
#include <zos/sys/error.h>
#include <zos/compile/limits.h>
#include <zos/x64/percpu.h>
#include <zos/x64/smp.h>
#include <zos/x64/rflags.h>
#include <zos/x64/vectors.h>

#define SOAK_PASSES 100
#define TARGET_NONE 0xFFFFFFFFU
#define TARGET_ALL 0xFFFFFFFEU
#define ASYNC_DEPTH 8
#define CHAIN_HOPS 4
#define BATCH_LEN 8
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
    CALL_CHAIN,
    CALL_MANY,
    CALL_MANY_NW,
    CALL_EACH,
    CALL_EACH_NW,
    CALL_MIX
} call_kind;

#define KIND_COUNT CALL_MIX

static const char* const kind_str[] = { "sync", "async", "chain", "many", "many-nw", "each", "each-nw", "mix" };

typedef struct {
    const char* name;
    test_mode mode;
    test_target tgt;
    call_kind kind;
    uint32_t iters;
    uint32_t jitter_mask;
    uint32_t fault_max;
    uint32_t hold_us;
} round_cfg_t;

typedef struct {
    uint32_t src;
    uint32_t dst;
    uint64_t seq;
    uint64_t check;
    uint64_t t_done;
    uint32_t pending;
    uint32_t hops;
    csd_t* csd;
    cpumask_t want;
    cpumask_t ran;
} payload_t;

typedef struct {
    csd_t csd;
    payload_t p;
    uint64_t t0;
    bool inflight;
} call_slot_t;

typedef struct {
    uint32_t tx[MAX_SUPPORTED_CPUS];
    uint32_t htx[MAX_SUPPORTED_CPUS];
    uint32_t rx[MAX_SUPPORTED_CPUS];
    uint32_t kinds[KIND_COUNT];
    uint32_t calls;
    uint32_t errs;
    uint32_t herrs;
    int32_t last_err;
    uint32_t bad_payload;
    uint32_t wrong_cpu;
    uint32_t dup;
    uint32_t if_set;
    uint32_t if_lost;
    uint32_t bad_csd;
    uint32_t bad_wait;
    uint32_t bad_ran;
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
} __attribute__((aligned(64))) cmd_t;

typedef struct {
    uint32_t senders_done;
} __attribute__((aligned(64))) round_sync_t;

typedef struct {
    uint64_t remote;
    uint64_t total_calls;
    uint64_t kinds[KIND_COUNT];
    uint64_t lat_sum;
    uint64_t lat_max;
    uint32_t lat_cpu;
    uint32_t mismatches;
    uint32_t errs;
    int32_t last_err;
    uint32_t bad_payload;
    uint32_t wrong_cpu;
    uint32_t dup;
    uint32_t if_set;
    uint32_t if_lost;
    uint32_t bad_csd;
    uint32_t bad_wait;
    uint32_t bad_ran;
    uint32_t bad_calls;
} round_result_t;

typedef struct {
    uint32_t entered;
    uint32_t release;
    uint32_t done;
    uint64_t hold_cycles;
    csd_t csd;
} gate_t;

static cpu_stat_t stats[MAX_SUPPORTED_CPUS];
static cmd_t cmd;
static round_sync_t round_sync;
static uint32_t last_gen[MAX_SUPPORTED_CPUS] __attribute__((aligned(64)));

static uint32_t active[MAX_SUPPORTED_CPUS];
static uint32_t n_active;
static uint64_t tsc_per_ms;
static bool soak_quiet;

static gate_t gate;
static payload_t api_p;
static csd_t api_csd;
static csd_t batch_csd[BATCH_LEN];
static uint32_t order_log[BATCH_LEN];
static uint32_t order_n;

static const round_cfg_t plan[] = {
    /* name              mode      target        kind          iters  jitter  fault  hold_us */
    { "a2o bsp tight",   MODE_A2O, TGT_BSP,      CALL_SYNC,    20000, 0,      0,     0   },
    { "a2o ap tight",    MODE_A2O, TGT_AP_FIRST, CALL_SYNC,    20000, 0,      0,     0   },
    { "a2o ap jitter",   MODE_A2O, TGT_AP_LAST,  CALL_SYNC,    20000, 0x3FF,  0,     0   },
    { "a2o ap hold",     MODE_A2O, TGT_AP_FIRST, CALL_SYNC,    5000,  0,      0,     300 },
    { "a2o bsp hold",    MODE_A2O, TGT_BSP,      CALL_SYNC,    5000,  0,      0,     300 },
    { "a2a tight",       MODE_A2A, TGT_BSP,      CALL_SYNC,    20000, 0,      0,     0   },
    { "a2a jitter",      MODE_A2A, TGT_BSP,      CALL_SYNC,    20000, 0x3FF,  0,     0   },
    { "a2o fault",       MODE_A2O, TGT_AP_FIRST, CALL_SYNC,    5000,  0,      6,     0   },
    { "a2a fault+jit",   MODE_A2A, TGT_BSP,      CALL_SYNC,    5000,  0x3F,   6,     0   },
    { "a2o bsp async",   MODE_A2O, TGT_BSP,      CALL_ASYNC,   20000, 0,      0,     0   },
    { "a2o ap async",    MODE_A2O, TGT_AP_FIRST, CALL_ASYNC,   20000, 0,      0,     0   },
    { "a2o async jit",   MODE_A2O, TGT_AP_LAST,  CALL_ASYNC,   20000, 0x3FF,  0,     0   },
    { "a2o async hold",  MODE_A2O, TGT_AP_FIRST, CALL_ASYNC,   5000,  0,      0,     300 },
    { "a2a async",       MODE_A2A, TGT_BSP,      CALL_ASYNC,   20000, 0,      0,     0   },
    { "a2a async jit",   MODE_A2A, TGT_BSP,      CALL_ASYNC,   20000, 0x3FF,  0,     0   },
    { "a2o async fault", MODE_A2O, TGT_AP_FIRST, CALL_ASYNC,   5000,  0,      6,     0   },
    { "a2a chain",       MODE_A2A, TGT_BSP,      CALL_CHAIN,   10000, 0,      0,     0   },
    { "a2a chain fl+j",  MODE_A2A, TGT_BSP,      CALL_CHAIN,   5000,  0x3F,   6,     0   },
    { "a2o many",        MODE_A2O, TGT_AP_FIRST, CALL_MANY,    5000,  0,      0,     0   },
    { "a2a many",        MODE_A2A, TGT_BSP,      CALL_MANY,    5000,  0,      0,     0   },
    { "a2a many-nw",     MODE_A2A, TGT_BSP,      CALL_MANY_NW, 5000,  0,      0,     0   },
    { "a2o many-nw hld", MODE_A2O, TGT_BSP,      CALL_MANY_NW, 2000,  0,      0,     300 },
    { "a2a many fl+j",   MODE_A2A, TGT_BSP,      CALL_MANY_NW, 2000,  0x3F,   6,     0   },
    { "a2a each",        MODE_A2A, TGT_BSP,      CALL_EACH,    5000,  0,      0,     0   },
    { "a2a each-nw",     MODE_A2A, TGT_BSP,      CALL_EACH_NW, 5000,  0x3F,   0,     0   },
    { "a2o mix hold",    MODE_A2O, TGT_BSP,      CALL_MIX,     5000,  0,      0,     300 },
    { "a2a mix fl+jit",  MODE_A2A, TGT_BSP,      CALL_MIX,     5000,  0x3F,   6,     0   },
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

static void payload_init(payload_t* p, uint32_t src, uint32_t dst, uint64_t seq) {
    *p = (payload_t){
        .src = src,
        .dst = dst,
        .seq = seq,
        .pending = 1
    };
    p->check = payload_check(p);
}

static void spin_until(uint64_t tsc) {
    while(rdtsc() < tsc) __builtin_ia32_pause();
}

static bool wait_u32(const uint32_t* v, uint32_t want) {
    uint64_t deadline = timeout_ms(2000);
    while(__atomic_load_n(v, __ATOMIC_ACQUIRE) != want) {
        if(rdtsc() >= deadline) return false;
        __builtin_ia32_pause();
    }
    return true;
}

static void test_fn(void* arg) {
    payload_t* p = arg;
    const volatile payload_t* vp = p;
    uint32_t me = get_percpu()->cpu_id;
    cpu_stat_t* st = &stats[me];
    if(read_rflags() & RFLAGS_IF) st->if_set++;
    bool sane = (vp->check == payload_check(vp)) && (vp->src < MAX_SUPPORTED_CPUS);
    if(sane) {
        st->rx[vp->src]++;
    } else st->bad_payload++;
    if(vp->dst == TARGET_ALL) {
        if(!cpumask_test_cpu(me, &p->want)) st->wrong_cpu++;
        uint64_t bit = 1ULL << (me % 64);
        if(__atomic_fetch_or(&p->ran.bits[me / 64], bit, __ATOMIC_ACQ_REL) & bit) st->dup++;
    } else if(vp->dst != me) st->wrong_cpu++;
    if(p->csd != NULL && (__atomic_load_n(&p->csd->flags, __ATOMIC_ACQUIRE) & CSD_BUSY)) st->bad_csd++;
    if(sane && p->hops != 0) {
        uint32_t next = active[(me + p->seq + p->hops) % n_active];
        p->hops--;
        p->src = me;
        p->dst = next;
        p->check = payload_check(p);
        st->htx[next]++;
        int ret = ipi_call_async(next, p->csd, test_fn, p);
        if(ret == 0) return;
        st->htx[next]--;
        st->herrs++;
        st->last_err = ret;
    }

    __atomic_store_n(&p->t_done, rdtsc(), __ATOMIC_RELAXED);
    __atomic_fetch_sub(&p->pending, 1, __ATOMIC_ACQ_REL);
}

static void slot_reap(cpu_stat_t* st, call_slot_t* s) {
    if(!s->inflight) return;
    uint64_t deadline = timeout_ms(5000);
    while(__atomic_load_n(&s->p.pending, __ATOMIC_ACQUIRE) != 0) {
        if(rdtsc() >= deadline) {
            printf("\n@f[IPI-T]: callback never ran - %u -> %u seq %u\n pending: %u flags: %x",
                   s->p.src, s->p.dst, (uint32_t)s->p.seq, s->p.pending, (uint32_t)s->csd.flags);
            panic("ipi-test: completion timeout");
        }
        __builtin_ia32_pause();
    }
    uint64_t dt = 0;
    if(s->p.t_done > s->t0) dt = s->p.t_done - s->t0;
    st->lat_sum += dt;
    if(dt > st->lat_max) st->lat_max = dt;

    if(s->p.dst == TARGET_ALL) {
        for(uint32_t i = 0; i < CPUMASK_WORDS; i++) {
            if(s->p.ran.bits[i] != s->p.want.bits[i]) st->bad_ran++;
        }
    }
    if(__atomic_load_n(&s->csd.flags, __ATOMIC_ACQUIRE) & CSD_BUSY) st->bad_csd++;
    volatile csd_t* vc = &s->csd;
    vc->next = (csd_t*)0xDEADDEADDEADDEADULL;
    vc->func = (void (*)(void*))0xDEADDEADDEADDEADULL;
    vc->arg = (void*)0xDEADDEADDEADDEADULL;
    poison_payload(&s->p);
    s->inflight = false;
}

static void run_target(void) {
    uint32_t senders = n_active - 1;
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

static void build_mask(uint32_t me, uint64_t* rng, cpumask_t* mask, cpumask_t* want) {
    cpumask_zero(mask);
    for(uint32_t i = 0; i < nr_cpu_ids; i++) {
        bool pick = (rng_next(rng) & 1) != 0;
        if(cmd.mode == MODE_A2O && i != me && cpu_is_online(smp_get_percpu(i))) pick = (i == cmd.target);
        if(pick) __cpumask_set_cpu(i, mask);
    }
    for(uint32_t i = 0; i < n_active; i++) {
        if(active[i] != me && cpumask_test_cpu(active[i], mask)) __cpumask_set_cpu(active[i], want);
    }
}

static void do_call(uint32_t me, uint64_t* rng, call_kind kind, uint32_t dst, call_slot_t* slot, uint64_t seq) {
    cpu_stat_t* st = &stats[me];
    payload_t* p = &slot->p;
    bool multi = (kind >= CALL_MANY);
    cpumask_t mask;
    payload_init(p, me, multi ? TARGET_ALL : dst, seq);
    if(kind == CALL_ASYNC || kind == CALL_CHAIN) p->csd = &slot->csd;
    if(kind == CALL_CHAIN) p->hops = (uint32_t)(rng_next(rng) % (CHAIN_HOPS + 1));
    if(kind == CALL_MANY || kind == CALL_MANY_NW) build_mask(me, rng, &mask, &p->want);
    if(kind == CALL_EACH || kind == CALL_EACH_NW) cpumask_copy(&p->want, &cpu_online_mask);
    if(multi) {
        p->pending = 0;
        for(uint32_t i = 0; i < n_active; i++) {
            if(cpumask_test_cpu(active[i], &p->want)) p->pending++;
        }
    }
    int ret = 0;
    slot->t0 = rdtsc();
    slot->inflight = true;
    st->calls++;
    st->kinds[kind]++;
    if(multi) {
        for(uint32_t i = 0; i < n_active; i++) {
            if(cpumask_test_cpu(active[i], &p->want)) st->tx[active[i]]++;
        }
    }

    switch(kind) {
        case CALL_SYNC: {
            ret = ipi_call(dst, test_fn, p);
            break;
        }
        case CALL_MANY:
        case CALL_MANY_NW: {
            ipi_call_many(&mask, test_fn, p, kind == CALL_MANY);
            break;
        }
        case CALL_EACH:
        case CALL_EACH_NW: {
            ipi_on_each_cpu(test_fn, p, kind == CALL_EACH);
            break;
        }
        default: {
            ret = ipi_call_async(dst, &slot->csd, test_fn, p);
            break;
        }
    }
    if(!(read_rflags() & RFLAGS_IF)) {
        st->if_lost++;
        __asm__ volatile("sti");
    }
    if(ret != 0) {
        st->errs++;
        st->last_err = ret;
        slot->inflight = false;
        return;
    }
    if(!multi) st->tx[dst]++;

    if(kind == CALL_SYNC || kind == CALL_MANY || kind == CALL_EACH) {
        if(__atomic_load_n(&p->pending, __ATOMIC_ACQUIRE) != 0) st->bad_wait++;
        slot_reap(st, slot);
    }
}

static void run_sender(uint32_t me, uint64_t rng) {
    cpu_stat_t* st = &stats[me];
    uint32_t jmask = 0;
    if(me % 3 != 0) jmask = cmd.jitter_mask >> (me % 4);
    call_slot_t slots[ASYNC_DEPTH];
    for(uint32_t s = 0; s < ASYNC_DEPTH; s++) {
        slots[s].csd = (csd_t)CSD_INIT;
        slots[s].inflight = false;
    }
    for(uint32_t i = 0; i < cmd.iters; i++) {
        uint32_t dst = cmd.target;
        if(cmd.mode == MODE_A2A) dst = active[rng_next(&rng) % n_active];

        call_kind kind = cmd.kind;
        if(kind == CALL_MIX) kind = (call_kind)(rng_next(&rng) % KIND_COUNT);

        call_slot_t* slot = &slots[i % ASYNC_DEPTH];
        slot_reap(st, slot);

        for(uint64_t k = rng_next(&rng) & jmask; k != 0; k--) {
            __builtin_ia32_pause();
        }
        if(cmd.fault_max != 0) {
            lapic_fault_budget[me] = (uint8_t)(rng_next(&rng) % (cmd.fault_max + 1));
        }

        do_call(me, &rng, kind, dst, slot, i);
    }
    for(uint32_t s = 0; s < ASYNC_DEPTH; s++) {
        slot_reap(st, &slots[s]);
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

static void reset_stats(void) {
    for(uint32_t i = 0; i < n_active; i++) {
        memset(&stats[active[i]], 0, sizeof(cpu_stat_t));
        ipi_stats_reset(active[i]);
        lapic_fault_budget[active[i]] = 0;
    }
}

static void start_round(const round_cfg_t* c, uint32_t target, uint32_t gen) {
    reset_stats();
    __atomic_store_n(&round_sync.senders_done, 0, __ATOMIC_RELAXED);
    cmd.mode = c->mode;
    cmd.kind = c->kind;
    cmd.target = target;
    cmd.iters = c->iters;
    cmd.jitter_mask = c->jitter_mask;
    cmd.fault_max = (c->fault_max > 6) ? 6 : c->fault_max;
    cmd.hold_cycles = tsc_per_ms * c->hold_us / 1000;
    cmd.open_cycles = tsc_per_ms * 50 / 1000;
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

static void collect_result(round_result_t* r) {
    uint32_t shown = 0;
    memset(r, 0, sizeof(round_result_t));
    for(uint32_t si = 0; si < n_active; si++) {
        uint32_t s = active[si];
        cpu_stat_t* st = &stats[s];

        r->total_calls += st->calls;
        for(uint32_t k = 0; k < KIND_COUNT; k++) {
            r->kinds[k] += st->kinds[k];
        }
        r->lat_sum += st->lat_sum;
        r->errs += st->errs + st->herrs;
        if(st->errs + st->herrs != 0) r->last_err = st->last_err;
        r->bad_payload += st->bad_payload;
        r->wrong_cpu += st->wrong_cpu;
        r->dup += st->dup;
        r->if_set += st->if_set;
        r->if_lost += st->if_lost;
        r->bad_csd += st->bad_csd;
        r->bad_wait += st->bad_wait;
        r->bad_ran += st->bad_ran;
        if(st->lat_max > r->lat_max) {
            r->lat_max = st->lat_max;
            r->lat_cpu = s;
        }

        for(uint32_t di = 0; di < n_active; di++) {
            uint32_t d = active[di];
            uint32_t tx = st->tx[d] + st->htx[d];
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

static bool result_clean(const round_result_t* r) {
    return (r->mismatches == 0) && (r->errs == 0) && (r->bad_payload == 0) && (r->wrong_cpu == 0)
           && (r->dup == 0) && (r->if_lost == 0) && (r->bad_csd == 0) && (r->bad_wait == 0) && (r->bad_ran == 0);
}

static void report_errors(const round_result_t* r) {
    printf("\n@f   FAIL:@t mism=%u errs=%u (last -%u) bad_payload=%u bad_csd=%u wrong_cpu=%u badcalls=%u",
           r->mismatches, r->errs, (uint32_t)(-r->last_err), r->bad_payload, r->bad_csd, r->wrong_cpu, r->bad_calls);
    printf("\n   dup=%u if_lost=%u bad_wait=%u bad_ran=%u", r->dup, r->if_lost, r->bad_wait, r->bad_ran);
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
    printf("\n   calls=%u remote=%u irq_runs=%u (empty %u) ipis_sent=%u maxbatch=%u calls/irq x100=%u",
           clamp_u32(r->total_calls), clamp_u32(r->remote), clamp_u32(t->irq_runs),
           clamp_u32(t->empty_runs), clamp_u32(t->ipis_sent), clamp_u32(t->batch_max), calls_per_irq);
    printf("\n   lat avg=%u max=%u cycles (cpu %u)", lat_avg, clamp_u32(r->lat_max), r->lat_cpu);

    if(ok) {
        printf("\n@s   PASS");
    } else {
        report_errors(r);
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
    collect_result(&res);
    collect_ipi_stats(&t);
    for(uint32_t i = 0; i < n_active; i++) {
        bool is_target = (c->mode == MODE_A2O) && (active[i] == target);
        if(stats[active[i]].calls != (is_target ? 0 : c->iters)) res.bad_calls++;
    }

    bool stats_ok = (t.batch_total == res.remote) && (t.irq_runs <= t.ipis_sent);
    bool kind_ok = true;
    for(uint32_t k = 0; k < KIND_COUNT; k++) {
        if(c->kind == CALL_MIX) {
            if(res.kinds[k] == 0) kind_ok = false;
        } else if(res.kinds[k] != ((k == c->kind) ? res.total_calls : 0)) kind_ok = false;
    }

    bool ok = stats_ok && kind_ok && result_clean(&res) && (res.bad_calls == 0);
    if(!ok || !soak_quiet) report_round(idx, c, target, &res, &t, ok);
    return ok;
}

static void expect(bool cond, const char* what, uint32_t* bad) {
    if(cond) return;
    printf("\n@f[IPI-T] API: %s", what);
    (*bad)++;
}

static void block_fn(void* arg) {
    gate_t* g = arg;
    __atomic_store_n(&g->entered, 1, __ATOMIC_RELEASE);
    uint64_t deadline = rdtsc() + g->hold_cycles;
    while(!__atomic_load_n(&g->release, __ATOMIC_ACQUIRE) && rdtsc() < deadline) {
        __builtin_ia32_pause();
    }
    __atomic_store_n(&g->done, 1, __ATOMIC_RELEASE);
}

static void gate_close(uint32_t cpu, uint32_t ms, uint32_t* bad) {
    gate.entered = 0;
    gate.release = 0;
    gate.done = 0;
    gate.hold_cycles = tsc_per_ms * ms;
    expect(ipi_call_async(cpu, &gate.csd, block_fn, &gate) == 0, "gate not queued", bad);
    expect(wait_u32(&gate.entered, 1), "gate never entered", bad);
}

static void gate_open(void) {
    __atomic_store_n(&gate.release, 1, __ATOMIC_RELEASE);
}

static void order_fn(void* arg) {
    uint32_t n = __atomic_load_n(&order_n, __ATOMIC_RELAXED);
    if(n < BATCH_LEN) order_log[n] = (uint32_t)(uintptr_t)arg;
    __atomic_store_n(&order_n, n + 1, __ATOMIC_RELEASE);
}

static void order_reset(void) {
    memset(order_log, 0xFF, sizeof(order_log));
    __atomic_store_n(&order_n, 0, __ATOMIC_RELEASE);
}

static bool order_is_fifo(uint32_t n) {
    for(uint32_t i = 0; i < n; i++) {
        if(order_log[i] != i) return false;
    }
    return true;
}

static void api_multi(uint32_t me, const cpumask_t* want) {
    payload_init(&api_p, me, TARGET_ALL, 0);
    cpumask_copy(&api_p.want, want);
    api_p.pending = 0;
    for(uint32_t i = 0; i < n_active; i++) {
        if(cpumask_test_cpu(active[i], want)) api_p.pending++;
    }
}

static void test_nobody(uint32_t me, uint32_t* bad) {
    cpumask_t offline;
    cpumask_zero(&offline);
    payload_init(&api_p, me, me, 0);
    for(uint32_t i = 0; i < nr_cpu_ids; i++) {
        if(cpu_is_online(smp_get_percpu(i))) continue;
        __cpumask_set_cpu(i, &offline);
        csd_t csd = CSD_INIT;
        expect(ipi_call(i, test_fn, &api_p) == -ENODEV, "offline sync: no -ENODEV", bad);
        expect(ipi_call_async(i, &csd, test_fn, &api_p) == -ENODEV, "offline async: no -ENODEV", bad);
        expect(csd.flags == 0 && csd.func == NULL, "offline async: csd touched", bad);
    }

    ipi_stats_t before, after;
    collect_ipi_stats(&before);
    cpumask_t empty, self;
    cpumask_zero(&empty);
    cpumask_zero(&self);
    __cpumask_set_cpu(me, &self);
    ipi_call_many(&offline, test_fn, &api_p, true);
    ipi_call_many(&empty, test_fn, &api_p, true);
    ipi_call_many(&self, test_fn, &api_p, true);
    ipi_call_many(&self, test_fn, &api_p, false);
    collect_ipi_stats(&after);
    expect(api_p.pending == 1, "empty/self/offline mask ran a callback", bad);
    expect(after.ipis_sent == before.ipis_sent, "empty/self/offline mask sent an IPI", bad);
}

static void test_self(uint32_t me, uint32_t* bad) {
    payload_init(&api_p, me, me, 0);
    expect(ipi_call(me, test_fn, &api_p) == 0 && api_p.pending == 0, "self sync not run", bad);
    expect(read_rflags() & RFLAGS_IF, "self sync lost IF", bad);

    api_csd = (csd_t)CSD_INIT;
    payload_init(&api_p, me, me, 0);
    api_p.csd = &api_csd;
    expect(ipi_call_async(me, &api_csd, test_fn, &api_p) == 0 && api_p.pending == 0, "self async not run", bad);
    expect(api_csd.flags == 0 && api_csd.func == NULL, "self async: csd written", bad);
    expect(read_rflags() & RFLAGS_IF, "self async lost IF", bad);

    payload_init(&api_p, me, me, 0);
    __asm__ volatile("cli");
    int ret = ipi_call_async(me, &api_csd, test_fn, &api_p);
    bool if_on = (read_rflags() & RFLAGS_IF) != 0;
    __asm__ volatile("sti");
    expect(ret == 0 && api_p.pending == 0 && !if_on, "self async with IF=0", bad);

    for(uint32_t i = 0; i < 2; i++) {
        csd_t busy = CSD_INIT;
        busy.flags = CSD_BUSY;
        payload_init(&api_p, me, active[i], 0);
        ret = ipi_call_async(active[i], &busy, test_fn, &api_p);
        expect(ret == -EBUSY && api_p.pending == 1, "busy csd: no -EBUSY", bad);
        expect(busy.flags == CSD_BUSY && busy.next == NULL && busy.func == NULL && busy.arg == NULL,
               "busy csd touched", bad);
    }

    uint32_t t = active[1];
    payload_init(&api_p, me, t, 0);
    api_p.csd = &api_csd;
    __asm__ volatile("cli");
    ret = ipi_call_async(t, &api_csd, test_fn, &api_p);
    if_on = (read_rflags() & RFLAGS_IF) != 0;
    __asm__ volatile("sti");
    expect(ret == 0 && !if_on && wait_u32(&api_p.pending, 0), "remote async with IF=0", bad);
}

static void test_retry(uint32_t me, uint32_t* bad) {
    uint32_t t = active[1];
    cpumask_t one;
    cpumask_zero(&one);
    __cpumask_set_cpu(t, &one);

    for(uint32_t k = 0; k < 3; k++) {
        ipi_stats_t before, after;
        ipi_stats_get(t, &before);
        if(k == 2) {
            api_multi(me, &one);
        } else payload_init(&api_p, me, t, 0);
        lapic_fault_budget[me] = 6;
        if(k == 0) {
            expect(ipi_call(t, test_fn, &api_p) == 0, "retry: sync failed", bad);
        } else if(k == 1) {
            expect(ipi_call_async(t, &api_csd, test_fn, &api_p) == 0, "retry: async failed", bad);
        } else ipi_call_many(&one, test_fn, &api_p, true);
        expect(lapic_fault_budget[me] == 0, "retry: injected failures not consumed", bad);
        expect(wait_u32(&api_p.pending, 0), "retry: callback never ran", bad);
        ipi_stats_get(t, &after);
        expect(after.ipis_sent == before.ipis_sent + 1, "retry: ipis_sent", bad);
        lapic_fault_budget[me] = 0;
    }
}

static void test_spurious(uint32_t* bad) {
    uint32_t t = active[1];
    ipi_stats_t before, after;
    ipi_stats_get(t, &before);
    int ret = lapic_send_ipi(IPI_TARGET_ONE, smp_get_percpu(t)->apic_id, IPI_MODE_FIXED, VEC_IPI_CALL);
    expect(ret == 0, "spurious: IPI not sent", bad);
    uint64_t deadline = timeout_ms(1000);
    do {
        __builtin_ia32_pause();
        ipi_stats_get(t, &after);
    } while(after.empty_runs == before.empty_runs && rdtsc() < deadline);
    expect(after.empty_runs > before.empty_runs, "spurious: empty run not seen", bad);
}

static void test_batch(uint32_t* bad) {
    uint32_t t = active[1];
    ipi_stats_t before, after;
    order_reset();
    gate_close(t, 1000, bad);
    ipi_stats_get(t, &before);
    for(uint32_t i = 0; i < BATCH_LEN; i++) {
        batch_csd[i] = (csd_t)CSD_INIT;
        expect(ipi_call_async(t, &batch_csd[i], order_fn, (void*)(uintptr_t)i) == 0, "batch: not queued", bad);
    }
    expect(ipi_call_async(t, &batch_csd[0], order_fn, NULL) == -EBUSY, "batch: queued csd not busy", bad);
    expect(!__atomic_load_n(&gate.done, __ATOMIC_ACQUIRE), "batch: async call waited", bad);
    gate_open();
    expect(wait_u32(&order_n, BATCH_LEN), "batch: callbacks missing", bad);
    ipi_stats_get(t, &after);
    expect(order_is_fifo(BATCH_LEN), "batch: not FIFO", bad);
    expect(after.ipis_sent == before.ipis_sent + 1, "batch: expected a single IPI", bad);
    expect(after.irq_runs == before.irq_runs + 1, "batch: expected a single handler run", bad);
    expect(after.batch_total == before.batch_total + BATCH_LEN, "batch: batch_total", bad);
    expect(after.batch_max >= BATCH_LEN, "batch: batch_max", bad);
}

static void test_many(uint32_t me, uint32_t* bad) {
    uint32_t t = active[1];
    cpumask_t one;
    cpumask_zero(&one);
    __cpumask_set_cpu(t, &one);

    order_reset();
    gate_close(t, 1000, bad);
    ipi_call_many(&one, order_fn, (void*)0, false);
    expect(!__atomic_load_n(&gate.done, __ATOMIC_ACQUIRE) && order_n == 0, "many-nw waited", bad);
    gate_open();
    expect(wait_u32(&order_n, 1), "many-nw: callback missing", bad);

    order_reset();
    gate_close(t, 2, bad);
    ipi_call_many(&one, order_fn, (void*)0, false);
    ipi_call_many(&one, order_fn, (void*)1, false);
    expect(__atomic_load_n(&gate.done, __ATOMIC_ACQUIRE), "csd_lock did not wait", bad);
    expect(wait_u32(&order_n, 2) && order_is_fifo(2), "csd_lock: callbacks lost or reordered", bad);

    order_reset();
    gate_close(t, 2, bad);
    api_csd = (csd_t)CSD_INIT;
    expect(ipi_call_async(t, &api_csd, order_fn, (void*)0) == 0, "mixed batch: not queued", bad);
    ipi_call_many(&one, order_fn, (void*)1, true);
    expect(order_n == 2 && order_is_fifo(2), "mixed batch: wait returned early or reordered", bad);

    cpumask_t all;
    cpumask_copy(&all, &cpu_online_mask);
    gate_close(t, 1000, bad);
    api_multi(me, &all);
    ipi_on_each_cpu(test_fn, &api_p, false);
    expect(cpumask_test_cpu(me, &api_p.ran), "each-nw: local call missing", bad);
    expect(!cpumask_test_cpu(t, &api_p.ran), "each-nw waited", bad);
    expect(read_rflags() & RFLAGS_IF, "each-nw lost IF", bad);
    gate_open();
    expect(wait_u32(&api_p.pending, 0), "each-nw: callbacks missing", bad);

    gate_close(t, 2, bad);
    api_multi(me, &all);
    ipi_on_each_cpu(test_fn, &api_p, true);
    expect(api_p.pending == 0, "each returned before its callbacks", bad);
    expect(read_rflags() & RFLAGS_IF, "each lost IF", bad);
}

static void test_partial_ipi(uint32_t me, uint32_t* bad) {
    if(n_active < 3) return;
    uint32_t a = active[1];
    uint32_t b = active[2];
    cpumask_t two;
    cpumask_zero(&two);
    __cpumask_set_cpu(a, &two);
    __cpumask_set_cpu(b, &two);

    order_reset();
    gate_close(a, 1000, bad);
    api_csd = (csd_t)CSD_INIT;
    expect(ipi_call_async(a, &api_csd, order_fn, (void*)0) == 0, "partial: not queued", bad);

    ipi_stats_t a0, a1, b0, b1;
    ipi_stats_get(a, &a0);
    ipi_stats_get(b, &b0);
    api_multi(me, &two);
    ipi_call_many(&two, test_fn, &api_p, false);
    ipi_stats_get(a, &a1);
    ipi_stats_get(b, &b1);
    expect(a1.ipis_sent == a0.ipis_sent, "partial: IPI sent to a non-empty queue", bad);
    expect(b1.ipis_sent == b0.ipis_sent + 1, "partial: no IPI to the empty queue", bad);
    gate_open();
    expect(wait_u32(&api_p.pending, 0) && wait_u32(&order_n, 1), "partial: callbacks missing", bad);
}

static void ask_fn(void* arg) {
    (void)arg;
    if(ipi_call_async(active[0], &api_csd, order_fn, (void*)0) != 0) order_fn((void*)1);
}

static void test_from_handler(uint32_t me, uint32_t* bad) {
    order_reset();
    api_csd = (csd_t)CSD_INIT;
    expect(ipi_call(active[1], ask_fn, NULL) == 0, "reply: sync failed", bad);
    expect(wait_u32(&order_n, 1) && order_is_fifo(1), "reply from sync callback lost", bad);

    api_csd = (csd_t)CSD_INIT;
    payload_init(&api_p, me, active[1], 1);
    api_p.csd = &api_csd;
    api_p.hops = 4 * n_active;
    expect(ipi_call_async(active[1], &api_csd, test_fn, &api_p) == 0, "ring: not queued", bad);
    expect(wait_u32(&api_p.pending, 0) && api_p.hops == 0, "ring: broken", bad);
    expect(api_csd.flags == 0, "ring: csd left busy", bad);
}

static bool test_api(void) {
    uint32_t me = get_percpu()->cpu_id;
    uint32_t bad = 0;
    reset_stats();
    gate.csd = (csd_t)CSD_INIT;
    api_csd = (csd_t)CSD_INIT;

    test_nobody(me, &bad);
    test_self(me, &bad);
    test_retry(me, &bad);
    test_spurious(&bad);
    test_batch(&bad);
    test_many(me, &bad);
    test_partial_ipi(me, &bad);
    test_from_handler(me, &bad);

    for(uint32_t i = 0; i < n_active; i++) {
        cpu_stat_t* st = &stats[active[i]];
        expect(st->bad_payload == 0, "bad payload", &bad);
        expect(st->wrong_cpu == 0, "wrong cpu", &bad);
        expect(st->dup == 0, "duplicated callback", &bad);
        expect(st->bad_csd == 0, "csd busy inside async callback", &bad);
        expect(st->herrs == 0, "send from callback failed", &bad);
    }
    if(bad == 0 && !soak_quiet) printf("\n@s[IPI-T] API: all deterministic checks ok");
    return bad == 0;
}

#if IPI_TEST_PANIC != 0
    static void nop_fn(void* arg) {
        (void)arg;
    }

    static void stuck_fn(void* arg) {
        (void)arg;
        spin_until(rdtsc() + tsc_per_ms * 7000);
    }

    static void test_panic(void) {
        uint32_t t = active[1];
        csd_t csd = CSD_INIT;
        cpumask_t one;
        cpumask_zero(&one);
        __cpumask_set_cpu(t, &one);
        printf("\n@i[IPI-T]: panic case %u, a BUG/panic is expected now", (uint32_t)IPI_TEST_PANIC);

        switch(IPI_TEST_PANIC) {
            case 1: __asm__ volatile("cli"); ipi_call(t, nop_fn, NULL); break;
            case 2: ipi_call(nr_cpu_ids, nop_fn, NULL); break;
            case 3: ipi_call(t, NULL, NULL); break;
            case 4: ipi_call_async(nr_cpu_ids, &csd, nop_fn, NULL); break;
            case 5: ipi_call_async(t, NULL, nop_fn, NULL); break;
            case 6: ipi_call_async(t, &csd, NULL, NULL); break;
            case 7: __asm__ volatile("cli"); ipi_call_many(&one, nop_fn, NULL, true); break;
            case 8: ipi_call_many(NULL, nop_fn, NULL, true); break;
            case 9: ipi_call_many(&one, NULL, NULL, true); break;
            case 10: __asm__ volatile("cli"); ipi_on_each_cpu(nop_fn, NULL, true); break;
            case 11: ipi_on_each_cpu(NULL, NULL, true); break;
            case 12: lapic_fault_budget[get_percpu()->cpu_id] = 7; ipi_call(t, nop_fn, NULL); break;
            case 13: ipi_call(t, stuck_fn, NULL); break;
            default: break;
        }
        __asm__ volatile("sti");
        printf("\n@f[IPI-T]: panic case %u did NOT halt", (uint32_t)IPI_TEST_PANIC);
    }
#endif

bool ipi_selftest(void) {
    n_active = 0;
    for(uint32_t i = 0; i < nr_cpu_ids; i++) {
        if(cpu_is_online(smp_get_percpu(i))) {
            active[n_active++] = i;
        }
    }
    printf("\n@s[IPI-T]: Starting, %u CPUs online", n_active);
    if(n_active < 2 || active[0] != 0) {
        printf("\n@f[IPI-T]: need the BSP (id 0) plus at least one AP");
        return false;
    }
    if(n_active < 3) printf("\n@i[IPI-T]: partial IPI test needs 3 CPUs, skipped");

    /* timeout_ms() returns an absolute TSC deadline */
    tsc_per_ms = (timeout_ms(100) - rdtsc()) / 100;
    if(tsc_per_ms == 0) {
        printf("\n@f[IPI-T]: bad tsc calibration");
        return false;
    }

    #if IPI_TEST_PANIC != 0
        test_panic();
        return false;
    #endif

    bool ok = true;
    soak_quiet = true;
    for(uint32_t pass = 1; ok && pass <= SOAK_PASSES; pass++) {
        ok = test_api();
        for(uint32_t i = 0; ok && i < PLAN_COUNT; i++) {
            ok = run_round(i, &plan[i]);
        }
        if(!ok) {
            printf("\n@f[IPI-T]: failed in pass %u", pass);
        } else if(pass % 5 == 0) {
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