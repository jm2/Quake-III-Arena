#!/usr/bin/env python3
"""Compare what the current tree and id's 1.32c code make of stock content (#253).

All the September hardening was checked on synthetic fixtures, and stock
content then showed five regressions no CI job could see. This builds small
harnesses around the real loaders twice, from the working tree ("current")
and from the baseline commit (id's 2005 release, which behaves as retail
1.32c), runs both on each stock file and fails on any difference that
tests/real_content_allowlist.txt does not allow.

Content (the same variables as tests/run_real_content_tests.sh):
  Q3_DEMO_PAK0        the demo's pak0.pk3
  Q3_RETAIL_BASEQ3    a baseq3 directory with the retail pak?.pk3
  Q3_REAL_CONTENT_MAPS  optional: only these maps (names without maps/ or .bsp)
Without either, it says so and exits 0. --synthetic uses the generated maps,
models and movie of tests/real_content_synthetic.py instead, which is how CI
checks the machinery on every PR. Paks are read in the engine's order, so a
later pak's file wins, and the files the harnesses need are extracted to a
temporary directory.

The baseline commit has to be in the clone. A shallow CI checkout lacks it:
fetch it first with `git fetch --depth=1 origin <sha>`, or pass
--fetch-baseline. Q3_EQUIVALENCE_BASELINE names another commit.

Harness interface. A harness is one C file in tests/, registered in HARNESSES
below with the tree sources it links (one list, or one for each tree where
the trees split a file), the tree directories its headers need, a regular
expression for the pk3 entries it takes, and optionally one for further
entries those read, such as included files. The driver compiles it
twice with the same flags, against each tree's copy of those directories, with
REAL_CONTENT_BASELINE defined as 1 for the baseline build and 0 for the
current one; tests/real_content_harness.h has the shared stubs and output
helpers. It runs as

    harness [--traces N] <data directory> <qpath>...

and prints canonical lines "<qpath> <key> <value>", where every key starts with
the harness name and a dot, has no white space and appears once per input; the
value is the rest of the line. A rejection is a result, not a failure. The
driver adds "<qpath> <name>.exit 0" for an input the harness finished, or the
exit status of a crash, and then compares only that line for the input.

Allow-list: tests/real_content_allowlist.txt; see the comment at its top.

On hosts retail never ran on, the baseline gets small explicit fixes
(BASELINE_SHIMS): for code that assumed a 32-bit long, on LP64 hosts; for
the Linux PowerPC byte-order header, which never compiled; and, on every
host, for strcpy calls on overlapping strings, which glibc may copy in any
order and AddressSanitizer stops on. Current has the same fixes; each keeps
what retail did on its own hosts.
"""
import argparse
import concurrent.futures
import hashlib
import io
import os
import re
import shlex
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TESTS = os.path.join(ROOT, 'tests')
BASELINE = os.environ.get('Q3_EQUIVALENCE_BASELINE', 'dbe4ddb10315479fc00086f08e25d968b4b43c49')
ALLOWLIST = os.path.join(TESTS, 'real_content_allowlist.txt')
JOBS = int(os.environ.get('Q3_EQUIVALENCE_JOBS', '2'))
TIMEOUT = int(os.environ.get('Q3_EQUIVALENCE_TIMEOUT', '900'))
SHOW = 40


class Harness:
    def __init__(self, name, source, tree_sources, tree_dirs, inputs, files=None, flags=(), real_args=(),
                 synthetic_args=()):
        self.name, self.source, self.tree_dirs = name, source, tree_dirs
        # {'baseline': [...], 'current': [...]}, or one list for both
        self.tree_sources = tree_sources if isinstance(tree_sources, dict) else {
            'baseline': tree_sources, 'current': tree_sources}
        self.inputs, self.flags = re.compile(inputs), list(flags)
        self.files = re.compile(files) if files else self.inputs
        self.real_args, self.synthetic_args = list(real_args), list(synthetic_args)


