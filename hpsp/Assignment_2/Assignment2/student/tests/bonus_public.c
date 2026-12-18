#include "cache.h"

#include <stdio.h>
#include <string.h>

static int cold_pool(unsigned s, unsigned t, unsigned b, size_t ways)
{
    const size_t sets = (size_t)1 << s, bytes = (size_t)1 << b;
    cache_t *cache = cache_create(s, t, b, ways);
    if (cache == NULL) return 0;
    int passed = cache->s == s && cache->t == t && cache->b == b &&
                 cache->S == sets && cache->B == bytes && cache->E == ways &&
                 cache->block_pool != NULL && cache->sets != NULL;
    for (size_t i = 0; passed && i < sets; ++i) {
        passed = cache->sets[i] != NULL;
        for (size_t j = 0; passed && j < ways; ++j) {
            const cache_line_t *line = &cache->sets[i][j];
            size_t offset = (i * ways + j) * bytes;
            passed = line->block == cache->block_pool + offset && line->valid == 0 &&
                     line->frequency == 0 && line->tag == 0;
            for (size_t k = 0; passed && k < bytes; ++k) {
                passed = line->block[k] == 0;
            }
        }
    }
    cache_destroy(cache);
    return passed;
}

int main(int argc, char **argv)
{
    if (argc != 2 || strcmp(argv[1], "P13") != 0) {
        fprintf(stderr, "Usage: %s P13\n", argv[0]);
        return 2;
    }
    int passed = cold_pool(2, 3, 2, 3) && cold_pool(0, 0, 0, 1);
    printf("P13 %s\n", passed ? "PASS" : "FAIL");
    return passed ? 0 : 1;
}
