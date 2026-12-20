# Build rules for the Vita port. Source lists follow Monolith's .dsp projects
# (the same files the Windows build compiles), minus the Windows-only ones.

# ---------------------------------------------------------------------------
# Flags shared by every translation unit of the game and engine: read from
# vita/flags.txt, which tools/census.py reads too (the reasons are there).
# ---------------------------------------------------------------------------
add_library(nolf2_flags INTERFACE)
file(STRINGS ${NOLF2_VITA}/flags.txt NOLF2_FLAG_LINES REGEX "^[a-z]+ ")
foreach(line IN LISTS NOLF2_FLAG_LINES)
  string(REGEX MATCH "^([a-z]+) +(.+)$" _ "${line}")
  set(kind ${CMAKE_MATCH_1})
  set(value ${CMAKE_MATCH_2})
  if(kind STREQUAL "define")
    target_compile_definitions(nolf2_flags INTERFACE ${value})
  elseif(kind STREQUAL "option" OR kind STREQUAL "build")
    target_compile_options(nolf2_flags INTERFACE ${value})
  elseif(kind STREQUAL "cxx")
    target_compile_options(nolf2_flags INTERFACE $<$<COMPILE_LANGUAGE:CXX>:${value}>)
  elseif(kind STREQUAL "c")
    target_compile_options(nolf2_flags INTERFACE $<$<COMPILE_LANGUAGE:C>:${value}>)
  elseif(kind STREQUAL "include")
    target_include_directories(nolf2_flags INTERFACE ${CMAKE_SOURCE_DIR}/${value})
  elseif(kind STREQUAL "force")
    target_compile_options(nolf2_flags INTERFACE "SHELL:-include ${CMAKE_SOURCE_DIR}/${value}")
  else()
    message(FATAL_ERROR "vita/flags.txt: unknown kind '${kind}'")
  endif()
endforeach()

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
