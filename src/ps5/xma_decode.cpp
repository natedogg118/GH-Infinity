// The sound of a Guitar Hero III disc decoded (gh3_songs.h) by the FFmpeg inside the SDK. That one decodes single XMA frames,
// as the game's own sound needs it, so the stream is split into its frames here.
#include "gh3_songs.h"

#include <algorithm>
#include <cmath>

extern "C" {
#include <libavcodec/avcodec.h>
}

namespace gh3_songs {

namespace {

constexpr size_t kPacket = 2048, kHead = 4;  // bytes
constexpr size_t kPayload = (kPacket - kHead) * 8;  // bits
constexpr uint32_t kNone = 0x7FFF;
constexpr size_t kDelay = 576;  // samples that the encoder puts before the sound: newer FFmpegs leave them out too

/** The bits of a stream without its packets' heads: frames run on from one packet into the next. */
class Stream {
 public:
  explicit Stream(std::span<const uint8_t> data) {
    for (size_t at = 0; at + kPacket <= data.size(); at += kPacket) {
      first_.push_back((uint32_t(data[at]) << 24 | uint32_t(data[at + 1]) << 16 | uint32_t(data[at + 2]) << 8 | data[at + 3]) >> 11 & kNone);
      bytes_.insert(bytes_.end(), data.begin() + ptrdiff_t(at + kHead), data.begin() + ptrdiff_t(at + kPacket));
    }
    size_ = bytes_.size() * 8;
    bytes_.resize(bytes_.size() + 8);
  }
  size_t Packets() const { return first_.size(); }
  uint32_t First(size_t packet) const { return first_[packet]; }  // where its first own frame begins
  size_t Size() const { return size_; }
  uint32_t Bits(size_t at, int count) const {
    uint32_t v = 0;
    for (int i = 0; i < count; ++i, ++at) v = v << 1 | (bytes_[at / 8] >> (7 - at % 8) & 1);
    return v;
  }
  const uint8_t* Byte(size_t at) const { return bytes_.data() + at / 8; }

 private:
  std::vector<uint8_t> bytes_;
  std::vector<uint32_t> first_;
  size_t size_ = 0;
};

}  // namespace

bool DecodeXma(std::span<const uint8_t> data, int channels, int rate, std::vector<int16_t>& out, std::string& error) {
  const AVCodec* const codec = avcodec_find_decoder(AV_CODEC_ID_XMAFRAMES);
  if (!codec) return error = "no decoder", false;
  struct State {
    AVCodecContext* codec = nullptr;
    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    ~State() { avcodec_free_context(&codec), av_packet_free(&packet), av_frame_free(&frame); }
  } s;
  s.codec = avcodec_alloc_context3(codec);
  if (!s.codec || !s.packet || !s.frame) return error = "no memory", false;
  s.codec->channels = channels;
  s.codec->sample_rate = rate;
  if (avcodec_open2(s.codec, codec, nullptr) < 0) return error = "the decoder does not start", false;

  const Stream in(data);
  int bad = 0, good = 0;
  for (size_t p = 0; p < in.Packets(); ++p) {
    if (in.First(p) >= kPayload) continue;  // all of it belongs to a frame from before
    const size_t end = (p + 1) * kPayload;
    for (size_t at = p * kPayload + in.First(p); at + 15 <= in.Size() && at < end;) {
      const uint32_t bits = in.Bits(at, 15);
      if (bits == kNone || bits < 16 || at + bits > in.Size()) break;
      // A byte with the unused bits before and after the frame, then the frame.
      const size_t before = at % 8, bytes = (before + bits + 7) / 8, after = bytes * 8 - before - bits;
      if (av_new_packet(s.packet, int(bytes + 1)) < 0) return error = "no memory", false;
      s.packet->data[0] = uint8_t(before << 5 | after << 2);
      std::copy_n(in.Byte(at), bytes, s.packet->data + 1);
      const bool ok = avcodec_send_packet(s.codec, s.packet) == 0 && avcodec_receive_frame(s.codec, s.frame) == 0;
      av_packet_unref(s.packet);
      ++(ok ? good : bad);
      if (ok) {
        for (int i = 0; i < s.frame->nb_samples; ++i) {
          for (int c = 0; c < channels; ++c) {
            const float v = reinterpret_cast<const float*>(s.frame->extended_data[c])[i] * 32768.0f;
            out.push_back(int16_t(std::lrintf(std::clamp(v, -32768.0f, 32767.0f))));
          }
        }
        av_frame_unref(s.frame);
      } else {
        out.resize(out.size() + size_t(512) * size_t(channels));  // the time stays right
      }
      const bool more = in.Bits(at + bits - 1, 1);  // another frame begins in this packet
      at += bits;
      if (!more) break;
    }
  }
  if (!good || bad > good / 100) return error = "a damaged sound", false;
  out.erase(out.begin(), out.begin() + ptrdiff_t(std::min(out.size(), kDelay * size_t(channels))));
  return true;
}

}  // namespace gh3_songs
