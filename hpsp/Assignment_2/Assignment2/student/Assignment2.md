# Assignment 2 — Cache Simulator: From Sequential to Parallel

*High-Performance Systems Programming — Ben-Gurion University of the Negev*

> Converted from `Assignment2.pdf` (11 pages, originally in Hebrew) and translated to English. Code, identifiers, numbers and examples are kept verbatim.

In this assignment you implement, in C, a simulator of a **Cache**: the small, fast memory between the CPU and RAM. The simulator receives requests to read or write a byte at a given address. If the byte is already in the Cache, it is returned immediately; if not, the block that contains it is loaded from RAM. Each task adds a component such a simulator needs:

- dynamic memory management for building and freeing the Cache,
- address mapping using bit operations,
- reads and writes that stay consistent with RAM,
- **LFU** eviction when a set is full,
- and finally, processing a sequence of reads with **two threads in parallel**, with no locks and without changing the result.

## Conceptual overview (figure on page 1)

```
CPU (calling code)  --address, read/write-->  Cache (S sets × E ways; here 4 × 2)  <--write-through (M4)-->  RAM (byte array)
  Worker 0                                     M2: address -> | tag | set | offset |
  Worker 1                                     set 0 .. set 3, each with E lines
  (Part B — Parallel Reads:                    M1: sets · lines · blocks
   read requests only,                         M3: LFU victim
   split by set ownership)       <--status, byte--                       <--load whole block on a miss--
```

The CPU represents the calling code, which sends an address and a read or write request. The simulator itself splits the address into tag, set and offset. In Part B, two workers handle read requests only, each one responsible for the requests belonging to the sets it owns. The Cache size in the figure is just an example. The figure labels show which task implements each component: M1–M4 are Tasks 1–4, and Part B is Part B.

## Assignment structure

| Part | What you implement | File | Points | Page |
|---|---|---|---|---|
| **Part A — Sequential implementation** | | | | |
| Task 1 | Building and freeing the Cache | `cache.c` | 15 | 3 |
| Task 2 | Address decoding and reading | `cache.c` | 20 | 5 |
| Task 3 | LFU replacement when a set is full | `cache.c` | 15 | 7 |
| Task 4 | Writing to the Cache and to RAM | `cache.c` | 20 | 8 |
| **Part B — Parallel implementation** | | | | |
| Part B | Parallel reads, by set ownership | `parallel.c` | 30 | 9 |
| **Total (full grade)** | | | **100** | |
| Deep-dive task (optional) | Contiguous storage of block data | `cache.c` | no points | 11 |

> **Before you start writing code, read the "Getting started" section (page 2):** which files you edit, how to run the tests, how the grade is determined, and what to submit.

---

## Getting started, tests and submission

Open a terminal in the `student/` folder, where the `Makefile` is located, and run the commands below. Requirements: C11, `make`, and POSIX threads support. The automated grading runs on Linux with GCC.

### Which files do you edit?

| File | Contents | What you do with it |
|---|---|---|
| `cache.c` | Tasks 1–4, and the optional task | Implement and submit |
| `parallel.c` | Part B | Implement and submit |
| `cache.h` | Structs and function signatures | Do not change |
| `Makefile`, `tests/`, `bench_bonus.c` | Build rules, public tests and the benchmark program | Do not change |

### Commands

| Command | What it does |
|---|---|
| `make` | Builds the five required test programs. Also catches code that doesn't compile. |
| `make test` | Runs the 12 public required tests, P1–P12. Tests of functions not yet implemented will fail. |
| `make test-m1` … `make test-parallel` | Runs the public tests of a single task (listed at the end of each task). |
| `make test-bonus` | Self-check for the optional task, building with `-DCACHE_BONUS_POOL`. |
| `make bench-bonus` | Self-benchmark for the optional task. Produces `bonus-benchmark.csv`. |

### How is the grade determined?

