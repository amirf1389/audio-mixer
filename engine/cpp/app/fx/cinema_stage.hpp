// CINEMA 128 on the console: the renderer (cinema.hpp) as the runtime's object stage. Each of the 128 inputs listens to one strip
// (-1 = nothing); the strip's own fader, mute and solo still set its level. Interface thread: assign(), the renderer's setters,
// setSampleRate() (only while the stage is not attached to a running runtime). Audio thread: render().
#pragma once
#include <atomic>

#include "audiomixer/runtime.hpp"
#include "fx/cinema.hpp"

namespace am::fx::cinema {
class Stage final : public Runtime::ObjectStage {
 public:
  Stage() { for (auto& s : strip_) s.store(-1); }
  Renderer& renderer() { return r_; }
  const Renderer& renderer() const { return r_; }
  void setSampleRate(double fs, int maxBlock) { r_.setSampleRate(fs, maxBlock); }
  void assign(int input, int strip) { if (input >= 0 && input < kInputs) strip_[input].store(strip < 0 ? -1 : strip); }
  int stripOf(int input) const { return input >= 0 && input < kInputs ? strip_[input].load() : -1; }
  int inputOf(int strip) const { if (strip >= 0) for (int i = 0; i < kInputs; ++i) if (strip_[i].load() == strip) return i; return -1; }
  void render(const float* const* strips, const float* gains, int nStrips, float* const* spk, int nSpk, float* binL, float* binR, std::size_t frames, double) override {
    const float* in[kInputs]; float g[kInputs];
    for (int i = 0; i < kInputs; ++i) { const int s = strip_[i].load(std::memory_order_relaxed); const bool ok = s >= 0 && s < nStrips; in[i] = ok ? strips[s] : nullptr; g[i] = ok && gains ? gains[s] : ok ? 1.f : 0.f; }
    r_.render(in, g, spk, nSpk, binL, binR, frames);
  }
 private:
  Renderer r_; std::atomic<int> strip_[kInputs];
};
}  // namespace am::fx::cinema
