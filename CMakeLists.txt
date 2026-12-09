cmake_minimum_required(VERSION 3.12) # FindPython3
project(Quake3 C CXX ASM)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# OFF during bring-up (implementation_plan.md 3.4): halves build/link time, and
# the Team Arena menus (read through botlib's precompiler, as in retail) are
# not yet validated on Mac OS 9. Re-enable with -DBUILD_TEAM_ARENA=ON.
option(BUILD_TEAM_ARENA "Build the Quake3_TeamArena (mission pack) executable" OFF)

# We deliberately do NOT use:
#   -ffunction-sections / -fdata-sections / -Wl,--gc-sections : section GC can
#       drop XCOFF sections (TOC entries, init/fini glue, weak refs) that
#       MakePEF needs to emit a valid PEF, producing a binary that loads but
#       executes garbage.
#   -Wl,-s : strip-before-MakePEF removes symbol info MakePEF uses to resolve
#       relocations. Strip after MakePEF if at all.
# Q3 type-puns aggressively, so -fno-strict-aliasing is required for correctness
# under any optimization level.
# -std=gnu99: GCC 16 defaults to C23, where 'false'/'true' are keywords
# (colliding with the enum in Universal Interfaces MacTypes.h) and limits.h
# defines CHAR_WIDTH (colliding with ui_shared.h). Q3 is C89/GNU89-era code.
# -fgnu89-inline: ID_INLINE is plain 'inline'; C99 inline semantics emit no
# external definition (undefined refs to AAS_*_inline at -O0), GNU89 does.
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -std=gnu99 -fgnu89-inline -O2 -g -fno-strict-aliasing")

# The optimized build is the default. Q3_BRINGUP keeps -O0, whose reloads of
# every variable and plain frames make a hang or crash on new hardware easier
# to read. -g stays either way: it costs no code, and mac_symbolize.py needs
# the XCOFF symbols. The flags beside -O2 keep what the code relies on:
#   -fwrapv: signed overflow wraps. FS_SetRestrictions' LCG once miscompiled
#       at -O2 without it (PR #430), and id's code assumes it elsewhere.
#   -fno-delete-null-pointer-checks: low memory is mapped on Mac OS 9, so a
#       NULL dereference carries on and a later NULL check still has to run.
#   -ffp-contract=off: no fused multiply-add. fmadds rounds once, so Pmove
#       and friends would not match the x86 peers of a network game. The
#       renderer, below, has no such peers.
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -fwrapv -fno-delete-null-pointer-checks -ffp-contract=off")
# -fno-aggressive-loop-optimizations: a loop's own bound stays. GCC otherwise
# assumes no iteration indexes past an array, and drops the second test of
# `for ( j = 0; a[j] && j < MAX; j++ )`. That crashed the ET port. Clang, which
# run_duplicate_global_tests.sh can use, rejects the flag.
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
  string(APPEND CMAKE_C_FLAGS " -fno-aggressive-loop-optimizations")
endif()
option(Q3_BRINGUP "Build at -O0 for hardware bring-up instead of the optimized build" OFF)
if(Q3_BRINGUP)
  string(REPLACE " -O2 " " -O0 " CMAKE_C_FLAGS "${CMAKE_C_FLAGS}")
endif()

# -fsigned-char: Retro68's PowerPC GCC defaults to unsigned 'char'
# (__CHAR_UNSIGNED__), but retail 1.32c was built with signed 'char' (x86,
# Darwin/CodeWarrior PPC; code/unix/Makefile passes -fsigned-char) and so are
# all host tests. Tokenizers such as SkipWhitespace and Cmd_TokenizeString
# (*text <= ' ') and bot match offsets (-1 = unset) depend on it: with unsigned
# 'char', bytes >= 0x80 tokenize differently from retail peers. mac_local.h
# fails the build if this flag goes missing.
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -fsigned-char")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fsigned-char")