- The grade is entirely based on the 100 required points. Each test case awards all of its points or none: 30 points in public tests (P) and 70 in hidden tests (H), so passing all public tests does not guarantee a full grade. The optional task awards no points.
- Each task is tested separately. In Tasks 2–4 the checker supplies its own Cache, so reading and writing are tested even if Task 1 is not finished. Therefore `cache_read` and `cache_write` must rely only on the fields of `cache_t`.
- In Part B the checker links your `parallel.c` to the course's sequential implementation. Therefore you may define helper functions in `parallel.c`, but you may not rely on helper functions defined in your `cache.c`. You may use the standard C library and pthreads. If linking fails, the Part B grade is 0.
- It is recommended to also run the tests with sanitizers, which help find memory leaks and invalid memory accesses. The grading tests include memory-correctness checks.

### What to submit?

Submit **a single ZIP file** that contains only the two implementation files, `cache.c` and `parallel.c`, under their original names and at the root of the archive (not inside a folder). Do not include headers, tests, the `Makefile`, PDFs, binaries, or files produced by the build.

**The optional task.** Whoever implements it does so inside the same `cache.c`. Do not submit a separate file or `bonus-benchmark.csv`. The required grade is determined by the regular build, without `CACHE_BONUS_POOL`.

---

## Task 1 — Building an empty Cache (`cache.c`, 15 points)

Implement `cache_create`, which allocates and initializes a Cache and returns a pointer to it, and `cache_destroy`, which frees all of its memory. The Cache does not allocate RAM: the RAM array is supplied by the calling code in the following tasks.

```c
typedef struct {
    unsigned s, t, b;
    size_t E;
    size_t S, B;
    cache_line_t **sets;
    uint8_t *block_pool;
} cache_t;

typedef struct {
    uint8_t valid;
    uint32_t frequency;
    size_t tag;
    uint8_t *block;
} cache_line_t;

cache_t *cache_create(unsigned s, unsigned t, unsigned b, size_t E);
void cache_destroy(cache_t *cache);
```

### Parameters

| Symbol | Meaning |
|---|---|
| `s, t, b` | Number of bits in the address for the set index, the tag and the offset (Task 2). Any of them may be 0. |
| `S = 2^s` | Number of sets in the Cache. |
| `E` | Number of lines in each set. A line's position inside the set is called a **way**, starting at 0. |
| `B = 2^b` | Number of bytes in a block. Each line holds one block. |

### What do you allocate?

1. One `cache_t` struct. Store in it `s`, `t`, `b`, `E`, and the computed `S` and `B`.
2. An array `sets` of `S` pointers.
3. For each set, allocate a separate contiguous array of `E` elements of type `cache_line_t`, and store the pointer in `sets[i]`.
4. For each line, a separate array of `B` bytes for the `block`. In the required implementation `block_pool` stays `NULL`.

**Initial state.** In every line, the fields `valid`, `frequency` and `tag` are 0, and all bytes of the block are 0. A line with `valid == 0` is free. The blocks of different lines are different memory: writing to one does not change another.

**Figure 1 — memory of a Cache with `S = E = B = 2`** in the required implementation:

```
cache_t                  Set directory      Line arrays (E × cache_line_t per set)      Blocks (B bytes per line)
+----------------------+  (S pointers)                valid freq tag block
| s, t, b, E, S, B     |                    [0][0]     0     0    0   ----->            [00 00]
| sets  ---------------+--> [0] ----------> [0][1]     0     0    0   ----->            [00 00]
| block_pool = NULL    |    [1] ----------> [1][0]     0     0    0   ----->            [00 00]
+----------------------+                    [1][1]     0     0    0   ----->            [00 00]
```

Every frame is a separate allocation: one struct, one pointer array, two line arrays and four blocks. `cache_destroy` frees all eight allocations.

### Parameter validation and freeing memory

Before any allocation, check that the parameters are valid and that all sizes can be represented. If any of the conditions does not hold, `cache_create` returns `NULL`.

Let `W` denote the number of value bits of `size_t` (on a typical 64-bit system, `W = 64`).

| Condition | Why it is required |
|---|---|
| `E > 0` | Each set must have at least one line. |
| `s + t + b < W` | The address space size, 2^(s+t+b) bytes, must be representable in `size_t`. |
| `S * sizeof(cache_line_t *) <= SIZE_MAX` | Size of the `sets` pointer array, in bytes. |
| `E * sizeof(cache_line_t) <= SIZE_MAX` | Size of one set's line array, in bytes. |
| `S * E * B <= SIZE_MAX` | Total data bytes in all blocks, even when they are allocated separately. |

