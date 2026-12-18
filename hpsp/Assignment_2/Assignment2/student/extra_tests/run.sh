#!/usr/bin/env bash
# Runs the self-written "hidden-like" tests (H1-H22) in several builds.
# Usage: extra_tests/run.sh   (from anywhere)
set -u
cd "$(dirname "$0")/.."
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT

WRAP="-Wl,--wrap=malloc,--wrap=calloc,--wrap=free,--wrap=pthread_create,--wrap=pthread_join,--wrap=cache_read"
SRC="cache.c parallel.c extra_tests/hidden_like.c"
status=0

echo "=== Strict compile (-Wall -Wextra -Wpedantic -Werror) ==="
cc -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -I. -c cache.c -o "$OUT/cache.o" &&
cc -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -I. -pthread -c parallel.c -o "$OUT/parallel.o" &&
echo "ok" || status=1

echo "=== No synchronization primitives in parallel.c ==="
forbidden=$(nm -u "$OUT/parallel.o" | grep -Ei 'mutex|rwlock|spin|sem_|cond_|barrier|atomic|__sync' || true)
if grep -Eq '_Atomic|stdatomic|__atomic|__sync' parallel.c; then forbidden="$forbidden (atomic usage in source)"; fi
if [ -n "$forbidden" ]; then echo "FAIL: $forbidden"; status=1; else echo "ok"; fi

echo "=== Does parallel.c link against only cache.h's public API? ==="
extra=$(nm -u "$OUT/parallel.o" | awk '{print $2}' | grep -Ev '^(cache_read|pthread_create|pthread_join|abort|__stack_chk_fail)$' || true)
echo "external symbols besides cache_read/pthread_create/pthread_join/abort: ${extra:-none}"
if nm -u "$OUT/parallel.o" | awk '{print $2}' | grep -Eq '^(cache_create|cache_destroy|cache_write)$'; then
    echo "note: uses other cache.h functions (allowed, they're public)"
fi

echo "=== -O2 build ==="
cc -std=c11 -O2 -I. -pthread $SRC $WRAP -o "$OUT/t_o2" && "$OUT/t_o2" || status=1

echo "=== ASan + UBSan build ==="
cc -std=c11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined \
   -I. -pthread $SRC $WRAP -o "$OUT/t_asan" && "$OUT/t_asan" || status=1

echo "=== TSan build (Part B cases, ASLR disabled for TSan) ==="
if cc -std=c11 -O1 -g -fsanitize=thread -I. -pthread $SRC $WRAP -o "$OUT/t_tsan" 2>/dev/null; then
    setarch "$(uname -m)" -R "$OUT/t_tsan" H17 H18 H19 H20 H21 || status=1
else
    echo "TSan not available, skipped"
fi

echo "=== Valgrind (if installed) ==="
if command -v valgrind >/dev/null; then
    cc -std=c11 -O0 -g -I. -pthread $SRC $WRAP -o "$OUT/t_vg" &&
    valgrind -q --leak-check=full --error-exitcode=9 "$OUT/t_vg" H1 H2 H4 H17 H22 >/dev/null || status=1
    echo "done (exit $status)"
else
    echo "valgrind not installed, skipped"
fi

echo
[ $status -eq 0 ] && echo "ALL CHECKS PASSED" || echo "SOME CHECKS FAILED"
exit $status
