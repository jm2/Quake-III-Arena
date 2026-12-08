#!/usr/bin/env bash
# The file lists of all pk3s are kept in the zone, and filling it is fatal, at
# every launch: pk3s that would are left out, but never id's own paks.
set -euo pipefail
export TMPDIR="${TMPDIR:-/var/tmp}"
Q3_TEST_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
Q3_TEST_DIR="$(mktemp -d -p "${TMPDIR:-/var/tmp}" q3-fs-pack-index.XXXXXX)"
trap 'rm -rf -- "$Q3_TEST_DIR"' EXIT

# Mounting a pk3 reads only its central directory, so that is all these have.
python3 - "$Q3_TEST_DIR/install" <<'PY_PAKS'
import struct, sys
from pathlib import Path
def pak(game, name, files):
    folder = Path(sys.argv[1]) / game
    folder.mkdir(parents=True, exist_ok=True)
    directory = b"".join(
        struct.pack("<4s6H3I5H2I", b"PK\1\2", 20, 20, 0, 0, 0, 0, 0, 0, 0, 255, 0, 0, 0, 0, 0, 0) +
        b"%05d" % i + b"n" * 250 for i in range(files))
    (folder / name).write_bytes(directory + struct.pack("<4s4H2IH", b"PK\5\6", 0, 0, files, files, len(directory), 0, 0))
pak("baseq3", "a1.pk3", 12000)
pak("baseq3", "a2.pk3", 12000)
pak("baseq3", "a3.pk3", 40000)
pak("baseq3", "a4.pk3", 12000)
pak("baseq3", "pak0.pk3", 8000)
pak("baseq3", "zz.pk3", 1)
pak("missionpack", "pak0.pk3", 8000)
pak("mymod", "pak0.pk3", 8000)
PY_PAKS

"${CC:-cc}" -std=gnu99 -O1 -fno-omit-frame-pointer -ffunction-sections -fdata-sections \
    -fsanitize=address,undefined \
    "$Q3_TEST_ROOT/tests/fs_pack_index_regression.c" "$Q3_TEST_ROOT/code/qcommon/unzip.c" \
    "$Q3_TEST_ROOT/code/qcommon/md4.c" "$Q3_TEST_ROOT/code/game/q_shared.c" \
    -Wl,--gc-sections -lm -o "$Q3_TEST_DIR/pack-index-tests"
# LeakSanitizer cannot initialize in the local ptrace sandbox.
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
    "$Q3_TEST_DIR/pack-index-tests" "$Q3_TEST_DIR/install"
