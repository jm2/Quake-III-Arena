#!/usr/bin/env bash
# Issue #45: renderer hunk exhaustion in RE_LoadWorldMap and the engine's
# ERR_DROP recovery, which must also free what the failed load held in the
# zone (#599). The test unit holds the real common.c, cm_load.c, tr_bsp.c and
# tr_curve.c; the other renderer units, built against
# tests/renderer_init_gl_stub.h, and cl_main.c are built apart.
set -euo pipefail
export TMPDIR="${TMPDIR:-/var/tmp}"
Q3_TEST_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
Q3_TEST_DIR="$(mktemp -d -p "${TMPDIR:-/var/tmp}" q3-bsp-hunk-recovery.XXXXXX)"
trap 'rm -rf -- "$Q3_TEST_DIR"' EXIT
# R_Init and Com_InitHunkMemory cast pointers to int, which LP64 hosts warn
# about, and common.c's Com_Crash_f writes through a null pointer on purpose.
Q3_TEST_CFLAGS=(-std=gnu99 -fno-omit-frame-pointer -ffunction-sections -fdata-sections
    -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast -Wno-null-dereference
    -fsanitize=address,undefined)
Q3_TEST_OBJECTS=()
for Q3_TEST_UNIT in tr_init tr_model tr_image tr_shader tr_noise; do
    "${CC:-cc}" "${Q3_TEST_CFLAGS[@]}" -include "$Q3_TEST_ROOT/tests/renderer_init_gl_stub.h" \
        -c "$Q3_TEST_ROOT/code/renderer/$Q3_TEST_UNIT.c" -o "$Q3_TEST_DIR/$Q3_TEST_UNIT.o"
    Q3_TEST_OBJECTS+=("$Q3_TEST_DIR/$Q3_TEST_UNIT.o")
done
"${CC:-cc}" "${Q3_TEST_CFLAGS[@]}" -c "$Q3_TEST_ROOT/code/client/cl_main.c" -o "$Q3_TEST_DIR/cl_main.o"
"${CC:-cc}" "${Q3_TEST_CFLAGS[@]}" "$Q3_TEST_ROOT/tests/bsp_hunk_recovery_regression.c" \
    "${Q3_TEST_OBJECTS[@]}" "$Q3_TEST_DIR/cl_main.o" \
    "$Q3_TEST_ROOT/code/game/q_shared.c" "$Q3_TEST_ROOT/code/game/q_math.c" \
    -Wl,--gc-sections -lm -o "$Q3_TEST_DIR/bsp-hunk-recovery-tests"
# CL_StartHunkUsers traces each start to stdout; keep the test's own lines.
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 "$Q3_TEST_DIR/bsp-hunk-recovery-tests" |
    grep -v '^CL_StartHunkUsers: '
