#!/usr/bin/env bash
# Issue #253: check tests/real_content_equivalence.py without game data. It
# compares the current tree with the baseline commit on generated maps,
# models and a movie (tests/real_content_synthetic.py), which must differ
# only where tests/real_content_allowlist.txt says, and then checks that it
# fails on what it is for: unallowed differences, allow-list entries whose
# count or values are wrong, and a current tree with a changed trace epsilon,
# the q3dm17 flare fog clamp (#284) reverted, the MD3 frame bounds order
# check that rejected tag-only models restored (#282), RoQ codebooks of 2x2
# entries only rejected again (#304), bot chat's word search and synonym
# growth back as #66 left them (#294), and a TGA decoder that drops alpha.
# A shallow clone fetches the baseline commit from origin; without it this
# fails rather than skips.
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

# a key the changed tree prints otherwise than the baseline
expect_difference() {
    local name="$1" key="$2" old new
    old="$(grep -F -- "$key " "$Q3_TEST_DIR/out/baseline.txt" || true)"
    new="$(grep -F -- "$key " "$Q3_TEST_DIR/changed/current.txt" || true)"
    if [ -z "$old" ] || [ -z "$new" ] || [ "$old" = "$new" ]; then
        echo "FAIL: $name: $key is the same in the baseline and the changed tree" >&2
        exit 1
    fi
}