The conditions refer to the mathematical values. Computing the multiplication directly, a sum, or a shift may overflow before the comparison, so check the bound before computing. For example, for `y > 0` the condition `x * y <= SIZE_MAX` is equivalent to `x <= SIZE_MAX / y`, which does not overflow.

The parameters `s`, `t` and `b` may be 0. For example, `cache_create(0, 0, 0, 1)` creates one set with one line holding a one-byte block. `E > 2^t` is also allowed, i.e. more lines in a set than possible tags, as long as all conditions hold.

### Who frees, and when?

**Invalid input or a failed allocation.** Free everything already allocated in the current call to `cache_create` and return `NULL`. For example, if an allocation fails in the middle of a set, free both what was already allocated for that set and all the sets completed before it.

**Successful creation.** The code that receives the pointer passes it to `cache_destroy` exactly once. The function frees every allocation of the Cache exactly once, including the struct itself. The call `cache_destroy(NULL)` returns immediately without doing anything.

### Example: a Cache right after `cache_create`

```c
cache_t *cache = cache_create(2, 3, 4, 2);  /* s = 2, t = 3, b = 4, E = 2 */
/* cache->S == 4 sets (2^s), cache->E == 2 ways per set               */
/* cache->B == 16 bytes per block (2^b)                               */
/* every line: valid == 0, frequency == 0, tag == 0, all block bytes 0 */
/* cache->block_pool == NULL (default build)                          */
cache_destroy(cache);
cache_t *bad = cache_create(2, 3, 4, 0);        /* E == 0, so bad == NULL */
```

### Task 1 tests

`make test-m1`

| Public tests (5 points) | Pts | Hidden tests (10 points) | Pts |
|---|---|---|---|
| P1 Shape and parameters | 2 | H1 Separate allocations for sets and data | 3 |
| P2 Initialization of fields and data bytes | 2 | H2 Freeing and handling `NULL` | 2 |
| P3 Zero-width fields and a single line | 1 | H3 Invalid input and representability bounds | 2 |
| | | H4 Cleanup after an allocation failure | 3 |

---

## Task 2 — Address decoding and reading (`cache.c`, 20 points)

Implement `cache_read`. The function reads the byte at address `address`. On success it writes its value to `*result` and returns `0`, whether it was a hit or a load from RAM was required.

```c
int cache_read(cache_t *cache, const uint8_t *ram, size_t ram_size,
               size_t address, uint8_t *result);
```

### Valid input

The calling code supplies a valid Cache, a RAM array and an output byte, in three separate memory regions. Throughout the whole sequence of operations on the same Cache, `cache_read` and the RAM use the same RAM array; `cache_read` only reads from it. Each address holds one byte, so:

```
ram_size == 2^(t + s + b)        0 ≤ address < ram_size
```

Return `-1` if `cache`, `ram` or `result` is `NULL`, if `ram_size` differs from the required size, or if `address` is out of range. In such a case do not change anything: neither the Cache nor `*result`.

### Three fields in each address

Read the address from the least significant bits upward. The `b` lowest bits are the **offset** of the byte within the block. The next `s` bits are the **set index**, i.e. the set being searched. The `t` highest bits are the **tag**, which distinguishes between blocks that map to the same set. A zero-width field always equals 0.

**Figure 2 — address 45 with `s = t = b = 2`:**

```
45 (decimal) = 1 0 | 1 1 | 0 1
               tag | set | offset
               bit5..4 | bit3..2 | bit1..0
tag = 2  (t = 2 bits)  = a >> (s + b)
set = 3  (s = 2 bits)  = (a >> b) & (S − 1)
offset = 1 (b = 2 bits) = a & (B − 1)
```

The bottom row gives the expression that extracts each field from address `a`. A zero-width field yields 0.

### Which bytes are loaded?

On a miss the whole block is loaded: `B` consecutive bytes from address `base = address − offset`. In the example `base = 44`, so these four RAM bytes are loaded together:

