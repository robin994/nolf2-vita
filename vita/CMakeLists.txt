# Build rules for the Vita port. Source lists follow Monolith's .dsp projects
# (the same files the Windows build compiles), minus the Windows-only ones.

# ---------------------------------------------------------------------------
# Flags shared by every translation unit of the game and engine.
#
#  * __LINUX / _LINUX: the tree's own "not Windows" switch (Monolith's Linux
#    dedicated-server paths). NOLF2SRC_VITA marks this port's changes.
#  * NOLF2SRC_MODERN: the modern variant's gameplay fixes and features
#    (decision recorded in docs/PORT_PLAN.md).
#  * _FINAL: the retail code path (asserts and debug-only code compiled out).
#  * -fsigned-char: x86 char is signed and the code relies on it (int8 is
#    `char`). The VitaSDK default happens to be signed too; say it anyway.
#  * -fno-strict-aliasing: 2002 code type-puns freely.
#  * No -ffast-math: same results as x87/SSE as far as IEEE single allows.
# ---------------------------------------------------------------------------
add_library(nolf2_flags INTERFACE)
target_compile_definitions(nolf2_flags INTERFACE
  __LINUX _LINUX NOLF2SRC_VITA NOLF2SRC_MODERN _FINAL NDEBUG)
target_compile_options(nolf2_flags INTERFACE
  -O2 -g -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard
  -fsigned-char -fno-strict-aliasing -fno-delete-null-pointer-checks
  -fms-extensions -fpermissive
  -Wno-write-strings -Wno-narrowing -Wno-multichar -Wno-unknown-pragmas -Wno-deprecated -Wno-deprecated-declarations
  "SHELL:-include ${NOLF2_VITA}/compat/vita_compat.h"
  $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++98 -Wno-register>
  $<$<COMPILE_LANGUAGE:C>:-Wno-old-style-definition>)
target_include_directories(nolf2_flags INTERFACE
  ${NOLF2_VITA}/compat
  ${NOLF2_SRC}/Engine/sdk/inc
  ${NOLF2_SRC}/libs/stdlith
  ${NOLF2_SRC}/libs/lith)

function(nolf2_library name dir)
  cmake_parse_arguments(A "" "" "SOURCES;INCLUDES;DEFINES" ${ARGN})
  list(TRANSFORM A_SOURCES PREPEND ${NOLF2_SRC}/${dir}/)
  add_library(${name} STATIC ${A_SOURCES})
  target_link_libraries(${name} PRIVATE nolf2_flags)
  target_include_directories(${name} PRIVATE ${NOLF2_SRC}/${dir} ${A_INCLUDES})
  target_compile_definitions(${name} PRIVATE ${A_DEFINES})
endfunction()

# --- Monolith's shared libraries (src/libs, src/Engine/libs) ---------------
nolf2_library(lt_zlib libs/zlib SOURCES
  adler32.c compress.c crc32.c deflate.c gzio.c infblock.c infcodes.c
  inffast.c inflate.c inftrees.c infutil.c trees.c uncompr.c zutil.c)

nolf2_library(lt_stdlith libs/stdlith SOURCES
  abstractio.cpp dynarray.cpp fileio.cpp goodlinklist.cpp helpers.cpp
  l_allocator.cpp linklist.cpp lithexception.cpp memory.cpp memoryio.cpp
  stringholder.cpp struct_bank.cpp)

# dprintf.cpp is left out: DOS serial-port and mono-screen debugging, called
# by nothing in the engine or the game.
nolf2_library(lt_lith libs/lith SOURCES
  basehash.cpp baselist.cpp baselistcounter.cpp lith.cpp
  lithbaselist.cpp lithchunkallocator.cpp lithsimpary.cpp lithsimparystat.cpp
  virtlist.cpp)

# rezutils.cpp is left out: the archive tool's extract/freshen commands,
# not reached from the engine.
nolf2_library(lt_rezmgr Engine/libs/rezmgr SOURCES
  rezfile.cpp rezhash.cpp rezmgr.cpp)

nolf2_library(lt_mem libs/ltmem SOURCES
  ltmem.cpp ltmemheap.cpp ltmemstats.cpp ltmemtrack.cpp)

nolf2_library(lt_butemgr libs/ButeMgr SOURCES
  arange.cpp avector.cpp butemgr.cpp
  INCLUDES ${NOLF2_SRC}/libs/MFCStub ${NOLF2_SRC}/libs/CryptMgr
  DEFINES _NOMFC)

nolf2_library(lt_cryptmgr libs/CryptMgr SOURCES
  blowfish.cpp cryptmgr.cpp)

nolf2_library(lt_mfcstub libs/MFCStub SOURCES
  mfcs_point.cpp mfcs_rect.cpp mfcs_string.cpp
  DEFINES _NOMFC)
