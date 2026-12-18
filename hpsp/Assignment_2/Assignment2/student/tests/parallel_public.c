#include "read_fixture.h"

static int original_indices(void)
{
    read_fixture_t f;
    setup_fixture(&f, 2, 2, 1, 2);
    uint8_t ram[32];
    for (size_t i = 0; i < sizeof(ram); ++i) {
        ram[i] = (uint8_t)(5 + 3 * i);
    }
    /* Address 9 hits set 0, tag 1, offset 1. Its cached byte differs from
       RAM, so the batch must preserve the value delivered by cache_read. */
    f.lines[0][0].valid = 1;
    f.lines[0][0].frequency = 3;
    f.lines[0][0].tag = 1;
    f.blocks[0][0][1] = 0x96;
    const size_t requests[] = {9, 2, 7, 16, 4, 2, 9, 31};
    const uint8_t expected[] = {0x96, 11, 26, 53, 17, 11, 0x96, 98};
    uint8_t results[sizeof(expected)];
    memset(results, 0xcc, sizeof(results));
    CHECK(cache_read_parallel(&f.cache, ram, sizeof(ram), requests, sizeof(results), results) == 0);
    CHECK(memcmp(results, expected, sizeof(results)) == 0);
    return 1;
}

static int empty_and_single_set(void)
{
    read_fixture_t f;
    setup_fixture(&f, 0, 2, 1, 2);
    uint8_t ram[] = {17, 24, 31, 38, 45, 52, 59, 66};
    const size_t requests[] = {1, 2, 5, 7, 3};
    uint8_t results[] = {0xcc, 0xcc, 0xcc, 0xcc, 0xcc};
    CHECK(cache_read_parallel(&f.cache, ram, sizeof(ram), NULL, 0, NULL) == 0);
    CHECK(cache_read_parallel(&f.cache, ram, sizeof(ram), requests, 0, NULL) == 0);
    CHECK(cache_read_parallel(&f.cache, ram, sizeof(ram), NULL, 0, results) == 0);
    CHECK(results[0] == 0xcc && !f.lines[0][0].valid && !f.lines[0][1].valid);
    CHECK(cache_read_parallel(&f.cache, ram, sizeof(ram), requests, sizeof(results), results) == 0);
    const uint8_t expected[] = {24, 31, 52, 66, 38};
    CHECK(memcmp(results, expected, sizeof(results)) == 0);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s P11|P12\n", argv[0]);
        return 2;
    }
    int passed, points;
    if (strcmp(argv[1], "P11") == 0) {
        passed = original_indices();
        points = 4;
    } else if (strcmp(argv[1], "P12") == 0) {
        passed = empty_and_single_set();
        points = 3;
    } else {
        return 2;
    }
    printf("%s %s  %d/%d\n", argv[1], passed ? "PASS" : "FAIL", passed ? points : 0, points);
    return passed ? 0 : 1;
}