| Address | 44 | 45 | 46 | 47 |
|---|---|---|---|---|
| Value | `0x08` | `0xA6` | `0xC1` | `0x7E` |

The RAM size is a multiple of `B`, so every valid address belongs to a complete block. For example, `63` is the last valid address and its block starts at `60`. Address `64` is already out of range.

### Searching the set and loading the block

After validating the input and decoding the address, `cache_read` works as follows:

1. **Search.** Go over all ways of the set. A line matches only if `valid == 1` and its tag equals the requested tag. Do not stop at the first free line: the requested tag may appear in a later way.
2. **Hit.** Write `block[offset]` of the matching line to `*result`, and increment its `frequency` by 1, unless it is already `UINT32_MAX`. The value is taken from what is cached in the Cache, even if the RAM content changed since loading.
3. **Miss.** Choose the first free line (`valid == 0`), i.e. the one with the smallest way. If there is no free line, choose according to the replacement rule of Task 3.
4. **Load.** Copy the `B` bytes starting at `base` into the line's existing `block`. Set the new tag, `valid = 1` and `frequency = 1`, and write `block[offset]` to `*result`.
5. **Done.** Return `0`. The RAM and the other lines remain unchanged.

In the Task 2 tests there is always a free line on a miss. Task 3 completes the case of a full set, and in the full implementation `cache_read` returns `0` there too.

### Example: two adjacent reads

Continue with `s = t = b = 2` and the RAM bytes from the previous page. The Cache is empty and every set has `E = 2` lines. Both addresses map to `set 3` with `tag 2`.

```c
uint8_t ram[64] = {0};
ram[44] = 0x08; ram[45] = 0xA6; ram[46] = 0xC1; ram[47] = 0x7E;
cache_t *cache = cache_create(2, 2, 2, 2);
uint8_t byte;
int rc = cache_read(cache, ram, 64, 45, &byte);  /* miss: rc == 0, byte == 0xA6 */
rc = cache_read(cache, ram, 64, 46, &byte);      /* hit:  rc == 0, byte == 0xC1 */
cache_destroy(cache);
```

| Address | Outcome | Set | Way | Offset | `*result` | frequency |
|---|---|---|---|---|---|---|
| 45 | Miss | 3 | 0 | 1 | `0xA6` | 1 |
| 46 | Hit | 3 | 0 | 2 | `0xC1` | 2 |

The read from address `45` loaded the whole block, bytes 44–47, so the first read from address `46` is a hit. `way 1` of `set 3` stays free.

### Task 2 tests

`make test-m2`

| Public tests (7 points) | Pts | Hidden tests (13 points) | Pts |
|---|---|---|---|
| P4 First read and loading a full block | 3 | H5 Address mapping and edge addresses | 4 |
| P5 Value and counter on a hit | 2 | H6 Choosing a free line and copying the data | 3 |
| P6 Zero-width fields | 2 | H7 Hit after a free line, and a saturated counter | 3 |
| | | H8 Invalid input and preserving state and output | 3 |

---

## Task 3 — LFU replacement when a set is full (`cache.c`, 15 points)

Extend `cache_read` to handle a miss in a full set. The **Least Frequently Used (LFU)** policy evicts the line whose access counter, `frequency`, is the smallest.

1. Look for a hit as usual. On a miss, if there is a free line, use the free line with the smallest way (Task 2).
2. If all lines are valid, choose the line whose `frequency` is minimal.
3. If several lines share the minimum, choose the one with the smallest way among them. The rule also holds when all counters have reached `UINT32_MAX`. When `E = 1` there is only one candidate.
4. Load the `B` bytes from `base` into the existing `block` of the chosen line, set the new tag, `valid = 1` and `frequency = 1`, write `block[offset]` to `*result` and return `0`. The RAM and the other lines do not change.

The input rules of Task 2 continue to apply. Note: `frequency` counts accesses since the block's most recent load.

### Example: two candidates with the same counter

`cache_create(1, 2, 1, 3)` creates two sets, three ways, and blocks of two bytes. The RAM has 16 bytes, `ram[a] = 0xA0 + a`, and all addresses in the table map to `set 0`. Read from left to right.

