// Tests for the Arduino codec-flac library: run as  test_flac <test name>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "flac.h"

#define CHECK(cond)                                                       \
  do {                                                                    \
    if (!(cond)) {                                                        \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, \
                   #cond);                                                \
      return 1;                                                           \
    }                                                                     \
  } while (0)

namespace {

// ---- helpers -------------------------------------------------------------

// interleaved test signal: different sine per channel plus a bit of noise
std::vector<FLAC__int32> makeSignal(unsigned channels, unsigned bps,
                                    size_t frames) {
  std::vector<FLAC__int32> pcm(frames * channels);
  const double amp = std::ldexp(1.0, bps - 1) * 0.8;
  unsigned seed = 12345;
  for (size_t i = 0; i < frames; i++) {
    for (unsigned c = 0; c < channels; c++) {
      seed = seed * 1103515245u + 12345u;
      double noise = ((seed >> 16) & 0xff) / 255.0 - 0.5;
      double v = std::sin(2.0 * M_PI * (440.0 + 110.0 * c) * i / 44100.0);
      pcm[i * channels + c] =
          (FLAC__int32)std::lround(amp * v + noise * amp * 0.01);
    }
  }
  return pcm;
}

// in-memory output with a write position, so that the encoder can seek back
// and rewrite STREAMINFO (with the MD5 signature) when finishing
struct Sink {
  std::vector<FLAC__byte> data;
  size_t pos = 0;
};

FLAC__StreamEncoderWriteStatus writeCb(const FLAC__StreamEncoder*,
                                       const FLAC__byte buf[], size_t bytes,
                                       unsigned, unsigned, void* client) {
  auto* s = static_cast<Sink*>(client);
  if (s->data.size() < s->pos + bytes) s->data.resize(s->pos + bytes);
  std::memcpy(s->data.data() + s->pos, buf, bytes);
  s->pos += bytes;
  return FLAC__STREAM_ENCODER_WRITE_STATUS_OK;
}
FLAC__StreamEncoderSeekStatus seekCb(const FLAC__StreamEncoder*,
                                     FLAC__uint64 offset, void* client) {
  auto* s = static_cast<Sink*>(client);
  if (offset > s->data.size()) return FLAC__STREAM_ENCODER_SEEK_STATUS_ERROR;
  s->pos = offset;
  return FLAC__STREAM_ENCODER_SEEK_STATUS_OK;
}
// the Ogg encoder reads back the first page when it updates STREAMINFO
FLAC__StreamEncoderReadStatus readBackCb(const FLAC__StreamEncoder*,
                                         FLAC__byte buf[], size_t* bytes,
                                         void* client) {
  auto* s = static_cast<Sink*>(client);
  size_t left = s->data.size() > s->pos ? s->data.size() - s->pos : 0;
  size_t n = *bytes < left ? *bytes : left;
  std::memcpy(buf, s->data.data() + s->pos, n);
  s->pos += n;
  *bytes = n;
  return n ? FLAC__STREAM_ENCODER_READ_STATUS_CONTINUE
           : FLAC__STREAM_ENCODER_READ_STATUS_END_OF_STREAM;
}
FLAC__StreamEncoderTellStatus tellCb(const FLAC__StreamEncoder*,
                                     FLAC__uint64* offset, void* client) {
  *offset = static_cast<Sink*>(client)->pos;
  return FLAC__STREAM_ENCODER_TELL_STATUS_OK;
}

struct Source {
  const std::vector<FLAC__byte>* data;
  size_t pos = 0;
  std::vector<FLAC__int32> pcm;
  unsigned channels = 0, bps = 0, rate = 0;
  FLAC__uint64 total = 0;
  bool md5Error = false, error = false;
};

FLAC__StreamDecoderReadStatus readCb(const FLAC__StreamDecoder*,
                                     FLAC__byte buf[], size_t* bytes,
                                     void* client) {
  auto* s = static_cast<Source*>(client);
  size_t left = s->data->size() - s->pos;
  if (left == 0) {
    *bytes = 0;
    return FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM;
  }
  size_t n = *bytes < left ? *bytes : left;
  std::memcpy(buf, s->data->data() + s->pos, n);
  s->pos += n;
  *bytes = n;
  return FLAC__STREAM_DECODER_READ_STATUS_CONTINUE;
}
FLAC__StreamDecoderWriteStatus decWriteCb(const FLAC__StreamDecoder*,
                                          const FLAC__Frame* frame,
                                          const FLAC__int32* const buffer[],
                                          void* client) {
  auto* s = static_cast<Source*>(client);
  for (unsigned i = 0; i < frame->header.blocksize; i++)
    for (unsigned c = 0; c < frame->header.channels; c++)
      s->pcm.push_back(buffer[c][i]);
  return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}
void metaCb(const FLAC__StreamDecoder*, const FLAC__StreamMetadata* m,
            void* client) {
  auto* s = static_cast<Source*>(client);
  if (m->type == FLAC__METADATA_TYPE_STREAMINFO) {
    s->channels = m->data.stream_info.channels;
    s->bps = m->data.stream_info.bits_per_sample;
    s->rate = m->data.stream_info.sample_rate;
    s->total = m->data.stream_info.total_samples;
  }
}
void errCb(const FLAC__StreamDecoder*, FLAC__StreamDecoderErrorStatus,
           void* client) {
  static_cast<Source*>(client)->error = true;
}

bool encode(const std::vector<FLAC__int32>& pcm, unsigned channels,
            unsigned bps, unsigned level, bool ogg, Sink& out) {
  FLAC__StreamEncoder* enc = FLAC__stream_encoder_new();
  if (!enc) return false;
  bool ok = FLAC__stream_encoder_set_verify(enc, true) &&
            FLAC__stream_encoder_set_compression_level(enc, level) &&
            FLAC__stream_encoder_set_channels(enc, channels) &&
            FLAC__stream_encoder_set_bits_per_sample(enc, bps) &&
            FLAC__stream_encoder_set_sample_rate(enc, 44100) &&
            FLAC__stream_encoder_set_total_samples_estimate(
                enc, pcm.size() / channels);
  if (ok) {
    FLAC__StreamEncoderInitStatus st =
        ogg ? FLAC__stream_encoder_init_ogg_stream(enc, readBackCb, writeCb,
                                                   seekCb, tellCb, nullptr,
                                                   &out)
            : FLAC__stream_encoder_init_stream(enc, writeCb, seekCb, tellCb,
                                               nullptr, &out);
    ok = st == FLAC__STREAM_ENCODER_INIT_STATUS_OK;
    if (!ok) std::fprintf(stderr, "encoder init: %s\n",
                          FLAC__StreamEncoderInitStatusString[st]);
  }
  if (ok)
    ok = FLAC__stream_encoder_process_interleaved(enc, pcm.data(),
                                                  pcm.size() / channels);
  if (ok) ok = FLAC__stream_encoder_finish(enc);
  if (!ok)
    std::fprintf(stderr, "encoder state: %s\n",
                 FLAC__StreamEncoderStateString[FLAC__stream_encoder_get_state(
                     enc)]);
  FLAC__stream_encoder_delete(enc);
  return ok;
}

bool decode(const std::vector<FLAC__byte>& data, bool ogg, Source& src) {
  src.data = &data;
  FLAC__StreamDecoder* dec = FLAC__stream_decoder_new();
  if (!dec) return false;
  FLAC__stream_decoder_set_md5_checking(dec, true);
  FLAC__StreamDecoderInitStatus st =
      ogg ? FLAC__stream_decoder_init_ogg_stream(dec, readCb, nullptr, nullptr,
                                                 nullptr, nullptr, decWriteCb,
                                                 metaCb, errCb, &src)
          : FLAC__stream_decoder_init_stream(dec, readCb, nullptr, nullptr,
                                             nullptr, nullptr, decWriteCb,
                                             metaCb, errCb, &src);
  bool ok = st == FLAC__STREAM_DECODER_INIT_STATUS_OK;
  if (ok) ok = FLAC__stream_decoder_process_until_end_of_stream(dec);
  // finish() returns false if the MD5 signature did not match
  bool md5ok = FLAC__stream_decoder_finish(dec);
  src.md5Error = !md5ok;
  FLAC__stream_decoder_delete(dec);
  return ok;
}

int roundtrip(unsigned channels, unsigned bps, unsigned level, bool ogg,
              size_t frames = 20000) {
  auto pcm = makeSignal(channels, bps, frames);
  Sink sink;
  CHECK(encode(pcm, channels, bps, level, ogg, sink));
  CHECK(sink.data.size() > 4);
  if (ogg)
    CHECK(std::memcmp(sink.data.data(), "OggS", 4) == 0);
  else
    CHECK(std::memcmp(sink.data.data(), "fLaC", 4) == 0);
  // lossless codec must compress the (mostly tonal) signal
  CHECK(sink.data.size() < pcm.size() * ((bps + 7) / 8));
  Source src;
  CHECK(decode(sink.data, ogg, src));
  CHECK(!src.error);
  CHECK(!src.md5Error);
  CHECK(src.channels == channels);
  CHECK(src.bps == bps);
  CHECK(src.rate == 44100);
  CHECK(src.pcm == pcm);
  return 0;
}

// ---- tests ---------------------------------------------------------------

int testVersion() {
  std::printf("FLAC__VERSION_STRING = %s\n", FLAC__VERSION_STRING);
  std::printf("FLAC__VENDOR_STRING  = %s\n", FLAC__VENDOR_STRING);
  CHECK(FLAC__VERSION_STRING != nullptr && *FLAC__VERSION_STRING);
  if (std::strlen(EXPECTED_VERSION) > 0)
    CHECK(std::strcmp(FLAC__VERSION_STRING, EXPECTED_VERSION) == 0);
  return 0;
}

int testMd5Mismatch() {
  auto pcm = makeSignal(2, 16, 20000);
  Sink sink;
  CHECK(encode(pcm, 2, 16, 5, false, sink));
  // corrupt the stored MD5 signature in STREAMINFO: "fLaC" + 4 byte block
  // header + 34 byte STREAMINFO of which the last 16 bytes are the MD5
  CHECK(sink.data.size() > 42);
  sink.data[4 + 4 + 18] ^= 0xff;
  Source src;
  decode(sink.data, false, src);
  CHECK(src.md5Error);
  return 0;
}

int testCompressionLevels() {
  size_t prev = 0;
  for (unsigned level = 0; level <= 8; level++) {
    auto pcm = makeSignal(2, 16, 20000);
    Sink sink;
    CHECK(encode(pcm, 2, 16, level, false, sink));
    Source src;
    CHECK(decode(sink.data, false, src));
    CHECK(!src.md5Error && src.pcm == pcm);
    if (level == 8) CHECK(sink.data.size() <= prev);  // 8 never worse than 0
    if (level == 0) prev = sink.data.size();
  }
  return 0;
}

int testVorbisComment() {
  FLAC__StreamMetadata* m =
      FLAC__metadata_object_new(FLAC__METADATA_TYPE_VORBIS_COMMENT);
  CHECK(m);
  FLAC__StreamMetadata_VorbisComment_Entry e;
  CHECK(FLAC__metadata_object_vorbiscomment_entry_from_name_value_pair(
      &e, "ARTIST", "Test Artist"));
  CHECK(FLAC__metadata_object_vorbiscomment_append_comment(m, e, false));
  CHECK(m->data.vorbis_comment.num_comments == 1);
  char *name = nullptr, *value = nullptr;
  CHECK(FLAC__metadata_object_vorbiscomment_entry_to_name_value_pair(
      m->data.vorbis_comment.comments[0], &name, &value));
  CHECK(std::strcmp(name, "ARTIST") == 0);
  CHECK(std::strcmp(value, "Test Artist") == 0);
  std::free(name);
  std::free(value);
  FLAC__metadata_object_delete(m);
  return 0;
}

int testSeektable() {
  FLAC__StreamMetadata* m = FLAC__metadata_object_new(FLAC__METADATA_TYPE_SEEKTABLE);
  CHECK(m);
  CHECK(FLAC__metadata_object_seektable_template_append_spaced_points(
      m, 10, 100000));
  CHECK(m->data.seek_table.num_points == 10);
  CHECK(FLAC__metadata_object_seektable_is_legal(m));
  FLAC__StreamMetadata* c = FLAC__metadata_object_clone(m);
  CHECK(c && FLAC__metadata_object_is_equal(m, c));
  FLAC__metadata_object_delete(c);
  FLAC__metadata_object_delete(m);
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  const std::map<std::string, std::function<int()>> tests = {
      {"version", testVersion},
      {"roundtrip_16bit_stereo", [] { return roundtrip(2, 16, 5, false); }},
      {"roundtrip_24bit_mono", [] { return roundtrip(1, 24, 5, false); }},
      {"roundtrip_8bit_mono", [] { return roundtrip(1, 8, 5, false); }},
      {"roundtrip_ogg", [] { return roundtrip(2, 16, 5, true); }},
      {"compression_levels", testCompressionLevels},
      {"md5_mismatch", testMd5Mismatch},
      {"metadata_vorbis_comment", testVorbisComment},
      {"metadata_seektable", testSeektable},
  };
  if (argc != 2 || !tests.count(argv[1])) {
    std::fprintf(stderr, "usage: %s <test>\n", argv[0]);
    return 2;
  }
  int rc = tests.at(argv[1])();
  std::printf("%s: %s\n", argv[1], rc == 0 ? "OK" : "FAILED");
  return rc;
}
