// 1.28 VOICE TOOLS as FX+ effects (see fx.hpp): AI DENOISE, AUTO-GAIN, 2-STAGE COMP, ROBOT VOICE, BROADCAST DELAY. The signal processing
// lives in the engine headers (audiomixer/spectral.hpp, voice_dyn.hpp, stream_mix.hpp) where the unit tests hold it; these are the knobs.
// Every buffer is made in the constructor / setSampleRate(), never in process().
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "audiomixer/spectral.hpp"
#include "audiomixer/stream_mix.hpp"
#include "audiomixer/voice_dyn.hpp"
#include "fx.hpp"

namespace am::fx {
namespace {
double clamp01(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
std::string fmt(const char* f, double v) { char b[40]; std::snprintf(b, sizeof b, f, v); return b; }
double rt60Of(double v) { return 0.2 + clamp01(v) * 2.8; }
}  // namespace

// ── AI DENOISE ──
struct DenoisePair { spec::SpectralDenoiser d[2]; };
AiDenoise::AiDenoise(double fs) : Simple(fs) { for (int i = 0; i < 6; ++i) k_[i] = knobDef(i); prepare(); }
void AiDenoise::prepare() { d_ = std::make_shared<DenoisePair>(); for (auto& d : d_->d) d.prepare(fs_); wasLearning_ = false; learned_ = false; }
void AiDenoise::setSampleRate(double fs) { fs_ = fs > 0 ? fs : 48000; prepare(); }
void AiDenoise::reset() { if (d_) for (auto& d : d_->d) d.reset(); red_ = 0; }
std::uint32_t AiDenoise::latencySamples() const { return static_cast<std::uint32_t>(spec::SpectralDenoiser::kN); }
std::string AiDenoise::text(const std::string& id, double v) const {
  v = clamp01(v);
  if (id == "learn") return v >= 0.5 ? std::string("LEARNING") : learned_.load() ? std::string("PROFILE KEPT") : std::string("AUTO");
  if (id == "reduce") return v < 0.005 ? std::string("off") : fmt("-%.0f dB", v * 30);
  if (id == "sense") return fmt("%.1fx", 1 + 3 * v);
  if (id == "dereverb") return v < 0.005 ? std::string("off") : fmt("%.0f %%", v * 100);
  if (id == "rt60") return fmt("%.2f s", rt60Of(v));
  return fmt("%+.1f dB", (v - 0.5) * 24);
}
void AiDenoise::process(float* L, float* R, std::size_t n) {
  if (bypass_.load() || !d_) return;
  const bool learn = k_[0].load() >= 0.5;
  spec::DenoiseParams p; p.reduction = k_[1].load(); p.sensitivity = k_[2].load(); p.dereverb = k_[3].load(); p.rt60 = rt60Of(k_[4].load());
  const float out = static_cast<float>(std::pow(10.0, (k_[5].load() - 0.5) * 24 / 20));
  float* ch[2] = {L, R};
  for (int c = 0; c < 2; ++c) { if (!ch[c]) continue; auto& d = d_->d[c]; d.set(p); if (learn != wasLearning_) d.learn(learn); d.process(ch[c], n); if (out != 1.f) for (std::size_t i = 0; i < n; ++i) ch[c][i] *= out; }
  wasLearning_ = learn; learned_ = d_->d[0].learned(); red_ = d_->d[0].reductionDb();
}

// ── AUTO-GAIN ──
struct AutoGainState { vdyn::AutoGain g; };
static double agTarget(double v) { return -30 + clamp01(v) * 20; }
static double agRange(double v) { return clamp01(v) * 24; }
static double agGate(double v) { return -70 + clamp01(v) * 40; }
AutoGainFx::AutoGainFx(double fs) : Simple(fs) { for (int i = 0; i < 4; ++i) k_[i] = knobDef(i); g_ = std::make_shared<AutoGainState>(); g_->g.prepare(fs_); }
void AutoGainFx::setSampleRate(double fs) { fs_ = fs > 0 ? fs : 48000; g_->g.prepare(fs_); }
void AutoGainFx::reset() { g_->g.reset(); gain_ = 0; }
std::string AutoGainFx::text(const std::string& id, double v) const {
  if (id == "target") return fmt("%.0f LUFS", agTarget(v)); if (id == "speed") return clamp01(v) >= 0.5 ? std::string("FAST") : std::string("SLOW");
  if (id == "range") return fmt("+-%.0f dB", agRange(v)); return fmt("%.0f LUFS", agGate(v));
}
void AutoGainFx::process(float* L, float* R, std::size_t n) {
  if (bypass_.load()) return;
  vdyn::AutoGainParams p; p.targetLufs = agTarget(k_[0].load()); p.fast = k_[1].load() >= 0.5; p.rangeDb = agRange(k_[2].load()); p.gateLufs = agGate(k_[3].load()); g_->g.set(p);
  for (std::size_t i = 0; i < n; ++i) { const double m = R ? 0.5 * (static_cast<double>(L[i]) + R[i]) : L[i]; const double g = g_->g.step(m); L[i] = static_cast<float>(L[i] * g); if (R) R[i] = static_cast<float>(R[i] * g); }
  gain_ = g_->g.gainDb(); lufs_ = g_->g.shortTermLufs();
}

// ── 2-STAGE COMP ──
struct TwoStageState { vdyn::TwoStage s[2]; };
static double tsTarget(double v) { return -36 + clamp01(v) * 26; }
static double tsRange(double v) { return clamp01(v) * 24; }
static double tsThr(double v) { return -40 + clamp01(v) * 40; }
static double tsRatio(double v) { return 1 + clamp01(v) * 19; }
TwoStageFx::TwoStageFx(double fs) : Simple(fs) { for (int i = 0; i < 6; ++i) k_[i] = knobDef(i); s_ = std::make_shared<TwoStageState>(); for (auto& s : s_->s) s.prepare(fs_); }
void TwoStageFx::setSampleRate(double fs) { fs_ = fs > 0 ? fs : 48000; for (auto& s : s_->s) s.prepare(fs_); }
void TwoStageFx::reset() { for (auto& s : s_->s) s.reset(); }
std::string TwoStageFx::text(const std::string& id, double v) const {
  if (id == "mode") return clamp01(v) >= 0.5 ? std::string("AUTO") : std::string("MANUAL"); if (id == "target") return fmt("%.0f dBFS", tsTarget(v));
  if (id == "range") return fmt("+-%.0f dB", tsRange(v)); if (id == "thresh") return clamp01(k_[0].load()) >= 0.5 ? fmt("AUTO %.0f dB", thr_.load()) : fmt("%.0f dB", tsThr(v));
  if (id == "ratio") return fmt("%.1f:1", tsRatio(v)); return fmt("%+.1f dB", (clamp01(v) - 0.5) * 24);
}
void TwoStageFx::process(float* L, float* R, std::size_t n) {
  if (bypass_.load()) return;
  vdyn::TwoStageParams p; p.autoMode = k_[0].load() >= 0.5; p.targetDb = tsTarget(k_[1].load()); p.rangeDb = tsRange(k_[2].load()); p.thresholdDb = tsThr(k_[3].load()); p.ratio = tsRatio(k_[4].load()); p.makeupDb = (k_[5].load() - 0.5) * 24;
  float* ch[2] = {L, R};
  for (int c = 0; c < 2; ++c) { if (!ch[c]) continue; vdyn::TwoStage& s = s_->s[c]; const vdyn::TwoStageParams& q = s.params();
    if (q.autoMode != p.autoMode || q.targetDb != p.targetDb || q.rangeDb != p.rangeDb || q.thresholdDb != p.thresholdDb || q.ratio != p.ratio || q.makeupDb != p.makeupDb) s.set(p);   // only on a change (set() redesigns the compressor)
    s.process(ch[c], n); }
  lev_ = s_->s[0].levelerGainDb(); gr_ = s_->s[0].compGainReductionDb(); thr_ = s_->s[0].thresholdDbNow();
}

// ── ROBOT VOICE ──
Robot::Robot(double fs) : Simple(fs) { for (int i = 0; i < 3; ++i) k_[i] = knobDef(i); reset(); }
void Robot::reset() { for (auto& c : comb_) std::fill(std::begin(c), std::end(c), 0.f); w_ = 0; ph_ = 0; lp_[0] = lp_[1] = 0; }
static double robotHz(double v) { return 30 + clamp01(v) * 270; }
std::string Robot::text(const std::string& id, double v) const { if (id == "pitch") return fmt("%.0f Hz", robotHz(v)); if (id == "metal") return fmt("%.0f %%", clamp01(v) * 100); return fmt("%.1f kHz", (1500 + clamp01(v) * 10500) / 1000); }
void Robot::process(float* L, float* R, std::size_t n) {
  if (bypass_.load()) return;
  const double hz = robotHz(k_[0].load()), fb = clamp01(k_[1].load()) * 0.85, lpA = 1 - std::exp(-2 * 3.14159265358979 * (1500 + clamp01(k_[2].load()) * 10500) / fs_);
  const int d = std::clamp(static_cast<int>(fs_ / hz + 0.5), 1, kComb - 1); const double inc = 2 * 3.14159265358979 * hz / fs_;
  const float wet = static_cast<float>(mix_.load()), dry = 1.f - wet; float* ch[2] = {L, R};
  for (std::size_t i = 0; i < n; ++i) {
    const double car = std::sin(ph_); ph_ += inc; if (ph_ > 6.283185307179586) ph_ -= 6.283185307179586;
    const int r = (w_ - d + kComb) % kComb;
    for (int c = 0; c < 2; ++c) { if (!ch[c]) continue; const double x = ch[c][i];
      const double cm = x + fb * comb_[c][r]; comb_[c][w_] = static_cast<float>(std::clamp(cm, -4.0, 4.0));
      const double y = 0.6 * x * car + 0.5 * cm; lp_[c] += (y - lp_[c]) * lpA;
      ch[c][i] = static_cast<float>(dry * x + wet * lp_[c]); }
    w_ = (w_ + 1) % kComb;
  }
}

// ── BROADCAST DELAY ──
struct AirState { smix::AirDelay d; double lastDump = 0; };
static double adDelay(double v) { return 1 + clamp01(v) * 4; }
static double adBack(double v) { return 0.5 + clamp01(v) * 4.5; }
static double adAhead(double v) { return clamp01(v) * 2; }
AirDelayFx::AirDelayFx(double fs) : Simple(fs) { for (int i = 0; i < 5; ++i) k_[i] = knobDef(i); a_ = std::make_shared<AirState>(); a_->d.prepare(fs_); a_->d.setDelaySec(adDelay(k_[0].load())); }
void AirDelayFx::setSampleRate(double fs) { fs_ = fs > 0 ? fs : 48000; a_->d.prepare(fs_); a_->d.setDelaySec(adDelay(k_[0].load())); }
void AirDelayFx::reset() { a_->d.setDelaySec(adDelay(k_[0].load())); }
void AirDelayFx::set(const std::string& id, double v) {
  Simple::set(id, v);
  if (id == "delay") a_->d.setDelaySec(adDelay(v));
  else if (id == "sound") a_->d.setTone(clamp01(v) < 0.5);
  else if (id == "dump") { if (v >= 0.5 && a_->lastDump < 0.5) a_->d.dump(); a_->lastDump = v; }   // a rising edge dumps
}
double AirDelayFx::bleep() { return a_->d.bleep(adBack(k_[1].load()), adAhead(k_[2].load())); }
double AirDelayFx::dump() { return a_->d.dump(); }
long AirDelayFx::bleepedSamples() const { return a_->d.bleepedSamples(); }
double AirDelayFx::delaySec() const { return a_->d.delaySec(); }
std::string AirDelayFx::text(const std::string& id, double v) const {
  if (id == "delay") return fmt("%.1f s", adDelay(v)); if (id == "back") return fmt("%.1f s", adBack(v)); if (id == "ahead") return fmt("%.1f s", adAhead(v));
  if (id == "sound") return clamp01(v) < 0.5 ? std::string("TONE") : std::string("SILENCE"); return clamp01(v) >= 0.5 ? std::string("DUMPED") : std::string("READY");
}
void AirDelayFx::process(float* L, float* R, std::size_t n) { if (bypass_.load()) return; a_->d.process(L, R, n); }

}  // namespace am::fx