| Address | 0 | 4 | 8 | 1 | 13 | 12 |
|---|---|---|---|---|---|---|
| Tag | 0 | 1 | 2 | 0 | 3 | 3 |
| Outcome | Miss | Miss | Miss | Hit | Miss | Hit |
| Way | 0 | 1 | 2 | 0 | 1 | 1 |
| `*result` | `0xA0` | `0xA4` | `0xA8` | `0xA1` | `0xAD` | `0xAC` |

**Figure 3 — set 0 before and after `read(13)`:**

```
Before read(13): set 0 is full                After read(13)
way  tag  frequency  block                    way  tag  frequency  block
0    0    2          A0 A1                    0    0    2          A0 A1
1    1    1          A4 A5   <- lower way wins -> 1  3    1          AC AD
2    2    1          A8 A9   (tie at frequency 1)   2  2    1          A8 A9
```

Before the read from address `13` the set is full, and the `frequency` of `way 1` and of `way 2` is 1. The smaller way decides: the block that starts at address `12` is loaded into `way 1`, so the next read, from address `12`, is a hit.

### Task 3 tests

`make test-m3`

| Public tests (5 points) | Pts | Hidden tests (10 points) | Pts |
|---|---|---|---|
| P7 Single minimal counter | 3 | H9 Single line, loading and resetting the counter | 2 |
| P8 Tie-break by smallest way | 2 | H10 Repeated replacements and preserving the other lines | 2 |
| | | H11 A sequence that distinguishes LFU from FIFO | 3 |
| | | H12 A sequence that distinguishes LFU from LRU | 3 |

---

## Task 4 — Writing to the Cache and to RAM (`cache.c`, 20 points)

Implement `cache_write`. Every write immediately updates RAM as well (**write-through**). If the block is not in the Cache, it is loaded before the write (**write-allocate**).

```c
int cache_write(cache_t *cache, uint8_t *ram, size_t ram_size,
                size_t address, uint8_t value);
```

The input is as in `cache_read`, except that here the RAM is writable, and it is separate from the Cache's memory and used throughout the whole sequence. Return `-1` if `cache` or `ram` is `NULL`, if `ram_size` differs from the required size, or if `address >= ram_size`, before any change to the Cache or to RAM.

1. **Hit.** Find the valid line with the requested tag. Write `value` to `block[offset]` and to `ram[address]` only, and increment `frequency` by 1 up to `UINT32_MAX`, even if `value` equals the existing value.
2. **Miss.** Choose a line as in a read: the free line with the smallest way, and in a full set by LFU (Task 3). Load into the `block` the `B` bytes from `base`, set the new tag, `valid = 1` and `frequency = 1`, and then write `value` to both locations.
3. **Done.** In both cases return `0`. The other lines and the other RAM bytes do not change.

### Example: what does a read after eviction return?

Start with `cache_create(0, 1, 2, 1)`: one set, one way, and blocks of four bytes. The RAM has eight bytes. The addresses are decimal, and byte values in the figure are in hex. `ram[a] = 0x10 + a`.

**Figure 4:**

| Operation | `write(1, 0xA5)` | `write(2, 0xC7)` | `write(5, 0xE8)` | `read(2)` |
|---|---|---|---|---|
| Access | Miss · load 0–3 | Hit | Miss · load 4–7 | Miss · reload 0–3 |
| Line | tag 0 · freq 1 | tag 0 · freq 2 | tag 1 · freq 1 | tag 0 · freq 1 |
| Block bytes (hex) | `10 [A5] 12 13` | `10 A5 [C7] 13` | `14 [E8] 16 17` | `10 A5 [C7] 13` |
| RAM / result | `RAM[1] ← A5` | `RAM[2] ← C7` | `RAM[5] ← E8` | `RAM[2] = C7`, `result = C7` |

The write to address `5` evicts the block of bytes 0–3. The read from address `2` loads it again from RAM, returns `0` and writes `*result = 0xC7`: the value that was stored in RAM thanks to write-through.

### Task 4 tests

