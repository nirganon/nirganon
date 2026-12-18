#include "cache.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

cache_t *cache_create(unsigned s, unsigned t, unsigned b, size_t E)
{
    const unsigned W = (unsigned)(sizeof(size_t) * CHAR_BIT);

    if (E == 0) {
        return NULL;
    }

    /* Check s + t + b < W without unsigned overflow */
    if (s >= W || t >= W || b >= W || s + t + b >= W) {
        return NULL;
    }

    size_t S = (size_t)1 << s;
    size_t B = (size_t)1 << b;

    /* Check allocation size limits before multiplying */
    if (S > SIZE_MAX / sizeof(cache_line_t *)) {
        return NULL;
    }
    if (E > SIZE_MAX / sizeof(cache_line_t)) {
        return NULL;
    }
    if (S > SIZE_MAX / E || S * E > SIZE_MAX / B) {
        return NULL;
    }

    cache_t *cache = malloc(sizeof(cache_t));
    if (cache == NULL) {
        return NULL;
    }

    cache->s = s;
    cache->t = t;
    cache->b = b;
    cache->E = E;
    cache->S = S;
    cache->B = B;
    cache->sets = NULL;
    cache->block_pool = NULL;

    cache->sets = malloc(S * sizeof(cache_line_t *));
    if (cache->sets == NULL) {
        cache_destroy(cache);
        return NULL;
    }
    for (size_t i = 0; i < S; i++) {
        cache->sets[i] = NULL;
    }

    for (size_t i = 0; i < S; i++) {
        cache->sets[i] = malloc(E * sizeof(cache_line_t));
        if (cache->sets[i] == NULL) {
            cache_destroy(cache);
            return NULL;
        }
        for (size_t j = 0; j < E; j++) {
            cache->sets[i][j].valid = 0;
            cache->sets[i][j].frequency = 0;
            cache->sets[i][j].tag = 0;
            cache->sets[i][j].block = NULL;
        }

        for (size_t j = 0; j < E; j++) {
            cache->sets[i][j].block = calloc(B, sizeof(uint8_t));
            if (cache->sets[i][j].block == NULL) {
                cache_destroy(cache);
                return NULL;
            }
        }
    }

    return cache;
}


void cache_destroy(cache_t *cache)
{
    if (cache == NULL) {
        return;
    }

    if (cache->sets != NULL) {
        for (size_t i = 0; i < cache->S; i++) {
            if (cache->sets[i] != NULL) {
                for (size_t j = 0; j < cache->E; j++) {
                    free(cache->sets[i][j].block);
                }
                free(cache->sets[i]);
            }
        }
        free(cache->sets);
    }

    free(cache);
}

int cache_read(cache_t *cache, const uint8_t *ram, size_t ram_size,
               size_t address, uint8_t *result)
{
    if (cache == NULL || ram == NULL || result == NULL) {
        return -1;
    }

    size_t expected_ram_size = (size_t)1 << (cache->s + cache->t + cache->b);
    if (ram_size != expected_ram_size || address >= ram_size) {
        return -1;
    }

    size_t offset = address & (cache->B - 1);
    size_t set_index = (address >> cache->b) & (cache->S - 1);
    size_t tag = address >> (cache->s + cache->b);
    size_t base = address - offset;

    cache_line_t *set = cache->sets[set_index];
    size_t free_way = cache->E; /* Sentinel: no free line found yet */
    size_t min = SIZE_MAX;
    size_t min_set = 0;

    for (size_t j = 0; j < cache->E; j++) {
        if (set[j].valid == 1 && set[j].tag == tag) {
            *result = set[j].block[offset];
            if (set[j].frequency < UINT32_MAX) {
                set[j].frequency++;
            }
            return 0;
        }
        if (set[j].valid == 0 && free_way == cache->E) {
            free_way = j;
        }
        if(min > set[j].frequency){
            min = set[j].frequency;
            min_set = j;
        }
    }

    if (free_way == cache->E) {
        free_way = min_set;
    }

    cache_line_t *victim = &set[free_way];
    memcpy(victim->block, ram + base, cache->B);
    victim->tag = tag;
    victim->valid = 1;
    victim->frequency = 1;

    *result = victim->block[offset];
    return 0;
}

int cache_write(cache_t *cache, uint8_t *ram, size_t ram_size,
                size_t address, uint8_t value)
{
    if (cache == NULL || ram == NULL) {
        return -1;
    }

    size_t expected_ram_size = (size_t)1 << (cache->s + cache->t + cache->b);
    if (ram_size != expected_ram_size || address >= ram_size) {
        return -1;
    }

    size_t offset_num = address & (cache->B - 1);
    size_t set_num = (address >> cache->b) & (cache->S - 1);
    size_t tag_num = address >> (cache->s + cache->b);
    size_t base = address - offset_num;

    cache_line_t* set = cache->sets[set_num];
    size_t free_way = cache->E;
    size_t min = SIZE_MAX;
    size_t min_set = 0;

    for(size_t i = 0; i < cache->E; i++){
        if(set[i].valid == 1 && tag_num == set[i].tag){
            set[i].block[offset_num] = value;
            ram[address] = value;
            if(set[i].frequency < UINT32_MAX){
                set[i].frequency++;
            }
            return 0;
        }
        if(set[i].valid == 0 && free_way == cache->E){
            free_way = i;
        }
        if(set[i].frequency < min){
            min = set[i].frequency;
            min_set = i;
        }
    }

    cache_line_t* ret = &set[min_set];

    if(free_way != cache->E){
        ret = &set[free_way];
    }

    memcpy(ret->block, &ram[base], cache->B);
    ret->block[offset_num] = value;
    ram[address] = value;
    ret->tag = tag_num;
    ret->frequency = 1;
    ret->valid = 1;

    return 0;

}
