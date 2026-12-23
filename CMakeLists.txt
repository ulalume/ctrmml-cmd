cmake_minimum_required(VERSION 3.13)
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

set(CTRMML_TEMPLATE_ROM "${CMAKE_CURRENT_SOURCE_DIR}/assets/template.bin")
if(NOT EXISTS "${CTRMML_TEMPLATE_ROM}")
  message(FATAL_ERROR "assets/template.bin not found. A marker-enabled template ROM is required.")
endif()

set(CTRMML_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(CTRMML_TEMPLATE_SRC "${CTRMML_GENERATED_DIR}/template_rom_data.cpp")
file(MAKE_DIRECTORY "${CTRMML_GENERATED_DIR}")

add_custom_command(
  OUTPUT "${CTRMML_TEMPLATE_SRC}"
  COMMAND ${CMAKE_COMMAND}
    -DINPUT_FILE=${CTRMML_TEMPLATE_ROM}
    -DOUTPUT_FILE=${CTRMML_TEMPLATE_SRC}
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_template.cmake"
  DEPENDS "${CTRMML_TEMPLATE_ROM}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_template.cmake"
  COMMENT "Embedding assets/template.bin into ctrmml-cmd binary"
  VERBATIM)

set_source_files_properties("${CTRMML_TEMPLATE_SRC}" PROPERTIES GENERATED TRUE)

include(FetchContent)
FetchContent_Declare(
  ctrmml
  GIT_REPOSITORY https://github.com/ulalume/ctrmml.git
  GIT_TAG e9877be
)
FetchContent_Declare(
  ymfm
  GIT_REPOSITORY https://github.com/aaronsgiles/ymfm
  GIT_TAG 17decfae857b92ab55fbb30ade2287ace095a381
)

FetchContent_MakeAvailable(ctrmml)
FetchContent_GetProperties(ymfm)
if(NOT ymfm_POPULATED)
  FetchContent_Populate(ymfm)
endif()

if(TARGET ctrmml)
  if(MSVC)
    target_compile_options(ctrmml PRIVATE /FIstring)
  endif()
endif()

# Do not build native CLI tools from ctrmml if present.
foreach(tgt mmlc mdslink)
  if(TARGET ${tgt})
    set_property(TARGET ${tgt} PROPERTY EXCLUDE_FROM_ALL TRUE)
    set_property(TARGET ${tgt} PROPERTY EXCLUDE_FROM_DEFAULT_BUILD TRUE)
  endif()
endforeach()

# Song playback and the preview synth, without the compiler, checks and exports.
set(CTRMML_CMD_PLAYBACK_SOURCES
  src/vgm_audio_renderer.cpp
  src/ymfm_ym2612_device.cpp
  src/mame_sn76496_device.cpp
  src/preview_synth.cpp
  src/playback.cpp)

set(CTRMML_CMD_CORE_SOURCES
  src/binary_file.cpp
  src/check_channel_events.cpp
  src/check_note_range.cpp
  src/check_supplemental.cpp
  src/highlight_tracker.cpp
  src/mml_compile.cpp
  src/mdslink_tool.cpp
  src/rom_builder.cpp
  "${CTRMML_TEMPLATE_SRC}"
  src/vgm_export.cpp
  src/wav_export.cpp
  src/ctrmml_cmd.cpp)

# Keep the C sources in their own STATIC library so the project-wide
# CMAKE_CXX_STANDARD does not leak C++ flags onto C compilations. MSBuild
# applies /std:c++17 across mixed-language targets, which causes MSVC's
# corecrt headers to drag yvals_core.h into the C translation unit and
# fail with STL1003 ("Unexpected compiler, expected C++ compiler").
add_library(ctrmml-cmd-csources STATIC
  src/sn76496/sn76496.c
  src/resampler/Resampler.c
  src/resampler/logging.c)
target_include_directories(ctrmml-cmd-csources PUBLIC src)

set(CTRMML_CMD_INCLUDE_DIRS
  src
  ${ctrmml_SOURCE_DIR}/src
  ${ymfm_SOURCE_DIR}/src)

add_library(ymfm-core STATIC
  ${ymfm_SOURCE_DIR}/src/ymfm_opn.cpp
  ${ymfm_SOURCE_DIR}/src/ymfm_adpcm.cpp
  ${ymfm_SOURCE_DIR}/src/ymfm_ssg.cpp
  src/ymfm_explicit_inst.cpp)
target_include_directories(ymfm-core PUBLIC ${ymfm_SOURCE_DIR}/src)

add_library(ctrmml-cmd-playback STATIC ${CTRMML_CMD_PLAYBACK_SOURCES})
target_include_directories(ctrmml-cmd-playback PUBLIC ${CTRMML_CMD_INCLUDE_DIRS})
target_link_libraries(ctrmml-cmd-playback PRIVATE
  ctrmml
  ymfm-core
  ctrmml-cmd-csources)
if(MSVC)
  target_compile_options(ctrmml-cmd-playback PRIVATE /FIstring)
else()
  # No fused multiply-adds: a native build renders the bits of the wasm player.
  target_compile_options(ctrmml-cmd-playback PRIVATE -ffp-contract=off)
endif()

set(CTRMML_CMD_LINK_LIBS
  ctrmml-cmd-playback
  ctrmml
  ymfm-core
  ctrmml-cmd-csources)

if(CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
  # ---------- WASM build ----------

  # Emscripten zlib (shipped with emsdk)
  if(NOT TARGET ZLIB::ZLIB)
    if(DEFINED ENV{EM_CACHE})
      set(_EM_SYSROOT "$ENV{EM_CACHE}/sysroot")
    else()
      execute_process(COMMAND em-config CACHE OUTPUT_VARIABLE _EM_CACHE_DIR OUTPUT_STRIP_TRAILING_WHITESPACE)
      set(_EM_SYSROOT "${_EM_CACHE_DIR}/sysroot")
    endif()
    set(_EM_ZLIB "${_EM_SYSROOT}/lib/wasm32-emscripten/libz.a")
    if(EXISTS "${_EM_ZLIB}")
      add_library(ZLIB::ZLIB UNKNOWN IMPORTED)
      set_target_properties(ZLIB::ZLIB PROPERTIES
        IMPORTED_LOCATION "${_EM_ZLIB}"
        INTERFACE_INCLUDE_DIRECTORIES ""
        INTERFACE_SYSTEM_INCLUDE_DIRECTORIES ""
      )
    endif()
  endif()

  add_library(ctrmml-cmd-lib STATIC ${CTRMML_CMD_CORE_SOURCES})

  target_include_directories(ctrmml-cmd-lib PUBLIC ${CTRMML_CMD_INCLUDE_DIRS})
  target_link_libraries(ctrmml-cmd-lib PRIVATE ${CTRMML_CMD_LINK_LIBS})

  add_executable(ctrmml-cmd-wasm src/ctrmml_cmd_wasm_api.cpp)
  target_link_libraries(ctrmml-cmd-wasm PRIVATE ctrmml-cmd-lib)
  set_target_properties(ctrmml-cmd-wasm PROPERTIES
    OUTPUT_NAME "ctrmml_cmd"
    SUFFIX ".js")

  option(CTRMML_WASM_ASSERTIONS
    "Enable Emscripten runtime assertions in ctrmml wasm build." OFF)
  if(CTRMML_WASM_ASSERTIONS)
    set(_CTRMML_WASM_ASSERTIONS "1")
  else()
    set(_CTRMML_WASM_ASSERTIONS "0")
  endif()

  target_link_options(ctrmml-cmd-wasm PRIVATE
    "SHELL:-sALLOW_MEMORY_GROWTH=1"
    "SHELL:-sEXPORTED_FUNCTIONS=_malloc,_free,_ctrmml_cmd_wasm_compile,_ctrmml_cmd_wasm_get_compile_error,_ctrmml_cmd_wasm_check_json,_ctrmml_cmd_wasm_pack_song,_ctrmml_cmd_wasm_set_ym2612_chip_type,_ctrmml_cmd_wasm_get_highlights,_ctrmml_cmd_wasm_export_vgm,_ctrmml_cmd_wasm_export_wav,_ctrmml_cmd_wasm_quickrom,_ctrmml_cmd_wasm_mdslink,_ctrmml_cmd_wasm_get_last_error,_ctrmml_cmd_wasm_get_track_data_json,_ctrmml_cmd_wasm_find_cursor_tick,_ctrmml_cmd_wasm_find_cursor_channel_json,_ctrmml_cmd_wasm_get_instrument_data_json,_ctrmml_cmd_wasm_get_quickrom_info,_ctrmml_cmd_wasm_get_mdslink_info"
    "SHELL:-sEXPORTED_RUNTIME_METHODS=ccall,cwrap,stringToUTF8,lengthBytesUTF8,UTF8ToString,HEAPU8,HEAPF32,HEAPU32,FS"
    "SHELL:-sENVIRONMENT=web"
    "SHELL:-sMODULARIZE=1"
    "SHELL:-sEXPORT_NAME=createCtrmmlModule"
    "SHELL:-sASSERTIONS=${_CTRMML_WASM_ASSERTIONS}"
    "SHELL:-sSTRICT=1")

  # The song player and preview synth alone, for an AudioWorkletProcessor to
  # instantiate from bytes: no Emscripten JavaScript, a fixed memory and only
  # WASI imports. See src/ctrmml_player.cpp.
  set(CTRMML_PLAYER_LINK_OPTIONS
    "SHELL:-sSTANDALONE_WASM=1"
    --no-entry
    "SHELL:-sALLOW_MEMORY_GROWTH=0"
    "SHELL:-sSTACK_SIZE=262144")

  add_executable(ctrmml-player src/ctrmml_player.cpp)
  target_link_libraries(ctrmml-player PRIVATE ctrmml-cmd-playback)
  set_target_properties(ctrmml-player PROPERTIES
    OUTPUT_NAME "ctrmml_player"
    SUFFIX ".wasm")
  target_link_options(ctrmml-player PRIVATE
    ${CTRMML_PLAYER_LINK_OPTIONS}
    "SHELL:-sINITIAL_MEMORY=33554432")

  # The player with room to spare and an export of its heap's high-water
  # mark, for tests/player/parity.mjs to measure the memory it needs.
  add_executable(ctrmml-player-heap-probe EXCLUDE_FROM_ALL
    src/ctrmml_player.cpp
    tests/player/heap_probe.cpp)
  target_link_libraries(ctrmml-player-heap-probe PRIVATE ctrmml-cmd-playback)
  set_target_properties(ctrmml-player-heap-probe PROPERTIES
    OUTPUT_NAME "ctrmml_player_heap_probe"
    SUFFIX ".wasm")
  target_link_options(ctrmml-player-heap-probe PRIVATE
    ${CTRMML_PLAYER_LINK_OPTIONS}
    "SHELL:-sINITIAL_MEMORY=268435456")

  # The player against the Playback class of a native build, on the fixtures.
  set(CTRMML_PLAYER_REFERENCE "" CACHE FILEPATH
    "player-reference of a native build, for the player_parity test")
  find_program(CTRMML_NODE node)
  if(BUILD_TESTING AND CTRMML_PLAYER_REFERENCE AND CTRMML_NODE)
    add_test(NAME player_parity
      COMMAND ${CTRMML_NODE} "${CMAKE_CURRENT_SOURCE_DIR}/tests/player/parity.mjs"
        --reference "${CTRMML_PLAYER_REFERENCE}" --seconds 10 "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(player_parity PROPERTIES TIMEOUT 300)
  endif()

else()
  # ---------- Native build ----------

  # The header alone: a clone of the repository is over 300 MB.
  FetchContent_Declare(
    miniaudio
    URL https://raw.githubusercontent.com/mackron/miniaudio/0.11.21/miniaudio.h
    URL_HASH SHA256=6b2029714f8634c4d7c70cc042f45074e0565766113fc064f20cd27c986be9c9
    DOWNLOAD_NO_EXTRACT TRUE
    DOWNLOAD_DIR "${FETCHCONTENT_BASE_DIR}/miniaudio-src"
  )
  FetchContent_MakeAvailable(miniaudio)

  add_library(ctrmml-cmd-lib STATIC
    ${CTRMML_CMD_CORE_SOURCES}
    src/audio_output.cpp)

  target_include_directories(ctrmml-cmd-lib PUBLIC
    ${CTRMML_CMD_INCLUDE_DIRS}
    ${miniaudio_SOURCE_DIR})
  target_link_libraries(ctrmml-cmd-lib PRIVATE ${CTRMML_CMD_LINK_LIBS})

  if(MSVC)
    target_compile_options(ctrmml-cmd-lib PRIVATE /FIstring)
  endif()

  add_executable(ctrmml-cmd src/main.cpp)
  target_link_libraries(ctrmml-cmd PRIVATE ctrmml-cmd-lib)

  if(BUILD_TESTING)
    function(add_check_json_test name fixture expected_ok expected_errors expected_warnings expected_message expected_position)
      set(expected_code "playback_unsupported_warning")
      if(ARGC GREATER 7)
        list(GET ARGN 0 expected_code)
      endif()
      add_test(NAME ${name}
        COMMAND ${CMAKE_COMMAND}
          "-DCTRMML_CMD=$<TARGET_FILE:ctrmml-cmd>"
          "-DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/${fixture}"
          "-DEXPECT_OK=${expected_ok}"
          "-DEXPECT_ERRORS=${expected_errors}"
          "-DEXPECT_WARNINGS=${expected_warnings}"
          "-DEXPECT_MESSAGE=${expected_message}"
          "-DEXPECT_POSITION=${expected_position}"
          "-DEXPECT_CODE=${expected_code}"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_json.cmake")
      set_tests_properties(${name} PROPERTIES TIMEOUT 5)
    endfunction()

    add_check_json_test(check_channel_macro_repro channel_macro_repro.mml TRUE 0 1
      "Panning is not supported for PSG channels: in-app playback will stop here (MDSDRV hardware ignores it) (channel G, macro *401)"
      "\"line\":4,\"col\":9")
    add_check_json_test(check_channel_macro_fm_only channel_macro_fm_only.mml TRUE 0 0 "" "")
    add_check_json_test(check_channel_direct_psg channel_direct_psg.mml FALSE 1 0
      "Panning not supported for PSG channels" "\"line\":2,\"col\":6")
    add_check_json_test(check_channel_pan_clear channel_pan_clear.mml TRUE 0 0 "" "")
    add_check_json_test(check_instrument_type_case instrument_type_case.mml TRUE 0 0 "" "")
    add_check_json_test(check_channel_nested_loop channel_nested_loop.mml TRUE 0 1
      "Panning is not supported for PSG channels: in-app playback will stop here (MDSDRV hardware ignores it) (channel G, macro *403)"
      "\"line\":4,\"col\":6")
    add_check_json_test(check_channel_lfo channel_lfo.mml TRUE 0 1
      "LFO is not supported for PSG channels: in-app playback will stop here (MDSDRV hardware interprets it as a noise-mode command) (channel G)"
      "\"line\":2,\"col\":6")
    add_check_json_test(check_note_range_macro note_range_macro.mml TRUE 0 1
      "Above the MDSDRV/ROM melodic range: ROM export will fail (95 > 94) (channel A, macro *401)"
      "\"line\":3,\"col\":9" rom_note_range_warning)
    add_check_json_test(check_note_range_macro_drum note_range_macro_drum.mml TRUE 0 0 "" "")
    add_check_json_test(check_note_range_direct_macro note_range_direct_macro.mml TRUE 0 2
      "Above the MDSDRV/ROM melodic range: ROM export will fail (95 > 94) (channel A, macro *401)"
      "\"line\":3,\"col\":9" rom_note_range_warning)

    add_test(NAME export_paths_native
      COMMAND ${CMAKE_COMMAND}
        "-DCTRMML_CMD=$<TARGET_FILE:ctrmml-cmd>"
        "-DBAD_FIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/channel_macro_repro.mml"
        "-DCLEAN_FIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/channel_pan_clear.mml"
        "-DOUTPUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/export-path-test-native"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/export_paths.cmake")
    set_tests_properties(export_paths_native PROPERTIES TIMEOUT 20)

    add_executable(wasm-export-api-test
      tests/wasm_export_api_test.cpp
      src/ctrmml_cmd_wasm_api.cpp)
    target_include_directories(wasm-export-api-test PRIVATE ${CTRMML_CMD_INCLUDE_DIRS})
    target_link_libraries(wasm-export-api-test PRIVATE ctrmml-cmd-lib)

    add_test(NAME export_paths_wasm_api
      COMMAND wasm-export-api-test
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/channel_macro_repro.mml"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/channel_pan_clear.mml"
        "${CMAKE_CURRENT_BINARY_DIR}/export-path-test-wasm-api")
    set_tests_properties(export_paths_wasm_api PROPERTIES TIMEOUT 20)

    add_executable(audio-render-test tests/audio_render_test.cpp)
    target_include_directories(audio-render-test PRIVATE ${CTRMML_CMD_INCLUDE_DIRS})
    target_link_libraries(audio-render-test PRIVATE ctrmml-cmd-lib)

    add_test(NAME audio_render COMMAND audio-render-test)
    set_tests_properties(audio_render PROPERTIES TIMEOUT 20)

    add_executable(playback-song-test tests/playback_song_test.cpp)
    target_include_directories(playback-song-test PRIVATE ${CTRMML_CMD_INCLUDE_DIRS})
    target_link_libraries(playback-song-test PRIVATE ctrmml-cmd-lib)

    add_test(NAME playback_song
      COMMAND playback-song-test
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/song_blob_fm_psg.mml"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/song_blob_pcm/song_blob_pcm.mml"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/channel_macro_repro.mml"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/channel_nested_loop.mml")
    set_tests_properties(playback_song PROPERTIES TIMEOUT 60)

    add_executable(playback-test tests/playback_test.cpp)
    target_include_directories(playback-test PRIVATE ${CTRMML_CMD_INCLUDE_DIRS})
    target_link_libraries(playback-test PRIVATE ctrmml-cmd-lib)

    add_test(NAME playback COMMAND playback-test)
    set_tests_properties(playback PROPERTIES TIMEOUT 20)

    # Replays the scripts of tests/player/parity.mjs.
    add_executable(player-reference tests/player/reference.cpp)
    target_include_directories(player-reference PRIVATE ${CTRMML_CMD_INCLUDE_DIRS})
    target_link_libraries(player-reference PRIVATE ctrmml-cmd-lib)

    add_executable(preview-volume-test tests/preview_volume_test.cpp)
    target_include_directories(preview-volume-test PRIVATE src)
    add_test(NAME preview_volume COMMAND preview-volume-test)
  endif()

  if(APPLE)
    find_library(COREAUDIO_FRAMEWORK CoreAudio)
    find_library(AUDIOUNIT_FRAMEWORK AudioUnit)
    find_library(COREFOUNDATION_FRAMEWORK CoreFoundation)
    target_link_libraries(ctrmml-cmd PRIVATE
      ${COREAUDIO_FRAMEWORK} ${AUDIOUNIT_FRAMEWORK} ${COREFOUNDATION_FRAMEWORK})
  elseif(WIN32)
    target_link_libraries(ctrmml-cmd PRIVATE winmm ole32 dsound uuid)
  endif()
endif()
