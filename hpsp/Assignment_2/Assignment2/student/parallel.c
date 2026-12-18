#include "cache.h"
#include <pthread.h>
#include <stdlib.h>

typedef struct {
    cache_t *cache;
    const uint8_t *ram;
    size_t ram_size;
    const size_t *requests;
    size_t count;
    uint8_t *results;
    size_t parity; /* 0 = even sets (Worker 0), 1 = odd sets (Worker 1) */
} worker_args_t;

static size_t set_index_of(const cache_t *cache, size_t address)
{
    return (address >> cache->b) & (cache->S - 1);
}

static void *worker(void *arg)
{
    const worker_args_t *w = arg;

    for (size_t i = 0; i < w->count; i++) {
        size_t address = w->requests[i];
        if ((set_index_of(w->cache, address) & 1) == w->parity) {
            cache_read(w->cache, w->ram, w->ram_size, address, &w->results[i]);
        }
    }
    return NULL;
}

int cache_read_parallel(cache_t *cache, const uint8_t *ram, size_t ram_size,
                        const size_t *requests, size_t count, uint8_t *results)
{
    if (cache == NULL || ram == NULL) {
        return -1;
    }

    size_t expected_ram_size = (size_t)1 << (cache->s + cache->t + cache->b);
    if (ram_size != expected_ram_size) {
        return -1;
    }

    if (count > 0) {
        if (requests == NULL || results == NULL) {
            return -1;
        }
        for (size_t i = 0; i < count; i++) {
            if (requests[i] >= ram_size) {
                return -1;
            }
        }
    }

    worker_args_t args[2];
    pthread_t threads[2];

    for (size_t k = 0; k < 2; k++) {
        args[k].cache = cache;
        args[k].ram = ram;
        args[k].ram_size = ram_size;
        args[k].requests = requests;
        args[k].count = count;
        args[k].results = results;
        args[k].parity = k;
    }

    if (pthread_create(&threads[0], NULL, worker, &args[0]) != 0) {
        return -1;
    }

    if (pthread_create(&threads[1], NULL, worker, &args[1]) != 0) {
        if (pthread_join(threads[0], NULL) != 0) {
            abort();
        }
        return -1;
    }

    if (pthread_join(threads[0], NULL) != 0) {
        abort();
    }
    if (pthread_join(threads[1], NULL) != 0) {
        abort();
    }

    return 0;
}
