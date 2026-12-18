#ifndef ASSIGNMENT2_READ_FIXTURE_H
#define ASSIGNMENT2_READ_FIXTURE_H

#include "cache.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

/* The tests supply a ready-to-use Cache so they can run before Mission 1
   works. Each line has its own buffer. The fixture owns all this storage. */
typedef struct {
    cache_t cache;
    cache_line_t *sets[4];
    cache_line_t lines[4][3];
    uint8_t blocks[4][3][8];
} read_fixture_t;

static inline void setup_fixture(read_fixture_t *f, unsigned s, unsigned t,
                                 unsigned b, size_t ways)
{
    assert(s <= 2 && b <= 3 && ways >= 1 && ways <= 3);
    *f = (read_fixture_t){0};
    f->cache = (cache_t){.s = s, .t = t, .b = b, .E = ways,
                         .S = (size_t)1 << s, .B = (size_t)1 << b,
                         .sets = f->sets};
    for (size_t i = 0; i < f->cache.S; ++i) {
        f->sets[i] = f->lines[i];
        for (size_t j = 0; j < ways; ++j) {
            f->lines[i][j].block = f->blocks[i][j];
        }
    }
}

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        return 0; \
    } \
} while (0)

#endif
