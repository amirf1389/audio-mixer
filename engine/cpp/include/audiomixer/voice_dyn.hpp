// VOICE DYNAMICS (1.28): AUTO-GAIN and the 2-STAGE COMPRESSOR, for one channel. Measured, rule-based automation: no trained model.
//
//   am::vdyn::AutoGain     steers a channel's SHORT-TERM LOUDNESS (BS.1770 K-weighting, mean square over the last 3 s, one channel:
//                          LUFS = -0.691 + 10 log10(ms)) to TARGET: the gain moves at most UP / DOWN dB per second (SLOW 1 / 3 dB/s,
//                          FAST 6 / 12 dB/s), stays within +-RANGE dB, and holds while the input is under the GATE (between sentences
//                          the room noise is not pulled up). The meter reads the input before the gain: no loop. Ramped per sample.
//   am::vdyn::TwoStage     STAGE 1 LEVELER (slow AGC): an RMS detector (300 ms) and a gain that brings the level to TARGET within
//                          +-RANGE, moving 2 dB/s up and 6 dB/s down, holding under the gate. STAGE 2: the console's own feed-forward
//                          compressor (am::dsp::Compressor: fast peak detector, soft knee) after the leveler catches what is left.
//                          AUTO: thresholds from the measured level. The leveler's gate sits 10 dB over the measured noise floor (the
//                          quietest 300 ms seen, rising 1 dB/s); the compressor's threshold is set to the leveled level plus half the
//                          measured crest (peak over RMS, 8 s memory), so it works on the peaks and leaves the body of the voice alone.
// Real-time safe: fixed state, no allocation.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>

#include "audiomixer/dsp.hpp"
#include "audiomixer/engine.hpp"