# an allow-list entry, by its references, that allowed this many differences
expect_allowed() {
    local name="$1" log="$2" count="$3" references="$4"
    if ! grep -Eq -- "^  allowed $count by [^ ]+ \($references\): " "$log"; then
        cat "$log"
        echo "FAIL: $name: no entry for $references allowed $count differences" >&2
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
expect_allowed "flare fog" "$Q3_TEST_DIR/synthetic.log" 18 "#284,#243"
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
expect_allowed "last chunk" "$Q3_TEST_DIR/synthetic.log" 3 "#70,#41"
# synth_t.c's team_leader type comes from an include behind a doubled separator
for Q3_KEY in "chat.synth.team_leader messages 2 2" "chat.names 2" "chat.files open 0 zone 0"; do
    expect_line "output" "$Q3_TEST_DIR/out/current.txt" "botfiles/bots/synth_t.c $Q3_KEY"
done
expect_line "rejection" "$Q3_TEST_DIR/out/baseline.txt" "botfiles/bots/broken_t.c chat.broken.load 8"
expect_line "output" "$Q3_TEST_DIR/out/current.txt" 'botfiles/syn.c chat.1.syn.game "Sarge\x19: I am the team leader"'
expect_line "output" "$Q3_TEST_DIR/out/current.txt" 'botfiles/match.c chat.4.match.command 1 type 8 subtype 128 0@0+5:"Visor"'
# a reply whose bot name starts past byte 127 of the match string, which
# retail's char offset wrapped negative and current leaves unset (#332)
expect_line "output" "$Q3_TEST_DIR/out/current.txt" 'Rocket Launcher": 1, candidates "[1] mine, " "[1] you wish"; 1 "you wish"; console none'
# synonyms that would grow a line past the message: retail wrote past it
expect_line "message end" "$Q3_TEST_DIR/out/baseline.txt" "botfiles/syn.c chat.51.syn.game past the message: length 786"
expect_allowed "message end" "$Q3_TEST_DIR/synthetic.log" 6 "#294,#245"
for Q3_KEY in "textures/synth/rle32.tga image.load 16x8 3c2652d9b0f3e329 alpha 12..255 translucent 58 gray 0" \
        "gfx/synth/palette.pcx image.load 16x8 1acdd18945fe7223 " "models/synth/skin24.bmp image.load 8x4 9c96c20c280609dc " \
        "menu/synth/indexed.bmp image.load 8x4 28039832ef666662 " "gfx/synth/gray.tga image.load 8x4 01bc6e60f08560a5 " \
        "levelshots/synth_room.jpg image.astga 16x16 " "textures/synth/edge.jpg image.load 20x12 "; do
    expect_line "output" "$Q3_TEST_DIR/out/baseline.txt" "$Q3_KEY"
done
expect_line "output" "$Q3_TEST_DIR/out/current.txt" "textures/synth/gray.jpg image.load 8x8 "
expect_allowed "grayscale JPEG" "$Q3_TEST_DIR/synthetic.log" 6 "#76,#43"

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

# a current tree that traces differently, has #284, #282, #304 and #294
# reverted and drops TGA alpha
Q3_TREE="$Q3_TEST_DIR/tree"
mkdir -p "$Q3_TREE/code"
for Q3_DIR in qcommon game cgame ui renderer client botlib jpeg-6; do cp -R "$Q3_TEST_ROOT/code/$Q3_DIR" "$Q3_TREE/code/"; done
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
# #294's three changes: the 1.32 word search, the skip past a replacement,
# and the caller's capacity for synonym growth
chat = sys.argv[1] + '/code/botlib/be_ai_chat.c'
change(chat, '''	int len, i, j;

	len = strlen(str1) - strlen(str2);
	for (i = 0; i <= len; i++, str1++)
	{
		//if not at the start of the string
		if (i)
		{
			//skip to the start of the next word
			while(*str1 && *str1 != ' ' && *str1 != '.' && *str1 != ',' && *str1 != '!') str1++;
			if (!*str1) break;
			str1++;
		} //end for
		//compare the word
		for (j = 0; str2[j]; j++)
		{
			if (casesensitive)
			{
				if (str1[j] != str2[j]) break;
			} //end if
			else
			{
				if (toupper((unsigned char)str1[j]) != toupper((unsigned char)str2[j])) break;
			} //end else
		} //end for
		//if there was a word match
		if (!str2[j])
		{
			//if the first string has an end of word
			if (!str1[j] || str1[j] == ' ' || str1[j] == '.' || str1[j] == ',' || str1[j] == '!') return str1;
		} //end if
		//a trailing delimiter leaves no later word before the terminator
		if (!*str1) break;
	} //end for
''', '''	char *word;
	int j;
	if (!*str2) return str1;
	for (word = str1; *word; word++) {
		if (word > str1 && word[-1] != ' ' && word[-1] != '.' && word[-1] != ',' && word[-1] != '!') continue;
		for (j = 0; str2[j] && word[j]; j++) {
			if (casesensitive ? word[j] != str2[j] : toupper((unsigned char)word[j]) != toupper((unsigned char)str2[j])) break;
		}
		if (!str2[j] && (!word[j] || word[j] == ' ' || word[j] == '.' || word[j] == ',' || word[j] == '!')) return word;
	}
''')
change(chat, '''		if (strlen(str) < strlen(replacement)) break;
		//find the next synonym in the string
		str = StringContainsWord(str+strlen(replacement), synonym, qfalse);''',
       '''		//find the next synonym in the string
		str = StringContainsWord(str + strlen(str2 ? synonym : replacement), synonym, qfalse);''')
change(chat, 'BotReplaceSynonymsSized(string, context, size);', 'BotReplaceSynonymsSized(string, context, strlen(string) + 1);')
change(sys.argv[1] + '/code/renderer/tr_image_tga.c', 'target[3] = bytesPerPixel == 4 ? pixel[3] : 255;', 'target[3] = 255;')
EOF
expect_failure "changed tree" "$Q3_TEST_DIR/changed.log" \
    "${Q3_DRIVER[@]}" --synthetic --current-tree "$Q3_TREE" --build-cache "$Q3_CACHE" --output-dir "$Q3_TEST_DIR/changed"
# the report lists only the first differences: the rest are in its output
expect_difference "changed tree" "maps/synth_flarefog.bsp cm.trace.box.00"
expect_line "changed tree" "$Q3_TEST_DIR/changed.log" "allows 18 differences on maps/synth_flarefog.bsp, but 0 were found"
expect_line "changed tree" "$Q3_TEST_DIR/changed.log" "allows 3 differences on video/synth_movie.roq, but 0 were found"
Q3_CHANGED="$Q3_TEST_DIR/changed/current.txt"
expect_line "changed tree" "$Q3_CHANGED" "models/weapons2/synth/synth_hand.md3 model.register 0"
expect_line "changed tree" "$Q3_CHANGED" \
    "synth_hand.md3 model.console.000 [2] RE_RegisterModel: models/weapons2/synth/synth_hand.md3: invalid frame bounds"
expect_line "changed tree" "$Q3_CHANGED" "video/synth_movie.roq roq.hold.end frames 3 "
# #66's word search finds a word after ", " or two spaces, which 1.32 skipped,
# and its capacity keeps "I'm" from growing into the "I am" match.c expects
expect_line "changed tree" "$Q3_TEST_DIR/changed.log" "DIFFERENCE botfiles/bots/synth_t.c chat.synth.game_enter.0"
expect_line "changed tree" "$Q3_CHANGED" "botfiles/syn.c chat.31.contains -1/-1 -1/-1 -1/-1 -1/-1 -1/-1 -1/-1 -1/-1 -1/-1 7/7 7/7 "
expect_line "changed tree" "$Q3_CHANGED" 'botfiles/syn.c chat.1.syn.game "Sarge\x19: I'"'"'m the team leader"'
expect_line "changed tree" "$Q3_CHANGED" "botfiles/rchat.c chat.1.command 0"
# the 32-bit TGAs, raw and run-length, lose their alpha
expect_line "changed tree" "$Q3_CHANGED" "textures/synth/raw32.tga image.load 8x8 c00adfe6eb59fc89 alpha 255..255 translucent 0"
expect_line "changed tree" "$Q3_CHANGED" "textures/synth/rle32.tga image.load 16x8 d44490186281d33c alpha 255..255 translucent 0"
expect_line "changed tree" "$Q3_TEST_DIR/changed.log" "the current tree does not load this content as the baseline does"
echo "real content equivalence self-tests passed"
