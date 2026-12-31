# Open-issue burndown plan, 2026-12-27

This plan covers `master` at `d0388f7` (PR #594), the nine open issues and draft
PR #505. [task.md](task.md) is still the ledger. This plan sets the order for
the remaining work and says what each step is waiting for. When a step lands,
tick its ledger entry as usual.

## Outcome, 2026-12-27

This is what came of the plan the same day. Every change is a draft PR, to be marked
ready after a Retro68 cross-build where it touches the engine. None has merged.

| Step | Result | Waits on |
| --- | --- | --- |
| 0a | #595 filed for the G4 launch freeze. | A G4 run. |
| 0b, 1b (D1) | #505's branch merged with `master`, fixed for a cold run (submodules before `setup_retro68.sh`), and its caches encrypted with a second secret. Not on GitHub yet: this session's token can't push workflow files, so the maintainer pushes the bundle. | The push, then the `RETRO68_SDK_MIRROR` and `RETRO68_CACHE_KEY` secrets. |
| 0c | #596 removes the two `-Wstringop-overflow` warnings in `R_LerpTag`. | A Retro68 cross-build (done 2026-12-28; #596 merged 2026-12-30). |
| 3a (D3) | #597 pins the renderer's `ERR_DROP` recovery at each of 34 first-failing hunk allocations and closes #45 without a preflight. It found a zone leak, filed as #599. #601, stacked on #597, fixes it. | A Retro68 cross-build of #601 (done 2026-12-28; #597 and #601 merged 2026-12-31). |
| 3b (D4) | #602 keeps every #35 check. Per VM instruction it costs 1.25 times what `204fe36` cost at -O2 (`master`: 2.34 times), counted with Linux GCC 12 on ppc32. An independent review found no input that gets further than on `master`. | A Retro68 cross-build, and the count with Retro68's GCC (both done since: see 2026-12-28 and 2026-12-30; #602 merged 2026-12-31). |
| 3c (D2) | #598 compares BSP collision and the renderer world with `dbe4ddb`, #600 adds models and RoQ, and #603 adds bot chat and images. AAS is not covered yet. The self-tests run on generated content. The CI job for the demo pak is a separate commit for the maintainer to push. | The demo license, the `Q3_DEMO_MIRROR` secret, the `Q3_DEMO_PAK0_SHA256` variable, and a first run on stock content. |
| Phases 2 and 4 (D5) | Not started. The maintainer does the G4 session and both packaging runs. | |

Found along the way:

- This tree's game, cgame and ui code no longer builds as QVMs. `q_shared.c` uses
  `strrchr`, which `bg_lib.h` doesn't declare, and `UI_Init` calls
  `fflush(stdout)`. The Mac links them statically, so nothing that ships is broken.
- The `printf(...); fflush(stdout);` traces in `ui_main.c`, `ui_atoms.c` and
  `cl_main.c` date from bring-up. `Sys_Yield` in `mac_main.c` writes to `stdout`
  to reproduce their timing, for "timing race conditions". Keep that in mind when
  reading a #595 log.
- `CM_ClipHandleToModel` rejects the capsule handle (254) in both this tree and
  `dbe4ddb` (#598). ioquake3 maps it to the box model.
- Two of botlib's chat loaders, in both trees, place structures straight after
  strings of any length, so they are misaligned: undefined behavior, which
  UBSan reports in the chat harness (#603 builds that harness without the
  alignment check). Filed as #605, and draft PR #606 aligns them. PR #187
  addressed part of it and was closed unmerged.

## Outcome, 2026-12-28

- The pinned Macintosh Garden URLs of both SDK archives answered 404. Macintosh
  Repository holds copies of both SDKs, as a zip and a disk image. They are not
  byte-identical to the pinned `.sit` files. The maintainer accepted them because a
  toolchain set up from them cross-builds both products correctly. #607, merged on
  2026-12-29, lets setup use either archive for each SDK, each pinned by its own
  SHA-256.
- With that toolchain, a cloud session cross-built `master` `d0388f7` and the engine
  drafts #596, #601, #602 and #606. Both products built for each, and none adds a
  warning. #596 removes `master`'s four `R_LerpTag` warnings (two per product). The
  ledger's "Current evidence" now has the new sizes (gap 6 below).
- Still open from the table above: #602's count with Retro68's GCC, the two workflow
  pushes, the CI secrets, the demo license, and Phases 2 and 4.

## Outcome, 2026-12-30

- #602 was counted with Retro68's GCC 12.2 and newlib. The Retro68 build ran under
  qemu-user, with a shim in place of the Mac runtime's file and memory calls, and was
  traced the same way as the Linux count. Its `vm_interpreted.c` at -O2 is
  byte-identical to the product build's object. A VM instruction costs 1.32 times
  what `204fe36` cost at -O2 (`master`: 2.42 times) and 1.22 times at -O0 (`master`:
  3.13 times). #250 asks for about 1.3 times. Most of the difference from the Linux
  count (1.25 times at -O2) is one instruction per dispatch: in #602, Retro68's GCC
  reloads the jump table's address on every dispatch instead of keeping it in a
  register. #602's description has the full table.
- The opcode mix is that of id's 1.32 qagame built from source, not the retail QVM.
  Whether #602 closes #250 is the maintainer's call.
- #596, #602 and #606 were marked ready. CodeRabbit found nothing in #596 or #602,
  and #596 merged (`f2a845f`), so `master` has the `R_LerpTag` fix.
- Still open: reviews of #602 and #606, #597 and #601, the two workflow pushes, the
  CI secrets, the demo license, Phases 2 and 4, and #250's close.

## Outcome, 2026-12-31

- CodeRabbit found nothing in #597, #601 or #606 either. #597, #601, #602 and #606
  merged, so 0c, 3a and 3b are on `master`, and #45, #599 and #605 are closed.
  #601 was moved onto `master` once #597 merged, as the repository keeps merged
  branches.
- #250 stays open: whether #602 closes it is the maintainer's call.
- Still open: the two workflow pushes, the CI secrets, the demo license (3c), #603's
  alignment flag now that #606 is in, Phases 2 and 4, and #250's close.

## Summary

The code is written for seven of the nine issues. Most of what is left is runs
that this repository's CI cannot do: on a real G4 (#5, #261, #28), on a macOS
host (#225) and on a Windows host (#50). Four issues wait on a maintainer
decision (#334, #253, #45, #250). Only #250 and the comparison half of #253
still need real engineering.

The decision that unblocks the most is where CI gets the Apple SDK archives
(#334). Until CI can cross-build, every engine PR needs someone's local Retro68
toolchain. Cloud agent sessions have no toolchain, and they cannot build one:
the archives' host refuses scripted downloads with HTTP 418. (On 2026-12-28 the
pinned URLs answered 404 instead. #607 lets setup use the Macintosh
Repository copies, and a cloud session then built the toolchain: see the
2026-12-28 outcome above.)

## Where each issue stands

| Issue | Severity | Code | What is left | Waits on |
| --- | --- | --- | --- | --- |
| [#5 Mac sound](https://github.com/jm2/Quake-III-Arena/issues/5) | high | Written. Opt-in on the Mac (`s_initsound 0`, `snd_dma.c:160`). Plays under ClassicMac. #593 has since added an AltiVec mixer | On the G4: playback, quit and disconnect, repeated `snd_restart`. Then decide whether sound is on by default | The G4 session, after the launch freeze |
| [#261 startup parameters](https://github.com/jm2/Quake-III-Arena/issues/261) | medium | Written (#486): `MacQuake3Parms.txt` or a Shift-launch prompt. Works under ClassicMac | On the G4: `+set s_initsound 1` and `safe` take effect, and an overlong line is rejected | The G4 session |
| [#28 release optimization](https://github.com/jm2/Quake-III-Arena/issues/28) | medium | Written. -O2 by default, -O0 with `--bringup` (#548). Multitexture and compiled vertex arrays on (#549). Since then, fused multiply-add in the renderer (#592) and AltiVec (#593) | Benchmark on period hardware and compare the output | The G4 session |
| [#45 BSP validation](https://github.com/jm2/Quake-III-Arena/issues/45) | high | Host criteria verified. Retail maps load on a G4. A map too big for the hunk is refused under ClassicMac | Decide on a renderer memory preflight | D3 |
| [#253 real-content tests](https://github.com/jm2/Quake-III-Arena/issues/253) | high | A smoke harness (#531) boots every map, runs bots, walks the menus and fails on any error. CI skips it | A data source for CI, and a comparison of outputs against a baseline (the harness compares none) | D2, then code |
| [#334 PPC product in CI](https://github.com/jm2/Quake-III-Arena/issues/334) | medium | Workflow written in draft PR #505 (two commits on a 2026-10-05 base) | An archive source, a merge with `master`, a warm cache, then a required check | D1 |
| [#250 interpreter speed](https://github.com/jm2/Quake-III-Arena/issues/250) | medium | Not started | Measure at -O2, move checks to load time, measure again | D4 |
| [#225 packaging on a macOS host](https://github.com/jm2/Quake-III-Arena/issues/225) | medium | Written (#297, #522). Packaging stages the `.bin` that Rez writes and exports its forks for `hdiutil` | One `./build_mac.sh package` run on a Mac | A Mac with the toolchain and retail data, or D5 |
| [#50 Windows Rez include path](https://github.com/jm2/Quake-III-Arena/issues/50) | high | Written. CMake checks both layouts for `Types.r` and `CodeFragments.r` and stops with an error if neither is found (`CMakeLists.txt:420-433`) | A native Windows packaging run. A native Windows toolchain build has never been completed | A Windows host, or D5 |

## Gaps the ledger does not show

1. **The G4 launch freeze had no issue.** [target-run.md](target-run.md#a-freeze-at-launch)
   and the ledger's next steps put it first, and the hardware checks for #5, #261
   and #28 wait behind it. The ledger tracks only issues, so the freeze had no
   number, no severity and no place to collect each `q3boot.log`. It is now
   [#595](https://github.com/jm2/Quake-III-Arena/issues/595), with a B5 entry
   in the ledger.
2. **PR #505 would fail even after provisioning.** Its job fails on any
   `warning:` in the build log. The ledger reports two `-Wstringop-overflow`
   warnings in `R_LerpTag` at `12fa1103`, and `tr_model.c` has not changed
   since then. #505's local run found no warnings, but it ran on its October
   base, before the -O2 default (#548) landed, so -O2 probably brought them in.
3. **#505's branch is out of date.** It is based on `5737390` (2026-10-05).
   `build_mac.sh` and the readiness checks have changed since then (#522, #578,
   #594).
4. **#250's numbers come from -O0.** At -O0, `VM_RequiredOperands` and
   `VM_DataRange` are out-of-line calls, and the product now builds at -O2.
   That call overhead goes away at -O2. The binary search in
   `VM_ValidReturnAddress` (`vm_interpreted.c:227`) does not: it takes about 17
   steps on every `LEAVE` and every syscall return.
5. **#592 and #593 have not run on a real G4.** They merged on 2026-12-09,
   three days after the last G4 run, and were tested only under the emulator.
   The G4 session will be their first time on real hardware, so it should
   compare `com_altivec 0` with `1`, as [target-run.md](target-run.md) asks.
6. **The ledger's "Current evidence" section is older than #588–#594.** The PEF
   sizes, the warning count and "the optimized build's speed has not been
   measured" need updating at the next cross-build.

## Decisions for the maintainer

**D1: Apple SDK archives for CI (#334).** PR #505 fetches them from the URL in
`RETRO68_SDK_MIRROR`, a repository secret. It checks their SHA-256 pins, so the
mirror itself does not have to be trusted. What is left to settle is exposure. A
fork PR's workflow can restore caches saved on `master`, and those caches hold
Apple's Universal Interfaces and OpenGL SDK.

- Recommended: put the two archives in a private bucket or a private-repo
  release. Also encrypt the cached toolchain with a key held in a second
  secret: fork PRs get no secrets, so they can restore the cache but cannot
  read it. Turn on approval for workflow runs from outside contributors too.
- Alternative: a self-hosted runner that runs only for pushes and same-repo PRs.
- Since 2026-12-28 (#607): the job could download the SDKs' public Macintosh
  Repository copies instead, so the mirror secret becomes optional. The cache
  still holds Apple's SDKs, so its encryption still matters.
- Not recommended: leaving #334 with no data source. It is the only CI check
  that builds the shipping product, and without it no cloud agent can
  cross-build an engine change.

**D2: Game data for CI (#253).**

- (a) Recommended: the Quake III demo `pak0.pk3` from a secret mirror, pinned by
  SHA-256 and cached. It runs on `master` pushes and same-repo PRs. Fork PRs get
  no secrets, so the job skips there. As the issue says, first confirm that
  the demo's license allows this use.
- (b) A self-hosted runner with retail data. Only this option catches problems
  that appear only with retail data. [ci.md](ci.md) notes that the demo pak has
  no optimized AAS files, and that is how the demo missed retail bots failing
  to load.
- (c) Keep the test manual. Close the CI half of #253 and write down the rule
  that a loader change means running it by hand.

**D3: Renderer memory preflight (#45).** Recommended: do not add one. On a valid
map, renderer hunk exhaustion fails in `Hunk_Alloc` with `ERR_DROP`, exactly as
retail does. `CL_FlushMemory` then shuts the renderer down and calls
`Hunk_Clear`, which restores the state. A preflight would have to predict the
image, shader and grid allocations made outside `tr_bsp.c`, and it would fall
out of step with them. Instead, add one host regression that pins the
recovery, then close #45.

**D4: Whether to take on #250.** Recommended: measure first (step 3b-1, which is
cheap). If -O2 still misses the 1.3× target, make the bounded fixes in 3b.
They are known techniques from ioquake3 and Quake3e, not a redesign of the
sandbox. QVMs are interpreted for mods, for `fs_restrict` and in cross-game play
(#325), and a G3 has far less headroom than the G4 the game has been tested on.

**D5: Supported build hosts (#50, #225).** If there is no Windows machine to
complete a native toolchain build, document Windows as supported only through
WSL2, which uses the tested Linux path, and close #50. No native Windows
toolchain build has ever been completed, and that is a bigger unknown than the
include path. For #225, a single run on a Mac closes the issue. Without a Mac,
mark macOS packaging as untested in [building-mac-os9.md](building-mac-os9.md)
rather than claiming it is supported.

## Plan

Sizes: S is one focused PR or about an hour on hardware, M is a few PRs or a
day, L is more.

### Phase 0: Housekeeping (an agent, now, no toolchain needed)

- 0a. File an issue for the G4 launch freeze and give it a B5 entry. Done:
  [#595](https://github.com/jm2/Quake-III-Arena/issues/595). (S)
- 0b. Merge `master` into #505's branch and run actionlint again. Leave the PR
  as a draft. (S)
- 0c. Fix the two `R_LerpTag` `-Wstringop-overflow` warnings. The fix can be
  written anywhere, but confirming it needs a Retro68 cross-build, by the
  maintainer or by 1b. (S)

### Phase 1: CI on the shipping product (after D1)

- 1a. Maintainer: set `RETRO68_SDK_MIRROR`, and the cache key if the cache is to
  be encrypted. (S)
- 1b. Agent: add the cache encryption to #505 if D1 chose it. Run the workflow
  on `master` to warm the cache, and record the cold and warm times and the
  cache sizes, which #505 could not measure. (M)
- 1c. Make `Retro68 PPC build (Quake3 + Team Arena)` a required check and close
  #334. From then on, CI cross-builds every engine PR, including those from
  agents. (S)

### Phase 2: One G4 session (maintainer, in this order)

Use a build that has #579, #592 and #593.

1. **The launch freeze (#595).** Launch, quit and launch again with sound off,
   keeping both logs each time, and attach them to #595. If it freezes, stop and
   triage before going on.
2. **#261.** Shift-launch, enter `safe`, and check that the config is not run.
   Then use a `MacQuake3Parms.txt` holding `+set s_initsound 1`, which also
   starts step 3. Finally, check that an overlong line is rejected and the game
   still starts.
3. **#5.** With sound on, check menu sounds, sounds and music in a local game,
   and the idlogo cinematic. Run `snd_restart` several times, disconnect, quit
   and relaunch. Do all of it with `com_altivec 0` and again with `1`. If
   everything is clean, decide whether Mac sound should be on by default. That
   is a one-line follow-up PR at `snd_dma.c:160`.
4. **#28.** Run `timedemo 1` and `demo four` at 640x480 on the -O2 and
   `--bringup` builds, each with `com_altivec 0` and `1`. Record the fps and
   any visual differences (lightmaps, multitexture, fog) in the ledger.

If they pass, close #261, #5 and #28.

### Phase 3: Host engineering (an agent)

- **3a. #45 (after D3).** Add a host regression that exhausts the renderer's
  hunk during a world load, then loads a second map in the same session. Then
  close #45. (S)
- **3b. #250 (after D4).** Every step changes the engine, so both products must
  be cross-built, by 1c or by the maintainer.
  1. Measure. Build `vm_interpreted.c` at -O2 with the PowerPC cross GCC that
     the ppc32 CI job already installs (`gcc-powerpc-linux-gnu`). Run a QVM
     built from this tree's game code with the repository's own `lcc` and
     `q3asm`, so no game data is needed. Count PowerPC instructions per VM
     instruction at `204fe36` and at `master`, under qemu-ppc with an
     instruction-count plugin, or from the disassembly as the issue did.
     Ubuntu's cross GCC is not Retro68's GCC 12.2, so check the final numbers
     once against a Retro68 build. (S–M)
  2. Replace the binary search with a map of valid instruction starts, built
     once at load time. (S)
  3. Check every opcode once at load time, so dispatch no longer has to. Then
     make the operand-stack index wrap inside a padded array, as ioquake3 does.
     The index can then never leave the array, so it needs no check on each
     instruction. (M)
  4. Keep the program-counter check only on computed jumps and returns. Measure
     again against the 1.3× target. Every malformed-QVM regression from #35
     must still be rejected. (S)
- **3c. #253 output comparison.** Steps 1–3 do not need D2, because they run
  locally until D2 lands.
  1. Commit the differential harnesses that the #45 verification built in a
     scratch directory: collision and renderer world hashes and seeded traces,
     compared with `dbe4ddb`. Extend them to AAS, models, images, RoQ and bot
     files. Record the goldens as hashes only, never as content. (L)
  2. Add an allow-list in which every entry gives its reason. It starts with the
     two intended differences that the #45 run found: the clamped fog on
     q3dm17's flares and the larger `srfGridMesh_t`. (S)
  3. Show that the job catches the five regressions listed in the issue. Run it
     with their fixes reverted: #284, #282, #304, #294 and #285. (S)
  4. Add the job to CI, using the data source D2 chose. (S)

### Phase 4: Other hosts (maintainer, or D5)

- **#225.** Run `./build_mac.sh package` on a Mac, run `mac_app.py verify` on
  the image, and check that the Finder lists `Quake3` as `APPL/IDQ3`. (S)
- **#50.** Run `.\setup_retro68.ps1` and `.\build_mac.ps1 package` on Windows,
  or make the documentation change from D5. (L if native)

## Order

```text
#595 (G4) ───────────────► Phase 2 (G4) ──► close #595, #261, #5, #28
D1 ─► 0b, 0c ─► 1a ─► 1b ─► 1c ──► close #334 ──► engine PRs cross-built in CI
D3 ─► 3a ─────────────────────────► close #45
D4 ─► 3b-1 ─► 3b-2 … 3b-4 ────────► close #250   (needs a cross-build: 1c or the maintainer)
      3c-1 … 3c-3 ─► D2 ─► 3c-4 ──► close #253
D5, or a run on another host ─────► close #225, #50
```

These can start today without any decision: 0b, 0c (written, but not yet
confirmed by a cross-build), 3b-1 and 3c-1 to 3c-3.
