# The TxK 2015 PC beta helper (txkpc_helper.cpp): 32-bit xinput1_3.dll with the collection's menu, SDL3 static (only
# its software renderer draws). Built by tools\build_txkpc_helper.bat into build_txkpc\, copied to build\txkpc\.
cmake_minimum_required(VERSION 3.24)
project(TxkPcHelper LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "The TxK PC beta is 32-bit: build this in the x86 environment (vcvars32)")
endif()
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(TOP "${CMAKE_CURRENT_SOURCE_DIR}/../..")
add_subdirectory("${TOP}/third_party/SDL" "${CMAKE_BINARY_DIR}/sdl" EXCLUDE_FROM_ALL)

set(SH "${CMAKE_BINARY_DIR}/shaders")
add_custom_command(OUTPUT "${SH}/overlay_vs.h" "${SH}/overlay_ps.h"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${SH}"
  COMMAND fxc /nologo /T vs_4_0 /E vs_main /Vn kOverlayVS /Fh "${SH}/overlay_vs.h" "${CMAKE_CURRENT_SOURCE_DIR}/overlay.hlsl"
  COMMAND fxc /nologo /T ps_4_0 /E ps_main /Vn kOverlayPS /Fh "${SH}/overlay_ps.h" "${CMAKE_CURRENT_SOURCE_DIR}/overlay.hlsl"
  DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/overlay.hlsl")

add_library(txkpc_helper SHARED txkpc_helper.cpp "${TOP}/src/menu.cpp" "${TOP}/src/pixfont.cpp"
            "${TOP}/src/controls.cpp" "${TOP}/src/settings.cpp" "${TOP}/src/volume.cpp" xinput.def
            "${SH}/overlay_vs.h" "${SH}/overlay_ps.h" "${TOP}/third_party/miniz/miniz.c")
set_target_properties(txkpc_helper PROPERTIES OUTPUT_NAME xinput1_3)
target_include_directories(txkpc_helper PRIVATE "${SH}" "${TOP}/third_party/miniz")
target_compile_definitions(txkpc_helper PRIVATE _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE)
target_link_libraries(txkpc_helper PRIVATE SDL3::SDL3-static d3d11 dxgi user32)
# a map file (to find a crash offset in the event log)
target_link_options(txkpc_helper PRIVATE /MAP)
