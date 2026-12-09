#!/usr/bin/env bash
# The AltiVec loops against the C ones they stand in for (issue #28). They need
# a big-endian PowerPC, so only the ppc32 job runs them. They have no
# <altivec.h>, like the Mac build's.
set -euo pipefail

export TMPDIR="${TMPDIR:-/var/tmp}"
Q3_TEST_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

if ! "${CC:-cc}" -dM -E - < /dev/null | grep -q '__BIG_ENDIAN__' ||
   ! "${CC:-cc}" -maltivec -dM -E - < /dev/null 2>/dev/null | grep -q '__ALTIVEC__'; then
    echo "SKIP: the AltiVec loops need a big-endian PowerPC compiler"
    exit 0
fi

Q3_TEST_BINARY="$(mktemp "${TMPDIR:-/var/tmp}/q3-altivec.XXXXXX")"
trap 'rm -f -- "$Q3_TEST_BINARY"' EXIT

for part in snd renderer; do
    sources=()
    # snd_mix.c can't include it as the renderer's test does: snd_local.h has no include guard
    if [ "$part" = snd ]; then
        sources=("$Q3_TEST_ROOT/code/client/snd_altivec.c")
    fi
    "${CC:-cc}" -std=gnu99 -fgnu89-inline -O2 -maltivec -mabi=altivec -DQ3_ALTIVEC \
        -fno-strict-aliasing -fno-omit-frame-pointer -ffunction-sections -fdata-sections \
        -fsanitize=address,undefined -fno-sanitize-recover=all \
        "$Q3_TEST_ROOT/tests/altivec_${part}_regression.c" "${sources[@]}" \
        "$Q3_TEST_ROOT/code/game/q_shared.c" "$Q3_TEST_ROOT/code/game/q_math.c" \
        -Wl,--gc-sections -lm -o "$Q3_TEST_BINARY"
    # qemu-user's default processor has no AltiVec
    QEMU_CPU=7447a \
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 \
    UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 "$Q3_TEST_BINARY"
done