namespace am::vdyn {

struct AutoGainParams {
  double targetLufs = -18;   // -30 .. -10
  bool fast = false;         // SLOW 1 / 3 dB/s, FAST 6 / 12 dB/s (up / down)
  double rangeDb = 15;       // 0 .. 24
  double gateLufs = -50;     // -70 .. -30: under this nothing moves
};

class AutoGain {
 public:
  static constexpr int kPieces = 60;   // 60 x 50 ms = 3 s
  void prepare(double fs) { fs_ = fs > 0 ? fs : 48000; kWeightCoeffs(fs_, c1_, c2_); piece_ = static_cast<long>(fs_ * 0.05 + 0.5); reset(); }
  void set(const AutoGainParams& p) noexcept { p_ = p; p_.targetLufs = std::clamp(p_.targetLufs, -30.0, -10.0); p_.rangeDb = std::clamp(p_.rangeDb, 0.0, 24.0); p_.gateLufs = std::clamp(p_.gateLufs, -70.0, -30.0); }
  const AutoGainParams& params() const noexcept { return p_; }
  void reset() noexcept { for (double& v : z_) v = 0; for (double& v : ring_) v = 0; ringN_ = 0; ringW_ = 0; acc_ = 0; accN_ = 0; gainDb_ = 0; gLin_ = 1; gTarget_ = 1; st_ = -120; }
  double upDbS() const noexcept { return p_.fast ? 6.0 : 1.0; }
  double downDbS() const noexcept { return p_.fast ? 12.0 : 3.0; }
  double gainDb() const noexcept { return gainDb_; }
  double shortTermLufs() const noexcept { return st_; }
  // measure one sample (the signal before the gain) and return the gain for it (linear): stereo-linked use
  double step(double v) noexcept {
    const double y1 = c1_[0] * v + z_[0]; z_[0] = c1_[1] * v - c1_[3] * y1 + z_[1]; z_[1] = c1_[2] * v - c1_[4] * y1;
    const double y2 = c2_[0] * y1 + z_[2]; z_[2] = c2_[1] * y1 - c2_[3] * y2 + z_[3]; z_[3] = c2_[2] * y1 - c2_[4] * y2;
    acc_ += y2 * y2;
    if (++accN_ >= piece_) { piece(); gTarget_ = std::pow(10.0, gainDb_ / 20.0); if (!std::isfinite(z_[0] + z_[1] + z_[2] + z_[3])) reset(); }
    gLin_ += (gTarget_ - gLin_) * 0.002;   // a soft follow of the dB gain (no steps)
    return gLin_;
  }
  void process(float* x, std::size_t n) noexcept { for (std::size_t i = 0; i < n; ++i) x[i] = static_cast<float>(x[i] * step(x[i])); }
 private:
  void piece() noexcept {
    ring_[ringW_] = acc_ / static_cast<double>(accN_); ringW_ = (ringW_ + 1) % kPieces; if (ringN_ < kPieces) ++ringN_; acc_ = 0; accN_ = 0;
    double s = 0; for (int k = 0; k < ringN_; ++k) s += ring_[k]; const double ms = s / ringN_;
    st_ = ms > 1e-14 ? -0.691 + 10.0 * std::log10(ms) : -120.0;
    if (st_ < p_.gateLufs || ringN_ < 4) return;   // nobody speaking, or not enough measured: hold
    const double want = std::clamp(p_.targetLufs - st_, -p_.rangeDb, p_.rangeDb), dt = 0.05;
    if (want > gainDb_) gainDb_ = std::min(want, gainDb_ + upDbS() * dt); else gainDb_ = std::max(want, gainDb_ - downDbS() * dt);
  }
  double fs_ = 48000, c1_[5] = {1, 0, 0, 0, 0}, c2_[5] = {1, 0, 0, 0, 0}, z_[4] = {0, 0, 0, 0}, ring_[kPieces] = {}, acc_ = 0, gainDb_ = 0, gLin_ = 1, gTarget_ = 1, st_ = -120;
  long piece_ = 2400, accN_ = 0; int ringN_ = 0, ringW_ = 0; AutoGainParams p_{};
};

struct TwoStageParams {
  bool autoMode = true;
  double targetDb = -20;      // the leveler's RMS target (dBFS), -36 .. -10
  double rangeDb = 12;        // leveler range 0 .. 24
  double gateDb = -55;        // leveler holds below this RMS (manual; AUTO sets it)
  double thresholdDb = -14;   // stage 2 threshold (manual; AUTO sets it)
  double ratio = 4;           // stage 2 ratio 1 .. 20
  double attackMs = 5, releaseMs = 80, kneeDb = 6;
  double makeupDb = 0;        // after both stages, -12 .. +12
};

class TwoStage {
 public:
  void prepare(double fs) { fs_ = fs > 0 ? fs : 48000; rmsA_ = 1.0 - std::exp(-1.0 / (0.3 * fs_)); pkRel_ = std::exp(-1.0 / (8.0 * fs_)); warmN_ = static_cast<long>(0.5 * fs_); apply(); reset(); }
  void set(const TwoStageParams& p) noexcept { p_ = p; p_.targetDb = std::clamp(p_.targetDb, -36.0, -10.0); p_.rangeDb = std::clamp(p_.rangeDb, 0.0, 24.0); p_.gateDb = std::clamp(p_.gateDb, -80.0, -20.0);
    p_.thresholdDb = std::clamp(p_.thresholdDb, -40.0, 0.0); p_.ratio = std::clamp(p_.ratio, 1.0, 20.0); p_.makeupDb = std::clamp(p_.makeupDb, -12.0, 12.0); apply(); }
  const TwoStageParams& params() const noexcept { return p_; }
  void reset() noexcept { ms_ = 0; levDb_ = 0; levLin_ = 1; floorDb_ = 0; floorSeen_ = false; warm_ = 0; pk_ = 0; actMs_ = 0; comp_.reset(); }
  // what AUTO decided (or the manual values)
  double gateDbNow() const noexcept { return p_.autoMode ? autoGate_ : p_.gateDb; }
  double thresholdDbNow() const noexcept { return p_.autoMode ? autoThr_ : p_.thresholdDb; }
  double levelerGainDb() const noexcept { return levDb_; }
  double compGainReductionDb() const noexcept { return comp_.gainReductionDb(); }
  double measuredRmsDb() const noexcept { return ms_ > 1e-14 ? 10.0 * std::log10(ms_) : -140.0; }
  double noiseFloorDb() const noexcept { return floorDb_; }
  double crestDb() const noexcept { const double r = actMs_ > 1e-14 ? 10.0 * std::log10(actMs_) : -140.0, p = pk_ > 1e-9 ? 20.0 * std::log10(pk_) : -180.0; return std::max(0.0, p - r); }
  // the static curve of stage 2 alone (what the page draws), dB in -> dB out
  double stage2Db(double inDb) const noexcept { return comp_.computeDb(inDb); }
  // the static curve of both stages for a steady input level (leveler settled): in -> out (dB RMS)
  double steadyDb(double inDb) const noexcept {
    const double gate = gateDbNow(); const double lev = inDb < gate ? 0.0 : std::clamp(p_.targetDb - inDb, -p_.rangeDb, p_.rangeDb);
    return comp_.computeDb(inDb + lev) + p_.makeupDb;
  }
  void process(float* x, std::size_t n) noexcept {
    const double up = 2.0 / fs_, down = 6.0 / fs_, flRise = 0.1 / fs_;
    double buf[256];
    for (std::size_t base = 0; base < n; base += 256) {
      const std::size_t m = std::min<std::size_t>(256, n - base); const double levT = std::pow(10.0, levDb_ / 20.0);   // the leveler's factor for this run (it moves 2 .. 6 dB/s)
      for (std::size_t i = 0; i < m; ++i) {
        const double v = x[base + i]; ms_ += (v * v - ms_) * rmsA_;
        const double lvl = ms_ > 1e-14 ? 10.0 * std::log10(ms_) : -140.0;
        if (warm_ < warmN_) ++warm_; else if (!floorSeen_) { floorDb_ = lvl; floorSeen_ = true; } else if (lvl < floorDb_) floorDb_ = lvl; else floorDb_ += flRise;   // the quietest level seen, creeping up 0.1 dB/s (a long voice must not look like a louder room)
        const double gate = gateDbNow();
        if (lvl >= gate) {   // a voice: the leveler moves, and AUTO learns its crest
          const double want = std::clamp(p_.targetDb - lvl, -p_.rangeDb, p_.rangeDb);
          levDb_ = want > levDb_ ? std::min(want, levDb_ + up) : std::max(want, levDb_ - down);
          const double a = std::fabs(v); pk_ = a > pk_ ? a : pk_ * pkRel_; actMs_ += (v * v - actMs_) * rmsA_ * 0.1;
        }
        levLin_ += (levT - levLin_) * 0.01;
        buf[i] = v * levLin_;
      }
      if (p_.autoMode) {   // AUTO: re-derive the thresholds from what was measured (once per run of samples)
        autoGate_ = std::clamp(floorDb_ + 10.0, -70.0, -30.0);
        const double thr = std::clamp(p_.targetDb + 0.5 * crestDb(), p_.targetDb + 3.0, -3.0);
        if (std::fabs(thr - autoThr_) > 0.25) { autoThr_ = thr; applyComp(); }
      }
      comp_.process(buf, m);
      const double mk = std::pow(10.0, p_.makeupDb / 20.0);
      for (std::size_t i = 0; i < m; ++i) x[base + i] = static_cast<float>(buf[i] * mk);
    }
  }
 private:
  void apply() noexcept { if (!p_.autoMode) autoThr_ = p_.thresholdDb; applyComp(); }
  void applyComp() noexcept { comp_.set(true, thresholdDbNow(), p_.ratio, p_.kneeDb, p_.attackMs, p_.releaseMs, 0.0, fs_); }
  double fs_ = 48000; TwoStageParams p_{}; dsp::Compressor comp_;
  double rmsA_ = 0.0001, pkRel_ = 0.9999, ms_ = 0, levDb_ = 0, levLin_ = 1, floorDb_ = 0, pk_ = 0, actMs_ = 0, autoGate_ = -55, autoThr_ = -14; bool floorSeen_ = false; long warm_ = 0, warmN_ = 24000;   // the floor is read once the RMS detector has settled (0.5 s)
};

}  // namespace am::vdyn