MAPS = r'maps/[^/]+\.bsp$'
HARNESSES = [
    Harness('cm', 'tests/real_content_cm.c',
            ['code/qcommon/cm_load.c', 'code/qcommon/cm_patch.c', 'code/qcommon/cm_polylib.c',
             'code/qcommon/cm_test.c', 'code/qcommon/cm_trace.c', 'code/qcommon/md4.c',
             'code/game/q_shared.c', 'code/game/q_math.c'],
            ['code/qcommon', 'code/game', 'code/cgame', 'code/ui'], MAPS,
            real_args=['--traces', os.environ.get('Q3_EQUIVALENCE_TRACES', '80000')],
            synthetic_args=['--traces', os.environ.get('Q3_EQUIVALENCE_TRACES', '8000')]),
    Harness('world', 'tests/real_content_world.c',
            ['code/renderer/tr_bsp.c', 'code/renderer/tr_curve.c', 'code/game/q_shared.c', 'code/game/q_math.c'],
            ['code/renderer', 'code/qcommon', 'code/game', 'code/cgame', 'code/ui'], MAPS,
            # no GL headers on the host: the loaders need only a few names
            flags=['-include', os.path.join(TESTS, 'renderer_image_gl_stub.h')]),
    Harness('model', 'tests/real_content_model.c',
            ['code/renderer/tr_model.c', 'code/game/q_shared.c', 'code/game/q_math.c'],
            ['code/renderer', 'code/qcommon', 'code/game', 'code/cgame', 'code/ui'], r'models/.+\.md[34]$',
            flags=['-include', os.path.join(TESTS, 'renderer_image_gl_stub.h')]),
    # the harness includes the tree's cl_cin.c, to read its decoded frames
    Harness('roq', 'tests/real_content_roq.c', ['code/game/q_shared.c'],
            ['code/client', 'code/qcommon', 'code/game', 'code/cgame', 'code/ui', 'code/renderer'], r'video/[^/]+\.roq$'),
    # the harness includes the tree's be_ai_chat.c, to read the loaded lists;
    # the chat files a character names are bots/<name>_t.c
    Harness('chat', 'tests/real_content_botchat.c',
            ['code/botlib/l_precomp.c', 'code/botlib/l_script.c', 'code/botlib/l_memory.c',
             'code/botlib/l_libvar.c', 'code/botlib/l_log.c', 'code/game/q_shared.c'],
            ['code/botlib', 'code/game'], r'botfiles/((syn|rnd|match|rchat)\.c|bots/[^/]+_t\.c)$',
            # retail's chat loaders put each list's structures after strings
            # of any length, misaligned in both trees, and x86 and PowerPC
            # load them anyway; UBSan's alignment check would stop every file
            files=r'botfiles/.+\.[ch]$', flags=['-DBOTLIB', '-fno-sanitize=alignment'],
            real_args=['--corpus', os.path.join(TESTS, 'real_content_botchat.txt')],
            synthetic_args=['--corpus', os.path.join(TESTS, 'real_content_botchat.txt')]),
    # retail's tr_image.c held the decoders that current splits out, and each
    # tree links the JPEG library as its build did (code/unix/Makefile, CMake)
    Harness('image', 'tests/real_content_image.c', {
        'baseline': ['code/renderer/tr_image.c', 'code/game/q_shared.c'] + [
            'code/jpeg-6/%s.c' % name for name in (
                'jcapimin jchuff jcinit jccoefct jccolor jfdctflt jcdctmgr jcphuff jcmainct jcmarker jcmaster '
                'jcomapi jcparam jcprepct jcsample jdapimin jdapistd jdatasrc jdcoefct jdcolor jddctmgr jdhuff '
                'jdinput jdmainct jdmarker jdmaster jdpostct jdsample jdtrans jerror jidctflt jmemmgr jmemnobs '
                'jutils').split()],
        'current': ['code/renderer/tr_image.c', 'code/renderer/tr_image_bmp.c', 'code/renderer/tr_image_jpeg.c',
                    'code/renderer/tr_image_pcx.c', 'code/renderer/tr_image_tga.c', 'code/game/q_shared.c'] + [
            'code/jpeg-6/%s.c' % name for name in (
                'jcapimin jcapistd jccoefct jccolor jcdctmgr jchuff jcinit jcmainct jcmarker jcmaster jcomapi '
                'jcparam jcphuff jcprepct jcsample jctrans jdapimin jdapistd jdatadst jdatasrc jdcoefct jdcolor '
                'jddctmgr jdhuff jdinput jdmainct jdmarker jdmaster jdmerge jdphuff jdpostct jdsample jdtrans '
                'jerror jfdctflt jfdctfst jfdctint jidctflt jidctfst jidctint jidctred jmemmgr jmemnobs jquant1 '
                'jquant2 jutils').split()]},
            ['code/renderer', 'code/jpeg-6', 'code/qcommon', 'code/game', 'code/cgame', 'code/ui'],
            r'(textures|gfx|models|menu|levelshots|sprites)/.+\.(tga|jpg|pcx|bmp)$',
            flags=['-include', os.path.join(TESTS, 'renderer_image_gl_stub.h')]),
]
HARNESS_FILES = ['tests/real_content_harness.h', 'tests/renderer_image_gl_stub.h']

