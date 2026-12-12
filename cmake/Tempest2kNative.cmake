# Native Tempest 2000 (t2k_native.exe): Frogacuda's reconstruction of the Jaguar game in C++ (src/t2k_runtime/game,
# received 2026-12-08), with his collection front end (src/t2k_runtime/app) on the collection's shared menu /
# settings / controls (src/). The cartridge image supplies the game's data; no emulator is involved.
# Its own Direct3D 11 renderer draws all three Graphics choices (Original / Enhanced / Remaster, CRT+ / CRT++: his
# version 2, 2026-12-08, built on our Remaster); Windows-only, Linux players run it under Proton (DXVK).
file(GLOB T2KN_GAME_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/t2k_runtime/game/*.cpp")
add_library(t2kn_game STATIC ${T2KN_GAME_SOURCES})
target_include_directories(t2kn_game PUBLIC "${CMAKE_SOURCE_DIR}/src/t2k_runtime/game")
target_compile_definitions(t2kn_game PRIVATE _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES T2K_RESIDENT_RENDERING)
# (as his package: Enhanced pages are drawn on the GPU only - his CPU path is gone, so tests run Original)

# His CRT shaders (app/collection/shaders/*.hlsl, compiled at run time by Direct3D 11) as strings in crt_programs.h
set(T2KN_CRT_PROGRAMS "")
foreach(name crt glow psy_trail psy_mix)
  set(shader "${CMAKE_SOURCE_DIR}/src/t2k_runtime/app/collection/shaders/${name}.hlsl")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${shader}")
  file(READ "${shader}" program)
  string(APPEND T2KN_CRT_PROGRAMS "static constexpr char ${name}_program[]=R\"CRT(${program})CRT\";\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/t2kn_generated/crt_programs.h" CONTENT "${T2KN_CRT_PROGRAMS}")

# (collection) T2.5K: Lightsynth's native Virtual Light Machine (src/vlm, MIT-0, ours: no emulator), the light synth
# in place of the stars (app/vlm_layer.h). Its core comes from the player's VirtualLightMachine.jag at run time.
add_library(t2kn_vlm STATIC src/vlm/vlm_cart.cpp src/vlm/vlm_beta.cpp src/vlm/vlm_params.cpp src/vlm/vlm_audio.cpp
  src/vlm/vlm_alpha.cpp src/vlm/vlm_delta.cpp src/vlm/vlm_sigma.cpp src/vlm/vlm_epsilon.cpp src/vlm/vlm_theta.cpp
  src/vlm/vlm_gamma.cpp src/vlm/vlm_fft.cpp src/vlm/vlm_machine.cpp src/vlm/vlm_picture.cpp src/vlm/vlm_pad.cpp
  src/vlm/vlm_engine.cpp src/vlm/vlm_blit.cpp src/vlm/vlm_frame.cpp)
target_include_directories(t2kn_vlm PUBLIC "${CMAKE_SOURCE_DIR}/src/vlm")
target_compile_definitions(t2kn_vlm PRIVATE _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES)

add_executable(t2k_native WIN32 src/t2k_runtime/app/collection/main.cpp src/t2k_runtime/app/collection/collection_menu.cpp
  src/t2k_runtime/app/collection/collection_crt.cpp
  src/settings.cpp src/volume.cpp src/runlog.cpp src/menu.cpp src/pixfont.cpp src/controls.cpp src/pads.cpp
  src/crt_menu.cpp res/t2k.rc)
# Debug information in a .pdb beside the exe (no cost when running; the packaging copies the exe only): names for
# crash reports.
if(WIN32)
  target_compile_options(t2kn_game PRIVATE -g -gcodeview)
  target_compile_options(t2k_native PRIVATE -g -gcodeview)
  target_link_options(t2k_native PRIVATE -g)
endif()
# app/collection first: his t2k_menu.h (Install takes enhanced_available); src/ supplies menu.h, settings.h etc.
target_include_directories(t2k_native PRIVATE "${CMAKE_SOURCE_DIR}/src/t2k_runtime/app/collection"
  "${CMAKE_SOURCE_DIR}/src/t2k_runtime/app" "${CMAKE_SOURCE_DIR}/src" "${CMAKE_BINARY_DIR}/t2kn_generated")
target_compile_definitions(t2k_native PRIVATE _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES)
target_link_libraries(t2k_native PRIVATE t2kn_game t2kn_vlm SDL3::SDL3-static)
if(WIN32)
  target_link_libraries(t2k_native PRIVATE d3d11 d3dcompiler winmm)
  # Microsoft's redistributable shader compiler beside the exe under its own name (app/shader_compiler.h: under
  # Proton, Wine's builtin d3dcompiler_47 miscompiles some shaders - the Steam Deck's missing bonus clouds)
  find_file(T2KN_D3DCOMPILER d3dcompiler_47.dll PATHS "$ENV{WindowsSdkDir}Redist/D3D/x64"
    "C:/Program Files (x86)/Windows Kits/10/Redist/D3D/x64" NO_DEFAULT_PATH)
  if(T2KN_D3DCOMPILER)
    add_custom_command(TARGET t2k_native POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${T2KN_D3DCOMPILER}" "$<TARGET_FILE_DIR:t2k_native>/t2k_d3dcompiler.dll")
  else()
    message(WARNING "d3dcompiler_47.dll (Windows SDK Redist) not found: t2k_native uses the system's compiler")
  endif()
endif()

# Save states replay exactly (skips without the cartridge beside the sources).
add_executable(t2kn_state_test tests/t2kn_state.cpp)
target_link_libraries(t2kn_state_test PRIVATE t2kn_game)
target_compile_definitions(t2kn_state_test PRIVATE _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES)
if(BUILD_TESTING)
  add_test(NAME t2kn_state COMMAND t2kn_state_test "${CMAKE_SOURCE_DIR}/Tempest 2000 (1994).jag")
endif()

# Frogacuda's pictures unchanged: every picture's hash with our game sources (t2kn_pictures_test) and, configured
# with -DT2KN_REFERENCE=<his game sources as received>, with his (t2kn_pictures_ref). tools/t2kn_pictures_check.py.
add_executable(t2kn_pictures_test tests/t2kn_pictures.cpp)
target_link_libraries(t2kn_pictures_test PRIVATE t2kn_game)
target_compile_definitions(t2kn_pictures_test PRIVATE _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES)
set(T2KN_REFERENCE "" CACHE PATH "Frogacuda's native T2K game sources as received (a checkout), for t2kn_pictures_ref")
if(T2KN_REFERENCE)
  file(GLOB T2KN_REF_SOURCES CONFIGURE_DEPENDS "${T2KN_REFERENCE}/*.cpp")
endif()
if(T2KN_REF_SOURCES)   # (the checkout may be gone: logs\ cleaned)
  add_library(t2kn_game_ref STATIC ${T2KN_REF_SOURCES})
  target_include_directories(t2kn_game_ref PUBLIC "${T2KN_REFERENCE}")
  target_compile_definitions(t2kn_game_ref PRIVATE _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES T2K_RESIDENT_RENDERING)
  add_executable(t2kn_pictures_ref tests/t2kn_pictures.cpp)
  target_link_libraries(t2kn_pictures_ref PRIVATE t2kn_game_ref)
  target_compile_definitions(t2kn_pictures_ref PRIVATE _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES)
endif()
