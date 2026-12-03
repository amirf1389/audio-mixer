// THE TWO WIRE FORMATS OF THE SRT EXTENSION (no SRT here: pure packing, so it is tested on its own).
//
//   AMFB LINK    AmF X1 to AmF X1. One SRT message = a 16-byte header + up to 192 frames of 24-bit PCM, little endian, interleaved.
//                Header: "AMX1", version 1, channels, bits (24), 0, sample rate (u32 LE), frame counter of the first frame (u32 LE).
//                Low delay (4 ms messages), no encoder; nothing else reads it.
//
//   MPEG-TS      what broadcast tools open on an SRT address: an MPEG transport stream with one audio stream as SMPTE 302M
//                (uncompressed PCM in a private PES, registration "BSSD"): 48 kHz only, 2 channels, 16 / 20 / 24 bit.
//                ffmpeg and the programs built on it read and write it. A transport stream that carries AAC, MP2 or AC-3 audio is
//                recognised and NAMED by the demultiplexer (so the page can say what arrived), but not decoded: no codec is built in.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace am::net::ts {

inline std::int32_t toS24(float v) noexcept { const float c = v > 1.f ? 1.f : (v < -1.f ? -1.f : v); return static_cast<std::int32_t>(std::lrintf(c * 8388607.f)); }
inline float fromS24(std::int32_t v) noexcept { return static_cast<float>(v) / 8388608.f; }

// ---------------------------------------------------------------- AMFB LINK
constexpr int kLinkHeader = 16, kLinkMaxFrames = 192, kLinkMaxChannels = 2;
struct LinkInfo { int channels = 0, rate = 0; std::uint32_t firstFrame = 0; int frames = 0; };
// out must hold kLinkHeader + frames * channels * 3 bytes; returns the bytes written
inline std::size_t linkPack(std::uint8_t* out, const float* interleaved, int frames, int channels, int rate, std::uint32_t firstFrame) noexcept {
  std::memcpy(out, "AMX1", 4); out[4] = 1; out[5] = static_cast<std::uint8_t>(channels); out[6] = 24; out[7] = 0;
  const std::uint32_t r = static_cast<std::uint32_t>(rate);
  for (int i = 0; i < 4; ++i) { out[8 + i] = static_cast<std::uint8_t>(r >> (8 * i)); out[12 + i] = static_cast<std::uint8_t>(firstFrame >> (8 * i)); }
  std::uint8_t* o = out + kLinkHeader;
  for (int i = 0; i < frames * channels; ++i) { const std::int32_t s = toS24(interleaved[i]); *o++ = static_cast<std::uint8_t>(s); *o++ = static_cast<std::uint8_t>(s >> 8); *o++ = static_cast<std::uint8_t>(s >> 16); }
  return static_cast<std::size_t>(o - out);
}
// false when the message is not an AMFB LINK message; on true, out holds info.frames * info.channels samples
inline bool linkUnpack(const std::uint8_t* in, std::size_t n, LinkInfo& info, std::vector<float>& out) {
  if (n < static_cast<std::size_t>(kLinkHeader) || std::memcmp(in, "AMX1", 4) != 0 || in[4] != 1 || in[6] != 24) return false;
  info.channels = in[5]; if (info.channels < 1 || info.channels > kLinkMaxChannels) return false;
  info.rate = static_cast<int>(in[8] | (in[9] << 8) | (in[10] << 16) | (static_cast<std::uint32_t>(in[11]) << 24));
  info.firstFrame = in[12] | (in[13] << 8) | (in[14] << 16) | (static_cast<std::uint32_t>(in[15]) << 24);
  if (info.rate < 8000 || info.rate > 192000) return false;
  const std::size_t bytes = n - kLinkHeader; if (bytes % (static_cast<std::size_t>(info.channels) * 3) != 0) return false;
  info.frames = static_cast<int>(bytes / (static_cast<std::size_t>(info.channels) * 3));
  out.resize(static_cast<std::size_t>(info.frames) * static_cast<std::size_t>(info.channels));
  const std::uint8_t* p = in + kLinkHeader;
  for (float& v : out) { std::int32_t s = p[0] | (p[1] << 8) | (p[2] << 16); if (s & 0x800000) s |= ~0xFFFFFF; v = fromS24(s); p += 3; }
  return true;
}

