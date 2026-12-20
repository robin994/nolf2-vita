cmake_minimum_required(VERSION 3.16)
project(probe C)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
set(ID NOLF20001)
option(PROFILE "psp2-tooling build" OFF)
add_executable(probe main.c)
target_compile_definitions(probe PRIVATE TITLE_ID="${ID}")
target_compile_options(probe PRIVATE -O2 -Wall -Wextra -Werror)
if(PROFILE)
  target_compile_options(probe PRIVATE -g -gdwarf-4 -funwind-tables -fno-omit-frame-pointer)
  set(self_flags NOASLR)
endif()
target_link_libraries(probe PRIVATE vitaGL vitashark mathneon SceShaccCgExt taihen_stub
  SceShaccCg_stub SceCommonDialog_stub SceGxm_stub SceDisplay_stub SceAppMgr_stub
  SceKernelDmacMgr_stub SceSysmem_stub SceRtc_stub SceLibKernel_stub
  SceKernelThreadMgr_stub SceIofilemgr_stub SceCtrl_stub SceProcessmgr_stub
  SceSysmodule_stub SceAppUtil_stub SceIme_stub SceTouch_stub SceMotion_stub
  ScePower_stub stdc++ m z c)
vita_create_self(eboot.bin probe ${self_flags})
set(VITA_MKSFOEX_FLAGS "-d ATTRIBUTE2=12")
vita_create_vpk(${ID}.vpk ${ID} eboot.bin VERSION "00.01" NAME "${ID} GL probe")
