#!/usr/bin/env bash
# Issue #253: check tests/real_content_equivalence.py without game data. It
# compares the current tree with the baseline commit on generated maps,
# models and a movie (tests/real_content_synthetic.py), which must differ
# only where tests/real_content_allowlist.txt says, and then checks that it
# fails on what it is for: unallowed differences, allow-list entries whose
# count or values are wrong, and a current tree with a changed trace epsilon,
# the q3dm17 flare fog clamp (#284) reverted, the MD3 frame bounds order
# check that rejected tag-only models restored (#282), and RoQ codebooks of
# 2x2 entries only rejected again (#304). A shallow clone fetches the
# baseline commit from origin; without it this fails rather than skips.
set -euo pipefail
export TMPDIR="${TMPDIR:-/var/tmp}"
Q3_TEST_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
Q3_TEST_DIR="$(mktemp -d "${TMPDIR:-/var/tmp}/q3-equivalence-tests.XXXXXX")"
trap 'rm -rf -- "$Q3_TEST_DIR"' EXIT
Q3_DRIVER=(python3 "$Q3_TEST_ROOT/tests/real_content_equivalence.py")
Q3_CACHE="$Q3_TEST_DIR/cache"
unset Q3_DEMO_PAK0 Q3_RETAIL_BASEQ3 Q3_REAL_CONTENT_MAPS

expect_failure() {
    local name="$1" log="$2"
    shift 2
    if "$@" > "$log" 2>&1; then
        cat "$log"
        echo "FAIL: $name passed" >&2
        exit 1
    fi
}

expect_line() {
    local name="$1" log="$2" pattern="$3"
    if ! grep -Fq -- "$pattern" "$log"; then
        cat "$log"
        echo "FAIL: $name: no '$pattern' in the report" >&2
        exit 1
    fi
}

# without content or --synthetic it skips
"${Q3_DRIVER[@]}" > "$Q3_TEST_DIR/skip.log"
expect_line "skip" "$Q3_TEST_DIR/skip.log" "real content equivalence skipped"

# the generated content, every harness: only allowed differences
"${Q3_DRIVER[@]}" --synthetic --fetch-baseline --build-cache "$Q3_CACHE" --output-dir "$Q3_TEST_DIR/out" \
    > "$Q3_TEST_DIR/synthetic.log" 2>&1 || { cat "$Q3_TEST_DIR/synthetic.log"; echo "FAIL: synthetic" >&2; exit 1; }
cat "$Q3_TEST_DIR/synthetic.log"
# pak1's synth_room.bsp replaces pak0's broken one, as in the engine
expect_line "pak order" "$Q3_TEST_DIR/synthetic.log" "input maps/synth_room.bsp from pak1.pk3"
expect_line "flare fog" "$Q3_TEST_DIR/synthetic.log" "allowed 18 by tests/real_content_allowlist.txt"
for Q3_KEY in "cm.load ok" "cm.trace.capsule.counts" "cm.areaconnect.2" "world.ob2-1.load ok" \
        "world.vertex.hunk.gridPayload" "world.ob0-0.surface.15.fogIndex"; do
    expect_line "output" "$Q3_TEST_DIR/out/current.txt" "maps/synth_room.bsp $Q3_KEY"
done
expect_line "rejection" "$Q3_TEST_DIR/out/baseline.txt" "maps/synth_onelightmap.bsp cm.load ok"
for Q3_KEY in "model.md3.0.header frames 16 tags 3 surfaces 0" "model.lerptag.2 tag_barrel found 24" \
        "model.bounds 99999 99999 99999 -99999" "model.console.again.lines 0"; do
    expect_line "output" "$Q3_TEST_DIR/out/current.txt" "models/weapons2/synth/synth_hand.md3 $Q3_KEY"