# Printf-style functions carry Q_PRINTF_FORMAT (code/game/q_shared.h), so a
# format whose arguments do not match fails the build (issue #395); on 32-bit
# PowerPC such a call reads the wrong argument words and can crash. A few
# formats are chosen at run time (q3_ui's team orders table, the Team Arena
# orders script, libjpeg's message table), so -Wformat-nonliteral stays off.
# -Wformat-overflow and -Wformat-truncation, which -Werror=format would also
# make errors, judge buffer sizes rather than arguments; they stay warnings.
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wformat=2 -Wno-format-nonliteral -Werror=format -Werror=format-security -Wno-error=format-overflow -Wno-error=format-truncation")

# CMake appends CMAKE_C_FLAGS_<CONFIG> *after* CMAKE_C_FLAGS on the compile
# line, and the Release defaults are "-O3 -DNDEBUG" — which would silently
# override the -O flag above (the last one wins) and add NDEBUG. Clear the
# per-config flags so those above are the ones used; build_mac.sh passes
# -DCMAKE_BUILD_TYPE=Release.
set(CMAKE_C_FLAGS_RELEASE "")
set(CMAKE_CXX_FLAGS_RELEASE "")

# No checkout paths in the PEF (issue #405): -ffile-prefix-map.
include("${CMAKE_SOURCE_DIR}/cmake/Quake3PrefixMap.cmake")

# Global definitions
add_definitions(-D__MACOS__ -D__POWERPC__ -DBOTLIB -DQ3_STATIC)

include_directories(
    ${CMAKE_SOURCE_DIR}/code/game
    ${CMAKE_SOURCE_DIR}/code/cgame
    ${CMAKE_SOURCE_DIR}/code/ui
    ${CMAKE_SOURCE_DIR}/code/client
    ${CMAKE_SOURCE_DIR}/code/server
    ${CMAKE_SOURCE_DIR}/code/renderer
    ${CMAKE_SOURCE_DIR}/code/qcommon
    ${CMAKE_SOURCE_DIR}/code/botlib
    ${CMAKE_SOURCE_DIR}/code/mac
    ${CMAKE_SOURCE_DIR}/code
    ${CMAKE_SOURCE_DIR}/code/game
)
# Deliberately NO include path into tools/Retro68-src/InterfacesAndLibraries:
# those raw MPW headers rely on '#pragma options align=mac68k', which this
# GCC silently ignores — Toolbox structs (EventRecord 20 vs 16 bytes, FSSpec
# 72 vs 70) compile misaligned and every Toolbox call corrupts memory. The
# toolchain's prepared headers (powerpc-apple-macos/include, '#pragma
# pack(push,2)') are on the default search path and are the only safe set;
# setup_retro68.sh step 6 copies the OpenGL SDK headers in there too.
# mac_local.h carries compile-time sizeof() guards against regressions.

