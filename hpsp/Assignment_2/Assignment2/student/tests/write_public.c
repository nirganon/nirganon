#include "read_fixture.h"

static int write_hit(void)
{
    read_fixture_t f;
    setup_fixture(&f, 0, 1, 2, 1);
    cache_line_t *line = &f.lines[0][0];
    line->valid = 1;
    line->tag = 1;
    line->frequency = 4;
    const uint8_t saved[] = {31, 32, 33, 34};
    memcpy(line->block, saved, 4);
    uint8_t ram[] = {1, 2, 3, 4, 5, 6, 7, 8};
    /* Byte 6 is offset 2 of the resident block. The other bytes in each
       copy keep their own values, even where the copies differ. */
    CHECK(cache_write(&f.cache, ram, sizeof(ram), 6, 0) == 0);
    const uint8_t expected_ram[] = {1, 2, 3, 4, 5, 6, 0, 8};
    const uint8_t expected_block[] = {31, 32, 0, 34};
    CHECK(memcmp(ram, expected_ram, sizeof(ram)) == 0);
    CHECK(line->block == f.blocks[0][0] && memcmp(line->block, expected_block, 4) == 0);
    CHECK(line->valid == 1 && line->tag == 1 && line->frequency == 5);
    return 1;
}

static int write_allocate(void)
{
    read_fixture_t f;
    setup_fixture(&f, 1, 1, 2, 1);
    uint8_t ram[16] = {1, 3, 5, 7, 9, 11, 13, 15, 17, 19, 21, 23, 25, 27, 29, 31};
    uint8_t expected_ram[sizeof(ram)];
    memcpy(expected_ram, ram, sizeof(ram));
    expected_ram[15] = 0xff;
    /* Address 15 maps to tag 1, set 1, offset 3. Bytes 12..15 form the block. */
    CHECK(cache_write(&f.cache, ram, sizeof(ram), 15, 0xff) == 0);
    CHECK(memcmp(ram, expected_ram, sizeof(ram)) == 0);
    const cache_line_t *line = &f.lines[1][0];
    CHECK(line->valid == 1 && line->tag == 1 && line->frequency == 1);
    CHECK(line->block == f.blocks[1][0] && memcmp(line->block, expected_ram + 12, 4) == 0);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s P9|P10\n", argv[0]);
        return 2;
    }
    int passed;
    if (strcmp(argv[1], "P9") == 0) {
        passed = write_hit();
    } else if (strcmp(argv[1], "P10") == 0) {
        passed = write_allocate();
    } else {
        return 2;
    }
    printf("%s %s  %d/3\n", argv[1], passed ? "PASS" : "FAIL", passed ? 3 : 0);
    return passed ? 0 : 1;
}
