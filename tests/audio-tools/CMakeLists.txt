# Test of codec-flac together with the FLACEncoder / FLACDecoder of
# arduino-audio-tools running on the desktop with the Arduino emulator.
# Included from tests/CMakeLists.txt when -DWITH_AUDIO_TOOLS=ON.

set(AUDIO_TOOLS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../arduino-audio-tools" CACHE PATH
    "arduino-audio-tools checkout")
set(ARDUINO_EMULATOR_DIR "" CACHE PATH
    "Optional local checkout of Arduino-Emulator (avoids the download)")
if(ARDUINO_EMULATOR_DIR)
  set(FETCHCONTENT_SOURCE_DIR_ARDUINO_EMULATOR "${ARDUINO_EMULATOR_DIR}" CACHE PATH "" FORCE)
endif()
if(NOT EXISTS "${AUDIO_TOOLS_DIR}/CMakeLists.txt")
  message(FATAL_ERROR "arduino-audio-tools not found in ${AUDIO_TOOLS_DIR}: set -DAUDIO_TOOLS_DIR")
endif()

# the emulator does not need Https for this test
set(USE_HTTPS OFF CACHE BOOL "" FORCE)

# provides the targets arduino-audio-tools and arduino_emulator
add_subdirectory(${AUDIO_TOOLS_DIR} ${CMAKE_CURRENT_BINARY_DIR}/arduino-audio-tools)

add_executable(test_audio_tools test_audio_tools.cpp)
target_compile_definitions(test_audio_tools PRIVATE ARDUINO IS_DESKTOP)
target_link_libraries(test_audio_tools PRIVATE arduino_emulator arduino_libflac arduino-audio-tools)

add_test(NAME audio_tools_flac_roundtrip COMMAND test_audio_tools)
add_test(NAME audio_tools_ogg_flac_roundtrip COMMAND test_audio_tools ogg)
set_tests_properties(audio_tools_flac_roundtrip audio_tools_ogg_flac_roundtrip
                     PROPERTIES TIMEOUT 60)
