cmake_minimum_required(VERSION 3.15)
project(ctrmml_cmd LANGUAGES C CXX)

include(CTest)

# Allow third-party projects with older cmake_minimum_required.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Emscripten exception handling — must be set BEFORE FetchContent so that
# dependent libraries (ctrmml) are compiled with the same ABI. Native wasm
# exceptions in the legacy encoding, which Safari supports from 15.2.
if(CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
  add_compile_options(-fwasm-exceptions "SHELL:-sWASM_LEGACY_EXCEPTIONS=1")
  add_link_options(-fwasm-exceptions "SHELL:-sWASM_LEGACY_EXCEPTIONS=1")
endif()

# The headers of ctrmml rely on <string> being included.
add_compile_options("$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/FIstring>")

include(FetchContent)
FetchContent_Declare(
  ctrmml
  GIT_REPOSITORY https://github.com/ulalume/ctrmml.git
  GIT_TAG e205597
)
FetchContent_Declare(
  ymfm
  GIT_REPOSITORY https://github.com/aaronsgiles/ymfm
  GIT_TAG 17decfae857b92ab55fbb30ade2287ace095a381
)
FetchContent_MakeAvailable(ctrmml ymfm)

# The command line tools of ctrmml are not needed.
set_target_properties(mmlc mdslink PROPERTIES
  EXCLUDE_FROM_ALL TRUE
  EXCLUDE_FROM_DEFAULT_BUILD TRUE)

add_library(ymfm-core STATIC
  ${ymfm_SOURCE_DIR}/src/ymfm_opn.cpp
  ${ymfm_SOURCE_DIR}/src/ymfm_adpcm.cpp
  ${ymfm_SOURCE_DIR}/src/ymfm_ssg.cpp
  src/preview/ymfm_explicit_inst.cpp)
target_include_directories(ymfm-core PUBLIC ${ymfm_SOURCE_DIR}/src)

# The C sources have libraries of their own: MSBuild would pass the C++
# standard of the project to them.
add_library(sn76496 STATIC src/sn76496/sn76496.c)
target_include_directories(sn76496 PUBLIC src/sn76496)
add_library(libvgm-resampler STATIC src/resampler/Resampler.c)

# The emulated chips and the preview synth.
add_library(ctrmml-preview-synth STATIC
  src/preview/averaging_resampler.cpp
  src/preview/preview_playback.cpp
  src/preview/preview_synth.cpp
  src/preview/sn76496_chip.cpp
  src/preview/ym2612_chip.cpp)
target_link_libraries(ctrmml-preview-synth PRIVATE sn76496 ymfm-core)

# The preview module links to these libraries alone. They have permissive
# licenses, unlike ctrmml and src/resampler.
set(CTRMML_PREVIEW_MODULE_SOURCES src/preview/ctrmml_preview.cpp src/preview/player_exports.cpp)
set(CTRMML_PREVIEW_LIBRARIES ctrmml-preview-synth sn76496 ymfm-core)
set(CTRMML_PREVIEW_ALL_SOURCES ${CTRMML_PREVIEW_MODULE_SOURCES})
foreach(library IN LISTS CTRMML_PREVIEW_LIBRARIES)
  get_target_property(links ${library} LINK_LIBRARIES)
  foreach(link IN LISTS links)
    if(link AND NOT link IN_LIST CTRMML_PREVIEW_LIBRARIES)
      message(FATAL_ERROR "${library} links to ${link}, which the preview module must not contain.")
    endif()
  endforeach()
  get_target_property(sources ${library} SOURCES)
  list(APPEND CTRMML_PREVIEW_ALL_SOURCES ${sources})
endforeach()

# Song playback, without the compiler, checks and exports.
add_library(ctrmml-cmd-playback STATIC
  src/audio/libvgm_resampler.cpp
  src/audio/playback.cpp
  src/audio/vgm_audio_renderer.cpp)
target_include_directories(ctrmml-cmd-playback PUBLIC src)
target_link_libraries(ctrmml-cmd-playback PUBLIC ctrmml ctrmml-preview-synth libvgm-resampler)
if(NOT MSVC)
  # No fused multiply-adds: a native build renders the bits of the wasm player.
  target_compile_options(ctrmml-preview-synth PRIVATE -ffp-contract=off)
  target_compile_options(ctrmml-cmd-playback PRIVATE -ffp-contract=off)
endif()

set(CTRMML_TEMPLATE_ROM "${CMAKE_CURRENT_SOURCE_DIR}/assets/template.bin")
set(CTRMML_TEMPLATE_SRC "${CMAKE_CURRENT_BINARY_DIR}/template_rom_data.cpp")
add_custom_command(
  OUTPUT "${CTRMML_TEMPLATE_SRC}"
  COMMAND ${CMAKE_COMMAND}
    -DINPUT_FILE=${CTRMML_TEMPLATE_ROM}
    -DOUTPUT_FILE=${CTRMML_TEMPLATE_SRC}
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_template.cmake"
  DEPENDS "${CTRMML_TEMPLATE_ROM}" cmake/embed_template.cmake
  VERBATIM)

add_library(ctrmml-cmd-lib STATIC
  src/check/check.cpp
  src/check/check_instruments.cpp
  src/check/check_psg_ends.cpp
  src/check/check_tracks.cpp
  src/common/binary_file.cpp
  src/common/json_writer.cpp
  src/export/mdslink_tool.cpp
  src/export/rom_builder.cpp
  src/export/song_export.cpp
  src/song/cursor_instrument.cpp
  src/song/highlight_tracker.cpp
  src/song/mml_compile.cpp
  src/song/track_data.cpp
  "${CTRMML_TEMPLATE_SRC}")
target_link_libraries(ctrmml-cmd-lib PUBLIC ctrmml-cmd-playback)

find_program(CTRMML_BASH bash)

# Compares what a command prints with a file. UPDATE=1 in the environment of
# ctest writes the file instead.
function(add_output_test name expected)
  if(BUILD_TESTING AND CTRMML_BASH AND NOT WIN32)
    add_test(NAME ${name} COMMAND ${CTRMML_BASH}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/compare.sh" "${CMAKE_CURRENT_SOURCE_DIR}/${expected}" ${ARGN})
    set_tests_properties(${name} PROPERTIES TIMEOUT 120)
  endif()
endfunction()

if(BUILD_TESTING AND CTRMML_BASH AND NOT WIN32)
  add_test(NAME preview_licenses
    COMMAND ${CTRMML_BASH} tests/allowed_includes.sh ${CMAKE_CXX_COMPILER}
      "$<TARGET_PROPERTY:ctrmml-preview-synth,INCLUDE_DIRECTORIES>"
      "src/preview;src/sn76496;${ymfm_SOURCE_DIR}/src"
      ${CTRMML_PREVIEW_ALL_SOURCES}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
  add_executable(ctrmml-cmd-wasm src/wasm/ctrmml_cmd_wasm_api.cpp)
  target_link_libraries(ctrmml-cmd-wasm PRIVATE ctrmml-cmd-lib)
  set_target_properties(ctrmml-cmd-wasm PROPERTIES
    OUTPUT_NAME "ctrmml_cmd"
    SUFFIX ".js")
  option(CTRMML_WASM_ASSERTIONS
    "Enable Emscripten runtime assertions in ctrmml wasm build." OFF)
  target_link_options(ctrmml-cmd-wasm PRIVATE
    "SHELL:-sALLOW_MEMORY_GROWTH=1"
    "SHELL:-sEXPORTED_FUNCTIONS=_malloc,_free,_ctrmml_cmd_wasm_compile,_ctrmml_cmd_wasm_get_compile_error,_ctrmml_cmd_wasm_check_json,_ctrmml_cmd_wasm_pack_song,_ctrmml_cmd_wasm_set_ym2612_chip_type,_ctrmml_cmd_wasm_get_highlights,_ctrmml_cmd_wasm_export_vgm,_ctrmml_cmd_wasm_get_vgm_loop,_ctrmml_cmd_wasm_export_wav,_ctrmml_cmd_wasm_quickrom,_ctrmml_cmd_wasm_mdslink,_ctrmml_cmd_wasm_get_last_error,_ctrmml_cmd_wasm_get_track_data,_ctrmml_cmd_wasm_find_cursor_tick,_ctrmml_cmd_wasm_find_cursor_channel_json,_ctrmml_cmd_wasm_get_instrument_data_json,_ctrmml_cmd_wasm_get_quickrom_info,_ctrmml_cmd_wasm_get_mdslink_info"
    "SHELL:-sEXPORTED_RUNTIME_METHODS=ccall,cwrap,stringToUTF8,lengthBytesUTF8,UTF8ToString,HEAPU8,HEAPF32,HEAPU32,FS"
    "SHELL:-sENVIRONMENT=web"
    "SHELL:-sMODULARIZE=1"
    "SHELL:-sEXPORT_NAME=createCtrmmlModule"
    "SHELL:-sASSERTIONS=$<BOOL:${CTRMML_WASM_ASSERTIONS}>"
    "SHELL:-sSTRICT=1")

  # A module of the exports in player_exports.cpp, without Emscripten's
  # JavaScript and with a fixed memory.
  function(add_player_module target output memory)
    add_executable(${target} ${ARGN})
    set_target_properties(${target} PROPERTIES
      OUTPUT_NAME ${output}
      SUFFIX ".wasm")
    target_link_options(${target} PRIVATE
      "SHELL:-sSTANDALONE_WASM=1"
      --no-entry
      "SHELL:-sALLOW_MEMORY_GROWTH=0"
      "SHELL:-sSTACK_SIZE=262144"
      "SHELL:-sINITIAL_MEMORY=${memory}")
  endfunction()

  add_player_module(ctrmml-player ctrmml_player 33554432
    src/preview/player_exports.cpp src/wasm/ctrmml_player.cpp)
  target_link_libraries(ctrmml-player PRIVATE ctrmml-cmd-playback)

  add_player_module(ctrmml-preview ctrmml_preview 2097152 ${CTRMML_PREVIEW_MODULE_SOURCES})
  target_link_libraries(ctrmml-preview PRIVATE ctrmml-preview-synth)

  find_program(CTRMML_NODE node)
  if(CTRMML_NODE)
    add_output_test(player tests/player/exports.expected ${CTRMML_NODE}
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/player/player_script.mjs" "${CMAKE_CURRENT_BINARY_DIR}"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/player/exports.script")
    if(BUILD_TESTING)
      add_test(NAME preview_module COMMAND ${CTRMML_NODE}
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/player/preview_module_test.mjs" "${CMAKE_CURRENT_BINARY_DIR}")
    endif()
  endif()
else()
  # The header alone: a clone of the repository is over 300 MB.
  FetchContent_Declare(
    miniaudio
    URL https://raw.githubusercontent.com/mackron/miniaudio/0.11.21/miniaudio.h
    URL_HASH SHA256=6b2029714f8634c4d7c70cc042f45074e0565766113fc064f20cd27c986be9c9
    DOWNLOAD_NO_EXTRACT TRUE
    DOWNLOAD_DIR "${FETCHCONTENT_BASE_DIR}/miniaudio-src"
  )
  FetchContent_MakeAvailable(miniaudio)

  add_executable(ctrmml-cmd
    src/cli/audio_output.cpp
    src/cli/cli_options.cpp
    src/cli/main.cpp
    src/cli/play_command.cpp
    src/cli/play_frames.cpp)
  target_include_directories(ctrmml-cmd PRIVATE ${miniaudio_SOURCE_DIR})
  target_link_libraries(ctrmml-cmd PRIVATE ctrmml-cmd-lib)
  if(WIN32)
    target_link_libraries(ctrmml-cmd PRIVATE winmm ole32 dsound uuid)
  endif()

  if(BUILD_TESTING)
    add_output_test(cli tests/cli.expected
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli.sh" $<TARGET_FILE:ctrmml-cmd>)

    add_executable(player-script tests/player/player_script.cpp src/wasm/ctrmml_player.cpp)
    target_link_libraries(player-script PRIVATE ctrmml-cmd-lib)
    add_output_test(player tests/player/exports.expected
      $<TARGET_FILE:player-script> "${CMAKE_CURRENT_SOURCE_DIR}/tests/player/exports.script")

    add_executable(wasm-export-api-test
      tests/wasm_export_api_test.cpp
      src/wasm/ctrmml_cmd_wasm_api.cpp)
    target_link_libraries(wasm-export-api-test PRIVATE ctrmml-cmd-lib)
    add_test(NAME wasm_export_api COMMAND wasm-export-api-test
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/channel_macro_repro.mml"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/channel_pan_clear.mml"
      "${CMAKE_CURRENT_BINARY_DIR}/wasm-export-api-output")

    add_executable(audio-render-test tests/audio_render_test.cpp)
    target_link_libraries(audio-render-test PRIVATE ctrmml-cmd-lib)
    add_test(NAME audio_render COMMAND audio-render-test)

    add_executable(play-frames-test
      tests/play_frames_test.cpp
      src/cli/cli_options.cpp
      src/cli/play_frames.cpp)
    target_link_libraries(play-frames-test PRIVATE ctrmml-cmd-lib)
    add_test(NAME play_frames COMMAND play-frames-test
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/song_blob_fm_psg.mml")

    add_executable(playback-song-test tests/playback_song_test.cpp)
    target_link_libraries(playback-song-test PRIVATE ctrmml-cmd-lib)
    add_test(NAME playback_song COMMAND playback-song-test
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/song_blob_fm_psg.mml"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/song_blob_pcm/song_blob_pcm.mml"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/channel_macro_repro.mml"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/channel_nested_loop.mml")
  endif()
endif()