`make test-m4`

| Public tests (6 points) | Pts | Hidden tests (14 points) | Pts |
|---|---|---|---|
| P9 Updating RAM and the Cache on a hit | 3 | H13 Hit after a free line, identical and saturated value | 3 |
| P10 Loading a full block on a miss | 3 | H14 Choosing a free line and preserving the other data | 3 |
| | | H15 LFU replacement and tie-breaking | 4 |
| | | H16 Invalid input and preserving both copies | 4 |

---

## Part B — Parallel reads: each thread owns its sets (`parallel.c`, 30 points)

Implement `cache_read_parallel`, which reads `count` addresses from the `requests` array using two threads. On success it returns `0`, and the output bytes and the Cache state are exactly identical to the result of sequential calls to `cache_read` in array order, from the same initial state.

```c
int cache_read_parallel(cache_t *cache, const uint8_t *ram,
                        size_t ram_size, const size_t *requests,
                        size_t count, uint8_t *results);
```

### Before creating the threads

Validate the whole input up front: `cache` and `ram` are not `NULL`, and `ram_size` equals the required size as in Task 2. If `count > 0`, also `requests` and `results` are not `NULL`, and every address is smaller than `ram_size`. On invalid input return `-1` without creating threads and without changing the Cache or the output.

The calling code is responsible for: a valid Cache, a valid RAM of size `ram_size`, and `requests` and `results` arrays of at least `count` elements. All objects are separate and remain valid until the function returns. `ram` and `requests` are used for reading only, and the calling code does not access the output or the Cache, nor does it free them, before the function returns.

### Who handles each request?

1. Create exactly two threads with `pthread_create`. The first one created is Worker 0 and the second is Worker 1.
2. Compute the set index of each address. Worker 0 handles requests whose set index is even, and Worker 1 handles requests whose set index is odd. When `s == 0` all requests belong to Worker 0, but both threads are still created.
3. Each worker goes over its requests in the array order, even when they belong to different sets, and calls `cache_read` once per request. It stores the byte in `results[i]`, at the original index `i`.
4. The arguments of each worker, including its number, are stored in memory that is its own and does not change until it finishes running: for example an element of a local array, not the address of a variable that changes in a loop.
5. Each worker changes only its own sets and its own output cells, so no synchronization is needed. Do not use mutexes, locks, semaphores, atomic operations, or shared counters for work or statistics.

### Creation, joining and failures

Check the return value of every `pthread_create` and every `pthread_join`.

| Situation | What to do |
|---|---|
| Both creations succeeded | Create both threads before the first `pthread_join`, join each one exactly once, and return `0`. |
| `count == 0` | Valid input: `requests` and `results` may be `NULL`. Create both threads, join both, and return `0` without any change. |
| The first creation failed | Return `-1`. The Cache and the output did not change. |
| The second creation failed | Join Worker 0 and return `-1`. It may have already updated part of the Cache and the output; there is no need to undo this. |
| `pthread_join` failed | Call `abort()`, also when joining after a creation failure: it is impossible to know whether the thread is still using memory. |

### Example: splitting the requests between the two workers

Start with an empty Cache from `cache_create(2, 1, 1, 1)`: four sets, one way in each set, and blocks of two bytes. The RAM has 16 bytes, `ram[a] = 0x30 + a`, and the set index of address `a` is `(a >> 1) & 3`.

**Figure 5:**

| index `i` | [0] | [1] | [2] | [3] | [4] | [5] | [6] | [7] |
|---|---|---|---|---|---|---|---|---|
| `requests[i]` | 3 | 1 | 5 | 11 | 2 | 4 | 7 | 9 |
| set index `(a >> 1) & 3` | 1 | 0 | 2 | 1 | 1 | 2 | 3 | 0 |
| Worker 0 (even sets) | | #1 | #2 | | | #3 | | #4 |
| Worker 1 (odd sets) | #1 | | | #2 | #3 | | #4 | |
| `results[i]` (hex) | 33 | 31 | 35 | 3B | 32 | 34 | 37 | 39 |

Each column is one request. The set index determines which worker handles it, and the byte is stored in `results` at the same column. The numbers in a worker's row are the order of its reads: there is no time relationship between the two rows.

