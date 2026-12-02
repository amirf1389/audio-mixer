// ROOM & MIC CALIBRATION (1.28): what the one-click wizard plays and how it reads the recording. Measurement, not guesswork:
//
//   plan       QUIET   1.0 s   nothing is played: the microphone's NOISE FLOOR (RMS) and its low-frequency share (rumble, below 100 Hz)
//              NOISE   2.0 s   pink noise at -20 dBFS on the output (or a 20 Hz .. 20 kHz exponential sweep): the room is excited
//              DECAY   1.5 s   the noise stops; the room's tail is recorded: RT60 by Schroeder backward integration of the energy,
//                              a line fitted from -5 dB to -25 dB (T20; -5 .. -15 dB, T10, when the tail does not get that far above the
//                              floor), RT60 = 60 / slope
//              VOICE   3.0 s   (separate step) the user speaks as on air: the voice's PEAK and RMS
//   suggests   INPUT GAIN  that brings the voice's peak to -12 dBFS (clamped +-24 dB)
//              HPF         80 Hz, 100 Hz or 120 Hz by how much of the noise floor is rumble
//              DENOISE     by the voice-to-noise ratio (45 dB and more 0.2 ... under 20 dB 0.8)
//              DE-REVERB   by the RT60 (over 0.6 s 0.5, over 0.4 s 0.3, else off)
//              GATE        10 dB over the noise floor after the suggested gain (-70 .. -30 dBFS)
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace am::cal {

struct Plan { double quietSec = 1.0, noiseSec = 2.0, decaySec = 1.5, levelDb = -20; bool sweep = false; };
inline std::size_t planFrames(const Plan& p, double fs) { return static_cast<std::size_t>((p.quietSec + p.noiseSec + p.decaySec) * fs); }

// the test signal (mono) for the plan: silence, pink noise (Paul Kellet's refined filter on white noise) or an exponential sweep, silence
inline std::vector<float> makeSignal(const Plan& p, double fs, std::uint32_t seed = 0x1234567u) {
  std::vector<float> v(planFrames(p, fs), 0.f);
  const std::size_t a = static_cast<std::size_t>(p.quietSec * fs), b = a + static_cast<std::size_t>(p.noiseSec * fs);
  const double amp = std::pow(10.0, p.levelDb / 20.0);
  if (p.sweep) {
    const double f1 = 20, f2 = std::min(20000.0, fs * 0.45), T = p.noiseSec, L = T / std::log(f2 / f1);
    for (std::size_t i = a; i < b; ++i) { const double t = static_cast<double>(i - a) / fs; const double edge = std::min({1.0, t / 0.01, (T - t) / 0.01}); v[i] = static_cast<float>(amp * std::sqrt(2.0) * edge * std::sin(2 * 3.141592653589793 * f1 * L * (std::exp(t / L) - 1))); }
    return v;
  }
  double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0; std::uint32_t s = seed; double ss = 0; std::vector<double> tmp(b - a);
  for (std::size_t i = 0; i < tmp.size(); ++i) {
    s = s * 1664525u + 1013904223u; const double w = static_cast<double>(s >> 8) / 8388608.0 - 1.0;
    b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759; b2 = 0.96900 * b2 + w * 0.1538520; b3 = 0.86650 * b3 + w * 0.3104856; b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980;
    tmp[i] = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362; b6 = w * 0.115926; ss += tmp[i] * tmp[i]; }
  const double rms = std::sqrt(ss / std::max<std::size_t>(1, tmp.size())), k = rms > 0 ? amp / rms : 0;
  for (std::size_t i = 0; i < tmp.size(); ++i) { const double t = static_cast<double>(i) / fs, T = p.noiseSec; const double edge = std::min({1.0, t / 0.005, (T - t) / 0.002}); v[a + i] = static_cast<float>(tmp[i] * k * edge); }
  return v;
}

struct Result {
  bool ok = false; std::string note;
  double noiseFloorDb = -120, rumbleShare = 0, roomLevelDb = -120, peakDb = -120, rt60 = 0, decayRangeDb = 0;
  double voicePeakDb = -120, voiceRmsDb = -120, snrDb = 0;
  double gainDb = 0, hpfHz = 80, denoise = 0.4, dereverb = 0, gateDb = -50;
};

inline double rmsDb(const float* x, std::size_t n) { double s = 0; for (std::size_t i = 0; i < n; ++i) s += static_cast<double>(x[i]) * x[i]; return n ? 10.0 * std::log10(s / static_cast<double>(n) + 1e-14) : -140.0; }
inline double peakDbOf(const float* x, std::size_t n) { float p = 0; for (std::size_t i = 0; i < n; ++i) p = std::max(p, std::fabs(x[i])); return 20.0 * std::log10(p + 1e-9); }

// RT60 from a recording of a decay that starts at x[0]; floorDb = the noise floor's mean-square level (dB). Returns 0 when the tail is too short.
inline double rt60FromDecay(const float* x, std::size_t n, double fs, double floorDb, double* rangeDb = nullptr) {
  if (n < 64) return 0;
  // energy in 10 ms pieces, the floor's energy subtracted (Lundeby-lite: cut where the tail meets the floor + 3 dB)
  const std::size_t piece = std::max<std::size_t>(1, static_cast<std::size_t>(0.01 * fs)); const std::size_t np = n / piece; if (np < 8) return 0;
  const double floorE = std::pow(10.0, floorDb / 10.0); std::vector<double> e(np);
  for (std::size_t k = 0; k < np; ++k) { double s = 0; for (std::size_t i = 0; i < piece; ++i) { const double v = x[k * piece + i]; s += v * v; } e[k] = s / static_cast<double>(piece); }
  std::size_t cut = np; for (std::size_t k = 0; k < np; ++k) if (e[k] < floorE * 2.0) { cut = k; break; }
  if (cut < 4) return 0;
  std::vector<double> edc(cut); double acc = 0; for (std::size_t k = cut; k-- > 0;) { acc += std::max(0.0, e[k] - floorE); edc[k] = acc; }
  if (edc[0] <= 0) return 0;
  std::vector<double> db(cut); for (std::size_t k = 0; k < cut; ++k) db[k] = 10.0 * std::log10(edc[k] / edc[0] + 1e-30);
  const double range = -db[cut - 1]; if (rangeDb) *rangeDb = 10.0 * std::log10(e[0] / (floorE + 1e-30) + 1e-30);
  const double hiDb = -5, loDb = range > 30 ? -25 : -15;   // T20, or T10 for a short range
  double sx = 0, sy = 0, sxx = 0, sxy = 0; int m = 0;
  for (std::size_t k = 0; k < cut; ++k) if (db[k] <= hiDb && db[k] >= loDb) { const double t = (static_cast<double>(k) + 0.5) * static_cast<double>(piece) / fs; sx += t; sy += db[k]; sxx += t * t; sxy += t * db[k]; ++m; }
  if (m < 3) return 0;
  const double slope = (m * sxy - sx * sy) / (m * sxx - sx * sx);   // dB per second (negative)
  return slope < -1e-6 ? std::clamp(-60.0 / slope, 0.05, 10.0) : 0.0;
}

// the room part: rec is what the microphone heard during makeSignal(plan) (aligned: rec[0] = the start of the plan)
inline Result analyseRoom(const float* rec, std::size_t n, double fs, const Plan& p) {
  Result r; const std::size_t a = static_cast<std::size_t>(p.quietSec * fs), b = a + static_cast<std::size_t>(p.noiseSec * fs);
  if (n < b + static_cast<std::size_t>(0.2 * fs)) { r.note = "recording too short"; return r; }
  const std::size_t q0 = static_cast<std::size_t>(0.1 * fs);
  r.noiseFloorDb = rmsDb(rec + q0, a - q0);
  { double lp = 0, el = 0, et = 0; const double c = 1 - std::exp(-2 * 3.141592653589793 * 100.0 / fs);   // rumble: the share of the floor under 100 Hz
    for (std::size_t i = q0; i < a; ++i) { lp += (rec[i] - lp) * c; el += lp * lp; et += static_cast<double>(rec[i]) * rec[i]; } r.rumbleShare = et > 0 ? std::clamp(el / et, 0.0, 1.0) : 0; }
  const std::size_t n0 = a + static_cast<std::size_t>(0.5 * fs);
  r.roomLevelDb = rmsDb(rec + n0, b - n0); r.peakDb = peakDbOf(rec, n);
  // the decay starts where the excitation stops, plus 5 ms for the speaker and the converter
  // (the sound card and the air delay it by some milliseconds: the first 10 ms piece after the stop that is 6 dB under the room's level)
  std::size_t d0 = std::min(n, b + static_cast<std::size_t>(0.005 * fs)); { const std::size_t pc = static_cast<std::size_t>(0.01 * fs);
    for (std::size_t k = b; k + pc <= n && k < b + static_cast<std::size_t>(0.5 * fs); k += pc / 2) if (rmsDb(rec + k, pc) < r.roomLevelDb - 6) { d0 = std::max(d0, k); break; } }
  r.rt60 = rt60FromDecay(rec + d0, n - d0, fs, r.noiseFloorDb, &r.decayRangeDb);
  r.ok = r.roomLevelDb > r.noiseFloorDb + 10; if (!r.ok) r.note = "the test sound did not reach the microphone (turn the speakers up)"; else if (r.rt60 <= 0) r.note = "the room's tail was too short or too quiet to time";
  return r;
}

// the voice part and the suggestions (the room result is updated in place)
inline void analyseVoice(Result& r, const float* voice, std::size_t n) {
  if (n == 0) return;
  r.voicePeakDb = peakDbOf(voice, n);
  // RMS over the louder half of 50 ms pieces (the pauses between words do not count)
  const std::size_t piece = 2400; std::vector<double> e; for (std::size_t k = 0; k + piece <= n; k += piece) { double s = 0; for (std::size_t i = 0; i < piece; ++i) s += static_cast<double>(voice[k + i]) * voice[k + i]; e.push_back(s / piece); }
  if (e.empty()) { r.voiceRmsDb = rmsDb(voice, n); } else { std::sort(e.begin(), e.end()); double s = 0; std::size_t m = 0; for (std::size_t k = e.size() / 2; k < e.size(); ++k) { s += e[k]; ++m; } r.voiceRmsDb = 10.0 * std::log10(s / static_cast<double>(m) + 1e-14); }
  r.snrDb = r.voiceRmsDb - r.noiseFloorDb;
}
inline void suggest(Result& r) {
  r.gainDb = r.voicePeakDb > -100 ? std::clamp(-12.0 - r.voicePeakDb, -24.0, 24.0) : 0.0;
  r.hpfHz = r.rumbleShare > 0.5 ? 120 : r.rumbleShare > 0.2 ? 100 : 80;
  r.denoise = r.snrDb >= 45 ? 0.2 : r.snrDb >= 30 ? 0.4 : r.snrDb >= 20 ? 0.6 : 0.8;
  r.dereverb = r.rt60 > 0.6 ? 0.5 : r.rt60 > 0.4 ? 0.3 : 0.0;
  r.gateDb = std::clamp(r.noiseFloorDb + r.gainDb + 10.0, -70.0, -30.0);
}

}  // namespace am::cal
