cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain")
endif()
project(ChestCam C CXX)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O3 -ffast-math -std=gnu11 -Wall")

add_executable(chestcam src/main.c src/game.c src/audio.c)
set_target_properties(chestcam PROPERTIES LINKER_LANGUAGE CXX)
target_link_libraries(chestcam
  -Wl,--start-group vitaGL vitashark SceShaccCgExt mathneon taihen_stub SceShaccCg_stub -Wl,--end-group m
  SceAppMgr_stub SceAppUtil_stub SceAudio_stub SceCommonDialog_stub SceCtrl_stub SceDisplay_stub SceGxm_stub
  SceKernelDmacMgr_stub ScePower_stub SceRtc_stub SceSysmodule_stub)

file(GLOB DATA_FILES "${CMAKE_SOURCE_DIR}/data/*")
set(VPK_FILES "FILE" "${CMAKE_SOURCE_DIR}/sce_sys/icon0.png" "sce_sys/icon0.png")
foreach(f ${DATA_FILES})
  get_filename_component(n ${f} NAME)
  list(APPEND VPK_FILES "FILE" "${f}" "data/${n}")
endforeach()
vita_create_self(eboot.bin chestcam UNSAFE)
vita_create_vpk(ChestCam.vpk CHCM00001 eboot.bin VERSION 01.00 NAME "Chest Cam" ${VPK_FILES})
