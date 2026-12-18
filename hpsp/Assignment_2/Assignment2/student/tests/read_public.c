#include "read_fixture.h"

static int cold_read(void)
{
    const uint8_t ram[16] = {0, 1, 2, 3, 4, 5, 6, 7,
                             8, 9, 10, 11, 0x76, 0x01, 0xee, 0x4f};
    read_fixture_t f;
    setup_fixture(&f, 1, 1, 2, 1);
    /* Address 14: tag 1, set 1, offset 2. Block starts at RAM byte 12. */
    uint8_t result = 0;
    CHECK(cache_read(&f.cache, ram, sizeof(ram), 14, &result) == 0);
    CHECK(result == 0xee);
    cache_line_t *line = &f.lines[1][0];
    CHECK(line->valid == 1 && line->tag == 1 && line->frequency == 1);
    CHECK(line->block == f.blocks[1][0]);
    CHECK(memcmp(line->block, ram + 12, 4) == 0);
    return 1;
}

static int cached_byte(void)
{
    const uint8_t ram[4] = {11, 22, 33, 44};
    read_fixture_t f;
    setup_fixture(&f, 0, 1, 1, 1);
    /* The only line already holds tag 1. Its saved value differs from RAM. */
    cache_line_t *line = &f.lines[0][0];
    line->valid = 1;
    line->tag = 1;
    line->frequency = 7;
    line->block[0] = 99;
    line->block[1] = 0;
    uint8_t result = 77;
    CHECK(cache_read(&f.cache, ram, sizeof(ram), 3, &result) == 0);
    CHECK(result == 0 && line->frequency == 8);
    CHECK(line->valid == 1 && line->tag == 1);
    CHECK(line->block == f.blocks[0][0] && line->block[0] == 99 && line->block[1] == 0);
    return 1;
}

static int minimum_widths(void)
{
    /* Each row lists an input and its expected set/tag explicitly. */
    static const struct {
        unsigned s, t, b;
        size_t length, address, set, tag;
    } examples[] = {
        {0, 0, 0, 1, 0, 0, 0},
        {0, 2, 1, 8, 6, 0, 3},
        {1, 0, 1, 4, 3, 1, 0},
        {1, 1, 0, 4, 3, 1, 1}
    };
    const uint8_t ram[8] = {19, 28, 37, 46, 55, 64, 73, 82};
    for (size_t i = 0; i < sizeof(examples) / sizeof(examples[0]); ++i) {
        read_fixture_t f;
        setup_fixture(&f, examples[i].s, examples[i].t, examples[i].b, 1);
        uint8_t result = 0;
        CHECK(cache_read(&f.cache, ram, examples[i].length,
                         examples[i].address, &result) == 0);
        CHECK(result == ram[examples[i].address]);
        cache_line_t *line = &f.lines[examples[i].set][0];
        CHECK(line->valid == 1 && line->tag == examples[i].tag);
    }
    return 1;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s P4|P5|P6\n", argv[0]);
        return 2;
    }
    int passed, points;
    if (strcmp(argv[1], "P4") == 0) {
        passed = cold_read();
        points = 3;
    } else if (strcmp(argv[1], "P5") == 0) {
        passed = cached_byte();
        points = 2;
    } else if (strcmp(argv[1], "P6") == 0) {
        passed = minimum_widths();
        points = 2;
    } else {
        return 2;
    }
    printf("%s %s  %d/%d\n", argv[1], passed ? "PASS" : "FAIL",
           passed ? points : 0, points);
    return passed ? 0 : 1;
}
