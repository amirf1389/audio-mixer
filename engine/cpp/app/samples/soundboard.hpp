// INSTANT SOUNDBOARD (1.28): 12 pads on one page, each with its own sound (an audio file, a built-in sample or a sound effect: the same
// sources as the custom pads, decoded by padbank's loadClip), its own GAIN and one of three PLAY MODES:
//   ONE-SHOT  a press plays the sound once from the start (a second press starts it again)
//   LOOP      a press starts it looping, the next press stops it (5 ms fade)
//   HOLD      plays while the pad (or its key) is held, stops on release (5 ms fade)
// The board is a Runtime::ExtraSource. The console routes it to its own SOUNDBOARD strip (fader, mute, sends, STREAM / MONITOR), not
// straight into the master. Keys 1-9 play pads 1-9 on the page.
//   CONTROL THREAD  setClip() swaps a pad's sound (the old one is freed only after the audio thread has let go of it), press() / release()
//   AUDIO THREAD    render(): no locks, no allocation.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "audiomixer/runtime.hpp"

namespace am::board {

enum class Mode : int { OneShot = 0, Loop = 1, Hold = 2 };
struct Clip { std::vector<float> L, R; };

class Board final : public Runtime::ExtraSource {
 public:
  static constexpr int kPads = 12;
  // control thread: the pad's new sound (nullptr empties it). Returns the clip the audio thread may still hold; keep it until audioPasses() moved on twice
  void setClip(int pad, std::shared_ptr<const Clip> c) {
    if (pad < 0 || pad >= kPads) return; Pad& p = pads_[static_cast<std::size_t>(pad)];
    if (p.owned) old_.push_back({std::move(p.owned), passes_.load() + 2}); p.owned = std::move(c); p.clip.store(p.owned.get(), std::memory_order_release); p.reset.store(true);
    collect();
  }
  bool hasClip(int pad) const { return pad >= 0 && pad < kPads && pads_[static_cast<std::size_t>(pad)].clip.load() != nullptr; }
  double seconds(int pad, double fs) const { const Clip* c = pad >= 0 && pad < kPads ? pads_[static_cast<std::size_t>(pad)].clip.load() : nullptr; return c && fs > 0 ? static_cast<double>(c->L.size()) / fs : 0; }
  void setMode(int pad, Mode m) { if (pad >= 0 && pad < kPads) pads_[static_cast<std::size_t>(pad)].mode.store(static_cast<int>(m)); }
  Mode mode(int pad) const { return pad >= 0 && pad < kPads ? static_cast<Mode>(pads_[static_cast<std::size_t>(pad)].mode.load()) : Mode::OneShot; }
  void setGainDb(int pad, double db) { if (pad >= 0 && pad < kPads) pads_[static_cast<std::size_t>(pad)].gain.store(static_cast<float>(std::pow(10.0, std::clamp(db, -60.0, 12.0) / 20.0))); }
  double gainDb(int pad) const { return pad >= 0 && pad < kPads ? 20.0 * std::log10(pads_[static_cast<std::size_t>(pad)].gain.load() + 1e-9) : 0; }
  void press(int pad) { if (pad >= 0 && pad < kPads) { Pad& p = pads_[static_cast<std::size_t>(pad)]; p.presses.fetch_add(1); p.held.store(true); } }
  void release(int pad) { if (pad >= 0 && pad < kPads) pads_[static_cast<std::size_t>(pad)].held.store(false); }
  void stopAll() { for (auto& p : pads_) p.stop.store(true); }
  bool playing(int pad) const { return pad >= 0 && pad < kPads && pads_[static_cast<std::size_t>(pad)].playing.load(); }
  float peak() const { return peak_.load(); }
  std::uint64_t audioPasses() const { return passes_.load(); }

  void render(float* L, float* R, std::size_t frames, double /*sampleRate*/) override {
    std::fill(L, L + frames, 0.f); std::fill(R, R + frames, 0.f); float pk = 0;
    for (Pad& p : pads_) {
      const Clip* c = p.clip.load(std::memory_order_acquire);
      if (p.reset.exchange(false)) { p.pos = 0; p.on = false; p.fade = 0; }
      const unsigned pr = p.presses.load(); const bool pressed = pr != p.seen; p.seen = pr;
      const Mode m = static_cast<Mode>(p.mode.load()); const bool held = p.held.load();
      if (p.stop.exchange(false)) { if (p.on) p.fade = kFade; }
      if (c && pressed) {
        if (m == Mode::Loop && p.on && p.fade == 0) p.fade = kFade;   // the second press stops a loop
        else { p.on = true; p.pos = 0; p.fade = 0; }
      }
      if (m == Mode::Hold && p.on && !held && p.fade == 0) p.fade = kFade;
      if (!c || !p.on) { p.playing.store(false); continue; }
      const float g = p.gain.load(); const std::size_t len = c->L.size(); const bool hasR = c->R.size() == len;
      for (std::size_t i = 0; i < frames; ++i) {
        if (p.pos >= len) { if (m == Mode::Loop || (m == Mode::Hold && held)) p.pos = 0; else { p.on = false; break; } }
        float e = 1.f; if (p.fade > 0) { e = static_cast<float>(p.fade) / kFade; if (--p.fade == 0) { p.on = false; L[i] += c->L[p.pos] * g * e; R[i] += (hasR ? c->R[p.pos] : c->L[p.pos]) * g * e; break; } }
        L[i] += c->L[p.pos] * g * e; R[i] += (hasR ? c->R[p.pos] : c->L[p.pos]) * g * e; ++p.pos;
      }
      p.playing.store(p.on);
    }
    for (std::size_t i = 0; i < frames; ++i) pk = std::max(pk, std::max(std::fabs(L[i]), std::fabs(R[i])));
    peak_.store(std::max(pk, peak_.load() * 0.9f)); passes_.fetch_add(1);
  }
 private:
  static constexpr int kFade = 240;   // 5 ms at 48 kHz
  struct Pad {
    std::atomic<const Clip*> clip{nullptr}; std::shared_ptr<const Clip> owned;   // owned: control thread only
    std::atomic<int> mode{0}; std::atomic<float> gain{1.f}; std::atomic<unsigned> presses{0}; std::atomic<bool> held{false}, stop{false}, reset{false}, playing{false};
    unsigned seen = 0; std::size_t pos = 0; bool on = false; int fade = 0;   // audio thread only
  };
  struct Old { std::shared_ptr<const Clip> c; std::uint64_t after; };
  void collect() { const std::uint64_t now = passes_.load(); old_.erase(std::remove_if(old_.begin(), old_.end(), [&](const Old& o) { return now >= o.after; }), old_.end()); }
  std::array<Pad, kPads> pads_; std::vector<Old> old_; std::atomic<std::uint64_t> passes_{0}; std::atomic<float> peak_{0};
};

}  // namespace am::board
