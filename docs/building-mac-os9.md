# Building the Mac OS 9 port

This port uses Retro68 to build one monolithic PowerPC Classic Mac OS
application. The base game is the default; Team Arena is an explicit option.

## Linux/macOS host

From the repository root (the scripts work from the repository root whatever
directory they are started from, so `~/Quake-III-Arena/build_mac.sh` works
too):

```sh
./setup_retro68.sh
./build_mac.sh --base-only
```

For Team Arena:

```sh
./build_mac.sh --team-arena
```

The script configures `build_mac/` and builds. As Retro68's `add_application`
does, CMake links `Quake3.xcoff`, converts it with MakePEF to `Quake3.pef`, and
runs Rez to combine that PEF (the data fork) with `code/mac/mac_resources.r`
and `code/mac/quake3_icons.r` into an `APPL`/`IDQ3` application. The script
rejects a PEF without the `Joy!peff` magic, `pwpc` architecture, and a
plausible size. No game data is needed.

Every build writes the same launchable application in host-independent
containers. There is no `Quake3.dsk`: Retro68's Rez sizes that image as the
forks plus 20 KB, rounded up to 800 KB, and ignores `hfs_write` errors
(`ResourceFiles/ResourceFile.cc`), so a larger application could come out
truncated, and nothing used it.

| Output | Contents |
| --- | --- |
| `build_mac/Quake3.bin` | MacBinary; decode on the Mac or copy into an emulator |
| `build_mac/Quake3.ad` + `build_mac/%Quake3.ad` | AppleDouble data fork + resource fork/Finder info pair, as `genisoimage -hfs -double` reads it |

A Team Arena build adds the same set for `Quake3_TeamArena`. Rez cannot set
Finder flags, so `mac_app.py` sets kHasBundle (without it the Finder ignores
the `BNDL`) and fails the build unless every container is `APPL`/`IDQ3`,
carries the PEF byte for byte as its data fork, has non-empty `cfrg`, `SIZE`,
`BNDL`, `FREF`, `ICN#`, `ics#`, `icl8` and `ics8` resources, a `cfrg` (0)
naming a PowerPC application in the data fork, and a `BNDL` signed `IDQ3`.
Re-check a build with:

```sh
python3 mac_app.py verify --pef build_mac/Quake3.pef \
    build_mac/Quake3.bin build_mac/%Quake3.ad
```

