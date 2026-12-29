# codec-flac

[![Arduino Library](https://img.shields.io/badge/Arduino-Library-blue.svg)](https://www.arduino.cc/reference/en/libraries/)
[![IDF Component](https://img.shields.io/badge/IDF-Component-blue.svg)](https://github.com/pschatzmann/codec-flac)
[![CMake](https://img.shields.io/badge/CMake-Supported-blue.svg)](https://cmake.org/)

FLAC is an Open Source lossless audio codec developed by Josh Coalson from 2001
to 2009. From 2012 to 2021 it was maintained by Erik de Castro Lopo. It continues
to be maintained by various volunteers under the auspices of the Xiph.org Foundation.

## Installation in Arduino

You can download the library as zip and execute -> Sketch -> Include Library -> Add .ZIP library. 
Or you can git clone this project into the Arduino libraries folder with

```
cd  ~/Documents/Arduino/libraries
git clone https://github.com/pschatzmann/codec-flac.git

```
## Documentation

I recommend to use this library together with my [Arduino Audio Tools](https://github.com/pschatzmann/arduino-audio-tools). 
This is just one of many __codecs__ that I have collected so far: Further details can be found in the [Encoding and Decoding Wiki](https://github.com/pschatzmann/arduino-audio-tools/wiki/Encoding-and-Decoding-of-Audio) of the Audio Tools.

## Dependencies

This library requires [codec-ogg](https://github.com/pschatzmann/codec-ogg)


## Updating to a new FLAC release

The files in `src/` are generated from the original [xiph/flac](https://github.com/xiph/flac)
sources, which are included as the git submodule `original/flac`:

```
git submodule update --init
git -C original/flac checkout <tag>      # e.g. 1.5.0
python3 tools/migrate.py                 # regenerates src/, flac_config.h and library.properties
```

## Tests

```
cmake -S tests -B build/tests            # add -DCODEC_OGG_DIR=<local codec-ogg> to avoid the download
cmake --build build/tests
ctest --test-dir build/tests --output-on-failure
```

Add `-DWITH_AUDIO_TOOLS=ON` to also run a round trip through the `FLACEncoder`/`FLACDecoder`
of [arduino-audio-tools](https://github.com/pschatzmann/arduino-audio-tools) on the desktop
(`-DAUDIO_TOOLS_DIR=...` if it is not a sibling folder).
