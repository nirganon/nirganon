#ifndef ASSIGNMENT2_CACHE_H
#define ASSIGNMENT2_CACHE_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t valid;
    uint32_t frequency;
    size_t tag;
    uint8_t *block;
} cache_line_t;

typedef struct {
    unsigned s, t, b;
    size_t E;
    size_t S, B;
    cache_line_t **sets;
    uint8_t *block_pool;
} cache_t;

cache_t *cache_create(unsigned s, unsigned t, unsigned b, size_t E);
void cache_destroy(cache_t *cache);
int cache_read(cache_t *cache, const uint8_t *ram, size_t ram_size,
               size_t address, uint8_t *result);
int cache_write(cache_t *cache, uint8_t *ram, size_t ram_size,
                size_t address, uint8_t value);
int cache_read_parallel(cache_t *cache, const uint8_t *ram, size_t ram_size,
                        const size_t *requests, size_t count, uint8_t *results);

#endif