// ---------------------------------------------------------------- SMPTE 302M
inline std::uint8_t rev8(std::uint8_t b) noexcept { b = static_cast<std::uint8_t>((b & 0xF0) >> 4 | (b & 0x0F) << 4); b = static_cast<std::uint8_t>((b & 0xCC) >> 2 | (b & 0x33) << 2); return static_cast<std::uint8_t>((b & 0xAA) >> 1 | (b & 0x55) << 1); }
constexpr int kAes3Header = 4;
// one 302M access unit: stereo, 24 bit. framing: the running AES3 frame index (0..191), kept by the caller between units.
inline void s302Pack(std::vector<std::uint8_t>& out, const float* stereo, int frames, int& framing) {
  const std::size_t body = static_cast<std::size_t>(frames) * 7; out.resize(kAes3Header + body);
  out[0] = static_cast<std::uint8_t>(body >> 8); out[1] = static_cast<std::uint8_t>(body); out[2] = 0 /* 2 channels, channel id 0 */; out[3] = 2 << 4 /* 24 bit */;
  std::uint8_t* o = out.data() + kAes3Header;
  for (int i = 0; i < frames; ++i) {
    const std::uint32_t a = static_cast<std::uint32_t>(toS24(stereo[2 * i])) << 8, b = static_cast<std::uint32_t>(toS24(stereo[2 * i + 1])) << 8;   // left-justified in 32 bits
    const std::uint8_t vucf = framing == 0 ? 0x10 : 0;
    o[0] = rev8(static_cast<std::uint8_t>(a >> 8)); o[1] = rev8(static_cast<std::uint8_t>(a >> 16)); o[2] = rev8(static_cast<std::uint8_t>(a >> 24));
    o[3] = static_cast<std::uint8_t>(rev8(static_cast<std::uint8_t>((b & 0x00000F00u) >> 4)) | vucf);
    o[4] = rev8(static_cast<std::uint8_t>(b >> 12)); o[5] = rev8(static_cast<std::uint8_t>(b >> 20)); o[6] = rev8(static_cast<std::uint8_t>((b & 0xF0000000u) >> 28));
    o += 7; if (++framing >= 192) framing = 0;
  }
}
// decodes one access unit (16 / 20 / 24 bit, the first channel pair of 2 / 4 / 6 / 8) into stereo floats appended to out; false = not 302M
inline bool s302Unpack(const std::uint8_t* in, std::size_t n, std::vector<float>& out, int* bitsOut = nullptr) {
  if (n < static_cast<std::size_t>(kAes3Header)) return false;
  std::size_t body = (static_cast<std::size_t>(in[0]) << 8) | in[1]; const int pairs = 1 + (in[2] >> 6), bits = 16 + 4 * ((in[3] >> 4) & 3);
  if (bits > 24) return false;
  if (body > n - kAes3Header) body = n - kAes3Header;
  if (bitsOut) *bitsOut = bits;
  const std::uint8_t* b = in + kAes3Header; const std::size_t unit = bits == 24 ? 7 : (bits == 20 ? 6 : 5), group = unit * static_cast<std::size_t>(pairs);
  auto f32 = [](std::uint32_t v) { return static_cast<float>(static_cast<std::int32_t>(v)) / 2147483648.f; };
  for (; body >= group; body -= group, b += group) {
    std::uint32_t l, r;
    if (bits == 24) { l = (static_cast<std::uint32_t>(rev8(b[2])) << 24) | (rev8(b[1]) << 16) | (rev8(b[0]) << 8);
      r = (static_cast<std::uint32_t>(rev8(b[6] & 0xF0)) << 28) | (rev8(b[5]) << 20) | (rev8(b[4]) << 12) | (rev8(b[3] & 0x0F) << 4); }
    else if (bits == 20) { l = (static_cast<std::uint32_t>(rev8(b[2] & 0xF0)) << 28) | (rev8(b[1]) << 20) | (rev8(b[0]) << 12);
      r = (static_cast<std::uint32_t>(rev8(b[5] & 0xF0)) << 28) | (rev8(b[4]) << 20) | (rev8(b[3]) << 12); }
    else { l = (static_cast<std::uint32_t>(rev8(b[1])) << 24) | (rev8(b[0]) << 16);
      r = (static_cast<std::uint32_t>(rev8(b[4] & 0xF0)) << 28) | (rev8(b[3]) << 20) | (static_cast<std::uint32_t>(rev8(b[2]) >> 4) << 16); }
    out.push_back(f32(l)); out.push_back(f32(r));
  }
  return true;
}

