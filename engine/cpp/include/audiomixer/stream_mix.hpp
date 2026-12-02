// STREAM MIX TOOLS (1.28): the MIX-MINUS MATRIX, the DUAL-STREAM send rules and the BROADCAST DELAY.
//
//   am::smix::MixMinus      N sources (up to kMax) -> N outputs; output i = (sum of every source x its gain) - source i x its gain: each
//                           caller hears everyone but themselves (no echo of their own voice). O(N) per sample, not O(N^2): one sum, then
//                           one subtraction per output. SIMD-accelerated: plain contiguous float loops with restrict pointers that the
//                           compiler vectorises (SSE2 / AVX2 on x86-64, NEON on ARM64); no GPU, no intrinsics to keep in step.
//   am::smix::DualRules     the two independent master mixes, STREAM (what the audience hears) and MONITOR (what you hear): every strip has
//                           its own send level to each. Flags on a strip change what reaches STREAM: VOICE CHAT with ISOLATION on goes to
//                           MONITOR only (game and voice-chat isolation), MEDIA / MUSIC with STREAM SAFE on is muted on STREAM only (the
//                           "copyright mute": no fingerprinting, no service; you mark the strips that carry music you may not broadcast).
//   am::smix::AirDelay      BROADCAST DELAY 1 .. 5 s on a stereo feed, so a mute can land before it is on air. BLEEP / DUMP mark a stretch of
//                           what is still in the delay (back up to the delay time, and ahead) to be replaced by a 1 kHz tone (-20 dBFS) or
//                           silence as it leaves. A KeywordDetector (pluggable interface) may call bleep() with its own timing; none ships
//                           in this release (no licence-clean small model was available): the hotkey / button is the detector.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#if defined(__GNUC__) || defined(__clang__)
#define AM_RESTRICT __restrict__
#elif defined(_MSC_VER)
#define AM_RESTRICT __restrict
#else
#define AM_RESTRICT
#endif