# Fixes to the baseline for hosts retail never ran on, each only where it
# applies: (host, path, retail text, replacement, why). Current has the same
# fixes, and each keeps what retail did on its own hosts.
BASELINE_SHIMS = [
    ('lp64', 'code/qcommon/md4.c', 'typedef unsigned long int UINT4;', 'typedef unsigned int UINT4;',
     'MD4 words must be 32 bits, or every map checksum differs'),
    ('lp64', 'code/client/cl_cin.c', '\tunsigned int\t\tmcomp[256];', '\tint\t\t\t\t\tmcomp[256];',
     'RoQ motion offsets are added to frame pointers, so a negative one must stay negative'),
    ('lp64', 'code/game/q_math.c', '\tlong i;\n\tfloat x2, y;\n\tconst float threehalfs = 1.5F;\n\n\tx2 = number * 0.5F;\n'
     '\ty  = number;\n\ti  = * ( long * ) &y;',
     '\tint i;\n\tfloat x2, y;\n\tconst float threehalfs = 1.5F;\n\n\tx2 = number * 0.5F;\n'
     '\ty  = number;\n\ti  = * ( int * ) &y;', "Q_rsqrt reads a float's 32 bits"),
    ('lp64', 'code/qcommon/cm_trace.c', '\tlong i;\n\tfloat x, y;\n\tconst float f = 1.5F;\n\n\tx = number * 0.5F;\n'
     '\ty  = number;\n\ti  = * ( long * ) &y;',
     '\tint i;\n\tfloat x, y;\n\tconst float f = 1.5F;\n\n\tx = number * 0.5F;\n'
     '\ty  = number;\n\ti  = * ( int * ) &y;', "SquareRootFloat, for capsule traces, reads a float's 32 bits"),
    # LoadBMP reads its header as longs into longs: 32 bits on retail's hosts
    ('lp64', 'code/renderer/tr_image.c', '\nBMP LOADING\n\n=========================================================\n*/\n',
     '\nBMP LOADING\n\n=========================================================\n*/\n#define long int\n',
     "LoadBMP's header fields and reads must be 32 bits, or it rejects every BMP with a data size"),
    ('lp64', 'code/renderer/tr_image.c', '/*\n=================================================================\n\nPCX LOADING\n',
     '#undef long\n/*\n=================================================================\n\nPCX LOADING\n',
     'the end of the 32-bit longs for LoadBMP'),
    # strcpy of a string onto itself one byte down: retail's C libraries
    # copied forward, as memmove does; glibc's strcpy need not, and ASan stops
    ('all', 'code/botlib/l_script.c', "\tif (*string == '\\\"')\n\t{\n\t\tstrcpy(string, string+1);",
     "\tif (*string == '\\\"')\n\t{\n\t\tmemmove(string, string+1, strlen(string+1)+1);",
     'StripDoubleQuotes moves a string onto itself, which ASan stops on'),
    ('all', 'code/botlib/l_script.c', "\tif (*string == '\\'')\n\t{\n\t\tstrcpy(string, string+1);",
     "\tif (*string == '\\'')\n\t{\n\t\tmemmove(string, string+1, strlen(string+1)+1);",
     'StripSingleQuotes moves a string onto itself, which ASan stops on'),
    ('all', 'code/botlib/l_precomp.c', '\t\t\tstrcpy(ptr, ptr+1);', '\t\t\tmemmove(ptr, ptr+1, strlen(ptr+1)+1);',
     'PC_ConvertPath moves a path onto itself, which ASan stops on'),
    # retail's big-endian builds were the Mac ones, which define it this way
    ('linux-ppc', 'code/game/q_shared.h', 'inline static float LittleFloat (const float *l) { return FloatSwap(l); }\n#endif',
     'inline static float LittleFloat (const float l) { return FloatSwap(&l); }\n#endif',
     'the Linux PowerPC LittleFloat took a pointer that no caller passes, so it never compiled'),
]

