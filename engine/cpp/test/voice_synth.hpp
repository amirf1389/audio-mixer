// Synthetic test signals for the 1.28 voice tools: a voice-like signal (a glottal pulse train with vibrato through two formant
// resonators, in syllables), white and pink noise, a reverberant version of a dry signal (convolution with exponentially decaying noise).
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace synth {
constexpr double kFs = 48000, kPi2 = 6.283185307179586;
struct Rng { std::uint32_t s = 12345u; double next() { s = s * 1664525u + 1013904223u; return static_cast<double>(s >> 8) / 8388608.0 - 1.0; } };
struct Reso { double b0 = 0, a1 = 0, a2 = 0, y1 = 0, y2 = 0; Reso(double f, double bw) { const double r = std::exp(-3.14159265 * bw / kFs); a1 = -2 * r * std::cos(kPi2 * f / kFs); a2 = r * r; b0 = 1 - r; }
  double run(double x) { const double y = b0 * x - a1 * y1 - a2 * y2; y2 = y1; y1 = y; return y; } };
inline double rms(const float* x, std::size_t n) { double s = 0; for (std::size_t i = 0; i < n; ++i) s += static_cast<double>(x[i]) * x[i]; return n ? std::sqrt(s / static_cast<double>(n)) : 0; }
inline double db(double lin) { return 20 * std::log10(lin + 1e-12); }
inline double rmsDb(const std::vector<float>& v, double t0, double t1) { const std::size_t a = static_cast<std::size_t>(t0 * kFs), b = std::min(v.size(), static_cast<std::size_t>(t1 * kFs)); return db(rms(v.data() + a, b > a ? b - a : 0)); }
// a voice: f0 ~140 Hz, syllables of `syl` seconds sounding then `gap` seconds of silence; scaled so its sounding RMS is `amp`
inline std::vector<float> voice(double sec, double amp, double syl = 0.18, double gap = 0.08, double f0 = 140) {
  std::vector<float> v(static_cast<std::size_t>(sec * kFs)); Reso f1(700, 110), f2(1220, 140), f3(2600, 200); double ph = 0, s2 = 0; std::size_t on = 0;
  for (std::size_t i = 0; i < v.size(); ++i) {
    const double t = static_cast<double>(i) / kFs, per = syl + gap, u = std::fmod(t, per); const double env = u < syl ? std::sin(3.14159265 * u / syl) : 0.0;
    ph += (f0 * (1 + 0.03 * std::sin(kPi2 * 5 * t))) / kFs; double pulse = 0; if (ph >= 1) { ph -= 1; pulse = 1; }
    const double y = f1.run(pulse) * 1.0 + f2.run(pulse) * 0.6 + f3.run(pulse) * 0.25; v[i] = static_cast<float>(y * env); if (env > 0.5) { s2 += y * y * env * env; ++on; } }
  const double r = on ? std::sqrt(s2 / static_cast<double>(on)) : 1; for (float& x : v) x = static_cast<float>(x * amp / r); return v;
}
inline std::vector<float> white(double sec, double amp, std::uint32_t seed = 777) { Rng g; g.s = seed; std::vector<float> v(static_cast<std::size_t>(sec * kFs)); for (float& x : v) x = static_cast<float>(g.next() * amp * 1.7320508); return v; }   // RMS = amp
inline std::vector<float> pink(double sec, double amp, std::uint32_t seed = 99) { Rng g; g.s = seed; std::vector<float> v(static_cast<std::size_t>(sec * kFs)); double b0 = 0, b1 = 0, b2 = 0; double s2 = 0;
  for (float& x : v) { const double w = g.next(); b0 = 0.99765 * b0 + w * 0.0990460; b1 = 0.96300 * b1 + w * 0.2965164; b2 = 0.57000 * b2 + w * 1.0526913; const double y = b0 + b1 + b2 + w * 0.1848; x = static_cast<float>(y); s2 += y * y; }
  const double r = std::sqrt(s2 / static_cast<double>(v.size())); for (float& x : v) x = static_cast<float>(x * amp / r); return v; }
// dry + a late reverberant tail: the tail's power is the dry power through an exponential decay with the given RT60 (the statistical model
// of late reverberation), carried by noise; tailGain sets its level against the direct sound
inline std::vector<float> reverberate(const std::vector<float>& dry, double rt60, double tailGain = 1.0) {
  Rng g; g.s = 4242; const double d = std::exp(-std::log(1e6) / (rt60 * kFs)); double e = 0; std::vector<float> out(dry.size());
  for (std::size_t i = 0; i < dry.size(); ++i) { e = d * e + (1 - d) * static_cast<double>(dry[i]) * dry[i] * 40.0; out[i] = static_cast<float>(dry[i] + tailGain * std::sqrt(e) * g.next() * 1.7320508); }
  return out;
}
}  // namespace synth
