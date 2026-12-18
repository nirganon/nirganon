/*
 * Self-written approximations of the hidden tests H1–H22, based on their
 * one-line descriptions in Assignment2.pdf. NOT the official tests.
 *
 * Linked with -Wl,--wrap=malloc,calloc,free,pthread_create,pthread_join,cache_read
 * so we can count/fail allocations, inject thread failures, and see which
 * worker performs each read.
 *
 * Usage: ./hidden_like            run every case
 *        ./hidden_like H17 H19    run selected cases
 */
#define _GNU_SOURCE
#include "cache.h"
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* ------------------------------------------------------------------ */
/* Allocation wrappers                                                 */
/* ------------------------------------------------------------------ */
void *__real_malloc(size_t n);
void *__real_calloc(size_t n, size_t m);
void __real_free(void *p);

static int tracking;          /* count only while 1 */
static long alloc_calls;      /* malloc + calloc calls while tracking */
static long live;             /* outstanding allocations while tracking */
static long fail_at = -1;     /* 1-based allocation call to fail */

static void track_reset(void) { alloc_calls = 0; live = 0; fail_at = -1; }

void *__wrap_malloc(size_t n)
{
    if (!tracking) return __real_malloc(n);
    if (++alloc_calls == fail_at) return NULL;
    void *p = __real_malloc(n);
    if (p) live++;
    return p;
}

void *__wrap_calloc(size_t n, size_t m)
{
    if (!tracking) return __real_calloc(n, m);
    if (++alloc_calls == fail_at) return NULL;
    void *p = __real_calloc(n, m);
    if (p) live++;
    return p;
}

void __wrap_free(void *p)
{
    if (tracking && p) live--;
    __real_free(p);
}

/* ------------------------------------------------------------------ */
/* Thread wrappers                                                     */
/* ------------------------------------------------------------------ */
int __real_pthread_create(pthread_t *, const pthread_attr_t *,
                          void *(*)(void *), void *);
int __real_pthread_join(pthread_t, void **);

static int create_calls, join_calls;
static int create_fail_at = -1; /* 0-based create call to fail */
static int join_fail;           /* report failure from join (after joining) */
static char events[32];
static int nev;

typedef struct { void *(*fn)(void *); void *arg; int idx; } tramp_t;
static tramp_t tramp[8];
static __thread int my_worker = -1;

static void *trampoline(void *p)
{
    tramp_t *t = p;
    my_worker = t->idx;
    return t->fn(t->arg);
}

int __wrap_pthread_create(pthread_t *th, const pthread_attr_t *attr,
                          void *(*fn)(void *), void *arg)
{
    int idx = create_calls++;
    if (nev < 31) events[nev++] = 'C';
    if (idx == create_fail_at) return EAGAIN;
    if (idx >= 8) return EAGAIN;
    tramp[idx].fn = fn;
    tramp[idx].arg = arg;
    tramp[idx].idx = idx;
    return __real_pthread_create(th, attr, trampoline, &tramp[idx]);
}

int __wrap_pthread_join(pthread_t th, void **ret)
{
    join_calls++;
    if (nev < 31) events[nev++] = 'J';
    int rc = __real_pthread_join(th, ret);
    return join_fail ? EINVAL : rc;
}

/* cache_read wrapper: logs which worker reads which address, in order */
int __real_cache_read(cache_t *, const uint8_t *, size_t, size_t, uint8_t *);

#define LOGCAP 8192
static size_t log_addr[2][LOGCAP];
static size_t log_n[2];
static int in_parallel;
static int main_thread_reads;
static int extra_worker_reads;

int __wrap_cache_read(cache_t *c, const uint8_t *ram, size_t n, size_t a,
                      uint8_t *res)
{
    if (my_worker == 0 || my_worker == 1) {
        if (log_n[my_worker] < LOGCAP)
            log_addr[my_worker][log_n[my_worker]++] = a;
    } else if (my_worker > 1) {
        extra_worker_reads++;
    } else if (in_parallel) {
        main_thread_reads++;
    }
    return __real_cache_read(c, ram, n, a, res);
}

static void thread_reset(void)
{
    create_calls = join_calls = 0;
    create_fail_at = -1;
    join_fail = 0;
    nev = 0;
    memset(events, 0, sizeof events);
    log_n[0] = log_n[1] = 0;
    main_thread_reads = extra_worker_reads = 0;
}

static int par(cache_t *c, const uint8_t *ram, size_t n, const size_t *rq,
               size_t cnt, uint8_t *res)
{
    in_parallel = 1;
    int rc = cache_read_parallel(c, ram, n, rq, cnt, res);
    in_parallel = 0;
    return rc;
}