COMMON_FLAGS = ['-std=gnu99', '-O1', '-g', '-fno-omit-frame-pointer', '-fno-strict-aliasing',
                # fused multiply-add must not depend on instrumentation (PowerPC)
                '-ffp-contract=off']
# UBSan on the current tree; the baseline has known undefined behavior that
# retail compilers defined (signed shifts in LongSwap), so it gets -fwrapv
# and AddressSanitizer only, which still stops it at an out-of-bounds read,
# and its 2005 warnings are not this test's business.
TREE_FLAGS = {'current': ['-fsanitize=address,undefined'], 'baseline': ['-fsanitize=address', '-fwrapv', '-w']}
RUN_ENV = {'ASAN_OPTIONS': 'detect_leaks=0:halt_on_error=1:abort_on_error=0',
           'UBSAN_OPTIONS': 'halt_on_error=1:print_stacktrace=1'}


def fail(message):
    sys.exit('real_content_equivalence: ' + message)


def compiler():
    return shlex.split(os.environ.get('CC', 'cc'))


def target_hosts():
    """Which BASELINE_SHIMS hosts the compiler targets."""
    macros = set(subprocess.run(compiler() + ['-dM', '-E', '-x', 'c', os.devnull], stdout=subprocess.PIPE,
                                stderr=subprocess.DEVNULL, text=True).stdout.split())
    hosts = {'all'}
    if '__LP64__' in macros:
        hosts.add('lp64')
    if '__linux__' in macros and macros & {'__powerpc__', '__ppc__', '__PPC__'}:
        hosts.add('linux-ppc')
    return hosts


# ---- content

def pak_order(paks):
    """FS_AddGameDirectory sorts with FS_PathCmp, and a later pak wins."""
    return sorted(paks, key=lambda path: os.path.basename(path).lower().replace('\\', '/'))


