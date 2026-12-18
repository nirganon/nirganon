#include "read_fixture.h"

/* All three ways are occupied by tags 0, 1 and 2. Reading byte 7 misses
   on tag 3. These tests check the choice of victim directly. */
static int expect_victim(const uint32_t frequencies[3], size_t victim)
{
    read_fixture_t f;
    setup_fixture(&f, 0, 2, 1, 3);
    for (size_t way = 0; way < 3; ++way) {
        f.lines[0][way].valid = 1;
        f.lines[0][way].tag = way;
        f.lines[0][way].frequency = frequencies[way];
    }
    const uint8_t ram[8] = {11, 22, 33, 44, 55, 66, 77, 88};
    uint8_t result = 0;
    CHECK(cache_read(&f.cache, ram, sizeof(ram), 7, &result) == 0);
    for (size_t way = 0; way < 3; ++way) {
        CHECK(f.lines[0][way].valid == 1);
        CHECK(f.lines[0][way].tag == (way == victim ? 3 : way));
    }
    return 1;
}

static int unique_minimum(void)
{
    const uint32_t middle[] = {UINT32_MAX, 4, UINT32_MAX - 2};
    const uint32_t last[] = {8, 4, 1};
    CHECK(expect_victim(middle, 1));
    CHECK(expect_victim(last, 2));
    return 1;
}

static int tied_minimum(void)
{
    const uint32_t tied_later[] = {7, 3, 3};
    const uint32_t all_tied[] = {UINT32_MAX, UINT32_MAX, UINT32_MAX};
    CHECK(expect_victim(tied_later, 1));
    CHECK(expect_victim(all_tied, 0));
    return 1;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s P7|P8\n", argv[0]);
        return 2;
    }
    int passed, points;
    if (strcmp(argv[1], "P7") == 0) {
        passed = unique_minimum();
        points = 3;
    } else if (strcmp(argv[1], "P8") == 0) {
        passed = tied_minimum();
        points = 2;
    } else {
        return 2;
    }
    printf("%s %s  %d/%d\n", argv[1], passed ? "PASS" : "FAIL",
           passed ? points : 0, points);
    return passed ? 0 : 1;
}