/* ------------------------------------------------------------------ */
/* Test harness                                                        */
/* ------------------------------------------------------------------ */
static int case_fail;
#define CHECK(cond)                                                      \
    do {                                                                 \
        if (!(cond)) {                                                   \
            if (case_fail < 5)                                           \
                fprintf(stderr, "    %s:%d: %s\n", __FILE__, __LINE__,   \
                        #cond);                                          \
            case_fail++;                                                 \
        }                                                                \
    } while (0)

static uint64_t rng = 88172645463325252ull;
static uint64_t rnd(void)
{
    rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
    return rng;
}

/* ---- a cache built by hand (like the checker's own Cache in Tasks 2-4) */
typedef struct { cache_t c; cache_line_t *lines; uint8_t *pool; } manual_t;

static cache_t *manual_cache(unsigned s, unsigned t, unsigned b, size_t E)
{
    manual_t *m = calloc(1, sizeof *m);
    m->c.s = s; m->c.t = t; m->c.b = b; m->c.E = E;
    m->c.S = (size_t)1 << s; m->c.B = (size_t)1 << b;
    m->lines = calloc(m->c.S * E, sizeof(cache_line_t));
    m->pool = calloc(m->c.S * E * m->c.B, 1);
    m->c.sets = malloc(m->c.S * sizeof(cache_line_t *));
    /* sets deliberately in reverse memory order, to catch code that assumes
       sets[i] == sets[0] + i*E */
    for (size_t i = 0; i < m->c.S; i++)
        m->c.sets[i] = m->lines + (m->c.S - 1 - i) * E;
    for (size_t k = 0; k < m->c.S * E; k++)
        m->lines[k].block = m->pool + k * m->c.B;
    m->c.block_pool = NULL;
    return &m->c;
}

static void manual_free(cache_t *c)
{
    manual_t *m = (manual_t *)c;
    free(m->pool); free(m->lines); free(m->c.sets); free(m);
}

/* ---- reference model ---------------------------------------------- */
typedef struct {
    unsigned s, t, b; size_t S, E, B;
    uint8_t *valid; uint32_t *freq; size_t *tag; uint8_t *data;
} model_t;

static void model_init(model_t *m, unsigned s, unsigned t, unsigned b, size_t E)
{
    m->s = s; m->t = t; m->b = b; m->E = E;
    m->S = (size_t)1 << s; m->B = (size_t)1 << b;
    m->valid = calloc(m->S * E, 1);
    m->freq = calloc(m->S * E, sizeof(uint32_t));
    m->tag = calloc(m->S * E, sizeof(size_t));
    m->data = calloc(m->S * E * m->B, 1);
}

static void model_free(model_t *m)
{
    free(m->valid); free(m->freq); free(m->tag); free(m->data);
}

/* copy model state into a cache (used to start from an occupied state) */
static void model_to_cache(const model_t *m, cache_t *c)
{
    for (size_t i = 0; i < m->S; i++)
        for (size_t j = 0; j < m->E; j++) {
            size_t k = i * m->E + j;
            c->sets[i][j].valid = m->valid[k];
            c->sets[i][j].frequency = m->freq[k];
            c->sets[i][j].tag = m->tag[k];
            memcpy(c->sets[i][j].block, m->data + k * m->B, m->B);
        }
}

static int model_access(model_t *m, uint8_t *ram, size_t addr, int write,
                        uint8_t value, uint8_t *out)
{
    size_t off = addr & (m->B - 1);
    size_t set = (addr >> m->b) & (m->S - 1);
    size_t tag = addr >> (m->s + m->b);
    size_t base = addr - off;
    size_t k0 = set * m->E;
    for (size_t j = 0; j < m->E; j++) {
        size_t k = k0 + j;
        if (m->valid[k] && m->tag[k] == tag) {
            if (m->freq[k] < UINT32_MAX) m->freq[k]++;
            if (write) { m->data[k * m->B + off] = value; ram[addr] = value; }
            else *out = m->data[k * m->B + off];
            return 0;
        }
    }
    size_t victim = SIZE_MAX;
    for (size_t j = 0; j < m->E; j++)
        if (!m->valid[k0 + j]) { victim = j; break; }
    if (victim == SIZE_MAX) {
        victim = 0;
        for (size_t j = 1; j < m->E; j++)
            if (m->freq[k0 + j] < m->freq[k0 + victim]) victim = j;
    }
    size_t k = k0 + victim;
    memcpy(m->data + k * m->B, ram + base, m->B);
    m->valid[k] = 1; m->freq[k] = 1; m->tag[k] = tag;
    if (write) { m->data[k * m->B + off] = value; ram[addr] = value; }
    else *out = m->data[k * m->B + off];
    return 0;
}

static int same_state(const model_t *m, const cache_t *c)
{
    for (size_t i = 0; i < m->S; i++)
        for (size_t j = 0; j < m->E; j++) {
            size_t k = i * m->E + j;
            const cache_line_t *l = &c->sets[i][j];
            if (l->valid != m->valid[k] || l->frequency != m->freq[k] ||
                l->tag != m->tag[k] ||
                memcmp(l->block, m->data + k * m->B, m->B) != 0)
                return 0;
        }
    return 1;
}

static int same_cache(const cache_t *a, const cache_t *b)
{
    for (size_t i = 0; i < a->S; i++)
        for (size_t j = 0; j < a->E; j++) {
            const cache_line_t *x = &a->sets[i][j], *y = &b->sets[i][j];
            if (x->valid != y->valid || x->frequency != y->frequency ||
                x->tag != y->tag || memcmp(x->block, y->block, a->B) != 0)
                return 0;
        }
    return 1;
}

/* deep copy of a cache's state into a model, for "unchanged" checks */
static void cache_to_model(const cache_t *c, model_t *m)
{
    model_init(m, c->s, c->t, c->b, c->E);
    for (size_t i = 0; i < m->S; i++)
        for (size_t j = 0; j < m->E; j++) {
            size_t k = i * m->E + j;
            m->valid[k] = c->sets[i][j].valid;
            m->freq[k] = c->sets[i][j].frequency;
            m->tag[k] = c->sets[i][j].tag;
            memcpy(m->data + k * m->B, c->sets[i][j].block, m->B);
        }
}

static uint8_t *rand_ram(size_t n)
{
    uint8_t *r = malloc(n);
    for (size_t i = 0; i < n; i++) r[i] = (uint8_t)rnd();
    return r;
}

/* random small configuration (address space up to 2^9 bytes) */
static void rand_cfg(unsigned *s, unsigned *t, unsigned *b, size_t *E)
{
    *s = rnd() % 4; *t = rnd() % 4; *b = rnd() % 3; *E = 1 + rnd() % 4;
}

/* random mixed read/write run against the model; returns mismatch count */
static int model_run(int manual, int writes, int iters, int len, int addr_mode)
{
    int bad = 0;
    for (int it = 0; it < iters; it++) {
        unsigned s, t, b; size_t E;
        rand_cfg(&s, &t, &b, &E);
        size_t n = (size_t)1 << (s + t + b);
        uint8_t *ram = rand_ram(n);
        uint8_t *mram = malloc(n); memcpy(mram, ram, n);
        cache_t *c = manual ? manual_cache(s, t, b, E) : cache_create(s, t, b, E);
        model_t m; model_init(&m, s, t, b, E);
        for (int q = 0; q < len; q++) {
            size_t a;
            if (addr_mode == 1 && q % 3 == 0) a = (q % 2) ? n - 1 : 0;
            else a = rnd() % n;
            int w = writes && (rnd() % 2);
            uint8_t v = (uint8_t)rnd();
            uint8_t r1 = 0x5A, r2 = 0x5A;
            int rc1 = w ? cache_write(c, ram, n, a, v)
                        : cache_read(c, ram, n, a, &r1);
            int rc2 = model_access(&m, mram, a, w, v, &r2);
            if (rc1 != rc2 || r1 != r2 || memcmp(ram, mram, n) != 0 ||
                !same_state(&m, c)) {
                if (bad == 0)
                    fprintf(stderr, "    mismatch: s=%u t=%u b=%u E=%zu "
                            "op#%d %s addr=%zu\n", s, t, b, E, q,
                            w ? "write" : "read", a);
                bad++;
                break;
            }
        }
        if (manual) manual_free(c); else cache_destroy(c);
        model_free(&m); free(ram); free(mram);
    }
    return bad;
}

/* ================================================================== */
/* Task 1                                                              */
/* ================================================================== */
static void H1(void) /* separate allocations for sets and data */
{
    unsigned cfg[][4] = {{2, 1, 2, 3}, {0, 0, 0, 1}, {3, 2, 4, 2}, {1, 0, 3, 5}};
    for (size_t q = 0; q < 4; q++) {
        unsigned s = cfg[q][0], t = cfg[q][1], b = cfg[q][2]; size_t E = cfg[q][3];
        size_t S = (size_t)1 << s, B = (size_t)1 << b;
        track_reset(); tracking = 1;
        cache_t *c = cache_create(s, t, b, E);
        tracking = 0;
        CHECK(c != NULL);
        if (!c) continue;
        CHECK(alloc_calls == (long)(2 + S + S * E));
        CHECK(c->block_pool == NULL);
        /* sets arrays don't overlap each other */
        for (size_t i = 0; i < S; i++)
            for (size_t k = i + 1; k < S; k++) {
                char *a = (char *)c->sets[i], *z = (char *)c->sets[k];
                CHECK(a + E * sizeof(cache_line_t) <= z ||
                      z + E * sizeof(cache_line_t) <= a);
            }
        /* blocks don't overlap; writing one leaves the others zero */
        for (size_t i = 0; i < S; i++)
            for (size_t j = 0; j < E; j++) {
                memset(c->sets[i][j].block, 0xFF, B);
                for (size_t i2 = 0; i2 < S; i2++)
                    for (size_t j2 = 0; j2 < E; j2++)
                        if (i2 != i || j2 != j)
                            for (size_t x = 0; x < B; x++)
                                CHECK(c->sets[i2][j2].block[x] == 0);
                memset(c->sets[i][j].block, 0, B);
            }
        tracking = 1; cache_destroy(c); tracking = 0;
        CHECK(live == 0);
    }
}

static void H2(void) /* freeing and NULL handling */
{
    cache_destroy(NULL);
    for (int it = 0; it < 50; it++) {
        unsigned s, t, b; size_t E;
        rand_cfg(&s, &t, &b, &E);
        track_reset(); tracking = 1;
        cache_t *c = cache_create(s, t, b, E);
        cache_destroy(c);
        tracking = 0;
        CHECK(c != NULL);
        CHECK(live == 0);
    }
    /* destroy after use */
    cache_t *c = cache_create(2, 2, 2, 2);
    uint8_t ram[64] = {0}, r;
    cache_read(c, ram, 64, 45, &r);
    cache_write(c, ram, 64, 3, 7);
    track_reset(); tracking = 1;
    cache_destroy(c);
    tracking = 0;
    CHECK(live == -(long)(2 + 4 + 8)); /* frees everything it owns */
}

static void H3(void) /* invalid input and representability bounds */
{
    const unsigned W = (unsigned)(sizeof(size_t) * CHAR_BIT);
    struct { unsigned s, t, b; size_t E; int ok; } cs[] = {
        {2, 2, 2, 0, 0},                                   /* E == 0 */
        {W, 0, 0, 1, 0}, {0, W, 0, 1, 0}, {0, 0, W, 1, 0}, /* field == W */
        {W / 2, W / 2, 0, 1, 0},                           /* sum == W */
        {20, 20, 24, 1, 0},
        {UINT_MAX, 1, 0, 1, 0},                            /* sum wraps */
        {UINT_MAX / 2 + 1, UINT_MAX / 2 + 1, 0, 1, 0},     /* sum wraps to 0 */
        {0, 1, UINT_MAX, 1, 0},
        {W - 3, 0, 0, 1, 0},          /* S * sizeof(ptr) overflows */
        {0, 0, 0, SIZE_MAX / sizeof(cache_line_t) + 1, 0}, /* E*sizeof overflows */
        {0, 0, 0, SIZE_MAX, 0},
        {W - 6, 0, 0, (size_t)1 << 7, 0},                  /* S*E overflows */
        {0, 0, W - 2, 4, 0},                               /* E*B overflows */
        {W - 30, 0, 20, (size_t)1 << 11, 0},               /* S*E*B overflows */
        /* valid edge cases */
        {0, 0, 0, 1, 1},
        {0, W - 1, 0, 1, 1},                               /* s+t+b == W-1 */
        {0, 0, 0, 9, 1},                                   /* E > 2^t */
        {1, 1, 0, 5, 1},
    };
    for (size_t q = 0; q < sizeof cs / sizeof cs[0]; q++) {
        track_reset(); tracking = 1;
        cache_t *c = cache_create(cs[q].s, cs[q].t, cs[q].b, cs[q].E);
        tracking = 0;
        if (cs[q].ok) {
            CHECK(c != NULL);
            if (c) {
                CHECK(c->S == ((size_t)1 << cs[q].s) && c->E == cs[q].E);
                tracking = 1; cache_destroy(c); tracking = 0;
            }
        } else {
            if (c != NULL)
                fprintf(stderr, "    accepted invalid case #%zu\n", q);
            CHECK(c == NULL);
            CHECK(alloc_calls == 0); /* rejected before allocating */
        }
        CHECK(live == 0);
    }
}

static void H4(void) /* cleanup after an allocation failure */
{
    unsigned cfg[][4] = {{2, 1, 2, 3}, {0, 0, 0, 1}, {1, 3, 1, 4}, {3, 0, 2, 2}};
    for (size_t q = 0; q < 4; q++) {
        size_t S = (size_t)1 << cfg[q][0], E = cfg[q][3];
        long total = (long)(2 + S + S * E);
        for (long k = 1; k <= total + 1; k++) {
            track_reset(); fail_at = k; tracking = 1;
            cache_t *c = cache_create(cfg[q][0], cfg[q][1], cfg[q][2], E);
            tracking = 0;
            if (k <= total) {
                CHECK(c == NULL);
                CHECK(live == 0);
                if (live != 0)
                    fprintf(stderr, "    leak of %ld after failing alloc #%ld\n",
                            live, k);
            } else {
                CHECK(c != NULL);
                tracking = 1; cache_destroy(c); tracking = 0;
                CHECK(live == 0);
            }
        }
    }
}

/* ================================================================== */
/* Task 2                                                              */
/* ================================================================== */
static void H5(void) /* address mapping and edge addresses (reads only) */
{
    CHECK(model_run(0, 0, 300, 80, 1) == 0);
    CHECK(model_run(1, 0, 300, 80, 1) == 0);
    /* the PDF example */
    uint8_t ram[64] = {0}, r = 0;
    ram[44] = 0x08; ram[45] = 0xA6; ram[46] = 0xC1; ram[47] = 0x7E;
    cache_t *c = manual_cache(2, 2, 2, 2);
    CHECK(cache_read(c, ram, 64, 45, &r) == 0 && r == 0xA6);
    CHECK(c->sets[3][0].valid == 1 && c->sets[3][0].tag == 2);
    CHECK(cache_read(c, ram, 64, 46, &r) == 0 && r == 0xC1);
    CHECK(c->sets[3][0].frequency == 2 && c->sets[3][1].valid == 0);
    manual_free(c);
}

static void H6(void) /* choosing a free line and copying the data */
{
    uint8_t ram[64];
    for (int i = 0; i < 64; i++) ram[i] = (uint8_t)(0x40 + i);
    cache_t *c = manual_cache(2, 2, 2, 3);
    /* set 1: way 0 valid (other tag), way 1 free, way 2 free */
    c->sets[1][0].valid = 1; c->sets[1][0].tag = 3; c->sets[1][0].frequency = 9;
    memset(c->sets[1][0].block, 0xEE, 4);
    uint8_t r;
    CHECK(cache_read(c, ram, 64, 0x04 | 2, &r) == 0); /* set 1 tag 0 off 2 */
    CHECK(r == 0x46);
    CHECK(c->sets[1][1].valid == 1 && c->sets[1][1].tag == 0 &&
          c->sets[1][1].frequency == 1);
    CHECK(memcmp(c->sets[1][1].block, ram + 4, 4) == 0);
    CHECK(c->sets[1][2].valid == 0);
    CHECK(c->sets[1][0].frequency == 9 && c->sets[1][0].block[0] == 0xEE);
    /* invalid line with a matching tag must NOT count as a hit */
    cache_t *d = manual_cache(1, 1, 1, 2);
    uint8_t ram2[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    d->sets[0][0].valid = 0; d->sets[0][0].tag = 1;
    memset(d->sets[0][0].block, 0x99, 2);
    CHECK(cache_read(d, ram2, 8, 5, &r) == 0 && r == 6);
    CHECK(d->sets[0][0].valid == 1 && d->sets[0][0].frequency == 1);
    manual_free(c); manual_free(d);
}

static void H7(void) /* hit after a free line, and a saturated counter */
{
    uint8_t ram[64];
    for (int i = 0; i < 64; i++) ram[i] = (uint8_t)i;
    cache_t *c = manual_cache(2, 2, 2, 3);
    /* way 0 free, way 1 holds the tag: must be a hit, not a load into way 0 */
    c->sets[2][1].valid = 1; c->sets[2][1].tag = 1; c->sets[2][1].frequency = 5;
    memset(c->sets[2][1].block, 0xAB, 4);
    uint8_t r;
    size_t addr = (1u << 4) | (2u << 2) | 3u;
    CHECK(cache_read(c, ram, 64, addr, &r) == 0 && r == 0xAB); /* cached, not RAM */
    CHECK(c->sets[2][1].frequency == 6);
    CHECK(c->sets[2][0].valid == 0 && c->sets[2][2].valid == 0);
    c->sets[2][1].frequency = UINT32_MAX;
    CHECK(cache_read(c, ram, 64, addr, &r) == 0);
    CHECK(c->sets[2][1].frequency == UINT32_MAX);
    c->sets[2][1].frequency = UINT32_MAX - 1;
    cache_read(c, ram, 64, addr, &r);
    CHECK(c->sets[2][1].frequency == UINT32_MAX);
    /* RAM changed after load: value still comes from the Cache */
    cache_t *d = cache_create(0, 1, 1, 1);
    uint8_t ram2[4] = {1, 2, 3, 4};
    cache_read(d, ram2, 4, 0, &r);
    ram2[1] = 99;
    CHECK(cache_read(d, ram2, 4, 1, &r) == 0 && r == 2);
    manual_free(c); cache_destroy(d);
}

static void H8(void) /* invalid input; state and output preserved */
{
    cache_t *c = manual_cache(2, 1, 2, 2);
    uint8_t ram[32];
    for (int i = 0; i < 32; i++) ram[i] = (uint8_t)i;
    uint8_t r;
    cache_read(c, ram, 32, 5, &r);
    cache_read(c, ram, 32, 20, &r);
    model_t before; cache_to_model(c, &before);
    uint8_t ramcopy[32]; memcpy(ramcopy, ram, 32);
    r = 0x77;
    CHECK(cache_read(NULL, ram, 32, 1, &r) == -1);
    CHECK(cache_read(c, NULL, 32, 1, &r) == -1);
    CHECK(cache_read(c, ram, 32, 1, NULL) == -1);
    CHECK(cache_read(c, ram, 31, 1, &r) == -1);
    CHECK(cache_read(c, ram, 64, 1, &r) == -1);
    CHECK(cache_read(c, ram, 0, 0, &r) == -1);
    CHECK(cache_read(c, ram, 32, 32, &r) == -1);
    CHECK(cache_read(c, ram, 32, SIZE_MAX, &r) == -1);
    CHECK(r == 0x77);
    CHECK(same_state(&before, c));
    CHECK(memcmp(ram, ramcopy, 32) == 0);
    model_free(&before); manual_free(c);
}

/* ================================================================== */
/* Task 3                                                              */
/* ================================================================== */
static void H9(void) /* single line: load and counter reset */
{
    cache_t *c = cache_create(1, 2, 1, 1);
    uint8_t ram[16], r;
    for (int i = 0; i < 16; i++) ram[i] = (uint8_t)(0xA0 + i);
    cache_read(c, ram, 16, 0, &r);
    cache_read(c, ram, 16, 1, &r);
    cache_read(c, ram, 16, 0, &r);
    CHECK(c->sets[0][0].frequency == 3);
    CHECK(cache_read(c, ram, 16, 5, &r) == 0 && r == 0xA5); /* set 0, tag 1 */
    CHECK(c->sets[0][0].tag == 1 && c->sets[0][0].frequency == 1);
    CHECK(c->sets[0][0].block[0] == 0xA4 && c->sets[0][0].block[1] == 0xA5);
    cache_destroy(c);
}

static void H10(void) /* repeated replacements; other lines preserved */
{
    CHECK(model_run(0, 0, 400, 200, 0) == 0);
    CHECK(model_run(1, 0, 400, 200, 0) == 0);
    /* all counters saturated -> way 0 */
    cache_t *c = manual_cache(0, 2, 0, 3);
    uint8_t ram[4] = {10, 11, 12, 13}, r;
    for (int j = 0; j < 3; j++) {
        c->sets[0][j].valid = 1; c->sets[0][j].tag = (size_t)j;
        c->sets[0][j].frequency = UINT32_MAX;
    }
    CHECK(cache_read(c, ram, 4, 3, &r) == 0 && r == 13);
    CHECK(c->sets[0][0].tag == 3 && c->sets[0][0].frequency == 1);
    CHECK(c->sets[0][1].tag == 1 && c->sets[0][2].tag == 2);
    manual_free(c);
}

static void H11(void) /* LFU, not FIFO */
{
    /* PDF example: (1,2,1,3), ram[a] = 0xA0 + a */
    cache_t *c = cache_create(1, 2, 1, 3);
    uint8_t ram[16], r;
    for (int i = 0; i < 16; i++) ram[i] = (uint8_t)(0xA0 + i);
    size_t seq[] = {0, 4, 8, 1, 13, 12};
    uint8_t exp[] = {0xA0, 0xA4, 0xA8, 0xA1, 0xAD, 0xAC};
    for (int i = 0; i < 6; i++) {
        CHECK(cache_read(c, ram, 16, seq[i], &r) == 0);
        CHECK(r == exp[i]);
    }
    /* FIFO would evict way 0 (tag 0); LFU evicts way 1 */
    CHECK(c->sets[0][0].tag == 0 && c->sets[0][0].frequency == 2);
    CHECK(c->sets[0][1].tag == 3 && c->sets[0][1].frequency == 2);
    CHECK(c->sets[0][2].tag == 2 && c->sets[0][2].frequency == 1);
    cache_destroy(c);
}

static void H12(void) /* LFU, not LRU */
{
    /* E=2, one set. A A B -> A(freq2), B(freq1). Then C: LRU evicts A
       (least recent), LFU evicts B. */
    cache_t *c = cache_create(0, 2, 0, 2);
    uint8_t ram[4] = {0x10, 0x11, 0x12, 0x13}, r;
    cache_read(c, ram, 4, 0, &r);
    cache_read(c, ram, 4, 0, &r);
    cache_read(c, ram, 4, 1, &r);
    CHECK(cache_read(c, ram, 4, 2, &r) == 0 && r == 0x12);
    CHECK(c->sets[0][0].tag == 0 && c->sets[0][0].frequency == 2);
    CHECK(c->sets[0][1].tag == 2 && c->sets[0][1].frequency == 1);
    cache_destroy(c);
}

/* ================================================================== */
/* Task 4                                                              */
/* ================================================================== */
static void H13(void) /* hit after a free line; identical and saturated value */
{
    cache_t *c = manual_cache(1, 1, 1, 2);
    uint8_t ram[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    c->sets[1][1].valid = 1; c->sets[1][1].tag = 1; c->sets[1][1].frequency = 3;
    c->sets[1][1].block[0] = 6; c->sets[1][1].block[1] = 7;
    CHECK(cache_write(c, ram, 8, 7, 0x55) == 0);         /* set 1, tag 1 */
    CHECK(c->sets[1][1].block[1] == 0x55 && ram[7] == 0x55);
    CHECK(c->sets[1][1].frequency == 4 && c->sets[1][0].valid == 0);
    CHECK(cache_write(c, ram, 8, 7, 0x55) == 0);         /* identical value */
    CHECK(c->sets[1][1].frequency == 5);
    c->sets[1][1].frequency = UINT32_MAX;
    CHECK(cache_write(c, ram, 8, 6, 0x66) == 0);
    CHECK(c->sets[1][1].frequency == UINT32_MAX);
    CHECK(ram[6] == 0x66 && c->sets[1][1].block[0] == 0x66);
    for (int i = 0; i < 6; i++) CHECK(ram[i] == i);
    manual_free(c);
}

static void H14(void) /* free line choice; other data preserved */
{
    CHECK(model_run(0, 1, 300, 150, 1) == 0);
    CHECK(model_run(1, 1, 300, 150, 1) == 0);
    /* PDF Figure 4 */
    cache_t *c = cache_create(0, 1, 2, 1);
    uint8_t ram[8], r;
    for (int i = 0; i < 8; i++) ram[i] = (uint8_t)(0x10 + i);
    CHECK(cache_write(c, ram, 8, 1, 0xA5) == 0);
    CHECK(cache_write(c, ram, 8, 2, 0xC7) == 0);
    CHECK(c->sets[0][0].frequency == 2);
    CHECK(cache_write(c, ram, 8, 5, 0xE8) == 0);
    CHECK(c->sets[0][0].tag == 1 && c->sets[0][0].frequency == 1);
    CHECK(c->sets[0][0].block[0] == 0x14 && c->sets[0][0].block[1] == 0xE8);
    CHECK(cache_read(c, ram, 8, 2, &r) == 0 && r == 0xC7);
    uint8_t expram[8] = {0x10, 0xA5, 0xC7, 0x13, 0x14, 0xE8, 0x16, 0x17};
    CHECK(memcmp(ram, expram, 8) == 0);
    cache_destroy(c);
}

static void H15(void) /* LFU replacement and tie-breaking on write */
{
    cache_t *c = manual_cache(0, 2, 1, 3);
    uint8_t ram[8];
    for (int i = 0; i < 8; i++) ram[i] = (uint8_t)(0x30 + i);
    for (int j = 0; j < 3; j++) {
        c->sets[0][j].valid = 1; c->sets[0][j].tag = (size_t)j;
    }
    c->sets[0][0].frequency = 4; c->sets[0][1].frequency = 2;
    c->sets[0][2].frequency = 2;
    CHECK(cache_write(c, ram, 8, 7, 0x99) == 0); /* tag 3 -> way 1 */
    CHECK(c->sets[0][1].tag == 3 && c->sets[0][1].frequency == 1);
    CHECK(c->sets[0][1].block[0] == 0x36 && c->sets[0][1].block[1] == 0x99);
    CHECK(ram[7] == 0x99 && ram[6] == 0x36);
    CHECK(c->sets[0][2].tag == 2 && c->sets[0][0].tag == 0);
    for (int j = 0; j < 3; j++) c->sets[0][j].frequency = UINT32_MAX;
    CHECK(cache_write(c, ram, 8, 2, 0x11) == 0); /* tag 1, all saturated -> way 0 */
    CHECK(c->sets[0][0].tag == 1 && c->sets[0][0].frequency == 1);
    manual_free(c);
}

static void H16(void) /* invalid input; both copies preserved */
{
    cache_t *c = manual_cache(1, 2, 1, 2);
    uint8_t ram[16];
    for (int i = 0; i < 16; i++) ram[i] = (uint8_t)i;
    cache_write(c, ram, 16, 3, 0x33);
    cache_write(c, ram, 16, 12, 0x44);
    model_t before; cache_to_model(c, &before);
    uint8_t ramcopy[16]; memcpy(ramcopy, ram, 16);
    CHECK(cache_write(NULL, ram, 16, 1, 9) == -1);
    CHECK(cache_write(c, NULL, 16, 1, 9) == -1);
    CHECK(cache_write(c, ram, 15, 1, 9) == -1);
    CHECK(cache_write(c, ram, 32, 1, 9) == -1);
    CHECK(cache_write(c, ram, 16, 16, 9) == -1);
    CHECK(cache_write(c, ram, 16, SIZE_MAX, 9) == -1);
    CHECK(same_state(&before, c));
    CHECK(memcmp(ram, ramcopy, 16) == 0);
    model_free(&before); manual_free(c);
}

/* ================================================================== */
/* Part B                                                              */
/* ================================================================== */
static void H17(void) /* two threads created, both joined */
{
    uint8_t ram[16] = {0}, res[8];
    size_t rq[8] = {3, 1, 5, 11, 2, 4, 7, 9};
    struct { unsigned s, t, b; size_t n, cnt; } cs[] = {
        {2, 1, 1, 16, 8}, /* normal */
        {2, 1, 1, 16, 0}, /* count == 0 */
        {0, 3, 1, 16, 8}, /* s == 0: one set, all for Worker 0 */
    };
    for (int q = 0; q < 3; q++) {
        cache_t *c = cache_create(cs[q].s, cs[q].t, cs[q].b, 1);
        thread_reset();
        int rc = par(c, ram, cs[q].n, cs[q].cnt ? rq : NULL, cs[q].cnt,
                     cs[q].cnt ? res : NULL);
        CHECK(rc == 0);
        CHECK(create_calls == 2 && join_calls == 2);
        CHECK(strcmp(events, "CCJJ") == 0);
        if (q == 2) CHECK(log_n[1] == 0 && log_n[0] == 8);
        cache_destroy(c);
    }
}

static void H18(void) /* ownership, one read per request, no main-thread reads */
{
    for (int it = 0; it < 200; it++) {
        unsigned s, t, b; size_t E;
        rand_cfg(&s, &t, &b, &E);
        size_t n = (size_t)1 << (s + t + b);
        uint8_t *ram = rand_ram(n);
        size_t cnt = rnd() % 300;
        size_t *rq = malloc((cnt + 1) * sizeof *rq);
        uint8_t *res = malloc(cnt + 1);
        for (size_t i = 0; i < cnt; i++) rq[i] = rnd() % n;
        cache_t *c = cache_create(s, t, b, E);
        thread_reset();
        CHECK(par(c, ram, n, rq, cnt, res) == 0);
        CHECK(log_n[0] + log_n[1] == cnt);
        CHECK(main_thread_reads == 0 && extra_worker_reads == 0);
        for (int w = 0; w < 2; w++)
            for (size_t k = 0; k < log_n[w]; k++) {
                size_t set = (log_addr[w][k] >> b) & (((size_t)1 << s) - 1);
                CHECK((set & 1) == (size_t)w);
            }
        cache_destroy(c); free(ram); free(rq); free(res);
    }
}

static void H19(void) /* order along each worker's requests */
{
    for (int it = 0; it < 200; it++) {
        unsigned s = 1 + rnd() % 3, t = rnd() % 3, b = rnd() % 3;
        size_t E = 1 + rnd() % 2;
        size_t n = (size_t)1 << (s + t + b);
        uint8_t *ram = rand_ram(n);
        size_t cnt = 1 + rnd() % 300;
        size_t *rq = malloc(cnt * sizeof *rq);
        uint8_t *res = malloc(cnt);
        for (size_t i = 0; i < cnt; i++) rq[i] = rnd() % n;
        cache_t *c = cache_create(s, t, b, E);
        thread_reset();
        CHECK(par(c, ram, n, rq, cnt, res) == 0);
        size_t pos[2] = {0, 0};
        int ok = 1;
        for (size_t i = 0; i < cnt; i++) {
            size_t w = ((rq[i] >> b) & (((size_t)1 << s) - 1)) & 1;
            if (pos[w] >= log_n[w] || log_addr[w][pos[w]] != rq[i]) ok = 0;
            pos[w]++;
        }
        CHECK(ok);
        cache_destroy(c); free(ram); free(rq); free(res);
    }
    /* PDF Figure 5 */
    cache_t *c = cache_create(2, 1, 1, 1);
    uint8_t ram[16], res[8];
    for (int i = 0; i < 16; i++) ram[i] = (uint8_t)(0x30 + i);
    size_t rq[8] = {3, 1, 5, 11, 2, 4, 7, 9};
    uint8_t exp[8] = {0x33, 0x31, 0x35, 0x3B, 0x32, 0x34, 0x37, 0x39};
    thread_reset();
    CHECK(par(c, ram, 16, rq, 8, res) == 0);
    CHECK(memcmp(res, exp, 8) == 0);
    CHECK(c->sets[1][0].tag == 0 && c->sets[1][0].frequency == 1);
    CHECK(c->sets[2][0].frequency == 2);
    cache_destroy(c);
}

static void H20(void) /* matches a sequential run on an occupied Cache */
{
    for (int it = 0; it < 300; it++) {
        unsigned s, t, b; size_t E;
        rand_cfg(&s, &t, &b, &E);
        size_t n = (size_t)1 << (s + t + b);
        uint8_t *ram = rand_ram(n);
        /* warm up a model into an occupied, non-trivial state */
        model_t m; model_init(&m, s, t, b, E);
        uint8_t tmp;
        for (int w = 0; w < 100; w++) model_access(&m, ram, rnd() % n, 0, 0, &tmp);
        for (size_t k = 0; k < m.S * E; k++)
            if (m.valid[k] && rnd() % 4 == 0) m.freq[k] = UINT32_MAX - (rnd() % 2);
        cache_t *seq = cache_create(s, t, b, E), *pc = manual_cache(s, t, b, E);
        model_to_cache(&m, seq); model_to_cache(&m, pc);
        size_t cnt = rnd() % 400;
        size_t *rq = malloc((cnt + 1) * sizeof *rq);
        uint8_t *r1 = malloc(cnt + 1), *r2 = malloc(cnt + 1);
        for (size_t i = 0; i < cnt; i++) rq[i] = rnd() % n;
        for (size_t i = 0; i < cnt; i++) cache_read(seq, ram, n, rq[i], &r1[i]);
        thread_reset();
        CHECK(par(pc, ram, n, rq, cnt, r2) == 0);
        CHECK(memcmp(r1, r2, cnt) == 0);
        CHECK(same_cache(seq, pc));
        cache_destroy(seq); manual_free(pc); model_free(&m);
        free(ram); free(rq); free(r1); free(r2);
    }
}

static void H21(void) /* invalid input rejected before creating threads */
{
    cache_t *c = cache_create(2, 1, 1, 1);
    uint8_t ram[16], res[4] = {0xEE, 0xEE, 0xEE, 0xEE};
    for (int i = 0; i < 16; i++) ram[i] = (uint8_t)i;
    uint8_t r;
    cache_read(c, ram, 16, 4, &r);
    model_t before; cache_to_model(c, &before);
    size_t good[4] = {0, 3, 9, 14}, badlast[4] = {0, 3, 9, 16};
    size_t badfirst[4] = {SIZE_MAX, 3, 9, 1};
    struct { cache_t *c; const uint8_t *ram; size_t n; const size_t *rq;
             size_t cnt; uint8_t *res; } cs[] = {
        {NULL, ram, 16, good, 4, res},
        {c, NULL, 16, good, 4, res},
        {c, ram, 15, good, 4, res},
        {c, ram, 32, good, 4, res},
        {c, ram, 15, NULL, 0, NULL},   /* wrong size even with count == 0 */
        {c, ram, 16, NULL, 4, res},
        {c, ram, 16, good, 4, NULL},
        {c, ram, 16, badlast, 4, res}, /* last address out of range */
        {c, ram, 16, badfirst, 4, res},
    };
    for (size_t q = 0; q < sizeof cs / sizeof cs[0]; q++) {
        thread_reset();
        int rc = par(cs[q].c, cs[q].ram, cs[q].n, cs[q].rq, cs[q].cnt, cs[q].res);
        CHECK(rc == -1);
        CHECK(create_calls == 0);
        CHECK(log_n[0] == 0 && log_n[1] == 0);
    }
    CHECK(same_state(&before, c));
    for (int i = 0; i < 4; i++) CHECK(res[i] == 0xEE);
    model_free(&before); cache_destroy(c);
}

static int run_child_expect_abort(int fail_create_second)
{
    fflush(NULL);
    pid_t pid = fork();
    if (pid == 0) {
        /* silence ASan/UBSan noise from the deliberate abort */
        if (!freopen("/dev/null", "w", stderr)) _exit(3);
        cache_t *c = cache_create(2, 1, 1, 1);
        uint8_t ram[16] = {0}, res[4];
        size_t rq[4] = {0, 2, 4, 6};
        thread_reset();
        join_fail = 1;
        if (fail_create_second) create_fail_at = 1;
        par(c, ram, 16, rq, 4, res);
        _exit(0); /* returned instead of aborting */
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}

static void H22(void) /* creation and join failures */
{
    cache_t *c = cache_create(2, 1, 1, 1);
    uint8_t ram[16], res[4] = {0xEE, 0xEE, 0xEE, 0xEE};
    for (int i = 0; i < 16; i++) ram[i] = (uint8_t)(0x50 + i);
    size_t rq[4] = {0, 2, 4, 6}; /* sets 0,1,2,3 */
    model_t before; cache_to_model(c, &before);

    /* first creation fails */
    thread_reset(); create_fail_at = 0;
    CHECK(par(c, ram, 16, rq, 4, res) == -1);
    CHECK(create_calls == 1 && join_calls == 0);
    CHECK(same_state(&before, c));
    for (int i = 0; i < 4; i++) CHECK(res[i] == 0xEE);

    /* second creation fails: Worker 0 is joined; its work may stand */
    thread_reset(); create_fail_at = 1;
    CHECK(par(c, ram, 16, rq, 4, res) == -1);
    CHECK(create_calls == 2 && join_calls == 1);
    CHECK(strcmp(events, "CCJ") == 0);
    CHECK(log_n[1] == 0);
    /* Worker 1's sets/outputs untouched */
    CHECK(c->sets[1][0].valid == 0 && c->sets[3][0].valid == 0);
    CHECK(res[1] == 0xEE && res[3] == 0xEE);

    /* join failure -> abort(), also after a failed second creation */
    CHECK(run_child_expect_abort(0));
    CHECK(run_child_expect_abort(1));
    model_free(&before); cache_destroy(c);
}

/* ------------------------------------------------------------------ */
typedef struct { const char *id; void (*fn)(void); int pts; const char *what; } case_t;
static const case_t cases[] = {
    {"H1", H1, 3, "separate allocations for sets and data"},
    {"H2", H2, 2, "freeing and handling NULL"},
    {"H3", H3, 2, "invalid input and representability bounds"},
    {"H4", H4, 3, "cleanup after an allocation failure"},
    {"H5", H5, 4, "address mapping and edge addresses"},
    {"H6", H6, 3, "choosing a free line and copying the data"},
    {"H7", H7, 3, "hit after a free line, saturated counter"},
    {"H8", H8, 3, "invalid input, state and output preserved"},
    {"H9", H9, 2, "single line, loading and resetting the counter"},
    {"H10", H10, 2, "repeated replacements, other lines preserved"},
    {"H11", H11, 3, "LFU vs FIFO"},
    {"H12", H12, 3, "LFU vs LRU"},
    {"H13", H13, 3, "write hit after a free line, identical/saturated"},
    {"H14", H14, 3, "write: free line choice, other data preserved"},
    {"H15", H15, 4, "write: LFU replacement and tie-breaking"},
    {"H16", H16, 4, "write: invalid input, both copies preserved"},
    {"H17", H17, 4, "two threads created, both joined"},
    {"H18", H18, 5, "ownership, one read per request"},
    {"H19", H19, 4, "order along each worker's requests"},
    {"H20", H20, 4, "matches sequential run on an occupied Cache"},
    {"H21", H21, 3, "invalid input rejected before creation"},
    {"H22", H22, 3, "creation and join failures"},
};

int main(int argc, char **argv)
{
    int total = 0, got = 0, failed = 0;
    setvbuf(stdout, NULL, _IONBF, 0); /* keep results visible if a case crashes */
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        int selected = argc == 1;
        for (int a = 1; a < argc; a++)
            if (strcmp(argv[a], cases[i].id) == 0) selected = 1;
        if (!selected) continue;
        case_fail = 0;
        cases[i].fn();
        total += cases[i].pts;
        if (case_fail == 0) got += cases[i].pts; else failed++;
        printf("%-4s %s  %d/%d  %s\n", cases[i].id, case_fail ? "FAIL" : "PASS",
               case_fail ? 0 : cases[i].pts, cases[i].pts, cases[i].what);
    }
    printf("--- %d/%d hidden-like points\n", got, total);
    return failed != 0;
}