def extract(paks, harnesses, data):
    """Extract every entry a harness takes or reads, the last pak's copy of each; returns the
    inputs, {qpath: pak}."""
    winners = {}
    for pak in pak_order(paks):
        with zipfile.ZipFile(pak) as archive:
            for info in archive.infolist():
                name = info.filename.replace('\\', '/').lower()
                if name.endswith('/') or not any(h.files.match(name) or h.inputs.match(name) for h in harnesses):
                    continue
                if name.startswith('/') or '..' in name.split('/'):
                    fail('unsafe entry %s in %s' % (info.filename, pak))
                winners[name] = (pak, info.filename)
    for name, (pak, entry) in sorted(winners.items()):
        path = os.path.join(data, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with zipfile.ZipFile(pak) as archive, archive.open(entry) as source, open(path, 'wb') as out:
            shutil.copyfileobj(source, out)
    return {name: pak for name, (pak, _) in winners.items() if any(h.inputs.match(name) for h in harnesses)}


def select_maps(inputs):
    wanted = os.environ.get('Q3_REAL_CONTENT_MAPS', '').split()
    if not wanted:
        return inputs
    maps = {name for name in inputs if re.match(MAPS, name)}
    missing = [name for name in wanted if 'maps/%s.bsp' % name not in maps]
    if missing:
        fail('no such maps: ' + ' '.join(missing))
    return {name: pak for name, pak in inputs.items()
            if not re.match(MAPS, name) or name[5:-4] in wanted}


# ---- trees and builds

def baseline_present():
    return subprocess.run(['git', '-C', ROOT, 'cat-file', '-e', BASELINE + '^{commit}'],
                          stderr=subprocess.DEVNULL).returncode == 0


def materialize_baseline(directory, dirs, fetch):
    if not baseline_present() and fetch:
        print('fetching baseline %s' % BASELINE)
        subprocess.run(['git', '-C', ROOT, 'fetch', '-q', '--no-tags', '--depth=1', 'origin', BASELINE])
    if not baseline_present():
        fail('baseline commit %s is not in this clone; fetch it with\n'
             '    git fetch --depth=1 origin %s\nor pass --fetch-baseline' % (BASELINE, BASELINE))
    archive = subprocess.run(['git', '-C', ROOT, 'archive', '--format=tar', BASELINE] + sorted(dirs),
                             stdout=subprocess.PIPE, check=True).stdout
    with tarfile.open(fileobj=io.BytesIO(archive)) as tar:
        for member in tar.getmembers():
            if member.name.startswith('/') or '..' in member.name.split('/'):
                fail('unsafe path in git archive: ' + member.name)
        try:
            tar.extractall(directory, filter='data')
        except TypeError:  # Python before 3.12 without the backport
            tar.extractall(directory)
    applied = []
    hosts = target_hosts()
    for host, path, old, new, why in BASELINE_SHIMS:
        full = os.path.join(directory, path)
        if host not in hosts or not os.path.exists(full):
            continue
        text = open(full, encoding='latin-1').read()
        if text.count(old) != 1:
            fail('%s shim for %s does not match the baseline exactly once' % (host, path))
        open(full, 'w', encoding='latin-1').write(text.replace(old, new))
        applied.append('%s: %s (%s)' % (host, path, why))
    return applied


def materialize_current(directory, source, dirs):
    for path in sorted(dirs):
        if not os.path.isdir(os.path.join(source, path)):
            fail('%s has no %s' % (source, path))
        shutil.copytree(os.path.join(source, path), os.path.join(directory, path))


def tree_digest(directory, dirs):
    digest = hashlib.sha256()
    for top in sorted(dirs):
        for base, subdirs, files in os.walk(os.path.join(directory, top)):
            subdirs.sort()
            for name in sorted(files):
                path = os.path.join(base, name)
                digest.update(os.path.relpath(path, directory).encode() + b'\0')
                with open(path, 'rb') as data:
                    digest.update(hashlib.sha256(data.read()).digest())
    return digest.hexdigest()


def build(harness, tree, kind, out_dir, cache):
    """Compile the harness against one tree; returns the binary's path."""
    flags = COMMON_FLAGS + TREE_FLAGS[kind] + harness.flags + [
        '-DREAL_CONTENT_BASELINE=%d' % (kind == 'baseline')] + [
        '-I' + os.path.join(tree, path) for path in harness.tree_dirs]
    key = hashlib.sha256()
    key.update(repr((compiler(), flags, kind, harness.name, harness.tree_sources[kind])).encode())
    key.update(tree_digest(tree, harness.tree_dirs).encode())
    for path in [harness.source] + HARNESS_FILES:
        with open(os.path.join(ROOT, path), 'rb') as data:
            key.update(data.read())
    tag = '%s-%s-%s' % (harness.name, kind, key.hexdigest()[:20])
    if cache:
        cached = os.path.join(cache, tag)
        if os.path.exists(cached):
            return cached
    work = os.path.join(out_dir, tag)
    os.makedirs(work, exist_ok=True)
    objects = []
    for source in harness.tree_sources[kind]:
        obj = os.path.join(work, source.replace('/', '_') + '.o')
        result = subprocess.run(compiler() + flags + ['-c', os.path.join(tree, source), '-o', obj],
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if result.returncode:
            fail('%s build of %s failed on %s:\n%s' % (kind, harness.name, source, result.stdout[-3000:]))
        objects.append(obj)
    binary = os.path.join(work, harness.name)
    result = subprocess.run(compiler() + flags + [os.path.join(ROOT, harness.source)] + objects + ['-lm', '-o', binary],
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if result.returncode:
        fail('%s build of %s failed:\n%s' % (kind, harness.name, result.stdout[-3000:]))
    if cache:
        os.makedirs(cache, exist_ok=True)
        shutil.copy2(binary, os.path.join(cache, tag + '.tmp'))
        os.replace(os.path.join(cache, tag + '.tmp'), os.path.join(cache, tag))
        return os.path.join(cache, tag)
    return binary


# ---- running

def parse_output(harness, text, inputs, lines):
    """Canonical lines into lines[(input, key)]; returns the inputs that ended."""
    for number, line in enumerate(text.split('\n'), 1):
        if not line:
            continue
        parts = line.split(' ', 2)
        if len(parts) < 2 or parts[0] not in inputs or not parts[1].startswith(harness.name + '.'):
            fail('%s printed a line that is not "<input> %s.<key> <value>" (line %d): %r' %
                 (harness.name, harness.name, number, line[:200]))
        key = (parts[0], parts[1])
        if key in lines:
            fail('%s printed %s twice for %s' % (harness.name, parts[1], parts[0]))
        lines[key] = parts[2] if len(parts) > 2 else ''


def run_harness(harness, binary, kind, data, inputs, args):
    """{(input, key): value} for one build, with each input's exit line."""
    def run(names):
        try:
            result = subprocess.run([binary] + args + [data] + names, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                    timeout=TIMEOUT, env=dict(os.environ, **RUN_ENV), errors='replace', text=True)
            return result.returncode, result.stdout, result.stderr
        except subprocess.TimeoutExpired:
            return 'timeout', '', 'timed out after %d seconds' % TIMEOUT

    lines, crashes = {}, {}
    status, stdout, stderr = run(inputs)
    if status == 0:
        parse_output(harness, stdout, inputs, lines)
        for name in inputs:
            lines[(name, harness.name + '.exit')] = '0'
        return lines, crashes
    # find the input that crashed, keeping the others' results
    for name in inputs:
        status, stdout, stderr = run([name])
        if status == 0:
            parse_output(harness, stdout, [name], lines)
        else:
            crashes[name] = stderr[-4000:]
        lines[(name, harness.name + '.exit')] = str(status)
    return lines, crashes


# ---- the allow-list

class Entry:
    def __init__(self, path, number, fields):
        self.where = '%s:%d' % (os.path.relpath(path, ROOT) if path.startswith(ROOT) else path, number)
        self.input, self.key, self.baseline, self.current, count, self.reference = fields[:6]
        self.justification = fields[6]
        if count != 'any' and not re.match(r'^[1-9][0-9]*$', count):
            fail('%s: count must be a positive number or "any"' % self.where)
        self.count = None if count == 'any' else int(count)
        if not all(re.match(r'^(#[0-9]+|[0-9a-f]{7,40})$', ref) for ref in self.reference.split(',')):
            fail('%s: reference must be #<issue> or a commit, comma-separated' % self.where)
        if len(self.justification.split()) < 3:
            fail('%s: every entry needs a justification' % self.where)
        self.patterns = [glob_regex(field) for field in (self.input, self.key, self.baseline, self.current)]
        self.matched = {}

    def applies(self, name, key):
        return self.patterns[0].match(name) and self.patterns[1].match(key)

    def allows(self, name, key, baseline, current):
        return bool(self.applies(name, key) and self.patterns[2].match(baseline) and self.patterns[3].match(current))


def glob_regex(pattern):
    """Only * is special: it matches any text, spaces included."""
    return re.compile('^' + '.*'.join(re.escape(part) for part in pattern.split('*')) + '$')


def load_allowlist(paths):
    entries = []
    for path in paths:
        with open(path, encoding='utf-8') as source:
            for number, line in enumerate(source, 1):
                line = line.strip()
                if not line or line.startswith('#'):
                    continue
                fields = []
                rest = line
                while len(fields) < 6 and rest:
                    token = re.match(r'"([^"]*)"\s*|(\S+)\s*', rest)
                    fields.append(token.group(1) if token.group(1) is not None else token.group(2))
                    rest = rest[token.end():]
                fields.append(rest)
                if len(fields) < 7 or not rest:
                    fail('%s:%d: an entry is "<input> <key> <baseline> <current> <count> <reference> '
                         '<justification>"' % (path, number))
                entries.append(Entry(path, number, fields))
    return entries


# ---- comparing

def compare(baseline, current, entries, crashes=None):
    """Prints the report; returns the number of problems."""
    crashes = crashes or {}
    crashed = set()
    for side in (baseline, current):
        for (name, key), value in side.items():
            if key.endswith('.exit') and value != '0':
                crashed.add((name, key[:-len('exit')]))
    differences = []
    keys = sorted(set(baseline) | set(current))
    for name, key in keys:
        prefix = key[:key.index('.') + 1]
        if (name, prefix) in crashed and not key.endswith('.exit'):
            continue  # a crash leaves nothing else to compare
        old, new = baseline.get((name, key), '-'), current.get((name, key), '-')
        if old != new:
            differences.append((name, key, old, new))
    inputs = sorted({name for name, _ in keys})
    problems = []
    unallowed = []
    for name, key, old, new in differences:
        entry = next((e for e in entries if e.allows(name, key, old, new)), None)
        if entry:
            entry.matched[name] = entry.matched.get(name, 0) + 1
        else:
            unallowed.append((name, key, old, new))
    for entry in entries:
        if entry.count is None:
            continue
        for name in inputs:
            if not any(entry.applies(name, key) for n, key in keys if n == name):
                continue
            if entry.matched.get(name, 0) != entry.count:
                problems.append('%s allows %d differences on %s, but %d were found; update or remove it' %
                                (entry.where, entry.count, name, entry.matched.get(name, 0)))
    print('compared %d lines for %d inputs: %d differences, %d allowed' %
          (len(keys), len(inputs), len(differences), len(differences) - len(unallowed)))
    for entry in entries:
        if entry.matched:
            print('  allowed %d by %s (%s): %s' % (sum(entry.matched.values()), entry.where, entry.reference,
                                                 entry.justification[:100]))
    for name, key, old, new in unallowed[:SHOW]:
        print('DIFFERENCE %s %s\n    baseline: %s\n    current:  %s' % (name, key, old[:300], new[:300]))
    if len(unallowed) > SHOW:
        print('... and %d more differences' % (len(unallowed) - SHOW))
    for (kind, name, harness), text in sorted(crashes.items()):
        print('CRASH %s build of %s on %s:\n%s' % (kind, harness, name, text))
    for problem in problems:
        print('ALLOW-LIST ' + problem)
    return len(unallowed) + len(problems) + len(crashes)


def read_lines(path):
    lines = {}
    with open(path, encoding='utf-8', errors='replace') as source:
        for line in source:
            parts = line.rstrip('\n').split(' ', 2)
            if len(parts) >= 2:
                lines[(parts[0], parts[1])] = parts[2] if len(parts) > 2 else ''
    return lines


def write_lines(path, lines):
    with open(path, 'w', encoding='utf-8') as out:
        for (name, key), value in sorted(lines.items()):
            out.write('%s %s %s\n' % (name, key, value))


# ---- main

def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--synthetic', action='store_true', help='use tests/real_content_synthetic.py maps')
    parser.add_argument('--harness', action='append', choices=[h.name for h in HARNESSES],
                        help='run only this harness (repeatable)')
    parser.add_argument('--current-tree', default=ROOT, help='the tree to compare with the baseline')
    parser.add_argument('--allowlist', action='append', help='instead of tests/real_content_allowlist.txt')
    parser.add_argument('--fetch-baseline', action='store_true', help='git fetch the baseline commit if missing')
    parser.add_argument('--build-cache', help='keep and reuse harness builds here (keyed on sources and flags, '
                        'not on the compiler version)')
    parser.add_argument('--output-dir', help='save baseline.txt and current.txt here')
    parser.add_argument('--compare', nargs=2, metavar=('BASELINE', 'CURRENT'),
                        help='only compare two saved outputs')
    options = parser.parse_args()
    entries = load_allowlist(options.allowlist or [ALLOWLIST])
    if options.compare:
        sys.exit(1 if compare(read_lines(options.compare[0]), read_lines(options.compare[1]), entries) else 0)

    paks = []
    if not options.synthetic:
        if os.environ.get('Q3_RETAIL_BASEQ3'):
            paks = [os.path.join(os.environ['Q3_RETAIL_BASEQ3'], name)
                    for name in os.listdir(os.environ['Q3_RETAIL_BASEQ3']) if re.match(r'^pak[0-9]\.pk3$', name, re.I)]
            if not paks:
                fail('no pak?.pk3 in Q3_RETAIL_BASEQ3=' + os.environ['Q3_RETAIL_BASEQ3'])
        elif os.environ.get('Q3_DEMO_PAK0'):
            paks = [os.environ['Q3_DEMO_PAK0']]
            if not os.path.isfile(paks[0]):
                fail('Q3_DEMO_PAK0 is not a file: ' + paks[0])
        else:
            print('real content equivalence skipped: neither Q3_DEMO_PAK0 nor Q3_RETAIL_BASEQ3 is set '
                  '(--synthetic runs it on generated maps)')
            return
    harnesses = [h for h in HARNESSES if not options.harness or h.name in options.harness]
    work = tempfile.mkdtemp(prefix='q3-equivalence.', dir=os.environ.get('TMPDIR', '/var/tmp'))
    try:
        if options.synthetic:
            sys.path.insert(0, TESTS)
            sys.dont_write_bytecode = True
            import real_content_synthetic
            paks = [os.path.join(work, 'paks', name) for name in ('pak0.pk3', 'pak1.pk3')]
            real_content_synthetic.write_paks(os.path.join(work, 'paks'))
        data = os.path.join(work, 'data')
        os.mkdir(data)
        inputs = select_maps(extract(paks, harnesses, data))
        if not inputs:
            fail('no inputs for %s in %s' % (' '.join(h.name for h in harnesses), ' '.join(paks)))
        for name, pak in sorted(inputs.items()):
            print('input %s from %s' % (name, os.path.basename(pak)))

        dirs = sorted({path for h in harnesses for path in h.tree_dirs})
        trees = {'baseline': os.path.join(work, 'baseline'), 'current': os.path.join(work, 'current')}
        os.mkdir(trees['baseline'])
        os.mkdir(trees['current'])
        for shim in materialize_baseline(trees['baseline'], dirs, options.fetch_baseline):
            print('baseline fix for this host, ' + shim)
        materialize_current(trees['current'], os.path.abspath(options.current_tree), dirs)
        print('baseline %s, current %s, CC=%s' % (BASELINE[:12], options.current_tree, ' '.join(compiler())))

        builds = {}
        with concurrent.futures.ThreadPoolExecutor(JOBS) as pool:
            futures = {(h.name, kind): pool.submit(build, h, trees[kind], kind, os.path.join(work, 'build'),
                                                   options.build_cache)
                       for h in harnesses for kind in ('baseline', 'current')}
            for key, future in futures.items():
                builds[key] = future.result()

        outputs = {'baseline': {}, 'current': {}}
        crashes = {}
        with concurrent.futures.ThreadPoolExecutor(JOBS) as pool:
            futures = {}
            for h in harnesses:
                names = sorted(name for name in inputs if h.inputs.match(name))
                args = h.synthetic_args if options.synthetic else h.real_args
                for kind in ('baseline', 'current'):
                    futures[(h.name, kind)] = pool.submit(run_harness, h, builds[(h.name, kind)], kind, data, names,
                                                          args)
            for (name, kind), future in futures.items():
                lines, crashed = future.result()
                outputs[kind].update(lines)
                for input_name, text in crashed.items():
                    crashes[(kind, input_name, name)] = text
        if options.output_dir:
            os.makedirs(options.output_dir, exist_ok=True)
            for kind in outputs:
                write_lines(os.path.join(options.output_dir, kind + '.txt'), outputs[kind])
        problems = compare(outputs['baseline'], outputs['current'], entries, crashes)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    if problems:
        fail('%d problem(s): the current tree does not load this content as the baseline does' % problems)
    print('real content equivalence passed')


if __name__ == '__main__':
    main()