# Source lists
file(GLOB COMMON_SRCS code/qcommon/*.c)
file(GLOB SERVER_SRCS code/server/*.c)
file(GLOB CLIENT_SRCS code/client/*.c)
file(GLOB RENDERER_SRCS code/renderer/*.c)
# What the renderer computes is only drawn, so it may fuse multiply-adds.
set_property(SOURCE ${RENDERER_SRCS} APPEND PROPERTY COMPILE_OPTIONS -ffp-contract=fast)
# AltiVec, only in these files: a G3 can't run any code that has it, and Sys_HasAltiVec
# keeps it from calling these. VRSAVE tells Mac OS 9 which vector registers to keep.
if(CMAKE_SYSTEM_NAME STREQUAL "Retro68")
  add_definitions(-DQ3_ALTIVEC)
  set(ALTIVEC_SRCS code/client/snd_altivec.c code/renderer/tr_altivec.c)
  set_property(SOURCE ${ALTIVEC_SRCS} APPEND PROPERTY COMPILE_OPTIONS -maltivec -mabi=altivec -mvrsave -Wa,-maltivec)
endif()
# The revision built, for the first line of the boot log (mac_main.c).
find_package(Git QUIET)
set(QUAKE3_BUILD_REV "unknown")
if(GIT_FOUND)
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${CMAKE_SOURCE_DIR}" rev-parse --short=10 HEAD
        OUTPUT_VARIABLE quake3_git_rev OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE quake3_git_result ERROR_QUIET)
    if(quake3_git_result EQUAL 0)
        set(QUAKE3_BUILD_REV "${quake3_git_rev}")
        execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${CMAKE_SOURCE_DIR}" diff --quiet HEAD -- code
            RESULT_VARIABLE quake3_git_dirty ERROR_QUIET)
        if(NOT quake3_git_dirty EQUAL 0)
            string(APPEND QUAKE3_BUILD_REV "-modified")
        endif()
    endif()
endif()
set_source_files_properties("${CMAKE_SOURCE_DIR}/code/mac/mac_main.c"
    PROPERTIES COMPILE_DEFINITIONS "Q3_BUILD_REV=\"${QUAKE3_BUILD_REV}\"")

# The .r resource sources are not compiled; Rez builds them below.
file(GLOB MAC_SRCS code/mac/*.c code/mac/*.cc)
# mac_consolehooks.cc replaces libRetroConsole's InitConsole.cc (issues #10 and
# #263) and builds retro::ConsoleWindow from the pinned Retro68 source's headers.
set_source_files_properties("${CMAKE_SOURCE_DIR}/code/mac/mac_consolehooks.cc"
    PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/tools/Retro68-src/Console")
file(GLOB BOTLIB_SRCS code/botlib/*.c)
file(GLOB JPEG_SRCS code/jpeg-6/*.c)

# Exclude incompatible/architecture-specific files
list(REMOVE_ITEM COMMON_SRCS 
    "${CMAKE_SOURCE_DIR}/code/qcommon/vm_x86.c"
    "${CMAKE_SOURCE_DIR}/code/qcommon/vm_ppc.c"
    "${CMAKE_SOURCE_DIR}/code/qcommon/vm_ppc_new.c"
    "${CMAKE_SOURCE_DIR}/code/qcommon/vm_sparc.c"
    "${CMAKE_SOURCE_DIR}/code/qcommon/vm_mips.c"
    "${CMAKE_SOURCE_DIR}/code/qcommon/vm_arm.c"
)
list(REMOVE_ITEM JPEG_SRCS
    "${CMAKE_SOURCE_DIR}/code/jpeg-6/jmemdos.c"
    "${CMAKE_SOURCE_DIR}/code/jpeg-6/jmemansi.c" # usually jmemnobs is best for games
    "${CMAKE_SOURCE_DIR}/code/jpeg-6/jmemname.c"
    "${CMAKE_SOURCE_DIR}/code/jpeg-6/jpegtran.c"
)
list(REMOVE_ITEM SERVER_SRCS "${CMAKE_SOURCE_DIR}/code/server/sv_rankings.c")

# Remove q_shared.c from COMMON_SRCS if it causes issues, but usually it's fine.
# We might need to handle 'unzip.c' carefully if zlib is required/included? 
# code/qcommon/unzip.c seems to be the implementation.

# Game Modules - Compiled with unique naming for monolithic build
file(GLOB GAME_SRCS code/game/*.c)
# bg_lib.c is the libc replacement for QVM bytecode builds only (the retail
# native targets - win32 x86, code/unix/Makefile incl. q3static, and the macOS
# project - exclude it). Linking it here would replace libc's rand/srand,
# atof, memmove and qsort for the whole executable: its rand() tops out at
# 0x7fff while RAND_MAX is 0x7fffffff, flattening the renderer noise table.
list(REMOVE_ITEM GAME_SRCS
    "${CMAKE_SOURCE_DIR}/code/game/g_rankings.c"
    "${CMAKE_SOURCE_DIR}/code/game/bg_lib.c"
)
# One copy of these serves the engine, game, cgame and ui (each retail QVM had
# its own). They hold only scratch state, so they live in their own archive,
# outside the module brackets that Sys_LoadDll resets (issue #457). Built with
# the game module's definitions, as before the split.
set(GAME_SHARED_SRCS
    "${CMAKE_SOURCE_DIR}/code/game/bg_misc.c"
    "${CMAKE_SOURCE_DIR}/code/game/bg_pmove.c"
    "${CMAKE_SOURCE_DIR}/code/game/bg_slidemove.c"
    "${CMAKE_SOURCE_DIR}/code/game/q_math.c"
    "${CMAKE_SOURCE_DIR}/code/game/q_shared.c"
)
list(REMOVE_ITEM GAME_SRCS ${GAME_SHARED_SRCS})

# All module libraries are STATIC, not OBJECT. Retro68's binutils has a known
# crash when consuming OBJECT libraries at link time (see q3ui_lib comment
# below); even when it doesn't crash outright, OBJECT libraries with this many
# cross-symbol references are a known source of silent symbol corruption on
# this toolchain.
add_library(game_obj STATIC ${GAME_SRCS})
target_compile_definitions(game_obj PRIVATE
    -DvmMain=Game_vmMain
    -DdllEntry=Game_dllEntry
    -DGAME_MODULE
)

add_library(game_shared_obj STATIC ${GAME_SHARED_SRCS})
target_compile_definitions(game_shared_obj PRIVATE
    -DvmMain=Game_vmMain
    -DdllEntry=Game_dllEntry
    -DGAME_MODULE
)

file(GLOB ALL_CGAME_SRCS code/cgame/*.c)

# Vanilla CGame (excludes cg_newdraw.c)
set(CGAME_SRCS ${ALL_CGAME_SRCS})
list(REMOVE_ITEM CGAME_SRCS "${CMAKE_SOURCE_DIR}/code/cgame/cg_newdraw.c")

# Mission Pack CGame (includes everything)
set(CGAME_MP_SRCS ${ALL_CGAME_SRCS})

add_library(cgame_obj STATIC ${CGAME_SRCS})
target_compile_definitions(cgame_obj PRIVATE
    -DvmMain=CGame_vmMain
    -DdllEntry=CGame_dllEntry
    -DCGAME_MODULE
)

# code/ui is the Team Arena UI (ui_mp_obj below); Quake3 links q3_ui.
file(GLOB UI_SRCS code/ui/*.c)

# Q3 UI (Original Quake 3 Arena - hardcoded menus)
# Using STATIC library to work around Retro68 linker crash with OBJECT libraries
file(GLOB Q3UI_SRCS code/q3_ui/*.c)
# Exclude removed ranking system files
list(REMOVE_ITEM Q3UI_SRCS 
    "${CMAKE_SOURCE_DIR}/code/q3_ui/ui_rankings.c"
    "${CMAKE_SOURCE_DIR}/code/q3_ui/ui_rankstatus.c"
    "${CMAKE_SOURCE_DIR}/code/q3_ui/ui_signup.c"
    "${CMAKE_SOURCE_DIR}/code/q3_ui/ui_login.c"
    "${CMAKE_SOURCE_DIR}/code/q3_ui/ui_specifyleague.c"
)
add_library(q3ui_lib STATIC ${Q3UI_SRCS})
target_compile_definitions(q3ui_lib PRIVATE 
    -DvmMain=UI_vmMain 
    -DdllEntry=UI_dllEntry
    -DUI_MODULE
)

# Mission Pack (Team Arena) Modules
if(BUILD_TEAM_ARENA)
    add_library(game_mp_obj STATIC ${GAME_SRCS})
    target_compile_definitions(game_mp_obj PRIVATE
        -DvmMain=Game_vmMain
        -DdllEntry=Game_dllEntry
        -DGAME_MODULE
        -DMISSIONPACK
    )

    add_library(game_shared_mp_obj STATIC ${GAME_SHARED_SRCS})
    target_compile_definitions(game_shared_mp_obj PRIVATE
        -DvmMain=Game_vmMain
        -DdllEntry=Game_dllEntry
        -DGAME_MODULE
        -DMISSIONPACK
    )

    # Like retail's cgame_ta QVM, the Team Arena cgame has its own copy of
    # code/ui/ui_shared.c, built with -DCGAME, so its HUD menus, string pool
    # and display context are not the ui module's (#459). In the cgame its
    # globals get CGUI_ names (code/ui/ui_shared_cgame.h), and each copy lies
    # in its own module's reset bracket (#457).
    add_library(cgame_mp_obj STATIC ${CGAME_MP_SRCS}
        "${CMAKE_SOURCE_DIR}/code/ui/ui_shared.c")
    target_compile_definitions(cgame_mp_obj PRIVATE
        -DvmMain=CGame_vmMain
        -DdllEntry=CGame_dllEntry
        -DCGAME_MODULE
        -DCGAME
        -DMISSIONPACK
    )

    add_library(ui_mp_obj STATIC ${UI_SRCS})
    target_compile_definitions(ui_mp_obj PRIVATE
        -DvmMain=UI_vmMain
        -DdllEntry=UI_dllEntry
        -DUI_MODULE
        -DMISSIONPACK
    )
endif()

# Link directories (Must be before add_executable)
link_directories(
    "${CMAKE_SOURCE_DIR}/tools/Retro68-build/powerpc-apple-macos/lib"
    "${CMAKE_SOURCE_DIR}/tools/Retro68-src/InterfacesAndLibraries/SharedLibraries"
)

# Main Executable (Original Quake 3 Arena - uses q3_ui)
add_executable(Quake3
    ${COMMON_SRCS}
    ${SERVER_SRCS}
    ${CLIENT_SRCS}
    ${RENDERER_SRCS}
    ${MAC_SRCS}
    ${BOTLIB_SRCS}
    ${JPEG_SRCS}
)

# Team Arena Executable
if(BUILD_TEAM_ARENA)
    add_executable(Quake3_TeamArena
        ${COMMON_SRCS}
        ${SERVER_SRCS}
        ${CLIENT_SRCS}
        ${RENDERER_SRCS}
        ${MAC_SRCS}
        ${BOTLIB_SRCS}
        ${JPEG_SRCS}
    )
    # Retail started Team Arena with "+set fs_game missionpack"; a Finder
    # launch passes no command line, so the engine defaults fs_game to it
    # (#235). A "+set fs_game" still overrides it; Quake3 keeps "".
    target_compile_definitions(Quake3_TeamArena PRIVATE
        DEFAULT_FS_GAME="missionpack"
    )
endif()


# Link Libraries
# Note: Retro68/GCC expects libraries to be -lName (searching libName.a) or full path.

# --whole-archive forces every .o in game_obj/cgame_obj into the link, so
# game/cgame functions only reachable via VM_Call dispatch (rather than direct
# link-time references) aren't dropped. q3ui_lib uses the same pattern; even
# though its top-level symbols are referenced from the client, missing a
# rarely-used menu would manifest as a half-working UI rather than a clean
# link failure.
target_link_libraries(Quake3 PUBLIC
    "-Wl,--whole-archive"
    game_obj
    cgame_obj
    q3ui_lib
    game_shared_obj
    "-Wl,--no-whole-archive"
    -lm
    -lInterfaceLib
    -lOpenTransportLib
    -lOpenTransportAppPPC
    -lOpenTptUtilsAppPPC
    -lOpenTptInternetLib
    -lInputSprocketLib
    -lDrawSprocketLib
    -lOpenGLLibraryStub
    -lSoundLib
    -lRetroConsole
    -lstdc++
)

if(BUILD_TEAM_ARENA)
    target_link_libraries(Quake3_TeamArena PUBLIC
        "-Wl,--whole-archive"
        game_mp_obj
        cgame_mp_obj
        ui_mp_obj
        game_shared_mp_obj
        "-Wl,--no-whole-archive"
        -lm
        -lInterfaceLib
        -lOpenTransportLib
        -lOpenTransportAppPPC
        -lOpenTptUtilsAppPPC
        -lOpenTptInternetLib
        -lInputSprocketLib
        -lDrawSprocketLib
        -lOpenGLLibraryStub
        -lSoundLib
        -lRetroConsole
        -lstdc++
    )
endif()


# Classic application (issues #225/#226). Like Retro68's add_application,
# every build links an XCOFF image, converts it with MakePEF, and lets Rez
# combine that PEF (the data fork) with code/mac's resources into an APPL/IDQ3
# application. Rez writes host-independent containers, so neither retail data
# nor host resource-fork support is needed:
#   <name>.bin              MacBinary
#   <name>.ad + %<name>.ad  AppleDouble pair (what package mode stages)
# There is no <name>.dsk: Rez sizes that image as the forks plus 20 KB, rounded
# up to 800 KB, and ignores hfs_write's errors, so an application just under a
# multiple came out truncated. Nothing used it.
# mac_app.py then sets the kHasBundle Finder flag Rez cannot express and checks
# type/creator, the data fork and the cfrg/SIZE/BNDL/FREF/icon resources.
# <name>.manifest.txt records the PEF's SHA-256 and the Retro68 toolchain that
# built it (issue #227; see cmake/Quake3BuildManifest.cmake).
get_filename_component(RETRO68_BIN_DIR "${CMAKE_C_COMPILER}" DIRECTORY)
find_program(RETRO68_MAKEPEF MakePEF
    HINTS "${RETRO68_BIN_DIR}" "${CMAKE_SOURCE_DIR}/tools/Retro68-build/bin")
find_program(RETRO68_REZ Rez
    HINTS "${RETRO68_BIN_DIR}" "${CMAKE_SOURCE_DIR}/tools/Retro68-build/bin")
if(NOT RETRO68_MAKEPEF OR NOT RETRO68_REZ)
    message(FATAL_ERROR "Retro68 MakePEF and Rez are required to build a Classic application.")
endif()
find_package(Python3 COMPONENTS Interpreter REQUIRED)
# cmake/altivec_constants.py reads the AltiVec objects with it
if(ALTIVEC_SRCS)
    find_program(RETRO68_OBJDUMP powerpc-apple-macos-objdump
        HINTS "${RETRO68_BIN_DIR}" "${CMAKE_SOURCE_DIR}/tools/Retro68-build/bin")
    if(NOT RETRO68_OBJDUMP)
        message(FATAL_ERROR "Retro68's powerpc-apple-macos-objdump is required to check the AltiVec code.")
    endif()
endif()

# Rez needs Types.r and CodeFragments.r (issue #50): prefer Retro68's prepared
# Universal Interfaces, then the source SDK's (CR line endings are accepted).
get_filename_component(RETRO68_INSTALL_ROOT "${RETRO68_REZ}" DIRECTORY)
get_filename_component(RETRO68_INSTALL_ROOT "${RETRO68_INSTALL_ROOT}" DIRECTORY)
set(QUAKE3_REZ_INCLUDE_DIR "")
foreach(candidate
        "${RETRO68_INSTALL_ROOT}/universal/RIncludes"
        "${CMAKE_SOURCE_DIR}/tools/Retro68-build/universal/RIncludes"
        "${CMAKE_SOURCE_DIR}/tools/Retro68-src/InterfacesAndLibraries/Interfaces/RIncludes")
    if(NOT QUAKE3_REZ_INCLUDE_DIR AND EXISTS "${candidate}/Types.r"
       AND EXISTS "${candidate}/CodeFragments.r")
        set(QUAKE3_REZ_INCLUDE_DIR "${candidate}")
    endif()
endforeach()
if(NOT QUAKE3_REZ_INCLUDE_DIR)
    message(FATAL_ERROR "Retro68 Rez includes are incomplete. Expected Types.r and "
        "CodeFragments.r under the prepared universal/RIncludes or the source "
        "InterfacesAndLibraries/Interfaces/RIncludes directory.")
endif()

# quake3_icons.r carries the BNDL/FREF/icons; an application without them is
# not a complete Classic release.
set(QUAKE3_RESOURCE_SOURCES
    "${CMAKE_SOURCE_DIR}/code/mac/mac_resources.r"
    "${CMAKE_SOURCE_DIR}/code/mac/quake3_icons.r")
foreach(resource_source ${QUAKE3_RESOURCE_SOURCES})
    if(NOT EXISTS "${resource_source}")
        message(FATAL_ERROR "${resource_source} is missing.")
    endif()
endforeach()

include("${CMAKE_SOURCE_DIR}/cmake/Quake3BuildManifest.cmake")
include("${CMAKE_SOURCE_DIR}/cmake/Quake3StaticModules.cmake")

function(quake3_add_classic_application target)
    set_target_properties(${target} PROPERTIES OUTPUT_NAME "${target}.xcoff")
    # The static module check (cmake/Quake3StaticModules.cmake) must pass first.
    get_property(static_modules_report TARGET ${target} PROPERTY QUAKE3_STATIC_MODULES_REPORT)
    set(altivec_check "")
    if(ALTIVEC_SRCS)
        set(altivec_check COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/cmake/altivec_constants.py"
            "${RETRO68_OBJDUMP}" "${CMAKE_BINARY_DIR}/CMakeFiles/${target}.dir")
    endif()
    add_custom_command(
        OUTPUT "${target}.pef"
        ${altivec_check}
        COMMAND "${RETRO68_MAKEPEF}" "$<TARGET_FILE:${target}>" -o "${target}.pef"
        DEPENDS ${target} ${static_modules_report} "${CMAKE_SOURCE_DIR}/cmake/altivec_constants.py"
        COMMENT "Converting ${target} to PEF"
        VERBATIM)
    # The SIZE minimum must hold the engine's fixed demand and this image
    # with headroom (issue #230).
    add_custom_command(
        OUTPUT "${target}.bin" "${target}.ad" "%${target}.ad"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/cmake/mac_partition.py" map
                --root "${CMAKE_SOURCE_DIR}" --map "${target}.map"
        COMMAND "${RETRO68_REZ}" "${CMAKE_SOURCE_DIR}/code/mac/mac_resources.r"
                -I "${QUAKE3_REZ_INCLUDE_DIR}" -I "${CMAKE_SOURCE_DIR}/code/mac"
                -t APPL -c IDQ3 --data "${target}.pef"
                -o "${target}.bin" --cc "%${target}.ad"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/mac_app.py" finalize
                --pef "${target}.pef"
                "${target}.bin" "%${target}.ad"
        DEPENDS "${target}.pef" ${QUAKE3_RESOURCE_SOURCES}
                "${CMAKE_SOURCE_DIR}/mac_app.py" "${CMAKE_SOURCE_DIR}/cmake/mac_partition.py"
        COMMENT "Building Classic application ${target} (APPL/IDQ3)"
        VERBATIM)
    quake3_add_build_manifest(${target})
    add_custom_target(${target}_APPL ALL
        DEPENDS "${target}.bin" "${target}.ad" "%${target}.ad"
                "${target}.manifest.txt")
endfunction()

quake3_static_modules(Quake3 game_obj cgame_obj q3ui_lib game_shared_obj)
quake3_add_classic_application(Quake3)
if(BUILD_TEAM_ARENA)
    quake3_static_modules(Quake3_TeamArena game_mp_obj cgame_mp_obj ui_mp_obj
        game_shared_mp_obj)
    # Its linked-in modules stand in for missionpack's stock QVMs, not
    # baseq3's; VM_Create interprets any other QVM (#13).
    target_compile_definitions(Quake3_TeamArena PRIVATE
        STATIC_MODULES_GAME="missionpack")
    quake3_add_classic_application(Quake3_TeamArena)
endif()