### Why does the order within each worker matter?

In `set 1` the addresses `3 → 11 → 2` arrive in this order. The read from address `11` (`tag 1`) evicts the block of bytes 2–3, and the read from address `2` loads it again, with `frequency = 1`. In the order `11 → 2 → 3`, for example, the set would end with `tag 1`. In `set 2`, by contrast, addresses `5` and `4` are in the same block, and its `frequency` ends at 2.

### Testing and grading

`make test-parallel`

When run locally, your two files work together. In grading, your `parallel.c` is linked to the course's sequential implementation. Therefore you may define helper functions in `parallel.c`, but you may not rely on helper functions defined in `cache.c`. You may use the standard C library and pthreads. The output bytes are checked, as well as the final state of each line: `valid`, `tag`, `frequency` and the `block` bytes. No speedup is required.

| Public tests (7 points) | Pts | Hidden tests (23 points) | Pts |
|---|---|---|---|
| P11 Output byte at the original index | 4 | H17 Creating two threads and joining both | 4 |
| P12 Empty sequence and a Cache with a single set | 3 | H18 Ownership, one read per request, and synchronization rules | 5 |
| | | H19 Order along each worker's requests | 4 |
| | | H20 Match against a sequential run of an occupied Cache | 4 |
| | | H21 Rejecting invalid input before creation | 3 |
| | | H22 Handling creation and join failures | 3 |

---

## Optional deep-dive task — Contiguous storage of block data (`cache.c`, no points)

> This task is for deeper learning only. It is not required for the full grade of 100 and awards no extra points.

Whoever chooses to implement it adds to `cache_create` and `cache_destroy` a second build mode, in which all block data is in one allocation. The interface, the `lines` arrays and the behavior of reading and writing are identical in both modes.

**Default build.** As in Task 1: a separate data allocation for every line, and `block_pool == NULL`.

**Build with `-DCACHE_BONUS_POOL`.** Allocate once `S * E * B` contiguous, zeroed bytes, and store the start address in `block_pool`. Each line points to its `B` bytes within the allocation, in order of the sets and within each set in order of the ways:

```c
sets[i][j].block == block_pool + (i * E + j) * B    /* 0 <= i < S, 0 <= j < E */
```

**Figure 6 — the block data in both build modes, for `S = E = B = 2`:**

```
line [i][j]          [0][0]   [0][1]   [1][0]   [1][1]
Default build:       [00 00]  [00 00]  [00 00]  [00 00]   4 data allocations, free each
Pool build:          [00 00 | 00 00 | 00 00 | 00 00]      1 data allocation, free once
byte                  0  1    2  3    4  5    6  7
                      ^ block_pool             ^ sets[1][0].block = block_pool + 4 (not freed)
                        free(block_pool) once
```

In the contiguous state, `sets[1][0].block` points to bytes 4–5 of the single allocation. `cache_destroy` frees `block_pool` once, together with the rest of the Cache's allocations: the `sets` array, the `lines` arrays and the struct itself. The pointers into the pool do not need to be freed separately.

Check all the multiplications according to the rules of Task 1 before computing sizes and pointers, and initialize all the fields as usual. On freeing, also on failure in the middle of construction, free the pool once (if it was allocated) and the rest of the allocations that completed. The pointers inside the pool are not independent allocations: do not pass them to `free`. A construction failure returns `NULL` without leaking.

### Self-check and benchmark

```
make test-bonus
make bench-bonus
```

The first command builds with `-DCACHE_BONUS_POOL` and checks the layout. The second builds both modes and measures construction and freeing times separately, in the configurations `(s,t,b,E) = (5,5,4,2)` and `(8,5,6,8)`. Both builds use `-O2` and `CLOCK_MONOTONIC`. After 5 warm-up runs, the median of the next 51 runs is reported per build, in the file `bonus-benchmark.csv`.

The results are for comparison and learning only, and are not to be submitted. Fewer allocations does not guarantee faster reads or a shorter overall run time. The required grade is determined by the regular build, without `CACHE_BONUS_POOL`.
