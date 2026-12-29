cmake_minimum_required(VERSION 3.16)
project(codec_flac_tests C CXX)

# Build & run:
#   cmake -S tests -B build/tests && cmake --build build/tests && ctest --test-dir build/tests --output-on-failure
#
# The library needs codec-ogg. By default it is fetched from GitHub; to use a
# local checkout pass  -DCODEC_OGG_DIR=/path/to/codec-ogg
set(CODEC_OGG_DIR "" CACHE PATH "Optional local checkout of codec-ogg (avoids the download)")
if(CODEC_OGG_DIR)
  set(FETCHCONTENT_SOURCE_DIR_CODEC-OGG "${CODEC_OGG_DIR}" CACHE PATH "" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# the library under test
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/.. ${CMAKE_CURRENT_BINARY_DIR}/codec-flac)

# the version the sources are expected to have: the one of the original submodule
set(ORIGINAL_CMAKE "${CMAKE_CURRENT_SOURCE_DIR}/../original/flac/CMakeLists.txt")
set(EXPECTED_VERSION "")
if(EXISTS "${ORIGINAL_CMAKE}")
  file(READ "${ORIGINAL_CMAKE}" _txt)
  if(_txt MATCHES "project\\(FLAC VERSION ([0-9.]+)")
    set(EXPECTED_VERSION "${CMAKE_MATCH_1}")
  endif()
endif()

enable_testing()

add_executable(test_flac test_flac.cpp)
target_link_libraries(test_flac PRIVATE arduino_libflac)
target_compile_definitions(test_flac PRIVATE EXPECTED_VERSION="${EXPECTED_VERSION}")

foreach(t version roundtrip_16bit_stereo roundtrip_24bit_mono roundtrip_8bit_mono
          roundtrip_ogg compression_levels md5_mismatch metadata_vorbis_comment
          metadata_seektable)
  add_test(NAME ${t} COMMAND test_flac ${t})
endforeach()

# Optional: round trip with the FLAC codec of arduino-audio-tools (desktop build
# with the Arduino emulator). Needs the arduino-audio-tools checkout, see
# tests/audio-tools/CMakeLists.txt:
#   cmake -S tests -B build/tests -DWITH_AUDIO_TOOLS=ON [-DAUDIO_TOOLS_DIR=..] [-DARDUINO_EMULATOR_DIR=..]
option(WITH_AUDIO_TOOLS "Also build the arduino-audio-tools codec test" OFF)
if(WITH_AUDIO_TOOLS)
  add_subdirectory(audio-tools)
endif()
