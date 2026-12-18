CC = cc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS = -I.

.PHONY: all test test-m1 test-m2 test-m3 test-m4 test-parallel test-bonus bench-bonus clean
all: public_tests public_read_tests public_lfu_tests public_write_tests public_parallel_tests

public_tests: cache.c cache.h tests/public.c
	$(CC) $(CPPFLAGS) $(CFLAGS) cache.c tests/public.c $(LDFLAGS) $(LDLIBS) -o $@

public_read_tests: cache.c cache.h tests/read_public.c tests/read_fixture.h
	$(CC) $(CPPFLAGS) $(CFLAGS) cache.c tests/read_public.c $(LDFLAGS) $(LDLIBS) -o $@

public_lfu_tests: cache.c cache.h tests/lfu_public.c tests/read_fixture.h
	$(CC) $(CPPFLAGS) $(CFLAGS) cache.c tests/lfu_public.c $(LDFLAGS) $(LDLIBS) -o $@

public_write_tests: cache.c cache.h tests/write_public.c tests/read_fixture.h
	$(CC) $(CPPFLAGS) $(CFLAGS) cache.c tests/write_public.c $(LDFLAGS) $(LDLIBS) -o $@

public_parallel_tests: parallel.c cache.c cache.h tests/parallel_public.c tests/read_fixture.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread parallel.c cache.c tests/parallel_public.c $(LDFLAGS) $(LDLIBS) -o $@

public_bonus_tests: cache.c cache.h tests/bonus_public.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCACHE_BONUS_POOL cache.c tests/bonus_public.c $(LDFLAGS) $(LDLIBS) -o $@

test:
	$(MAKE) -k test-m1 test-m2 test-m3 test-m4 test-parallel

test-m1: public_tests
	@status=0; for case_id in P1 P2 P3; do ./public_tests $$case_id || status=1; done; exit $$status

test-m2: public_read_tests
	@status=0; for case_id in P4 P5 P6; do ./public_read_tests $$case_id || status=1; done; exit $$status

test-m3: public_lfu_tests
	@status=0; for case_id in P7 P8; do ./public_lfu_tests $$case_id || status=1; done; exit $$status

test-m4: public_write_tests
	@status=0; for case_id in P9 P10; do ./public_write_tests $$case_id || status=1; done; exit $$status

test-parallel: public_parallel_tests
	@status=0; for case_id in P11 P12; do ./public_parallel_tests $$case_id || status=1; done; exit $$status

test-bonus: public_bonus_tests
	./public_bonus_tests P13

bench_default: cache.c cache.h bench_bonus.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -UCACHE_BONUS_POOL cache.c bench_bonus.c $(LDFLAGS) $(LDLIBS) -o $@

bench_pool: cache.c cache.h bench_bonus.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCACHE_BONUS_POOL cache.c bench_bonus.c $(LDFLAGS) $(LDLIBS) -o $@

bench-bonus: bench_default bench_pool
	@set -e; tmp=$$(mktemp ./bonus-benchmark.XXXXXX); trap 'rm -f "$$tmp"' EXIT; \
	    echo 'mode,s,t,b,E,repetitions,create_median_ns,destroy_median_ns' > "$$tmp"; \
	    ./bench_default >> "$$tmp"; ./bench_pool >> "$$tmp"; mv "$$tmp" bonus-benchmark.csv
	@cat bonus-benchmark.csv

clean:
	$(RM) public_tests public_read_tests public_lfu_tests public_write_tests public_parallel_tests public_bonus_tests bench_default bench_pool