done
expect_line "output" "$Q3_TEST_DIR/out/current.txt" "models/synth/crate.md3 model.md3.0.surface.0.xyz"
expect_line "output" "$Q3_TEST_DIR/out/current.txt" "models/synth/skeleton.md4 model.md4.frames"
expect_line "output" "$Q3_TEST_DIR/out/current.txt" "models/synth/version14.md3 model.register 0"
for Q3_KEY in "roq.hold.frame.4 512x256" "roq.loop.end passes 2 frames 5 5" "roq.small.frame.4 draw 1" \
        "roq.hold.files open 0 opens 1 streams 0 zone 0"; do
    expect_line "output" "$Q3_TEST_DIR/out/current.txt" "video/synth_movie.roq $Q3_KEY"
done
expect_line "last chunk" "$Q3_TEST_DIR/synthetic.log" "allowed 3 by tests/real_content_allowlist.txt"

# the same outputs against other allow-lists
Q3_OUT=("$Q3_TEST_DIR/out/baseline.txt" "$Q3_TEST_DIR/out/current.txt")
Q3_ALLOW="$Q3_TEST_ROOT/tests/real_content_allowlist.txt"
: > "$Q3_TEST_DIR/empty.txt"
expect_failure "empty allow-list" "$Q3_TEST_DIR/empty.log" \
    "${Q3_DRIVER[@]}" --compare "${Q3_OUT[@]}" --allowlist "$Q3_TEST_DIR/empty.txt"
expect_line "empty allow-list" "$Q3_TEST_DIR/empty.log" "DIFFERENCE maps/synth_flarefog.bsp world.ob2-1.surface.15.fogIndex"
expect_line "empty allow-list" "$Q3_TEST_DIR/empty.log" "    baseline: 1"
grep -v synth_flarefog "$Q3_ALLOW" > "$Q3_TEST_DIR/count.txt"
echo 'maps/synth_flarefog.bsp world.*.surface.*.fogIndex 1 0 17 #284 One flare too few for this test.' >> "$Q3_TEST_DIR/count.txt"
expect_failure "wrong count" "$Q3_TEST_DIR/count.log" \
    "${Q3_DRIVER[@]}" --compare "${Q3_OUT[@]}" --allowlist "$Q3_TEST_DIR/count.txt"
expect_line "wrong count" "$Q3_TEST_DIR/count.log" "allows 17 differences on maps/synth_flarefog.bsp, but 18 were found"
grep -v synth_flarefog "$Q3_ALLOW" > "$Q3_TEST_DIR/value.txt"
echo 'maps/synth_flarefog.bsp world.*.surface.*.fogIndex 1 2 18 #284 The wrong current value for this test.' >> "$Q3_TEST_DIR/value.txt"
expect_failure "wrong value" "$Q3_TEST_DIR/value.log" \
    "${Q3_DRIVER[@]}" --compare "${Q3_OUT[@]}" --allowlist "$Q3_TEST_DIR/value.txt"
expect_line "wrong value" "$Q3_TEST_DIR/value.log" "DIFFERENCE maps/synth_flarefog.bsp world.vertex.surface.17.fogIndex"
cp "$Q3_ALLOW" "$Q3_TEST_DIR/stale.txt"
echo 'maps/synth_room.bsp cm.trace.point.00 * * 1 #253 A difference that is not there, for this test.' >> "$Q3_TEST_DIR/stale.txt"
expect_failure "stale entry" "$Q3_TEST_DIR/stale.log" \
    "${Q3_DRIVER[@]}" --compare "${Q3_OUT[@]}" --allowlist "$Q3_TEST_DIR/stale.txt"
expect_line "stale entry" "$Q3_TEST_DIR/stale.log" "allows 1 differences on maps/synth_room.bsp, but 0 were found"
echo 'maps/synth_room.bsp cm.load * * 1 #253' > "$Q3_TEST_DIR/bare.txt"
expect_failure "no justification" "$Q3_TEST_DIR/bare.log" \
    "${Q3_DRIVER[@]}" --compare "${Q3_OUT[@]}" --allowlist "$Q3_TEST_DIR/bare.txt"
