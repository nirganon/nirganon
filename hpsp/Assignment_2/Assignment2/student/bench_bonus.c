#define _POSIX_C_SOURCE 200809L
#include "cache.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { WARMUP = 5, SAMPLES = 51 };

static uint64_t now_ns(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }
    return (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
}

static int compare_ns(const void *a, const void *b)
{
    const uint64_t left = *(const uint64_t *)a, right = *(const uint64_t *)b;
    return (left > right) - (left < right);
}

static void measure(unsigned s, unsigned t, unsigned b, size_t ways)
{
#ifdef CACHE_BONUS_POOL
    const int pooled = 1;
#else
    const int pooled = 0;
#endif
    uint64_t create_ns[SAMPLES], destroy_ns[SAMPLES];
    for (int i = -WARMUP; i < SAMPLES; ++i) {
        uint64_t start = now_ns();
        cache_t *cache = cache_create(s, t, b, ways);
        uint64_t created = now_ns();
        if (cache == NULL || (cache->block_pool != NULL) != pooled) {
            fprintf(stderr, "Benchmark requires a working %s constructor\n", pooled ? "pool" : "default");
            cache_destroy(cache);
            exit(EXIT_FAILURE);
        }
        uint64_t before_destroy = now_ns();
        cache_destroy(cache);
        uint64_t destroyed = now_ns();
        if (i >= 0) {
            create_ns[i] = created - start;
            destroy_ns[i] = destroyed - before_destroy;
        }
    }
    qsort(create_ns, SAMPLES, sizeof(*create_ns), compare_ns);
    qsort(destroy_ns, SAMPLES, sizeof(*destroy_ns), compare_ns);
    printf("%s,%u,%u,%u,%zu,%d,%" PRIu64 ",%" PRIu64 "\n", pooled ? "pool" : "default",
           s, t, b, ways, SAMPLES, create_ns[SAMPLES / 2], destroy_ns[SAMPLES / 2]);
}

int main(void)
{
    measure(5, 5, 4, 2);
    measure(8, 5, 6, 8);
    return 0;
}