Next to the PEF, `build_mac/Quake3.manifest.txt` records its SHA-256 and the
toolchain that built it; see [Pinned toolchain inputs](#pinned-toolchain-inputs).
The script stops unless the manifest's `pef_sha256` is the PEF's.

Building needs Retro68 (compiler, MakePEF, Rez and its `RIncludes`), CMake
3.12 or newer, make, and Python 3 (`build_mac.ps1`: CMake and Python). Package
mode also needs genisoimage or mkisofs (or hdiutil on macOS). The scripts
check for these before they start.

## Pinned toolchain inputs

`retro68-versions.txt` pins what `setup_retro68.sh` and `setup_retro68.ps1`
build the toolchain from (issue #227): Retro68 commit `83b9c8d2c5` (GCC 12.2.0)
and its `multiversal` submodule, and the SHA-256 of each SDK archive. Each SDK
comes from either of two archives, each with its own pin, in any mix:

| SDK | Original (Macintosh Garden) | Alternate (Macintosh Repository) |
| --- | --- | --- |
| MPW Universal Interfaces 3.4 | `MPW_fully_updated.sit` | `InterfacesAndLibraries.zip` (item 20277) |
| OpenGL SDK 1.2 | `OpenGL_SDK_1.2.sit` | `OpenGL_SDK_1.2.img_.bin` (item 20119) |

The Macintosh Garden URLs answered 404 in December 2026. The alternates do not
hold the same bytes as the originals: the zip is MPW's `Interfaces&Libraries`
folder, and the `.img_.bin` is Apple's Disk Copy 6 (NDIF) image of the OpenGL
SDK volume. They are accepted because a toolchain set up from them
cross-builds both products (`build_mac.sh --team-arena`) with no new
warnings. unar extracts the zip. It cannot open the disk image, so `ndif_extract.py` lays out
its files and resource forks as unar would; that needs `python3`
(`setup_retro68.ps1`: `python`), and only for that image.

- A fresh setup clones Retro68 into `tools/Retro68-src.partial`, checks out
  the pinned commit and its submodules, and renames the clone to
  `tools/Retro68-src` only if `git submodule status --recursive` lists exactly
  the pinned submodule commits. Otherwise it removes the partial clone and
  stops.
- An existing `tools/Retro68-src` is never pulled, switched or updated, its
  submodules included. If it is at another commit, is not a git checkout, or
  has a submodule that is missing, at another commit or in conflict, setup
  stops before anything changes (`setup_retro68.ps1` also before it accepts
  an installed toolchain or builds unar). To build the pinned toolchain, move
  `tools/Retro68-src`, `tools/Retro68-build` and `tools/Retro68-work` aside
  and run setup again.
- For each SDK, setup looks for the original in `tools/`, then at the
  repository root, then for the alternate in the same places. Otherwise it
  downloads the original, and if that fails or does not match, the
  alternate, each to `tools/<name>.part`. A Macintosh Repository URL is that
  site's download page, and setup posts the page's download form as a
  browser does. Setup extracts neither SDK until both match their pins, and
  hashes each archive again right before extracting it. A local copy that
  does not match (truncated, damaged, empty or another file) is reported and
  left in place, and one in `tools/` stops setup before anything is
  downloaded; a download that does not match is discarded.
- On Windows without `unar`, `setup_retro68.ps1` builds it from XADMaster and
  universal-detector at pinned commits.

To move to another Retro68 commit, change `RETRO68_COMMIT` and every
`RETRO68_SUBMODULE` line together, then rebuild the toolchain.

After MakePEF, every build writes `build_mac/<name>.manifest.txt` next to
`<name>.pef`:

```text
pef=Quake3.pef
pef_sha256=<SHA-256 of Quake3.pef>
gcc_version=powerpc-apple-macos-gcc (GCC) 12.2.0
retro68_commit=83b9c8d2c58f8efb0925a305aca1e0edab2e6571
retro68_submodule=multiversal 25b78f82807a967772797ab3b9d4b86c9137fcdf
retro68_pinned=yes
static_modules_ldscript_sha256=<SHA-256 of Quake3.static-modules.x>
```

`gcc_version` is the first line of the compiler's `--version`. The commit and
submodules come from the Retro68 checkout next to the toolchain
(`tools/Retro68-src` for `tools/Retro68-build`); `unknown` means there is
none. `retro68_pinned=no` means they are not the ones `retro68-versions.txt`
pins. `static_modules_ldscript_sha256` is the hash of the linker script the
configure generates from the toolchain's default script to bracket the game
modules (issue #457). The manifest holds no dates or paths, so it changes only
with the PEF or the toolchain.

## Reproducible builds

The same commit, built with the same toolchain and the same
`SOURCE_DATE_EPOCH`, gives byte-identical `<name>.pef`, `<name>.bin`,
`<name>.ad` and `%<name>.ad` files, and the same `pef_sha256`, in any checkout
directory and at any time (issue #405). Package mode's
`Quake3_Install.img.bin` is byte-identical too when it is made with
genisoimage or mkisofs from the same game data.

`build_mac.sh` and `build_mac.ps1` set `SOURCE_DATE_EPOCH` to the time of the
last commit (`git log -1 --format=%ct`) when it is unset or empty and the
repository root is a git checkout, and print the value they use. Every build
of a commit is therefore reproducible by default. Uncommitted changes do not
change the value. To use another time, set it yourself:

```sh
SOURCE_DATE_EPOCH=1767225600 ./build_mac.sh
```

- `cmake/Quake3PrefixMap.cmake` compiles with
  `-ffile-prefix-map=<source tree>=.`, so `__FILE__` (in `assert()` messages)
  and debug information name `./code/...` instead of the checkout directory.
- GCC takes `__DATE__` (the version string and the `gamedate` cvar) from
  `SOURCE_DATE_EPOCH`.
- Rez stamps the MacBinary dates with the time it runs, whatever
  `SOURCE_DATE_EPOCH` says. `mac_app.py finalize` writes `SOURCE_DATE_EPOCH`
  over them. The AppleDouble pair holds no dates.
- In package mode, `mac_app.py set-dates` sets the modification time of
  everything in `release_mac/content` to `SOURCE_DATE_EPOCH`, genisoimage runs
  with `TZ=UTC`, and `mac_app.py set-dates` then writes `SOURCE_DATE_EPOCH`
  over the dates genisoimage stamped with the time it ran: the HFS volume
  dates (both master directory blocks), folder and file dates, and the ISO
  9660 volume descriptor dates. It also zeroes the free space of the HFS
  catalog's leaf nodes, where genisoimage leaves stale records, and each
  fork's slack (its logical end to the end of its last allocation block).
  With the retail 457 MB `pak0.pk3` the allocation blocks are 8 KB, and
  genisoimage leaves uninitialized memory there. No ISO 9660 extent lies in
  that slack.
  `ndif_image.py` writes its MacBinary dates from `SOURCE_DATE_EPOCH` too.
  Images made with hdiutil (HFS+) are not normalized.

Without `SOURCE_DATE_EPOCH` (no git, or a source tree without `.git`), the
dates are those of the build, and builds made on different days also differ
in `__DATE__`.

`tests/run_reproducible_build_tests.sh` checks the prefix map. With
genisoimage or mkisofs installed, it compares two install images made a second
apart from a 200 MB sparse `pak0.pk3`, so the allocation blocks are larger
than 2 KB, as with the retail data. When Rez is installed, it also compares
two Rez and `finalize` runs made in different directories and time zones.

## Checking and rebuilding the toolchain

Before CMake runs, `build_mac.sh` runs `check_retro68.sh` (`build_mac.ps1` runs
`check_retro68.ps1`). Finding the programs is not enough: after a host OS
upgrade `powerpc-apple-macos-gcc --version` can still work while `cc1`, `ar`,
Rez and MakeImport fail to load their shared libraries, and CMake would then
report only that the compiler identification is unknown. The check therefore
runs the toolchain in a scratch directory under `${TMPDIR:-/var/tmp}`, which
takes well under a second: `gcc --version`, `gcc -c` and `g++ -c` with the
`CMakeLists.txt` flags, `ar` and `ranlib` on the object, `ld --version`,
`objdump --version` (the build reads the AltiVec objects with it), and
MakePEF, MakeImport and Rez without input. It then links a small C file with
`-lm -lInterfaceLib`, converts it with MakePEF (the result must start with
`Joy!peff`/`pwpc`) and has Rez build an application from it. Run it by hand
with `bash check_retro68.sh [tools/Retro68-build]`.

If a step fails (exit status 1), the build stops before CMake and prints the
step and the tool's output, which names a library the host cannot load (for
example `libisl.so.23` for `cc1`). On Linux the check also lists every library
`ldd` cannot find for the toolchain's programs. Install the missing libraries
or rebuild the toolchain. Exit status 3 means the check itself could not run:
its scratch directory is missing, read-only, full or out of inodes, or a
signal from outside (the OOM killer, a timeout, Ctrl-C) stopped a step. It
says nothing about the toolchain, and the build stops with that message
instead.

`setup_retro68.sh` resumes an earlier build with `--skip-thirdparty` only if
`check_retro68.sh --tools-only` passes. If the tools cannot run, it rebuilds
everything, but it never deletes the toolchain: it first moves
`tools/Retro68-build` and `tools/Retro68-work` aside to `*.broken-<UTC time>`
(an incomplete earlier build to `*.previous-<UTC time>`) and prints how to
restore them. Moved-aside toolchains are never removed automatically; delete
them once the new toolchain works. The work tree holds only build
intermediates (several GB), so setup keeps one moved-aside copy of it and
removes the older one when it moves a newer one aside. If the check could not
run, for example because a signal from outside stopped a step or TMPDIR is out
of space or inodes, setup stops before changing anything. `setup_retro68.ps1`
does the same with `check_retro68.ps1` (it renames `tools/Retro68-build`
aside).

### Rebuilding on a host with GCC 16

`setup_retro68.sh` builds Retro68's GCC 12.2 with the host's default compiler.
GCC 16 (Fedora 44) defaults to C++20, which GCC 12.2's host build fails under:
libcody's `u8` literals become `char8_t`, and `<memory>`, which
`gcc/system.h` includes after `safe-ctype.h`, now pulls in `<locale>` and
clashes with its `toupper`/`isalpha` macros. Binutils, hfsutils and the
Retro68 host tools build as they are. Setting `CC`/`CXX` does not help,
because `build-toolchain.bash` overwrites them from its
`--host-c-compiler`/`--host-cxx-compiler` options, but it keeps `CXXFLAGS`.
So when the host `g++` defaults to a C++ newer than C++17, `setup_retro68.sh`
and `setup_retro68.ps1` build with `CXXFLAGS="-O2 -std=gnu++11"` and say so
(C++11, because libcody's `configure` accepts no other `-std`; a `-std` you
set in `CXXFLAGS` yourself is kept). Retro68's CMake projects add `-std=gnu++17`
after it, and GCC's target libraries do not use `CXXFLAGS`.

Before setup did this, the toolchain in use since 2026-09-23 (Retro68
`83b9c8d2c5`, GCC 12.2.0) was rebuilt by hand. Building everything with
Clang was not enough: the Clang-built PowerPC `ld` segfaults on large links
such as Quake3. It was rebuilt as follows, and builds PEFs byte-identical to
the previous toolchain's:

```sh
SRC=$PWD/tools/Retro68-src
PREFIX=$PWD/tools/Retro68-build.new   # must not exist yet
WORK=${TMPDIR:-/var/tmp}/retro68-rebuild-work
mkdir -p "$WORK" && cd "$WORK"

# GCC, the host tools and the target libraries, built with Clang. This stops
# at the LaunchAPPLServer sample (the Clang-built ld crashes on it), which
# Quake3 does not need.
bash "$SRC/build-toolchain.bash" --prefix="$PREFIX" --no-68k --no-carbon \
    --host-c-compiler=clang --host-cxx-compiler=clang++

# binutils again, built with host GCC in C17 mode, over the Clang-built ones.
mkdir binutils-build-ppc-gcc && cd binutils-build-ppc-gcc
CC=gcc CFLAGS='-O2 -std=gnu17' "$SRC/binutils/configure" --disable-plugins \
    --target=powerpc-apple-macos --prefix="$PREFIX" --disable-doc
make -j"$(nproc)" && make install
cd ..

# The target libraries the stopped build did not install.
cmake -P build-target-ppc/libretro/cmake_install.cmake
cmake -P build-target-ppc/Console/cmake_install.cmake
```

Then check the new toolchain with
`bash check_retro68.sh tools/Retro68-build.new`, move the old
`tools/Retro68-build` aside and rename the new one to `tools/Retro68-build`
(the install tree is relocatable). The next
`build_mac.sh` run copies the OpenGL SDK headers into its prepared include
directory. The rebuilt toolchain needs no `LD_LIBRARY_PATH`.

## Windows host

In PowerShell:

```powershell
.\setup_retro68.ps1
.\build_mac.ps1 --base-only
```

Use `--team-arena` for the expansion. Like `setup_retro68.sh`, the setup
script runs `build-toolchain.bash` from `tools\Retro68-work` and moves an
earlier `tools\Retro68-build` and `tools\Retro68-work` aside before a full
build. A `unar` it has to build goes to `tools\unar-bin`, not into the
toolchain prefix. The scripts parse successfully under
PowerShell, but this review has not completed a native Windows toolchain/build
run; that remains required.

## Legal game data and packaging

The GPL source does not include retail Quake III Arena or Team Arena data.
Packaging requires legally obtained `baseq3\pak0.pk3`; a Team Arena package
also requires `missionpack\pak0.pk3`. The old demo fallback was removed because
it placed `demoq3` data under `baseq3` and produced an application that could
not load `default.cfg`.

Every `pak*.pk3` beside the `pak0.pk3` goes into the image, so keep exactly one
`baseq3` (and `missionpack`) folder with a `pak0.pk3` under the data root:
packaging stops and lists them if it finds more than one. The data root is the
repository tree, or the directory given with `--data=DIR`. When `pak1.pk3` is
missing, the point release paks are downloaded from ioquake3's
`quake3-latest-pk3s.zip`, and packaging stops if the zip's SHA-256 is not the
one pinned in both scripts, or if the download fails. With `--offline` nothing
is downloaded, and packaging stops instead if the point release paks are not
already there.

Before the image is made, `pak_identity.py` checks the staged paks: `baseq3`
must hold exactly id's `pak0.pk3` to `pak8.pk3`, and `missionpack` exactly
`pak0.pk3` to `pak3.pk3`, each with the header checksum the engine itself
computes and recognises (`FS_IdPakGame` in `code/qcommon/files.c`). A demo
pak, a pak from another release, an edited or renamed pak, a missing one and
any extra `pak*.pk3` stop packaging. Retail copies from the CD, GOG or Steam
carry the same paks. `python3 pak_identity.py checksum PAK...` prints a pak's
checksum.

With data present under the repository tree, package with:

```sh
./build_mac.sh package --base-only
```

or, for data elsewhere and no network:

```sh
./build_mac.sh package --base-only --data=/path/to/quake3 --offline
```

or:

```powershell
.\build_mac.ps1 package --base-only
```

Packaging only adds game data: it stages the applications the build already
produced instead of recompiling resources, so it no longer depends on how the
host's Rez stores resource forks. With `genisoimage` or `mkisofs` it copies
each `Name.ad`/`%Name.ad` pair into place for `-hfs -double`, then re-verifies
every application inside the finished HFS images. With the native macOS
`hdiutil` path it copies the data fork and writes the resource fork and Finder
info exported from `Name.bin` (`mac_app.py resource-fork` / `finder-info`);
that path has not yet been run on a Mac host since this change. Packaging
requires an HFS-capable `genisoimage`, `mkisofs`, or `hdiutil`. Missing image
tools are fatal: an ordinary ZIP does not preserve a usable Classic Mac
resource fork.

Package mode writes to `release_mac/`:

| Output | Contents |
| --- | --- |
| `Quake3_Install.img.bin` | The install image, a Disk Copy read/write image in MacBinary |
| `Quake3.bin` (and `Quake3_TeamArena.bin`) | The bare application, for redeploying after a rebuild |
| `Quake3.manifest.txt` (and Team Arena's) | The PEF's SHA-256 and toolchain, as in `build_mac/` |

Disk Copy 6.3.3, which Mac OS 9 includes, mounts only its own formats. It
refuses a bare HFS or HFS/ISO hybrid volume whatever the file's type: `rohd`
gives -39, `dImg` gives -8819, and type `iso ` is not even offered. Its
creator is `ddsk`, not `dCpy`. `ndif_image.py` leaves the volume unchanged as
the data fork and adds the `bcem` resource that describes it as a read/write
NDIF image, typed `dimg`/`ddsk`. Its layout was read back from images Disk
Copy 6.3.3 made, and the docstring lists it. Under ClassicMac, double-clicking
the wrapped image mounted it with the stock Disk Copy. That test used Enemy
Territory's 279 MB image, built the same way as this one. Copying the folder
off it gave identical files, and the game ran from the copy. The old images
needed Toast.

Packaging refuses more than one candidate retail tree, pins the point release
download by SHA-256 and checks every pak against id's retail checksums. Do not
publish an artifact until the mounted image boots on Mac OS 9 hardware.

## Startup parameters

Mac OS 9 has no command line. As in id's original Classic Mac port, the
applications read their startup parameters from one of two places:

- a text file named `MacQuake3Parms.txt` in the folder that holds the
  application and `baseq3`. `Quake3` and `Quake3_TeamArena` both read it. Put
  each command on its own line, with or without a leading `+`, for example:

  ```
  +set s_initsound 1
  +set fs_game mymod
  ```

  CR (SimpleText), LF and CRLF line endings all work. Because both
  applications read the same file, an `fs_game` line there also replaces
  Team Arena's built-in `missionpack` default, so `Quake3_TeamArena` then
  starts in that game directory instead of Team Arena. Keep such a line out
  of the shared file, or use the Shift prompt for a one-off mod launch.
- holding Shift while the application starts. The console window then asks
  for one line of parameters (for example `safe +set s_initsound 1`). That
  line replaces the file for this launch only. Press Return to start with no
  parameters.

Use these to set cvars that take effect at startup, such as `fs_game` and
`com_hunkMegs`, to turn on the experimental sound backend with
`+set s_initsound 1`, or to start in `safe` mode. `com_zoneMegs` cannot be set:
the zone is allocated before any startup setting is applied. Safe mode skips
`q3config.cfg`, which is the way back after an archived setting stops the game
from starting. As on other platforms' command lines, the parameters can be
at most 1023 bytes once line endings are folded. A longer file or line stops
the launch with a message in the console window. It is not cut short.
The engine also splits the parameters into at most 32 pieces
(`Com_ParseCommandLine`), and each `+` and each line break starts a new one,
so a file of `+set` lines holds 16 commands (one fewer for each blank
line). Commands past that are not applied as startup settings. Writing the
lines without the leading `+` (`set s_initsound 1`) fits up to 32.

The console window stays closed unless something needs it: the Shift prompt,
an error, a dedicated server (`+set dedicated 1`), whose commands are typed in
it, or `+set viewlog 1`, which shows the engine's log in it. The log is
kept in memory either way. It is written to `retro68_console.txt` at quit and
when Cmd-D is pressed, and to `retro68_console_crash.txt` after a fatal error.
`q3boot.log` gets every line as it happens, and survives a freeze.

[target-run.md](target-run.md) is the checklist for a run on a real Mac: the
install layout, the logs, a test for each subsystem in turn, and how to read a
crash.

## Current validation level

Cross-compilation, structural PEF validation, and the container checks above
pass for both products, and both have run on a G4. Sound defaults off, and the
G4 can freeze at launch for an unknown reason. See [task.md](task.md) before
debugging or releasing.
