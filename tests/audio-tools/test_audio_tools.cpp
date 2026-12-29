/**
 * Round trip test with the codecs of arduino-audio-tools:
 *   sine -> FLACEncoder -> bytes -> FLACDecoder -> PCM, which must be identical
 * Runs on the desktop with the Arduino emulator. Pass "ogg" to test Ogg FLAC.
 */
#include <cstdlib>
#include <cstring>
#include <vector>

#include "AudioTools.h"
#include "AudioTools/AudioCodecs/CodecFLAC.h"

namespace {

// collects everything which is written
class ByteSink : public Print {
 public:
  size_t write(uint8_t b) override {
    data.push_back(b);
    return 1;
  }
  size_t write(const uint8_t* buf, size_t len) override {
    data.insert(data.end(), buf, buf + len);
    return len;
  }
  std::vector<uint8_t> data;
};

bool failed(const char* what) {
  fprintf(stderr, "FAILED: %s\n", what);
  return false;
}

bool run(bool ogg) {
  AudioInfo info(44100, 2, 16);
  const int frames = 20000;

  // generate the test signal
  std::vector<int16_t> pcm(frames * info.channels);
  for (int i = 0; i < frames; i++) {
    pcm[2 * i] = (int16_t)(20000 * sin(2.0 * M_PI * 440.0 * i / info.sample_rate));
    pcm[2 * i + 1] = (int16_t)(15000 * sin(2.0 * M_PI * 660.0 * i / info.sample_rate));
  }

  // encode
  ByteSink encoded;
  FLACEncoder encoder(ogg);
  encoder.setOutput(encoded);
  encoder.setAudioInfo(info);
  if (!encoder.begin()) return failed("encoder.begin");
  size_t bytes = pcm.size() * sizeof(int16_t);
  if (encoder.write((const uint8_t*)pcm.data(), bytes) != bytes)
    return failed("encoder.write");
  encoder.end();
  printf("%s: %zu pcm bytes -> %zu encoded bytes\n", ogg ? "ogg" : "flac", bytes,
         encoded.data.size());
  if (encoded.data.size() < 4 || encoded.data.size() >= bytes)
    return failed("encoded size");
  if (memcmp(encoded.data.data(), ogg ? "OggS" : "fLaC", 4) != 0)
    return failed("stream signature");

  if (const char* dump = getenv("FLAC_TEST_DUMP")) {
    FILE* f = fopen(dump, ogg ? "wb" : "wb");
    if (f) { fwrite(encoded.data.data(), 1, encoded.data.size(), f); fclose(f); }
  }

  // decode
  MemoryStream in(encoded.data.data(), encoded.data.size());
  ByteSink decoded;
  FLACDecoder decoder(ogg);
  decoder.setTimeout(100);  // all data is in memory: end of input is final
  decoder.setInput(in);
  decoder.setOutput(decoded);
  if (!decoder.begin()) return failed("decoder.begin");
  decoder.copyAll();
  AudioInfo out = decoder.audioInfo();
  decoder.end();  // must not hang at the end of the stream
  if (out.sample_rate != info.sample_rate || out.channels != info.channels)
    return failed("decoded audio info");
  if (decoded.data.size() != bytes) {
    fprintf(stderr, "decoded %zu bytes, expected %zu\n", decoded.data.size(), bytes);
    return failed("decoded size");
  }
  if (memcmp(decoded.data.data(), pcm.data(), bytes) != 0)
    return failed("decoded data differs from the input");
  return true;
}

}  // namespace

static bool test_ogg = false;

void setup() {
  AudioToolsLogger.begin(Serial, AudioToolsLogLevel::Warning);
  bool ok = run(test_ogg);
  printf("%s\n", ok ? "OK" : "FAILED");
  exit(ok ? 0 : 1);
}

void loop() {}

// the emulator provides main() which calls setup()/loop(): get the arguments
// from /proc so that we can select Ogg
__attribute__((constructor)) static void parseArgs() {
  FILE* f = fopen("/proc/self/cmdline", "r");
  if (!f) return;
  char buf[1024];
  size_t n = fread(buf, 1, sizeof(buf) - 1, f);
  fclose(f);
  buf[n] = 0;
  for (size_t i = 0; i < n; i += strlen(buf + i) + 1)
    if (strcmp(buf + i, "ogg") == 0) test_ogg = true;
}