expect_line "no justification" "$Q3_TEST_DIR/bare.log" "bare.txt:1: an entry is"
echo 'maps/synth_room.bsp cm.load * * 1 soon Because it was easier this way.' > "$Q3_TEST_DIR/noref.txt"
expect_failure "no reference" "$Q3_TEST_DIR/noref.log" \
    "${Q3_DRIVER[@]}" --compare "${Q3_OUT[@]}" --allowlist "$Q3_TEST_DIR/noref.txt"
expect_line "no reference" "$Q3_TEST_DIR/noref.log" "reference must be"

# a current tree that traces differently and has #284, #282 and #304 reverted
Q3_TREE="$Q3_TEST_DIR/tree"
mkdir -p "$Q3_TREE/code"
for Q3_DIR in qcommon game cgame ui renderer client; do cp -R "$Q3_TEST_ROOT/code/$Q3_DIR" "$Q3_TREE/code/"; done
python3 - "$Q3_TREE" <<'EOF'
import sys
def change(path, old, new):
    text = open(path).read()
    assert text.count(old) == 1, (path, old)
    open(path, 'w').write(text.replace(old, new))
change(sys.argv[1] + '/code/qcommon/cm_local.h', 'SURFACE_CLIP_EPSILON\t(0.125)', 'SURFACE_CLIP_EPSILON\t(0.0625)')
change(sys.argv[1] + '/code/renderer/tr_bsp.c', 'fogNum < -1 || fogNum >= s_worldData.numfogs - 1', 'fogNum < -1')
change(sys.argv[1] + '/code/renderer/tr_model_validate.h', '\tif ( !R_ModelFloats(data, 10) || R_ModelFloat(data + 36) < 0 ) return qfalse;\n',
       '\tunsigned int axis;\n\tif ( !R_ModelFloats(data, 10) || R_ModelFloat(data + 36) < 0 ) return qfalse;\n'
       '\tfor ( axis = 0; axis < 3; axis++ ) if ( R_ModelFloat(data + axis * 4) > R_ModelFloat(data + 12 + axis * 4) ) return qfalse;\n')
change(sys.argv[1] + '/code/client/cl_cin.c', '\tif ( !four && end - input >= two * 6 + 256 * 4 ) four = 256;', '\tif ( !flags ) four = 256;')
EOF
expect_failure "changed tree" "$Q3_TEST_DIR/changed.log" \
    "${Q3_DRIVER[@]}" --synthetic --current-tree "$Q3_TREE" --build-cache "$Q3_CACHE" --output-dir "$Q3_TEST_DIR/changed"
expect_line "changed tree" "$Q3_TEST_DIR/changed.log" "DIFFERENCE maps/synth_flarefog.bsp cm.trace.box.00"
expect_line "changed tree" "$Q3_TEST_DIR/changed.log" "allows 18 differences on maps/synth_flarefog.bsp, but 0 were found"
expect_line "changed tree" "$Q3_TEST_DIR/changed.log" "allows 3 differences on video/synth_movie.roq, but 0 were found"
# the report lists only the first differences: the rest are in its output
Q3_CHANGED="$Q3_TEST_DIR/changed/current.txt"
expect_line "changed tree" "$Q3_CHANGED" "models/weapons2/synth/synth_hand.md3 model.register 0"
expect_line "changed tree" "$Q3_CHANGED" \
    "synth_hand.md3 model.console.000 [2] RE_RegisterModel: models/weapons2/synth/synth_hand.md3: invalid frame bounds"
expect_line "changed tree" "$Q3_CHANGED" "video/synth_movie.roq roq.hold.end frames 3 "
expect_line "changed tree" "$Q3_TEST_DIR/changed.log" "the current tree does not load this content as the baseline does"
echo "real content equivalence self-tests passed"
