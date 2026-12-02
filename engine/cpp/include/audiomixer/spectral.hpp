// SPECTRAL VOICE TOOLS (1.28): our own short-time Fourier processing for a voice channel. No third-party code, no trained model:
// signal processing that the tests measure on synthetic signals.
//
//   am::spec::Fft              radix-2 complex FFT of a fixed size; prepare() allocates once (control thread), run() never allocates
//   am::spec::SpectralDenoiser NOISE REDUCTION + DE-REVERB on one channel (STFT, 512-point Hann frames, 75 % overlap, weighted overlap-add):
//                                NOISE PROFILE  LEARN: the bins' mean power while only the noise sounds (press LEARN during a pause);
//                                               without a learned profile the floor is tracked (each bin's minimum, rising 3 dB/s)
//                                SPECTRAL GATE  power subtraction: gain sqrt(1 - over * noise / power), over = 1 .. 4 (SENSITIVITY),
//                                               floored at -REDUCTION (up to 30 dB), smoothed over time and over neighbouring bins
//                                               (less "musical noise")
//                                DE-REVERB      late reverberation suppression (Lebart et al. 2001 style): the late tail of the room in a
//                                               bin is predicted as the bin's power 50 ms earlier, decayed by the room's RT60
//                                               (exp(-6 ln10 * 0.05 / RT60)); that share is subtracted, floored at -18 dB
//                              Both amounts at 0 = the input, delayed by kN samples (perfect reconstruction, tested to 1e-4).
//                              Latency: kN = 512 samples (10.7 ms at 48 kHz). Real-time safe after prepare().
//   am::spec::Vad              VOICE ACTIVITY: 512-sample frames; a voice frame is loud enough above the tracked noise floor (energy) AND
//                              not noise-like in the voice band 100 Hz .. 4 kHz (spectral flatness = geometric / arithmetic mean of the
//                              power spectrum; speech is harmonic and formant-shaped: low flatness; fans, hiss and rain: high). A hangover
//                              keeps it active between words.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace am::spec {

constexpr double kPi = 3.14159265358979323846;

class Fft {
 public:
  void prepare(std::size_t n) {
    std::size_t p = 1; while (p < n) p <<= 1; n_ = p; bits_ = 0; while ((std::size_t{1} << bits_) < n_) ++bits_;
    rev_.assign(n_, 0); for (std::size_t i = 0; i < n_; ++i) { std::size_t r = 0; for (unsigned b = 0; b < bits_; ++b) if (i & (std::size_t{1} << b)) r |= std::size_t{1} << (bits_ - 1 - b); rev_[i] = static_cast<std::uint32_t>(r); }
    cos_.resize(n_ / 2); sin_.resize(n_ / 2); for (std::size_t k = 0; k < n_ / 2; ++k) { cos_[k] = static_cast<float>(std::cos(2 * kPi * static_cast<double>(k) / static_cast<double>(n_))); sin_[k] = static_cast<float>(std::sin(2 * kPi * static_cast<double>(k) / static_cast<double>(n_))); }
  }
  std::size_t size() const { return n_; }
  // in place; inverse scales by 1/n
  void run(float* re, float* im, bool inverse) const noexcept {
    const std::size_t n = n_;
    for (std::size_t i = 0; i < n; ++i) { const std::size_t j = rev_[i]; if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); } }
    const float sgn = inverse ? 1.f : -1.f;
    for (std::size_t len = 2; len <= n; len <<= 1) {
      const std::size_t half = len >> 1, step = n / len;
      for (std::size_t i = 0; i < n; i += len)
        for (std::size_t k = 0; k < half; ++k) {
          const float wr = cos_[k * step], wi = sgn * sin_[k * step];
          const std::size_t a = i + k, b = a + half;
          const float tr = re[b] * wr - im[b] * wi, ti = re[b] * wi + im[b] * wr;
          re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
        }
    }
    if (inverse) { const float s = 1.f / static_cast<float>(n); for (std::size_t i = 0; i < n; ++i) { re[i] *= s; im[i] *= s; } }
  }
 private:
  std::size_t n_ = 0; unsigned bits_ = 0; std::vector<std::uint32_t> rev_; std::vector<float> cos_, sin_;
};

