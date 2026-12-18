#include "cache.h"

#include <stdio.h>
#include <string.h>

static int dimensions(const cache_t *cache)
{
    return cache != NULL && cache->s == 2 && cache->t == 3 && cache->b == 1 &&
           cache->E == 3 && cache->S == 4 && cache->B == 2 &&
           cache->sets != NULL && cache->block_pool == NULL;
}

static int cold_state(const cache_t *cache)
{
    if (cache == NULL || cache->sets == NULL) {
        return 0;
    }
    for (size_t set = 0; set < 2; ++set) {
        if (cache->sets[set] == NULL) {
            return 0;
        }
        for (size_t way = 0; way < 3; ++way) {
            const cache_line_t *line = &cache->sets[set][way];
            if (line->block == NULL || line->valid != 0 ||
                line->frequency != 0 || line->tag != 0) {
                return 0;
            }
            for (size_t byte = 0; byte < 4; ++byte) {
                if (line->block[byte] != 0) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

static int smallest_geometry(const cache_t *cache)
{
    return cache != NULL && cache->S == 1 && cache->E == 1 && cache->B == 1 &&
           cache->s == 0 && cache->t == 0 && cache->b == 0 &&
           cache->sets != NULL && cache->sets[0] != NULL &&
           cache->sets[0][0].block != NULL;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s P1|P2|P3\n", argv[0]);
        return 2;
    }
    cache_t *cache;
    int passed;
    int points;
    const char *description;
    if (strcmp(argv[1], "P1") == 0) {
        cache = cache_create(2, 3, 1, 3);
        passed = dimensions(cache);
        points = 2;
        description = "configuration and dimensions";
    } else if (strcmp(argv[1], "P2") == 0) {
        cache = cache_create(1, 2, 2, 3);
        passed = cold_state(cache);
        points = 2;
        description = "cold metadata and block bytes";
    } else if (strcmp(argv[1], "P3") == 0) {
        cache = cache_create(0, 0, 0, 1);
        passed = smallest_geometry(cache);
        points = 1;
        description = "zero-width fields and one line";
    } else {
        fprintf(stderr, "Unknown case: %s\n", argv[1]);
        return 2;
    }
    cache_destroy(cache);
    printf("%s %s  %d/%d  %s\n", argv[1], passed ? "PASS" : "FAIL",
           passed ? points : 0, points, description);
    return passed ? 0 : 1;
}
