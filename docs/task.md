# Quake III Arena Mac OS 9 burndown ledger

Last updated: 2026-12-31

This is the authoritative continuation ledger. It lists every tracked GitHub
issue exactly once as a checkbox entry, grouped into burndown sections that
are worked roughly in order: what blocks a clean, bootable base game comes
first, then remote security, then target bring-up and the remaining hardening.
The [2026-09-23 review](review-2026-09-23.md) explains why the order changed.
The previous security-first queue for #1–#52, with every September sub-step
and its evidence links, is archived unchanged in
[task-2026-09-19.md](task-2026-09-19.md).

## Process

- One focused PR per fix. A PR merges automatically, with no further sign-off,
  once it is clean: no conflicts, CI passing on the current head, and every
  bot review finding (CodeRabbit and the like) fixed or answered with a reason.
  Absent, pending or failed CI is not clean.
- If bot reviews are throttled, the PR's one original bot review is enough,
  even if later commits were not reviewed. If even that was blocked, a fresh
  reviewer agent that did not write the change reviews it first, and the PR
  merges automatically once that review comes back clean.
- The passing run must have tested the head merged onto a `master` that
  already contains every merged PR it could interact with. GitHub does not
  rerun a PR's checks when `master` moves, and its test-merge ref can lag, so
  after a related merge close and reopen the PR and confirm the run's
  checkout line (`Merge <head> into <base>`) names a current base. A green
  run from before #312 let #323 break a host regression's link on `master`
  (fixed by #328).
- Engine changes cross-build both products (base and `BUILD_TEAM_ARENA=ON`)
  with the local Retro68 toolchain and add no compiler warnings. Host changes
  run the relevant host checks.
- Evidence (commands, results, PEF size) goes in the PR description. Do not
  add per-PR `docs/*-validation.md` files; update an existing one only when it
  would otherwise state something false.
- Use `Closes #N` only when the issue's acceptance criteria can be met without
  Mac OS 9. Otherwise reference the issue and add the `needs target test`
  label after merge; the entry below stays unchecked until the target run.
- Behavior changes to retail-content handling must be checked against real
  data where it is available locally (never committed), or against the
  original `dbe4ddb` code in a differential host test.
- The paused September hardening PRs (#171, #184–#196, #211–#219) are closed,
  unmerged. Their issues keep their entries below.
- A checkbox is ticked when its issue closes. Entry titles omit bracketed
  prefixes such as `[security]`; the severity carries that information.

## Current evidence

- Last run on real hardware: 2026-12-06, on a Mac mini G4 (1.33 GHz, Radeon 9200,
  Mac OS 9.2.2). The base game at `f666329b` worked, with sound off. An -O0 build
  ran at 70–80 fps at 640x480 there on 2026-11-06, and Team Arena ran too. The
  optimized build's speed has not been measured.
- **The G4 can freeze at launch**
  ([#595](https://github.com/jm2/Quake-III-Arena/issues/595)), with the menu bar
  cleared, after an earlier run has quit. The cause is unknown. It needs neither sound nor a parameters file,
  leaves no log, and has not been reproduced under ClassicMac. Since #579 the log starts at
  the top of `main`, so the next freeze should show
  [how far it got](target-run.md#a-freeze-at-launch).
- Under ClassicMac (Mac OS 9.2.2, retail data), every stage of
  [target-run.md](target-run.md) passed on 2026-11-06. On 2026-12-07, every fix that
  was still waiting for a check it could do passed: Team Arena's menus and HUD,
  interpreted retail QVMs, a dedicated server, a pak download, the minimum memory
  partition, and the rest. Those checks found #583, which #584 fixed, and the
  dedicated server's console faults, which #585 fixed. A review of #585 found
  another, which #587 fixed. ClassicMac can't show a real card's quirks, Rage Pro
  paths, real speed, or whether the boot log survives a power cut.
- `master` at `d0388f7` cross-builds with Retro68 (GCC 12.2.0, Retro68
  `83b9c8d2c5`): `Quake3.pef` 3,154,435 bytes and `Quake3_TeamArena.pef` 3,388,133
  bytes. There are two compiler warnings in each product, `-Wstringop-overflow` in
  `R_LerpTag`. #596, merged on 2026-12-30 (`f2a845f`), removes them: its cross-build
  had none. That build, on 2026-12-28, used a toolchain
  set up from the Macintosh Repository copies of the Apple SDKs (#607),
  not the pinned `.sit` archives.
- The pinned Macintosh Garden URLs of both SDK archives (`retro68-versions.txt`)
  answered 404 on 2026-12-28. Since #607 (merged 2026-12-29), setup uses, for each
  SDK, either the original or its Macintosh Repository copy, each pinned by its own
  SHA-256, and downloads the copy when the original fails. A cloud session sets up
  the toolchain this way and cross-builds. `setup_retro68.ps1`'s download has run
  only under PowerShell 7 on Linux, not on Windows.
- All CI checks pass at `12fa1103`. They run the 265 host regression runners with
  GCC and Clang, and on 32-bit big-endian PowerPC Linux.

## B0 — Process and CI unblock

Land these first: every later PR depends on a CI run that finishes and a ledger that can take new issues.

- [x] [#220 — setup_retro68.sh syntax error aborts every fresh setup after the toolchain build](https://github.com/jm2/Quake-III-Arena/issues/220) — **high**; fresh setup exits 2 after the toolchain build; PR #278 merged.
- [x] [#221 — CI Bash syntax check parses only the first script on each line](https://github.com/jm2/Quake-III-Arena/issues/221) — **medium**; CI syntax step only parsed the first script; PR #278 merged.
- [x] [#222 — Host C regression job serializes ~190 runners and now exceeds its 30-minute timeout](https://github.com/jm2/Quake-III-Arena/issues/222) — **medium**; host job serial and at its 30-minute limit; PR #279 merged.
- [x] [#228 — CI cancels in-progress master runs, leaving most merged commits untested](https://github.com/jm2/Quake-III-Arena/issues/228) — **low**; master runs cancelled by later merges; PR #279 merged.
- [x] [#229 — Review ledger test freezes the issue set at #1-#52 and blocks triage of new issues](https://github.com/jm2/Quake-III-Arena/issues/229) — **low**; ledger test frozen at #1–#52; PR #283 merged.

## B1 — Regressions and runtime bugs to clear before the first target run

Each original entry blocked or corrupted a normal base-game session. All are fixed.

- [x] [#270 — SV_GentityNum bound faults the server on botlib passent -1 traces during map load](https://github.com/jm2/Quake-III-Arena/issues/270) — **critical**; server faults on botlib passent -1 traces while loading maps with suspended items; PR #285 merged.
- [x] [#243 — BSP reference preflight rejects retail q3dm17 (flare surfaces with fogNum 0 and no fogs)](https://github.com/jm2/Quake-III-Arena/issues/243) — **critical**; retail q3dm17 rejected by both BSP loaders; PR #284 merged.
- [x] [#233 — Monolithic link aliases botlib g_gametype/bot_developer onto the game's vmCvar_t globals](https://github.com/jm2/Quake-III-Arena/issues/233) — **high**; static link aliases botlib ints onto game vmCvar_t globals; PR #287 merged; checked under ClassicMac.
- [x] [#246 — Unsigned char match-variable offsets make SV_GameBotMatch drop the server on PPC](https://github.com/jm2/Quake-III-Arena/issues/246) — **high**; unsigned char match offsets drop the server on PPC; PR #286 merged.
- [x] [#223 — Retro68 target compiles with unsigned char, diverging from retail 1.32c and all host tests](https://github.com/jm2/Quake-III-Arena/issues/223) — **medium**; target char signedness differs from retail and every host test; PR #286 merged.
- [x] [#244 — MD3 frame-bounds check rejects all stock tag-only weapon hand models](https://github.com/jm2/Quake-III-Arena/issues/244) — **high**; stock weapon hand models rejected; PR #282 merged.
- [x] [#245 — Bot synonym replacement can no longer lengthen text, and chat word matching changed](https://github.com/jm2/Quake-III-Arena/issues/245) — **high**; bots stop understanding lengthening synonyms and some chat; PR #294 merged.
- [x] [#237 — QVM libc shim bg_lib.c replaces libc rand/atof/memmove/qsort in the native executable](https://github.com/jm2/Quake-III-Arena/issues/237) — **medium**; bg_lib.c replaces libc rand/atof/memmove/qsort; PR #280 merged; checked under ClassicMac.
- [x] [#256 — Modifier keys only register when another OS event arrives (Ctrl-fire/Shift-run latch)](https://github.com/jm2/Quake-III-Arena/issues/256) — **high**; Ctrl/Shift/Alt only noticed on unrelated events; PR #281 merged.
- [x] [#240 — Info_SetValueForKey_Big rejects values of 1024+ chars, dropping pure pak lists from systeminfo](https://github.com/jm2/Quake-III-Arena/issues/240) — **medium**; pure pak lists of 1024+ chars dropped from systeminfo; PR #289 merged.
- [x] [#236 — glconfig_t layout change breaks retail 1.32c cgame/UI QVMs](https://github.com/jm2/Quake-III-Arena/issues/236) — **high**; glconfig_t layout break for retail cgame/UI QVMs; PR #295 merged; checked under ClassicMac.
- [x] [#248 — Interpreter traps on shifts >= 32 break retail cgame QVM scoreboards with clients >= 32](https://github.com/jm2/Quake-III-Arena/issues/248) — **medium**; interpreter traps on shifts that retail QVMs rely on; PR #293 merged; checked under ClassicMac.
- [x] [#247 — RoQ codebook rule truncates retail idlogo.RoQ, and VQ decode is ~5x slower](https://github.com/jm2/Quake-III-Arena/issues/247) — **medium**; retail idlogo.RoQ truncated (latent behind #14); decode ~5x slower; PR #304 merged.
- [x] [#252 — Botlib disables bots on level-item pool exhaustion and drops zero-cost goal routes](https://github.com/jm2/Quake-III-Arena/issues/252) — **low**; botlib fails closed on pool exhaustion and zero-cost routes; PR #305 merged.
- [x] [#242 — trap_BotMutateGoalFuzzyLogic passes a float without PASSFLOAT](https://github.com/jm2/Quake-III-Arena/issues/242) — **low**; missing PASSFLOAT on one botlib trap; PR #288 merged.
- [x] [#241 — Monolithic cgame compiles the non-retail cg_particles.c instead of the 1.32 particle code](https://github.com/jm2/Quake-III-Arena/issues/241) — **low**; non-retail particle code compiled into cgame; PR #292 merged.
- [x] [#301 — Native cgame scoreboard shifts 1 << client for clients 32-63 (undefined behavior)](https://github.com/jm2/Quake-III-Arena/issues/301) — **low**; scoreboard ready markers shift 1 << client for clients 32–63 (undefined behavior); PR #349 merged.
- [x] [#583 — map_restart with bots fighting drops the game: "Server game entity index out of range"](https://github.com/jm2/Quake-III-Arena/issues/583) — **critical**; a `map_restart` with bots fighting drops to the menu; found under ClassicMac; PR #584 merged.
- [x] [#303 — Large pure pak lists push sv_serverid out of systeminfo, leaving clients stuck reloading the gamestate](https://github.com/jm2/Quake-III-Arena/issues/303) — **medium**; large pure pak lists push sv_serverid out of systeminfo now that #240 allows long values; PRs #338 and #354 merged.
- [x] [#363 — vote/teamvote test msg[1] instead of msg[0]: 'vote Y', 'vote Yes' and 'vote 1' count as no](https://github.com/jm2/Quake-III-Arena/issues/363) — **low**; `vote Y` and `vote 1` counted as no; a retail 1.32c behavior bug whose reads stay in bounds; PR #365 merged.
- [x] [#375 — q3_ui Team Orders menu never lists bots (bk001204 resets playerTeam in the loop)](https://github.com/jm2/Quake-III-Arena/issues/375) — **low**; the base q3_ui Team Orders menu lists no bot teammates; ioquake3 has the fix; PR #381 merged.
- [x] [#382 — q3_ui Team Orders: clicking a list's last pixel row selects one past the end (NULL format / botNames overrun)](https://github.com/jm2/Quake-III-Arena/issues/382) — **low**; a click on a Team Orders list's last pixel row selects one past the end (`NULL` format string; `botNames` overrun once #375 is fixed); PR #381 merged.
- [x] [#453 — Configstrings with a double quote are reparsed differently by retail clients' cs/bcs transport (worldspawn message/music, vote strings)](https://github.com/jm2/Quake-III-Arena/issues/453) — **medium**; configstrings with a double quote reach retail clients changed; PR #460 merged.
- [x] [#457 — Statically linked modules keep globals and alloc pools across VM restarts; retail QVM reload started each module fresh](https://github.com/jm2/Quake-III-Arena/issues/457) — **medium**; statically linked modules kept their globals across VM restarts; PR #462 merged.
- [x] [#461 — target_location_linkup and CS_BOTINFO write configstrings past their reserved ranges](https://github.com/jm2/Quake-III-Arena/issues/461) — **low**; two configstring ranges written past their end; PR #464 merged.
- [x] [#463 — CalculateRanks clears numteamVotingClients[0..3] of an int[2], zeroing level.spawning and numSpawnVars](https://github.com/jm2/Quake-III-Arena/issues/463) — **medium**; `CalculateRanks` writes two ints past an array; PR #465 merged.

## B2 — Build, toolchain and packaging

A launchable application must come out of every build, from a pinned toolchain, before release packaging work.

- [x] [#226 — Default build produces a non-launchable PEF; resources are only compiled in package mode](https://github.com/jm2/Quake-III-Arena/issues/226) — **medium**; default build output is a bare PEF; resources only in package mode; PR #297 merged.
- [ ] [#225 — Packaging on a macOS host fails because Rez output lives in the resource fork](https://github.com/jm2/Quake-III-Arena/issues/225) — **medium**; macOS-host packaging reads the empty data fork; PRs #297 and #522 merged; the macOS `hdiutil` packaging run remains.
- [x] [#269 — Toolchain readiness accepts binaries that cannot run, and setup cannot repair them](https://github.com/jm2/Quake-III-Arena/issues/269) — **medium**; readiness accepts a toolchain that cannot run; PR #386 merged.
- [x] [#227 — Retro68 toolchain and Apple SDK inputs are unpinned and unverified](https://github.com/jm2/Quake-III-Arena/issues/227) — **medium**; Retro68 and SDK inputs unpinned; PR #402 merged.
- [x] [#1 — Build scripts accept incomplete Retro68 toolchain and fail on missing prepared OpenGL headers](https://github.com/jm2/Quake-III-Arena/issues/1) — **high**; readiness does not check prepared OpenGL SDK files.
- [x] [#230 — Minimum SIZE partition leaves ~5 MB headroom; enabling sound can corrupt memory](https://github.com/jm2/Quake-III-Arena/issues/230) — **medium**; SIZE partition headroom about 5 MB, sound pool unchecked; PRs #513 and #515 merged; checked under ClassicMac.
- [x] [#8 — Demo packaging fallback produces an unusable directory/layout](https://github.com/jm2/Quake-III-Arena/issues/8) — **high**; retail data required; demo fallback removed.
- [x] [#22 — Packaging selects unverified assets and unpinned downloads](https://github.com/jm2/Quake-III-Arena/issues/22) — **high**; asset provenance and pinned downloads; PRs #554 and #575 merged.
- [x] [#23 — Packaging can report success without a complete Classic application](https://github.com/jm2/Quake-III-Arena/issues/23) — **high**; mounted-image resource and Finder validation; PR #297 merged.
- [x] [#2 — Disabled Team Arena builds still validate and package stale binaries](https://github.com/jm2/Quake-III-Arena/issues/2) — **high**; stale Team Arena artifacts; PR #571 merged.
- [x] [#27 — Build target selection is cache-dependent](https://github.com/jm2/Quake-III-Arena/issues/27) — **medium**; cache-dependent target selection; PR #571 merged.
- [ ] [#50 — Windows packaging uses a nonexistent Retro68 Rez include path](https://github.com/jm2/Quake-III-Arena/issues/50) — **high**; Windows Rez include path; PR #297 merged; a packaging run on Windows remains.
- [x] [#51 — Retro68 setup requires unrelated tools even for cached inputs](https://github.com/jm2/Quake-III-Arena/issues/51) — **medium**; setup needs unrelated tools; PR #571 merged.
- [x] [#9 — Finder creator code does not match the BNDL icon signature](https://github.com/jm2/Quake-III-Arena/issues/9) — **medium**; IDQ3 everywhere; PR #516 merged.
- [x] [#231 — Build/setup scripts depend on the caller's directory and lack xxd/ruby/exit-code checks](https://github.com/jm2/Quake-III-Arena/issues/231) — **low**; scripts depend on the caller directory; missing tool checks.
- [x] [#232 — Remove stale build inputs: MacGamma.cpp, empty q3.rsrc, unused ui_obj and CMake variables](https://github.com/jm2/Quake-III-Arena/issues/232) — **low**; stale build inputs.
- [x] [#299 — Packaging mapping file leaves pk3 type/creator codes unquoted, giving garbage HFS codes](https://github.com/jm2/Quake-III-Arena/issues/299) — **medium**; packaging mapping leaves pk3 type/creator codes unquoted.
- [x] [#296 — Legacy non-QVM build recipes lack the particle code since cg_marks.c was trimmed](https://github.com/jm2/Quake-III-Arena/issues/296) — **low**; legacy non-QVM build recipes still lack cg_particles.c; PR #570 merged.
- [x] [#387 — Toolchain setup fails on GCC 16 hosts and setup_retro68.ps1 cannot run a fresh build](https://github.com/jm2/Quake-III-Arena/issues/387) — **medium**; a fresh toolchain setup fails on GCC 16 hosts, and `setup_retro68.ps1` cannot run a fresh build (#269 follow-up).
- [x] [#405 — Build outputs are not byte-reproducible: PEF embeds source paths, Rez ignores SOURCE_DATE_EPOCH](https://github.com/jm2/Quake-III-Arena/issues/405) — **low**; the PEF embeds absolute source paths and Rez ignores `SOURCE_DATE_EPOCH`, so builds are not byte-reproducible (#227 follow-up); PR #578 merged.
- [x] [#406 — Setup and manifest follow-ups from the #402 review](https://github.com/jm2/Quake-III-Arena/issues/406) — **low**; non-blocking setup and manifest findings from the #402 review: silent submodule resets, a shallow manifest check, ps1 step order.

## B3 — Test and CI coverage

Close the gaps that let the September regressions through.

- [ ] [#253 — No real-content equivalence tests; synthetic fixtures missed stock-asset regressions](https://github.com/jm2/Quake-III-Arena/issues/253) — **high**; real-content equivalence tests; PR #531 added a boot harness, which CI skips for lack of game data; draft PRs #598 (BSP collision and renderer world), #600 (models, RoQ) and #603 (bot chat, images) compare stock content with `dbe4ddb`, AAS not yet; their CI job needs the demo license confirmed, the `Q3_DEMO_MIRROR` secret and the `Q3_DEMO_PAK0_SHA256` variable.
- [x] [#224 — CI never builds the PPC product or tests any 32-bit big-endian configuration](https://github.com/jm2/Quake-III-Arena/issues/224) — **medium**; 32-bit big-endian CI; PR #335 merged; the PPC product build criterion moved to #334.
- [x] [#29 — Modern CVE coverage has no auditable provenance or regression matrix](https://github.com/jm2/Quake-III-Arena/issues/29) — **assurance gate**; CVE provenance and regression matrix; PR #572 merged.
- [x] [#276 — Code comments and plan cite CVE ids that belong to unrelated products or other bugs](https://github.com/jm2/Quake-III-Arena/issues/276) — **informational**; CVE ids in comments that belong to other products; PR #572 merged.
- [ ] [#334 — CI never compiles the Retro68 PPC product (follow-up to #224)](https://github.com/jm2/Quake-III-Arena/issues/334) — **medium**; CI never compiles the Retro68 PPC product (base and Team Arena); draft PR #505 waits on its update (merge with master, a cold-run fix, encrypted caches) being pushed, then on the `RETRO68_SDK_MIRROR` and `RETRO68_CACHE_KEY` secrets; since #607 merged, the job could download the SDKs' Macintosh Repository copies in place of the mirror.
- [x] [#333 — LongSwap shifts a byte into the int sign bit (undefined behaviour) on every big-endian swap](https://github.com/jm2/Quake-III-Arena/issues/333) — **low**; `LongSwap` shifted a byte into the `int` sign bit (undefined behavior) on every big-endian swap; found by the ppc32 big-endian CI; PR #343 merged.
- [x] [#395 — Add printf format attributes to engine and module print/format functions and build with -Werror=format](https://github.com/jm2/Quake-III-Arena/issues/395) — **low**; no printf format attributes, so format/argument mismatches such as #390 and #394 compile silently; build with `-Werror=format`.

## B4 — Remote and network security

Remote memory corruption and denial of service reachable from the network come before further local-content hardening.

- [x] [#254 — Netchan fragment reassembly overflows the receive buffer by 4 bytes](https://github.com/jm2/Quake-III-Arena/issues/254) — **critical**; netchan reassembly overruns the receive buffer by 4 bytes; PR #311 merged.
- [x] [#255 — Unauthenticated master-server responses overflow cls.globalServerAddresses](https://github.com/jm2/Quake-III-Arena/issues/255) — **critical**; unauthenticated master replies overflow the server list; PR #310 merged.
- [x] [#257 — Sys_SendPacket errors on replies over 1400 bytes; one getstatus drops a Mac server](https://github.com/jm2/Quake-III-Arena/issues/257) — **high**; one oversized getstatus reply drops a Mac-hosted server; PR #309 merged.
- [x] [#271 — Repeated donedl commands queue unbounded gamestate copies and exhaust the server zone](https://github.com/jm2/Quake-III-Arena/issues/271) — **high**; repeated donedl exhausts the server zone; PR #312 merged.
- [x] [#239 — Native cgame trusts server tinfo client numbers and entity weapon indices](https://github.com/jm2/Quake-III-Arena/issues/239) — **high**; server-controlled tinfo/weapon indices write native cgame memory; PR #321 merged.
- [x] [#238 — UI/cgame syscalls pass unchecked key, ping and entity indices to native arrays](https://github.com/jm2/Quake-III-Arena/issues/238) — **high**; QVM key/ping/sound indices write native arrays; PR #316 merged.
- [x] [#37 — Bind connection setup and sequenced packets to negotiated challenges](https://github.com/jm2/Quake-III-Arena/issues/37) — **high**; challenge binding for connection setup and netchan, 1.32c compatible.
- [x] [#36 — Reject oversized and truncated PK3 entries before allocation](https://github.com/jm2/Quake-III-Arena/issues/36) — **high**; hostile ZIP fixtures around caps and truncation; host criteria met (PR #421), and retail paks mount on a G4; checked under ClassicMac.
- [x] [#272 — One client's userinfo burst overflows every other client's reliable-command window](https://github.com/jm2/Quake-III-Arena/issues/272) — **medium**; userinfo bursts overflow other clients; PRs #317 and #354 merged.
- [x] [#273 — Clients can remove or forge the server-maintained ip userinfo key and evade IP bans](https://github.com/jm2/Quake-III-Arena/issues/273) — **medium**; client-forged ip userinfo evades bans; PRs #323 and #328 merged.
- [x] [#274 — CVE-2017-6903 only partly ported: configs load from pk3s, VM writes are not extension-restricted](https://github.com/jm2/Quake-III-Arena/issues/274) — **medium**; CVE-2017-6903 partial: configs from pk3s, VM writes; PR #324 merged.
- [x] [#262 — HFS ':' separators bypass qpath and fs_game traversal checks](https://github.com/jm2/Quake-III-Arena/issues/262) — **medium**; HFS : separators bypass traversal checks; PR #322 merged.
- [x] [#38 — Rate-limit all connectionless commands fairly per address and globally](https://github.com/jm2/Quake-III-Arena/issues/38) — **medium**; per-address and global connectionless rate limits.
- [x] [#39 — Prevent QVMs from modifying protected cvars and engine commands](https://github.com/jm2/Quake-III-Arena/issues/39) — **medium**; protected cvars and engine commands; PR #407 merged.
- [x] [#40 — Validate server-controlled clientNum before native cgame initialization](https://github.com/jm2/Quake-III-Arena/issues/40) — **medium**; clientNum check present; PRs #321 (index audit) and #418 (clientNum boundary tests and gamestate fuzzing) merged.
- [x] [#275 — Client echo/print connectionless handlers accept any source address](https://github.com/jm2/Quake-III-Arena/issues/275) — **low**; echo/print accept any sender; PR #315 merged.
- [x] [#277 — Mac Sys_StringToAdr copies unbounded hostnames into a 256-byte DNSAddress](https://github.com/jm2/Quake-III-Arena/issues/277) — **low**; unbounded hostnames into a 256-byte DNSAddress; PR #427 merged.
- [x] [#265 — Sys_GetPacket ignores T_MORE, splitting oversize datagrams into two packets](https://github.com/jm2/Quake-III-Arena/issues/265) — **low**; T_MORE datagrams split into two packets; PR #427 merged.
- [x] [#306 — Bot chat appends match variables to the 256-byte match string with unbounded strcat](https://github.com/jm2/Quake-III-Arena/issues/306) — **high**; a long player chat line overflowed the bots' 256-byte match string; PRs #332 and #354 merged.
- [x] [#302 — Info_Print overflows 512-byte stack buffers with client userinfo (dumpuser)](https://github.com/jm2/Quake-III-Arena/issues/302) — **medium**; Info_Print overflowed 512-byte stack buffers with client userinfo; PR #308 merged.
- [x] [#313 — SV_ChangeMaxClients leaves netchan queue pointers into the freed client array](https://github.com/jm2/Quake-III-Arena/issues/313) — **medium**; sv_maxclients change leaves netchan queue pointers into the freed client array; PRs #331 and #354 merged.
- [x] [#314 — Reconnecting into a client slot leaks the in-progress download's buffers and file handle](https://github.com/jm2/Quake-III-Arena/issues/314) — **medium**; reconnecting into a slot leaks the in-progress download's buffers and file handle; PR #336 merged.
- [x] [#319 — Invalid exec_when from a QVM console-command trap kills the engine with ERR_FATAL](https://github.com/jm2/Quake-III-Arena/issues/319) — **medium**; invalid exec_when from a QVM console-command trap is ERR_FATAL; PRs #330 and #354 merged.
- [x] [#320 — sv_floodProtect is disabled on listen servers, so remote clients can flood game commands](https://github.com/jm2/Quake-III-Arena/issues/320) — **medium**; sv_floodProtect is off on listen servers; PRs #339 and #354 merged.
- [x] [#318 — S_StartSound reads past s_channels and sound handle warnings never print](https://github.com/jm2/Quake-III-Arena/issues/318) — **low**; S_StartSound reads past s_channels; handle warnings never print; PR #391 merged.
- [x] [#326 — Global netchan queue budget lets 32+ attacker slots drop honest clients at map changes](https://github.com/jm2/Quake-III-Arena/issues/326) — **low**; global netchan queue budget lets 32+ attacker slots drop honest clients (#271 follow-up); PR #355 merged.
- [x] [#340 — A player's long chat line can ERR_DROP the server through SV_GameBotChatVariables](https://github.com/jm2/Quake-III-Arena/issues/340) — **critical**; one player's long chat line dropped the whole server through the bot reply-chat guard; PRs #346 and #354 merged.
- [x] [#356 — Client-chosen weapon number in TossClientItems shifts and indexes out of range and can ERR_DROP the server](https://github.com/jm2/Quake-III-Arena/issues/356) — **high**; a client-chosen weapon number in `TossClientItems` shifted and indexed out of range and could drop the map; PR #358 merged.
- [x] [#359 — gc command accepts order 7 and reads past gc_orders[] (remote OOB pointer read)](https://github.com/jm2/Quake-III-Arena/issues/359) — **high**; `gc` order 7 read a pointer past `gc_orders[]` and used it as a string (any client); PR #360 merged.
- [x] [#361 — follownext/followprev in follow1/follow2 mode hangs the server when nobody can be followed](https://github.com/jm2/Quake-III-Arena/issues/361) — **high**; `follownext`/`followprev` in follow1/follow2 mode hangs the server when nobody can be followed (any client); PR #364 merged.
- [x] [#368 — Team Arena UI_BuildPlayerList trusts server sv_maxclients and writes past its player arrays](https://github.com/jm2/Quake-III-Arena/issues/368) — **high**; a hostile server's `sv_maxclients` made the Team Arena UI write past its player arrays; PR #374 merged.
- [x] [#337 — SV_Shutdown leaks in-progress download file handles and buffers](https://github.com/jm2/Quake-III-Arena/issues/337) — **medium**; `SV_Shutdown` left in-progress downloads' file handles and buffers open; PR #351 merged.
- [x] [#341 — Clients held in CS_PRIMED bypass sv_floodProtect for game commands](https://github.com/jm2/Quake-III-Arena/issues/341) — **medium**; clients held in `CS_PRIMED` bypassed `sv_floodProtect` for game commands; PR #371 merged.
- [x] [#342 — Pure pak name lists longer than the checksum list leak zone memory on every gamestate](https://github.com/jm2/Quake-III-Arena/issues/342) — **medium**; pure pak name lists longer than the checksum list leaked zone memory on every gamestate; PR #353 merged.
- [x] [#378 — Game commands from CS_CONNECTED clients can spawn a client that never took a gamestate](https://github.com/jm2/Quake-III-Arena/issues/378) — **medium**; game commands from `CS_CONNECTED` clients reach the game and can spawn a client that never took a gamestate; PR #385 merged.
- [x] [#379 — Server-set selected-player cvars index UI/cgame arrays without bounds (OOB reads)](https://github.com/jm2/Quake-III-Arena/issues/379) — **medium**; server-set selected-player cvars index UI/cgame arrays without bounds (out-of-bounds reads); PR #388 merged.
- [x] [#345 — Large pure pak lists can exceed the gamestate budget now that systeminfo keeps them](https://github.com/jm2/Quake-III-Arena/issues/345) — **low**; large pure pak lists can push a near-full gamestate over its budget now that systeminfo keeps them (#303 follow-up).
- [x] [#348 — Connect-time userinfo-overflow rejection misreports mod drops and bypasses sv_reconnectlimit](https://github.com/jm2/Quake-III-Arena/issues/348) — **low**; a mod's drop in `ClientConnect` is reported as a userinfo overflow, and that rejection skips `sv_reconnectlimit`; PR #417 merged.
- [x] [#362 — SanitizeString reads past a trailing ESC in player-name arguments](https://github.com/jm2/Quake-III-Arena/issues/362) — **low**; `SanitizeString` read one byte past a trailing ESC in player-name arguments; PR #366 merged.
- [x] [#376 — Session data is not range-checked; spectatorClient >= 64 reads past level.clients](https://github.com/jm2/Quake-III-Arena/issues/376) — **low**; unchecked session data lets `spectatorClient` >= 64 read past `level.clients` (admin or rcon only); PR #393 merged.
- [x] [#398 — FS_ReturnPath strcpy overflows a 256-byte stack buffer with a module-supplied list path](https://github.com/jm2/Quake-III-Arena/issues/398) — **high**; a module-supplied file-list path overflowed `FS_ReturnPath`'s 256-byte stack buffer (mod QVMs, `dir`); PR #404 merged.
- [x] [#408 — Com_Error formats module and server text into a 4096-byte buffer with unbounded vsprintf](https://github.com/jm2/Quake-III-Arena/issues/408) — **high**; `Com_Error` formatted module and server text into its 4096-byte buffer with unbounded `vsprintf`; PR #409 merged.
- [x] [#389 — Team Arena and q3_ui list-selection cvars index menu lists without bounds (follow-up to #379)](https://github.com/jm2/Quake-III-Arena/issues/389) — **medium**; list-selection cvars, which a server can set, index Team Arena and q3_ui menu lists without bounds (#379 follow-up).
- [x] [#411 — Menu word-wrap helpers read past their 1024-byte stack buffer on server-supplied text](https://github.com/jm2/Quake-III-Arena/issues/411) — **medium**; the menu word-wrap helpers read past their 1024-byte stack copy of server-supplied connect and disconnect text; PR #412 merged.
- [x] [#413 — A truncated stored pk3 entry makes unzReadCurrentFile loop forever](https://github.com/jm2/Quake-III-Arena/issues/413) — **medium**; a truncated stored pk3 entry made `unzReadCurrentFile` loop forever (hostile downloaded pk3; found in the #36 triage); PR #421 merged.
- [x] [#419 — Team Arena connect screen strcpy overflows a 256-byte stack buffer; addBot and server-list selections index without bounds](https://github.com/jm2/Quake-III-Arena/issues/419) — **medium**; the Team Arena connect screen overflowed a 256-byte stack buffer with a long server name; addBot and server-list selections indexed without bounds; PR #428 merged.
- [x] [#414 — VM write-extension check runs on the qpath before FS_BuildOSPath silently truncates it](https://github.com/jm2/Quake-III-Arena/issues/414) — **low**; the VM write-extension check runs on the qpath before `FS_BuildOSPath` truncates it at `MAX_OSPATH` (related to #327).
- [x] [#429 — Download progress display divides by zero and overflows on server-announced sizes](https://github.com/jm2/Quake-III-Arena/issues/429) — **low**; the Team Arena download progress display divides by zero and overflows on server-announced sizes.
- [x] [#435 — MSG_ReadBigString leaves the terminator of an 8191-char string in the message (client drops with bad command byte)](https://github.com/jm2/Quake-III-Arena/issues/435) — **low**; `MSG_ReadBigString` leaves the terminator of an 8191-character string in the message, so the client drops with a bad command byte (#345 follow-up).
- [x] [#438 — Snapshot and download messages can exceed a retail client's reassembly buffer by up to 4 bytes](https://github.com/jm2/Quake-III-Arena/issues/438) — **medium**; snapshot and download messages overrun a retail client by up to 4 bytes; PR #442 merged.
- [x] [#444 — Team Arena cgame strcats '/' onto a full 64-byte team name from serverinfo](https://github.com/jm2/Quake-III-Arena/issues/444) — **medium**; a server's team name overruns a Team Arena stack buffer; PR #446 merged.
- [x] [#445 — Download error reply can be dropped with an over-full snapshot, leaving the client on Downloading… forever](https://github.com/jm2/Quake-III-Arena/issues/445) — **low**; a lost download error leaves the client waiting; PR #452 merged.
- [x] [#450 — Native game/cgame/ui print and error functions vsprintf into 1024-byte stack buffers](https://github.com/jm2/Quake-III-Arena/issues/450) — **medium**; module print and error functions format into fixed stack buffers; PR #451 merged.

## B5 — Mac OS 9 platform and target bring-up

Most items need a Mac OS 9 run, on hardware or under ClassicMac ([target-run.md](target-run.md)). Entries marked needs target test already have code fixes.

- [ ] [#595 — Mac mini G4 can freeze at launch, with the menu bar cleared, after an earlier run has quit](https://github.com/jm2/Quake-III-Arena/issues/595) — **high**; a later launch on the G4 freezes with the menu bar cleared; cause unknown; not reproduced under ClassicMac; since #579 the log starts at the top of `main`; needs a G4 run, and the hardware checks for #5, #261 and #28 wait on it.
- [x] [#268 — Renderer requires accelerated AGL, so Mac OS 9 emulators cannot run acceptance tests](https://github.com/jm2/Quake-III-Arena/issues/268) — **medium**; ClassicMac passes the accelerated-renderer check; [target-run.md](target-run.md) says what still needs hardware.
- [x] [#258 — Retro68 open() requests read/write for every fopen, so locked or read-only data cannot load](https://github.com/jm2/Quake-III-Arena/issues/258) — **high**; Retro68 open() asks for write access; read-only media fail; PR #488 merged.
- [x] [#15 — Mac renderer initialization leaks partial AGL and DrawSprocket state](https://github.com/jm2/Quake-III-Arena/issues/15) — **high**; partial AGL/DrawSprocket state on failure.
- [x] [#16 — Gamma snapshot allocation failures make restore unsafe](https://github.com/jm2/Quake-III-Arena/issues/16) — **high**; gamma snapshot allocation failure; PR #517 merged.
- [x] [#17 — InputSprocket initialization trusts counts and element ordering](https://github.com/jm2/Quake-III-Arena/issues/17) — **high**; InputSprocket counts and element ordering; PR #520 merged.
- [x] [#19 — Classic Mac event pumping and application event handlers are incomplete](https://github.com/jm2/Quake-III-Arena/issues/19) — **high**; incomplete event pump and application events; PRs #520 and #579 merged.
- [x] [#20 — Open Transport initialization ignores critical errors and network cvars](https://github.com/jm2/Quake-III-Arena/issues/20) — **high**; Open Transport errors and network cvars; PR #493 merged; checked under ClassicMac.
- [ ] [#5 — Classic Mac sound backend remains disabled and unvalidated](https://github.com/jm2/Quake-III-Arena/issues/5) — **high**; sound plays under ClassicMac but is off by default; needs target test on real hardware, where the launch freeze comes first.
- [x] [#259 — Retro68 rename/unlink are stubs; downloads fall back to an unchecked whole-file malloc copy](https://github.com/jm2/Quake-III-Arena/issues/259) — **medium**; rename/unlink stubs; unchecked copy fallback; PRs #492 and #494 merged.
- [x] [#260 — Unique pk3 reads buffer whole entries in the 16 MB zone and fatally fail on large RoQ/music](https://github.com/jm2/Quake-III-Arena/issues/260) — **medium**; unique pk3 entries buffered whole in the zone; PRs #488 and #491 merged; checked under ClassicMac.
- [ ] [#261 — Classic Mac build has no startup parameters: +set, safe and fs_game are unreachable](https://github.com/jm2/Quake-III-Arena/issues/261) — **medium**; no startup parameters on Classic Mac OS; PR #486 merged, and they work under ClassicMac; needs target test: a harmless parameters file on real hardware.
- [x] [#13 — Static built-in modules override QVM-only mods](https://github.com/jm2/Quake-III-Arena/issues/13) — **high**; static modules override QVM-only mods.
- [x] [#14 — Intro and idlogo cinematics are unconditionally bypassed](https://github.com/jm2/Quake-III-Arena/issues/14) — **high**; intro/idlogo bypass; PR #495 merged.
- [x] [#18 — Classic Mac event queue overflow leaks payloads and can latch input](https://github.com/jm2/Quake-III-Arena/issues/18) — **high**; event queue ownership.
- [x] [#24 — Classic Mac startup command-line assembly can overflow](https://github.com/jm2/Quake-III-Arena/issues/24) — **high**; bounded command line.
- [x] [#4 — Classic Mac Sys_ListFiles hardcodes filenames and disables mods/custom content](https://github.com/jm2/Quake-III-Arena/issues/4) — **high**; Catalog Manager enumeration; PR #508 merged.
- [x] [#3 — Mac GL extension detection dereferences an unregistered anisotropic-filter cvar](https://github.com/jm2/Quake-III-Arena/issues/3) — **high**; anisotropic cvar registered.
- [x] [#6 — Mac renderer overrides r_fullscreen and cannot honor fullscreen configuration](https://github.com/jm2/Quake-III-Arena/issues/6) — **medium**; r_fullscreen override removed; PRs #517 and #519 merged.
- [x] [#7 — Mac 16-bit pixel-format fallback still requests 24-bit color](https://github.com/jm2/Quake-III-Arena/issues/7) — **medium**; 16-bit 5/5/5 request.
- [x] [#25 — Fatal engine errors exit with success status](https://github.com/jm2/Quake-III-Arena/issues/25) — **medium**; fatal exit status 1; PR #500 merged.
- [x] [#26 — Opening the console while recording freezes client time](https://github.com/jm2/Quake-III-Arena/issues/26) — **medium**; record/console clock fix; checked under ClassicMac.
- [x] [#34 — AGL console commands re-register on every renderer initialization](https://github.com/jm2/Quake-III-Arena/issues/34) — **medium-low**; AGL command registration guard.
- [x] [#10 — Startup logging always opens the Retro68 console even when viewlog is hidden](https://github.com/jm2/Quake-III-Arena/issues/10) — **medium**; RetroConsole always opens; PRs #499 and #500 merged.
- [x] [#21 — Dedicated server networking busy-spins without console input](https://github.com/jm2/Quake-III-Arena/issues/21) — **medium**; dedicated server busy-spins; PRs #518 and #585 merged; checked under ClassicMac.
- [x] [#33 — Synchronous DNS resolution can freeze the Mac client for ten seconds](https://github.com/jm2/Quake-III-Arena/issues/33) — **medium**; synchronous DNS; PR #518 merged.
- [x] [#263 — Toolbox is initialized only as a side effect of the first printf](https://github.com/jm2/Quake-III-Arena/issues/263) — **low**; Toolbox initialized only by the first printf.
- [x] [#264 — Sound Manager runs at 22254.5 Hz while the mixer assumes 22050 Hz](https://github.com/jm2/Quake-III-Arena/issues/264) — **low**; Sound Manager rate 22254.5 Hz vs mixer 22050 Hz; PR #507 merged; checked under ClassicMac.
- [x] [#266 — Mac console input: navigation keys emit control characters and clipboard paste is a stub](https://github.com/jm2/Quake-III-Arena/issues/266) — **low**; navigation keys emit control chars; clipboard stub; PR #569 merged.
- [x] [#267 — Base path at a volume root lacks a trailing ':' and fails catalog enumeration](https://github.com/jm2/Quake-III-Arena/issues/267) — **low**; base path at a volume root; PR #508 merged; checked under ClassicMac.
- [x] [#30 — Stereo screen path begins two eyes but renders one centered frame](https://github.com/jm2/Quake-III-Arena/issues/30) — **low**; stereo sequencing; PR #570 merged.
- [x] [#327 — Possible HFS 31-byte name truncation could bypass VM write extension checks](https://github.com/jm2/Quake-III-Arena/issues/327) — **medium**; possible HFS 31-byte name truncation bypassing VM write checks.
- [x] [#291 — Background windowed game reacts to modifier keys pressed in other applications](https://github.com/jm2/Quake-III-Arena/issues/291) — **low**; background windowed game reacts to modifier keys pressed in other applications; PRs #509, #511 and #514 merged; checked under ClassicMac.

## B6 — Remaining content-hardening parents

The paused September queue. Resume only after B1–B4, and fix false positives against real content (#253) before extending checks.

- [x] [#35 — Harden interpreted QVM validation and sandbox bounds](https://github.com/jm2/Quake-III-Arena/issues/35) — **high**; QVM sandbox hardening merged, the last of it in PR #504; checked under ClassicMac.
- [x] [#41 — Bound RoQ chunks, dimensions, audio output, and decoder cursors](https://github.com/jm2/Quake-III-Arena/issues/41) — **high**; RoQ: retail acceptance.
- [x] [#42 — Replace legacy BMP, PCX, and TGA loaders with bounded cursor decoders](https://github.com/jm2/Quake-III-Arena/issues/42) — **high**; BMP/PCX/TGA: retail and PPC acceptance.
- [x] [#43 — Make JPEG I/O length-aware and consolidate duplicate libjpeg APIs](https://github.com/jm2/Quake-III-Arena/issues/43) — **high**; JPEG: retail and screenshot acceptance.
- [x] [#44 — Validate MD3 and MD4 layout before allocation, copy, or endian swap](https://github.com/jm2/Quake-III-Arena/issues/44) — **high**; MD3/MD4: retail and missionpack acceptance.
- [x] [#45 — Validate BSP lumps and cross-references transactionally](https://github.com/jm2/Quake-III-Arena/issues/45) — **high**; BSP host criteria verified, and retail maps load on a G4; a map too big for a small `com_hunkMegs` is refused under ClassicMac; no renderer preflight: PR #597 merged, which tests the `ERR_DROP` recovery instead and found #599.
- [x] [#599 — A world load that runs out of hunk leaves its patch grids and a decoded texture in the zone](https://github.com/jm2/Quake-III-Arena/issues/599) — **low**; a world load that runs out of hunk leaked about 4 KB of renderer zone per try, as 1.32c did; PR #601 merged, which frees it; both products cross-build with it and add no warning.
- [x] [#605 — Bot chat loaders pack random strings and initial chats misaligned](https://github.com/jm2/Quake-III-Arena/issues/605) — **low**; `BotLoadRandomStrings` and `BotLoadInitialChat` place structures after strings of any length, as 1.32c did; UBSan reports it in draft PR #603's chat harness, which skips the alignment check for now; nothing seen to fail on a G4; PR #606 merged, which aligns them; both products cross-build with it and add no warning.
- [x] [#46 — Enforce fixed limits and ownership in shader, skin, and font parsers](https://github.com/jm2/Quake-III-Arena/issues/46) — **high**; shader/skin/font: derived rendering conversions.
- [x] [#47 — Validate AAS lumps and graph indexes before enabling bot world](https://github.com/jm2/Quake-III-Arena/issues/47) — **high**; AAS: validate the whole file before loaded.
- [x] [#48 — Bound bot preprocessor, token, and path operations](https://github.com/jm2/Quake-III-Arena/issues/48) — **high**; bot parser: work and recursion limits.
- [x] [#290 — BotExpandChatMessage accepts match variable index 8 and overflowing digit strings](https://github.com/jm2/Quake-III-Arena/issues/290) — **medium**; out-of-bounds match variable read and stack copy from chat templates; PR #298 merged.
- [x] [#300 — BotLoadChatMessage reserves 7 bytes for escape sequences of unbounded length](https://github.com/jm2/Quake-III-Arena/issues/300) — **medium**; BotLoadChatMessage reserves 7 bytes for escapes of unbounded length; PR #422 merged.
- [x] [#307 — Route-cache reader lets zero-time portal entries carry out-of-range reachability numbers](https://github.com/jm2/Quake-III-Arena/issues/307) — **low**; route-cache reader lets zero-time portal entries carry out-of-range reachability numbers; PR #424 merged.
- [x] [#347 — WAV chunk walker overflows on chunk lengths near INT_MAX](https://github.com/jm2/Quake-III-Arena/issues/347) — **medium**; WAV chunk walker overflowed on chunk lengths near `INT_MAX` and left the file buffer; PR #350 merged.
- [x] [#352 — WAV loader divides by zero on sub-8-bit samples; ADPCM temp buffer overflows at 4x upsampling](https://github.com/jm2/Quake-III-Arena/issues/352) — **medium**; WAV loader divided by zero on sub-8-bit samples; ADPCM temp buffer overflowed at 4x upsampling; PR #369 merged.
- [x] [#370 — Remaining sound edge cases: music divide by zero, zero sample rate, resample accumulator overflow](https://github.com/jm2/Quake-III-Arena/issues/370) — **medium**; remaining sound edge cases: music divide by zero, zero sample rate, resample accumulator overflow; PR #399 merged.
- [x] [#344 — Undefined left shifts of negative or oversized values in g_mover.c constantLight and snd_mem.c resampling](https://github.com/jm2/Quake-III-Arena/issues/344) — **low**; undefined left shifts in `g_mover.c` constantLight and 8-bit WAV resampling; PRs #367 and #372 merged.
- [x] [#373 — InitMover float-to-int conversion of out-of-range light/color keys is undefined](https://github.com/jm2/Quake-III-Arena/issues/373) — **low**; `InitMover` float-to-int conversion of out-of-range light/color keys is undefined; PR #396 merged.
- [x] [#384 — FS_ListFilteredFiles reads before an empty path; CL_PlayDemo_f forms a pointer before short arguments](https://github.com/jm2/Quake-III-Arena/issues/384) — **low**; `FS_ListFilteredFiles` reads one byte before an empty path (menu listings reach it); `CL_PlayDemo_f` forms a pointer before short arguments; PR #397 merged.
- [x] [#400 — S_FreeOldestSound can free a sound a channel is still playing; the mixer then dereferences NULL](https://github.com/jm2/Quake-III-Arena/issues/400) — **medium**; sound eviction freed a sound a channel was still playing, and the mixer then dereferenced NULL; PR #416 merged.
- [x] [#423 — BotLoadReplyChat concatenates key names into a 256-byte stack buffer without a bound](https://github.com/jm2/Quake-III-Arena/issues/423) — **medium**; `BotLoadReplyChat` concatenated reply-chat key names into a 256-byte stack buffer without a bound; PR #432 merged.
- [x] [#394 — snd_dma.c: s_show 2 passes ints to %f/%s (crash on PPC), play repeats its first argument](https://github.com/jm2/Quake-III-Arena/issues/394) — **low**; `s_show 2` passes ints to `%f`/`%s` (can crash on PPC), `play` repeats its first argument, and `soundinfo` prints a pointer with `%x`.
- [x] [#415 — Challenge generation left-shifts rand() into signed overflow](https://github.com/jm2/Quake-III-Arena/issues/415) — **low**; challenge generation left-shifted `rand()` into signed overflow (undefined behavior); PR #425 merged.
- [x] [#420 — Sound follow-ups from the #416 review: failed loop page-in drops the player, mixer NULL->sndChunk UB, LRU test gap](https://github.com/jm2/Quake-III-Arena/issues/420) — **low**; #416 review follow-ups: a failed looping-sound page-in drops the player, the mixer forms `NULL->sndChunk`, and the eviction test does not pin LRU order.
- [x] [#426 — Q_rand multiplies in signed int and overflows (UB in native game/cgame/engine)](https://github.com/jm2/Quake-III-Arena/issues/426) — **low**; `Q_rand` multiplied in signed `int` and overflowed (undefined behavior in the native game, cgame and engine); PR #430 merged.
- [x] [#440 — Arena and bot loaders strcat pk3 file names into a 128-byte stack buffer (UI, q3_ui, game)](https://github.com/jm2/Quake-III-Arena/issues/440) — **medium**; arena and bot loaders overrun a stack buffer on long pk3 file names; PR #443 merged.
- [x] [#454 — G_NewString leaves a map value ending in a backslash unterminated](https://github.com/jm2/Quake-III-Arena/issues/454) — **low**; a map value ending in a backslash is left unterminated; PR #456 merged.
- [x] [#466 — Upload32 hangs (and would overflow) on a power-of-two texture with an extreme aspect ratio](https://github.com/jm2/Quake-III-Arena/issues/466) — **medium**; `Upload32` hangs on an extreme aspect ratio; PR #468 merged.
- [x] [#475 — PCX loader dimensions diverge from retail (xmin/ymin, bytes_per_line, planes)](https://github.com/jm2/Quake-III-Arena/issues/475) — **low**; PCX dimensions differ from retail; PR #476 merged.

## B7 — Performance

Measure on target after B1. The product builds at -O2, or -O0 with `--bringup`.

- [ ] [#28 — Release builds force debug optimization and disable key GL fast paths](https://github.com/jm2/Quake-III-Arena/issues/28) — **medium**; Release builds at -O0 with GL fast paths disabled; PRs #548 and #549 merged; the benchmark on period hardware remains.
- [x] [#249 — Per-vertex float guards call out-of-line Com_Memcpy (5-13x slower lighting loops)](https://github.com/jm2/Quake-III-Arena/issues/249) — **medium**; per-vertex float guards 5–13x slower; PR #568 merged.
- [ ] [#250 — Interpreted VM executes ~3x more PPC instructions per QVM instruction](https://github.com/jm2/Quake-III-Arena/issues/250) — **medium**; interpreted VM about 3x more instructions per op; PR #602, merged 2026-12-31, keeps every #35 check; counted with Retro68's GCC 12.2, a VM instruction costs 1.32x what it cost at `204fe36` at -O2 (master: 2.42x) and 1.22x at -O0 (Linux GCC 12: 1.25x and 1.23x); both products cross-build with it and add no warning.
- [x] [#251 — Map-load preflights and non-recursive box queries add 1.2-2.3x load and query cost](https://github.com/jm2/Quake-III-Arena/issues/251) — **low**; map-load preflights and box queries 1.2–2.3x slower; PR #576 merged.

## B8 — Team Arena

Team Arena has run on a G4. Keep it building (BUILD_TEAM_ARENA=ON). Every entry is fixed and has been checked under ClassicMac or on the host.

- [x] [#235 — Team Arena executable never mounts missionpack data on a Finder launch](https://github.com/jm2/Quake-III-Arena/issues/235) — **high**; executable never mounts missionpack; PR #487 merged.
- [x] [#234 — Team Arena cgame uses the UI module's ui_shared.c and issues UI syscalls in cgame context](https://github.com/jm2/Quake-III-Arena/issues/234) — **high**; cgame uses the UI module ui_shared.c; PR #484 merged; checked under ClassicMac.
- [x] [#11 — Team Arena simple parser cannot represent retail menu syntax](https://github.com/jm2/Quake-III-Arena/issues/11) — **high**; simple parser cannot read retail menus; PR #485 merged; checked under ClassicMac.
- [x] [#12 — Team Arena skips model and bot discovery](https://github.com/jm2/Quake-III-Arena/issues/12) — **high**; model and bot discovery skipped; PR #489 merged; checked under ClassicMac.
- [x] [#49 — Make Team Arena UI menu and reload failures allocation-safe](https://github.com/jm2/Quake-III-Arena/issues/49) — **moderate-high**; UI allocation and reload failures.
- [x] [#325 — Base and Team Arena executables accept a mismatched server game and fail later in cgame](https://github.com/jm2/Quake-III-Arena/issues/325) — **medium**; base and Team Arena executables accept a mismatched server game; they now run its QVMs interpreted, as retail does (PRs #487, #490 and #498 merged); checked under ClassicMac.
- [x] [#357 — Team Arena UI_ParseTeamInfo writes past teamList[] with more than 64 teams](https://github.com/jm2/Quake-III-Arena/issues/357) — **medium**; Team Arena list parsers wrote past their arrays, e.g. `teamList[]` with more than 64 teams; PR #367 merged.
- [x] [#377 — UI_LoadMovies/UI_LoadDemos read one byte before short file names](https://github.com/jm2/Quake-III-Arena/issues/377) — **low**; Team Arena `UI_LoadMovies`/`UI_LoadDemos` read one byte before names shorter than the extension; PR #383 merged.
- [x] [#401 — Team Arena menu scripts use menu-file strings as printf formats (va overflow, %n/%s)](https://github.com/jm2/Quake-III-Arena/issues/401) — **high**; Team Arena menu scripts used menu-file strings, which any pk3 can supply, as `va()` formats (`%n`, `%s`, width overflow); PR #403 merged.
- [x] [#390 — Team Arena 'orders' script passes a player name where its format expects a client number](https://github.com/jm2/Quake-III-Arena/issues/390) — **low**; the Team Arena `orders` script passed a player name where its format expects a client number; PR #392 merged.
- [x] [#448 — Team Arena AddRemap strcpys team-icon shader names built from g_redteam/g_blueteam into a 64-byte array](https://github.com/jm2/Quake-III-Arena/issues/448) — **low**; team icon names overrun a 64-byte array; PR #449 merged.
- [x] [#459 — Team Arena cgame and UI share one copy of ui_shared.c state in the static build; CG_Init wipes the UI's menus and string pool](https://github.com/jm2/Quake-III-Arena/issues/459) — **high**; cgame and UI share one copy of ui_shared.c's state; PR #484 merged; checked under ClassicMac.
- [x] [#467 — String_Alloc's hash-chain append orphans the tail, losing dedup and filling the Team Arena string pool](https://github.com/jm2/Quake-III-Arena/issues/467) — **low**; `String_Alloc` loses strings and fills the Team Arena pool; PR #470 merged.

## B9 — Low-risk metadata

- [x] [#31 — Generated icl8/ics8 icons use adaptive indexes without a matching CLUT](https://github.com/jm2/Quake-III-Arena/issues/31) — **low**; icon CLUT; PR #516 merged.
- [x] [#32 — MacBinary encoder writes invalid zero creation and modification dates](https://github.com/jm2/Quake-III-Arena/issues/32) — **low**; MacBinary dates; PR #516 merged.
- [x] [#52 — MacBinary filename length counts Unicode characters instead of encoded bytes](https://github.com/jm2/Quake-III-Arena/issues/52) — **low**; MacBinary name bytes; PR #516 merged.

## Next steps

- First, the G4's launch freeze (#595): launch, quit and relaunch a build that has #579,
  with sound off, and read the log. The other hardware checks come after it.
- Then on the G4: sound (#5), a harmless parameters file (#261) and the benchmark
  (#28).
- Packaging runs on other machines: macOS (#225) and Windows (#50).
- The engine PRs #596, #597, #601, #602 and #606 have merged: #596 on 2026-12-30,
  the rest on 2026-12-31, each after CodeRabbit found nothing in it. The four engine
  changes were cross-built on 2026-12-28 with the toolchain from the SDK copies in
  #607; none adds a warning, and #596 removes the four `R_LerpTag` ones. #45, #599
  and #605 are closed.
- #602 was counted with Retro68's GCC on 2026-12-30: 1.32x of `204fe36` at -O2 and
  1.22x at -O0, against #250's "about 1.3x". The opcode mix comes from id's qagame
  built from source, not the retail QVM. #250 is still open: whether #602 closes it is
  the maintainer's call.
- #606 has merged, so #603's chat harness can drop `-fno-sanitize=alignment`.
- Pushes this session's token can't make, because they change workflows: #505's
  update, and #598's CI job.
- Decisions: the demo license, a mirror and a pak checksum for the content checks
  (#253), and the SDK mirror and cache key for CI (#334).