struct DenoiseParams {
  double reduction = 0.6;     // 0 .. 1: noise reduction depth, up to 30 dB (0 = off)
  double sensitivity = 0.5;   // 0 .. 1: over-subtraction 1 .. 4 (higher removes more, and more of a quiet voice)
  double dereverb = 0.0;      // 0 .. 1: share of the predicted late reverb removed (0 = off), floor -18 dB
  double rt60 = 0.6;          // 0.2 .. 3 s: the room's reverberation time (the ROOM & MIC CALIBRATION measures it)
};

class SpectralDenoiser {
 public:
  static constexpr std::size_t kN = 512, kHop = kN / 4, kBins = kN / 2 + 1, kHist = 32;
  void prepare(double fs) {
    fs_ = fs > 0 ? fs : 48000; fft_.prepare(kN);
    win_.resize(kN); for (std::size_t i = 0; i < kN; ++i) win_[i] = static_cast<float>(0.5 - 0.5 * std::cos(2 * kPi * static_cast<double>(i) / static_cast<double>(kN)));   // periodic Hann
    in_.assign(kN, 0.f); acc_.assign(kN, 0.f); ready_.assign(kHop, 0.f); re_.assign(kN, 0.f); im_.assign(kN, 0.f);
    noise_.assign(kBins, 0.f); noiseMin_.assign(kBins, 0.f); pTr_.assign(kBins, 0.f); pSm_.assign(kBins, 0.f); g_.assign(kBins, 1.f); gTmp_.assign(kBins, 1.f); hist_.assign(kHist * kBins, 0.f);
    reset();
  }
  void set(const DenoiseParams& p) noexcept { p_ = p; p_.reduction = std::clamp(p_.reduction, 0.0, 1.0); p_.sensitivity = std::clamp(p_.sensitivity, 0.0, 1.0); p_.dereverb = std::clamp(p_.dereverb, 0.0, 1.0); p_.rt60 = std::clamp(p_.rt60, 0.2, 3.0); }
  const DenoiseParams& params() const noexcept { return p_; }
  // LEARN: while on, the noise profile is the mean of the frames seen; turning it off keeps that profile (learned() true)
  void learn(bool on) noexcept { if (on && !learning_) { learnN_ = 0; } if (!on && learning_ && learnN_ > 0) learned_ = true; learning_ = on; }
  bool learning() const noexcept { return learning_; }
  bool learned() const noexcept { return learned_; }
  void forget() noexcept { learned_ = false; learning_ = false; learnN_ = 0; tracked_ = false; }
  std::size_t latency() const noexcept { return kN; }
  double reductionDb() const noexcept { return redDb_; }   // <= 0: the mean gain of the last frame over the voice band
  double noiseDb() const noexcept { return noiseDb_; }      // the noise profile's level (dB, relative; for a meter)
  void reset() noexcept {
    std::fill(in_.begin(), in_.end(), 0.f); std::fill(acc_.begin(), acc_.end(), 0.f); std::fill(ready_.begin(), ready_.end(), 0.f);
    std::fill(g_.begin(), g_.end(), 1.f); std::fill(pSm_.begin(), pSm_.end(), 0.f); std::fill(hist_.begin(), hist_.end(), 0.f);
    pos_ = 0; histW_ = 0; frames_ = 0; redDb_ = 0; if (!learned_) { std::fill(noise_.begin(), noise_.end(), 0.f); tracked_ = false; }
  }
  // in place, any block size
  void process(float* x, std::size_t n) noexcept {
    for (std::size_t i = 0; i < n; ++i) {
      in_[kN - kHop + pos_] = x[i]; x[i] = ready_[pos_];
      if (++pos_ == kHop) { pos_ = 0; frame(); std::copy(in_.begin() + kHop, in_.end(), in_.begin()); }
    }
  }
 private:
  void frame() noexcept {
    for (std::size_t i = 0; i < kN; ++i) { re_[i] = in_[i] * win_[i]; im_[i] = 0.f; }
    fft_.run(re_.data(), im_.data(), false);
    const bool doN = p_.reduction >= 0.005, doR = p_.dereverb >= 0.005;
    const float floorN = static_cast<float>(std::pow(10.0, -p_.reduction * 30.0 / 20.0)), floorR = static_cast<float>(std::pow(10.0, -p_.dereverb * 18.0 / 20.0));
    const float over = static_cast<float>(1.0 + 3.0 * p_.sensitivity);
    const double hopS = static_cast<double>(kHop) / fs_;
    const float rise = static_cast<float>(std::pow(10.0, 3.0 * hopS / 10.0));   // the tracked floor rises 3 dB a second
    // the late tail: the power ~50 ms ago, decayed by the RT60 (power falls 60 dB in RT60)
    std::size_t lag = static_cast<std::size_t>(0.05 / hopS + 0.5); if (lag < 1) lag = 1; if (lag >= kHist) lag = kHist - 1;
    const float decay = static_cast<float>(std::exp(-6.0 * std::log(10.0) * (static_cast<double>(lag) * hopS) / p_.rt60));
    const std::size_t past = (histW_ + kHist - lag) % kHist;
    double gSum = 0, nSum = 0; int gCount = 0;
    const std::size_t lo = static_cast<std::size_t>(150.0 * kN / fs_), hi = std::min(kBins - 1, static_cast<std::size_t>(6000.0 * kN / fs_));
    for (std::size_t k = 0; k < kBins; ++k) {
      const float P = re_[k] * re_[k] + im_[k] * im_[k] + 1e-20f;
      pSm_[k] = 0.5f * pSm_[k] + 0.5f * P;
      if (learning_) { const float w = 1.f / static_cast<float>(std::min<std::size_t>(learnN_ + 1, 200)); noise_[k] += (P - noise_[k]) * w; }
      else if (!learned_) {   // MINIMUM TRACKING on a longer average (about 8 frames), with the bias of a minimum of noisy values made up (x4)
        pTr_[k] = tracked_ ? 0.88f * pTr_[k] + 0.12f * P : P;
        if (!tracked_) noiseMin_[k] = pTr_[k]; else noiseMin_[k] = std::min(noiseMin_[k] * rise, std::max(pTr_[k], 1e-20f));
        noise_[k] = 4.0f * noiseMin_[k]; }
      float g = 1.f;
      if (doN) { const float r = 1.f - over * noise_[k] / P; const float gn = r > 0 ? std::sqrt(r) : 0.f; g = std::max(floorN, gn); }
      if (doR && frames_ > lag) { const float late = decay * hist_[past * kBins + k]; const float r = 1.f - static_cast<float>(p_.dereverb) * 1.5f * late / P; const float gr = r > 0 ? std::sqrt(r) : 0.f; g *= std::max(floorR, gr); }
      gTmp_[k] = g; hist_[histW_ * kBins + k] = pSm_[k];
      if (k >= lo && k <= hi) nSum += noise_[k];
    }
    if (learning_) ++learnN_;
    tracked_ = true; histW_ = (histW_ + 1) % kHist; ++frames_;
    for (std::size_t k = 0; k < kBins; ++k) {   // over neighbouring bins, then over time (rise fast, fall slower): less musical noise
      const float gf = (k > 0 && k + 1 < kBins) ? 0.25f * gTmp_[k - 1] + 0.5f * gTmp_[k] + 0.25f * gTmp_[k + 1] : gTmp_[k];
      g_[k] = gf > g_[k] ? 0.3f * g_[k] + 0.7f * gf : 0.6f * g_[k] + 0.4f * gf;
      if (!doN && !doR) g_[k] = 1.f;
      if (k >= lo && k <= hi) { gSum += 20.0 * std::log10(g_[k] + 1e-9); ++gCount; }
    }
    redDb_ = gCount ? gSum / gCount : 0.0; noiseDb_ = 10.0 * std::log10(nSum / std::max(1.0, static_cast<double>(hi - lo + 1)) + 1e-20);
    re_[0] *= g_[0]; im_[0] *= g_[0];
    for (std::size_t k = 1; k < kBins; ++k) { const float g = g_[k]; re_[k] *= g; im_[k] *= g; if (k < kN - k) { re_[kN - k] *= g; im_[kN - k] *= g; } }
    fft_.run(re_.data(), im_.data(), true);
    constexpr float kNorm = 1.f / 1.5f;   // Hann x Hann at 75 % overlap sums to 1.5
    for (std::size_t i = 0; i < kN; ++i) acc_[i] += re_[i] * win_[i] * kNorm;
    std::copy(acc_.begin(), acc_.begin() + kHop, ready_.begin());
    std::copy(acc_.begin() + kHop, acc_.end(), acc_.begin()); std::fill(acc_.end() - kHop, acc_.end(), 0.f);
  }
  double fs_ = 48000; DenoiseParams p_{}; Fft fft_;
  std::vector<float> win_, in_, acc_, ready_, re_, im_, noise_, noiseMin_, pTr_, pSm_, g_, gTmp_, hist_;
  std::size_t pos_ = 0, histW_ = 0, learnN_ = 0; std::uint64_t frames_ = 0; bool learning_ = false, learned_ = false, tracked_ = false; double redDb_ = 0, noiseDb_ = -120;
};