namespace am::smix {

class MixMinus {
 public:
  static constexpr int kMax = 16;
  void prepare(std::size_t maxFrames) { sum_.assign(maxFrames, 0.f); }
  std::size_t capacity() const { return sum_.size(); }
  // in[j] (nullptr = silent), gain[j] linear; out[i] (nullptr = not wanted). frames <= capacity()
  void process(const float* const* in, const float* gain, int n, float* const* out, std::size_t frames) noexcept {
    n = std::clamp(n, 0, kMax); frames = std::min(frames, sum_.size());
    float* AM_RESTRICT s = sum_.data();
    for (std::size_t i = 0; i < frames; ++i) s[i] = 0.f;
    for (int j = 0; j < n; ++j) { const float g = gain[j]; const float* AM_RESTRICT x = in[j]; if (!x || g == 0.f) continue; for (std::size_t i = 0; i < frames; ++i) s[i] += g * x[i]; }
    for (int j = 0; j < n; ++j) {
      float* AM_RESTRICT o = out[j]; if (!o) continue; const float g = gain[j]; const float* AM_RESTRICT x = in[j];
      if (!x || g == 0.f) { for (std::size_t i = 0; i < frames; ++i) o[i] = s[i]; continue; }
      for (std::size_t i = 0; i < frames; ++i) o[i] = s[i] - g * x[i];
    }
  }
 private:
  std::vector<float> sum_;
};

struct DualStrip { double streamDb = 0, monitorDb = 0; bool voiceChat = false, media = false; };
struct DualState { bool isolateChat = false, streamSafe = false; };
constexpr double kOffDb = -120;   // a send at or below -60 dB is off in the mixer
// the send levels that go to the mixer for one strip
inline void dualSends(const DualStrip& s, const DualState& st, double& streamDb, double& monitorDb) {
  streamDb = s.streamDb; monitorDb = s.monitorDb;
  if (s.voiceChat && st.isolateChat) streamDb = kOffDb;   // voice chat: MONITOR only
  if (s.media && st.streamSafe) streamDb = kOffDb;        // copyright mute: off the STREAM, still in your ears
}

// the interface a local keyword spotter implements; feed() runs on the audio thread (no allocation), poll() on the control thread
struct KeywordDetector {
  virtual ~KeywordDetector() = default;
  virtual const char* name() const = 0;
  virtual void feed(const float* mono, std::size_t n, double fs) = 0;
  // a word found: how far back it started and how long it lasts (seconds, relative to the newest sample fed); false when nothing new
  virtual bool poll(double& backSec, double& lenSec) = 0;
};

class AirDelay {
 public:
  static constexpr double kMinSec = 1, kMaxSec = 5;
  static constexpr int kMarks = 16;
  void prepare(double fs) { fs_ = fs > 0 ? fs : 48000; const std::size_t len = static_cast<std::size_t>(kMaxSec * fs_) + 8; buf_[0].assign(len, 0.f); buf_[1].assign(len, 0.f); w_ = 0; written_ = 0; nMarks_ = 0; setDelaySec(delaySec_); }
  // the delay; a change takes effect at the next block and empties the line (what was waiting is not aired twice or skipped)
  void setDelaySec(double s) { s = std::clamp(s, kMinSec, kMaxSec); delaySec_ = s; wantD_.store(static_cast<long>(s * fs_ + 0.5)); }
  double delaySec() const { return delaySec_; }
  void setTone(bool on) { tone_.store(on); }   // true: 1 kHz bleep tone; false: silence
  // control thread: replace [now - backSec, now + aheadSec) (in input time) with the bleep. Only what has not left yet is changed; returns
  // the seconds that will really be covered (0 when everything asked for is already on air)
  double bleep(double backSec, double aheadSec) {
    backSec = std::max(0.0, backSec); aheadSec = std::max(0.0, aheadSec);
    const double back = std::min(backSec, delaySec_);   // older than the delay has aired already
    const unsigned w = reqW_.load(); if (w - reqR_.load() >= kMarks) return 0;
    req_[w % kMarks] = {back, aheadSec}; reqW_.store(w + 1, std::memory_order_release);
    return back + aheadSec;
  }
  double dump() { return bleep(delaySec_, 0); }   // everything still in the delay
  long bleepedSamples() const { return bleeped_.load(); }
  std::uint64_t written() const { return written_; }
  void process(float* L, float* R, std::size_t n) noexcept {
    const long want = wantD_.load(); if (want != d_) { d_ = want; for (auto& b : buf_) std::fill(b.begin(), b.end(), 0.f); nMarks_ = 0; }
    for (unsigned r = reqR_.load(); r != reqW_.load(std::memory_order_acquire); ++r) {   // new marks, in write time
      const Req q = req_[r % kMarks]; const std::int64_t now = static_cast<std::int64_t>(written_);
      const Mark m{now - static_cast<std::int64_t>(q.back * fs_), now + static_cast<std::int64_t>(q.ahead * fs_)};
      if (nMarks_ < kMarks) { marks_[nMarks_++] = m; } else { marks_[kMarks - 1] = m; }
      reqR_.store(r + 1); }
    const std::size_t len = buf_[0].size(); const bool tone = tone_.load(); const double step = 2 * 3.14159265358979 * 1000.0 / fs_; long hit = 0;
    for (std::size_t i = 0; i < n; ++i) {
      buf_[0][w_] = L[i]; buf_[1][w_] = R ? R[i] : L[i];
      const std::size_t rp = (w_ + len - static_cast<std::size_t>(d_)) % len;
      const std::int64_t airIdx = static_cast<std::int64_t>(written_) - d_;   // the input sample that leaves now
      bool mute = false; for (int k = 0; k < nMarks_; ++k) if (airIdx >= marks_[k].from && airIdx < marks_[k].to) { mute = true; break; }
      float l = buf_[0][rp], r = buf_[1][rp];
      if (mute) { const float t = tone ? static_cast<float>(0.1 * std::sin(phase_)) : 0.f; l = r = t; ++hit; }
      phase_ += step; if (phase_ > 6.283185307179586) phase_ -= 6.283185307179586;
      L[i] = l; if (R) R[i] = r; w_ = (w_ + 1) % len; ++written_;
    }
    if (hit) bleeped_.fetch_add(hit);
    int keep = 0; const std::int64_t airNow = static_cast<std::int64_t>(written_) - d_;   // marks that have fully aired are dropped
    for (int k = 0; k < nMarks_; ++k) { if (marks_[k].to > airNow) marks_[keep++] = marks_[k]; }
    nMarks_ = keep;
  }
 private:
  struct Req { double back, ahead; }; struct Mark { std::int64_t from, to; };
  double fs_ = 48000, delaySec_ = 3, phase_ = 0; std::vector<float> buf_[2]; std::size_t w_ = 0; std::uint64_t written_ = 0; long d_ = -1;
  std::atomic<long> wantD_{144000}; std::atomic<bool> tone_{true}; std::atomic<long> bleeped_{0};
  Req req_[kMarks]{}; std::atomic<unsigned> reqW_{0}, reqR_{0}; Mark marks_[kMarks]{}; int nMarks_ = 0;
};

}  // namespace am::smix