// ---------------------------------------------------------------- MPEG-TS
constexpr int kTs = 188, kPmtPid = 0x1000, kAudioPid = 0x0100;
inline std::uint32_t crc32Mpeg(const std::uint8_t* p, std::size_t n) noexcept {
  std::uint32_t c = 0xFFFFFFFFu;
  for (std::size_t i = 0; i < n; ++i) { c ^= static_cast<std::uint32_t>(p[i]) << 24; for (int k = 0; k < 8; ++k) c = (c & 0x80000000u) ? (c << 1) ^ 0x04C11DB7u : c << 1; }
  return c;
}
// Writes transport packets (188 bytes each, appended to out) for 302M access units. PAT and PMT are repeated every 100 ms.
class Mux {
 public:
  // pts90k: the presentation time of the unit's first sample on the 90 kHz clock
  void write(std::vector<std::uint8_t>& out, const std::uint8_t* au, std::size_t n, std::uint64_t pts90k) {
    if (first_ || pts90k - lastPsi_ >= 9000) { psi(out); lastPsi_ = pts90k; first_ = false; }
    std::vector<std::uint8_t> pes; pes.reserve(n + 14);
    const std::size_t len = n + 8;   // after the length field: 3 header bytes + 5 PTS bytes + data
    const std::uint8_t h[9] = {0, 0, 1, 0xBD, static_cast<std::uint8_t>(len >> 8), static_cast<std::uint8_t>(len), 0x84 /* data alignment */, 0x80 /* PTS */, 5};
    pes.insert(pes.end(), h, h + 9);
    const std::uint64_t p = pts90k & 0x1FFFFFFFFull;
    pes.push_back(static_cast<std::uint8_t>(0x21 | ((p >> 29) & 0x0E))); pes.push_back(static_cast<std::uint8_t>(p >> 22)); pes.push_back(static_cast<std::uint8_t>(0x01 | ((p >> 14) & 0xFE)));
    pes.push_back(static_cast<std::uint8_t>(p >> 7)); pes.push_back(static_cast<std::uint8_t>(0x01 | ((p << 1) & 0xFE)));
    pes.insert(pes.end(), au, au + n);
    std::size_t at = 0; bool start = true;
    while (at < pes.size()) {
      std::uint8_t pk[kTs]; std::size_t hdr = 4; const std::size_t left = pes.size() - at;
      pk[0] = 0x47; pk[1] = static_cast<std::uint8_t>((start ? 0x40 : 0) | (kAudioPid >> 8)); pk[2] = kAudioPid & 0xFF;
      std::size_t af = 0;                                   // adaptation field bytes (including its length byte)
      if (start) af = 8;                                    // PCR on the first packet of every unit
      if (left < kTs - 4 - af) af = kTs - 4 - left;         // stuffing so that the payload ends the packet
      pk[3] = static_cast<std::uint8_t>((af ? 0x30 : 0x10) | (cc_ & 0x0F)); cc_ = static_cast<std::uint8_t>(cc_ + 1);
      if (af) {
        pk[4] = static_cast<std::uint8_t>(af - 1);
        if (af > 1) { pk[5] = start ? 0x10 : 0x00; std::size_t w = 6;
          if (start) { const std::uint64_t pcr = pts90k >= kPcrLead ? pts90k - kPcrLead : 0;   // the clock runs a little ahead of the audio it stamps
            pk[6] = static_cast<std::uint8_t>(pcr >> 25); pk[7] = static_cast<std::uint8_t>(pcr >> 17); pk[8] = static_cast<std::uint8_t>(pcr >> 9); pk[9] = static_cast<std::uint8_t>(pcr >> 1);
            pk[10] = static_cast<std::uint8_t>(((pcr & 1) << 7) | 0x7E); pk[11] = 0; w = 12; }
          for (; w < 4 + af; ++w) pk[w] = 0xFF; }
        hdr += af;
      }
      const std::size_t take = std::min(left, static_cast<std::size_t>(kTs) - hdr);
      std::memcpy(pk + hdr, pes.data() + at, take); at += take; start = false;
      out.insert(out.end(), pk, pk + kTs);
    }
  }
 private:
  static constexpr std::uint64_t kPcrLead = 9000;   // 100 ms
  void section(std::vector<std::uint8_t>& out, int pid, std::uint8_t& cc, const std::uint8_t* sec, std::size_t n) {
    std::uint8_t pk[kTs]; std::memset(pk, 0xFF, sizeof pk);
    pk[0] = 0x47; pk[1] = static_cast<std::uint8_t>(0x40 | (pid >> 8)); pk[2] = static_cast<std::uint8_t>(pid); pk[3] = static_cast<std::uint8_t>(0x10 | (cc & 0x0F)); cc = static_cast<std::uint8_t>(cc + 1);
    pk[4] = 0; std::memcpy(pk + 5, sec, n); out.insert(out.end(), pk, pk + kTs);
  }
  void psi(std::vector<std::uint8_t>& out) {
    std::uint8_t pat[16] = {0x00, 0xB0, 0x0D, 0x00, 0x01, 0xC1, 0x00, 0x00, 0x00, 0x01, static_cast<std::uint8_t>(0xE0 | (kPmtPid >> 8)), kPmtPid & 0xFF};
    std::uint32_t c = crc32Mpeg(pat, 12); pat[12] = static_cast<std::uint8_t>(c >> 24); pat[13] = static_cast<std::uint8_t>(c >> 16); pat[14] = static_cast<std::uint8_t>(c >> 8); pat[15] = static_cast<std::uint8_t>(c);
    section(out, 0, ccPat_, pat, 16);
    // PMT: PCR on the audio PID; one stream, type 0x06 (private PES) with the registration descriptor "BSSD" = SMPTE 302M
    std::uint8_t pmt[27] = {0x02, 0xB0, 0x18, 0x00, 0x01, 0xC1, 0x00, 0x00, static_cast<std::uint8_t>(0xE0 | (kAudioPid >> 8)), kAudioPid & 0xFF, 0xF0, 0x00,
                            0x06, static_cast<std::uint8_t>(0xE0 | (kAudioPid >> 8)), kAudioPid & 0xFF, 0xF0, 0x06, 0x05, 0x04, 'B', 'S', 'S', 'D'};
    c = crc32Mpeg(pmt, 23); pmt[23] = static_cast<std::uint8_t>(c >> 24); pmt[24] = static_cast<std::uint8_t>(c >> 16); pmt[25] = static_cast<std::uint8_t>(c >> 8); pmt[26] = static_cast<std::uint8_t>(c);
    section(out, kPmtPid, ccPmt_, pmt, 27);
  }
  std::uint8_t cc_ = 0, ccPat_ = 0, ccPmt_ = 0; std::uint64_t lastPsi_ = 0; bool first_ = true;
};