struct VadParams {
  double sensitivity = 0.5;   // 0 .. 1: higher = a quieter voice counts (energy margin 15 .. 4 dB over the floor, flatness limit 0.25 .. 0.45)
  double hangMs = 300;        // stays active this long after the last voice frame
  double minDb = -60;         // nothing quieter than this is a voice (dBFS)
};

class Vad {
 public:
  static constexpr std::size_t kN = 512;
  void prepare(double fs) { fs_ = fs > 0 ? fs : 48000; fft_.prepare(kN); buf_.assign(kN, 0.f); re_.assign(kN, 0.f); im_.assign(kN, 0.f); win_.resize(kN);
    for (std::size_t i = 0; i < kN; ++i) win_[i] = static_cast<float>(0.5 - 0.5 * std::cos(2 * kPi * static_cast<double>(i) / static_cast<double>(kN)));
    reset(); }
  void set(const VadParams& p) noexcept { p_ = p; p_.sensitivity = std::clamp(p_.sensitivity, 0.0, 1.0); p_.hangMs = std::clamp(p_.hangMs, 0.0, 3000.0); p_.minDb = std::clamp(p_.minDb, -90.0, -20.0); }
  const VadParams& params() const noexcept { return p_; }
  void reset() noexcept { pos_ = 0; floorDb_ = 0; first_ = true; active_ = false; voiced_ = false; hang_ = 0; flat_ = 1; eDb_ = -120; std::fill(buf_.begin(), buf_.end(), 0.f); }
  void push(const float* x, std::size_t n) noexcept { for (std::size_t i = 0; i < n; ++i) push(x[i]); }
  void push(float v) noexcept { buf_[pos_] = v; if (++pos_ == kN) { pos_ = 0; frame(); } }
  bool active() const noexcept { return active_; }       // voice now (with hangover)
  bool voiced() const noexcept { return voiced_; }       // the last frame alone
  double flatness() const noexcept { return flat_; }     // 0 (tonal) .. 1 (white)
  double energyDb() const noexcept { return eDb_; }
  double floorDb() const noexcept { return floorDb_; }
 private:
  void frame() noexcept {
    double e = 0; for (std::size_t i = 0; i < kN; ++i) { e += static_cast<double>(buf_[i]) * buf_[i]; re_[i] = buf_[i] * win_[i]; im_[i] = 0.f; }
    eDb_ = 10.0 * std::log10(e / kN + 1e-14);
    fft_.run(re_.data(), im_.data(), false);
    const std::size_t lo = std::max<std::size_t>(1, static_cast<std::size_t>(100.0 * kN / fs_)), hi = std::min(kN / 2, static_cast<std::size_t>(4000.0 * kN / fs_));
    double lg = 0, ar = 0; for (std::size_t k = lo; k <= hi; ++k) { const double P = static_cast<double>(re_[k]) * re_[k] + static_cast<double>(im_[k]) * im_[k] + 1e-18; lg += std::log(P); ar += P; }
    const double m = static_cast<double>(hi - lo + 1); flat_ = ar > 0 ? std::exp(lg / m) / (ar / m) : 1.0;
    const double frameS = static_cast<double>(kN) / fs_;
    if (first_) { floorDb_ = eDb_; first_ = false; } else if (eDb_ < floorDb_) floorDb_ = eDb_; else floorDb_ += 3.0 * frameS;   // the floor follows the quietest frames, rises 3 dB/s
    const double margin = 15.0 - 11.0 * p_.sensitivity, flatMax = 0.25 + 0.2 * p_.sensitivity;
    voiced_ = eDb_ > p_.minDb && eDb_ > floorDb_ + margin && flat_ < flatMax;
    if (voiced_) { active_ = true; hang_ = p_.hangMs * 0.001; } else if (hang_ > 0) { hang_ -= frameS; active_ = hang_ > 0; } else active_ = false;
  }
  double fs_ = 48000; VadParams p_{}; Fft fft_; std::vector<float> buf_, re_, im_, win_; std::size_t pos_ = 0;
  double floorDb_ = 0, flat_ = 1, eDb_ = -120, hang_ = 0; bool first_ = true, active_ = false, voiced_ = false;
};

}  // namespace am::spec