// Reads transport packets and hands back the 302M audio as stereo floats. Any bytes may be fed (it looks for the 0x47 sync itself).
class Demux {
 public:
  // appends decoded stereo samples to out
  void feed(const std::uint8_t* p, std::size_t n, std::vector<float>& out) {
    buf_.insert(buf_.end(), p, p + n);
    std::size_t at = 0;
    while (buf_.size() - at >= static_cast<std::size_t>(kTs)) {
      if (buf_[at] != 0x47) { ++at; continue; }
      packet(buf_.data() + at, out); at += kTs;
    }
    buf_.erase(buf_.begin(), buf_.begin() + static_cast<std::ptrdiff_t>(at));
  }
  bool hasAudio() const { return audioPid_ >= 0; }
  int bits() const { return bits_; }
  // what the stream carries when it is NOT 302M ("AAC", "MPEG audio", "AC-3", "video only" ...); "" while unknown or when 302M was found
  const std::string& other() const { return other_; }
 private:
  void packet(const std::uint8_t* pk, std::vector<float>& out) {
    const int pid = ((pk[1] & 0x1F) << 8) | pk[2]; const bool start = (pk[1] & 0x40) != 0; const int afc = (pk[3] >> 4) & 3;
    std::size_t off = 4; if (afc & 2) off += 1 + pk[4]; if (!(afc & 1) || off >= static_cast<std::size_t>(kTs)) return;
    const std::uint8_t* pl = pk + off; const std::size_t n = kTs - off;
    if (pid == 0 && start) { const std::size_t s = 1 + pl[0]; if (s + 12 <= n && pl[s] == 0x00) {   // PAT: the first programme's PMT
        const std::size_t len = ((pl[s + 1] & 0x0F) << 8) | pl[s + 2];
        for (std::size_t i = s + 8; i + 4 <= s + 3 + len - 4 && i + 4 <= n; i += 4) { const int prog = (pl[i] << 8) | pl[i + 1]; if (prog != 0) { pmtPid_ = ((pl[i + 2] & 0x1F) << 8) | pl[i + 3]; break; } } }
      return; }
    if (pid == pmtPid_ && start) { pmt(pl, n); return; }
    if (pid != audioPid_) return;
    if (start) { flush(out); pes_.clear(); open_ = true; }
    if (open_) pes_.insert(pes_.end(), pl, pl + n);
    // a unit whose length is known is complete as soon as its bytes are in: do not wait for the next one (that would add its length as delay)
    if (open_ && pes_.size() >= 6) { const std::size_t len = (static_cast<std::size_t>(pes_[4]) << 8) | pes_[5]; if (len && pes_.size() >= 6 + len) { flush(out); pes_.clear(); open_ = false; } }
  }
  void pmt(const std::uint8_t* pl, std::size_t n) {
    const std::size_t s = 1 + pl[0]; if (s + 12 > n || pl[s] != 0x02) return;
    const std::size_t len = ((pl[s + 1] & 0x0F) << 8) | pl[s + 2], end = std::min(n, s + 3 + len - 4);
    std::size_t i = s + 12 + (((pl[s + 10] & 0x0F) << 8) | pl[s + 11]); int found = -1; std::string other;
    while (i + 5 <= end) {
      const int type = pl[i], pid = ((pl[i + 1] & 0x1F) << 8) | pl[i + 2]; const std::size_t es = ((pl[i + 3] & 0x0F) << 8) | pl[i + 4]; bool bssd = false;
      for (std::size_t d = i + 5; d + 2 <= std::min(end, i + 5 + es);) { const std::size_t dl = pl[d + 1]; if (pl[d] == 0x05 && dl >= 4 && d + 6 <= end && std::memcmp(pl + d + 2, "BSSD", 4) == 0) bssd = true; d += 2 + dl; }
      if (type == 0x06 && bssd) { found = pid; break; }
      const char* name = type == 0x0F || type == 0x11 ? "AAC" : (type == 0x03 || type == 0x04 ? "MPEG audio (MP2 / MP3)" : (type == 0x81 || type == 0x87 ? "AC-3" : (type == 0x06 ? "private data" : nullptr)));
      if (name && other.empty()) other = name; else if (!name && other.empty() && (type == 0x1B || type == 0x24 || type == 0x02)) other = "video only";
      i += 5 + es;
    }
    if (found >= 0) { audioPid_ = found; other_.clear(); } else { audioPid_ = -1; other_ = other.empty() ? "no audio stream" : other; }
  }
  void flush(std::vector<float>& out) {
    if (pes_.size() < 9 || pes_[0] != 0 || pes_[1] != 0 || pes_[2] != 1) return;
    const std::size_t hdr = 9 + pes_[8]; if (hdr >= pes_.size()) return;
    s302Unpack(pes_.data() + hdr, pes_.size() - hdr, out, &bits_);
  }
  std::vector<std::uint8_t> buf_, pes_; int pmtPid_ = -1, audioPid_ = -1, bits_ = 0; bool open_ = false; std::string other_;
};

}  // namespace am::net::ts
