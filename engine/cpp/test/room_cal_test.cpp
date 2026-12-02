// 1.28 ROOM & MIC CALIBRATION on synthetic recordings: the test signal's level and shape, the noise floor, the RT60 of a room with a known
// decay (0.3, 0.6 and 1.2 s), rumble detection, the voice's peak and RMS, and the suggestions (gain to -12 dBFS peak, HPF, denoise,
// de-reverb, gate).
#include <cmath>
#include <cstdio>
#include <vector>

#include "audiomixer/room_cal.hpp"
#include "voice_synth.hpp"

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)
using namespace am;
using synth::kFs;

// what a microphone in a room hears: the played signal through a late reverb with the given RT60 (the excitation's power through an
// exponential decay, carried by noise), the room's noise floor (white, optional 50 Hz rumble) at floorDb
static std::vector<float> room(const std::vector<float>& play, double rt60, double floorDb, double rumbleDb = -200) {
  synth::Rng g; g.s = 99; const double d = std::exp(-std::log(1e6) / (rt60 * kFs)); double e = 0; std::vector<float> out(play.size()); const double fl = std::pow(10.0, floorDb / 20.0) * 1.7320508, ru = std::pow(10.0, rumbleDb / 20.0) * 1.41421356;
  for (std::size_t i = 0; i < play.size(); ++i) { e = d * e + (1 - d) * static_cast<double>(play[i]) * play[i]; out[i] = static_cast<float>(0.5 * std::sqrt(e) * g.next() * 1.7320508 + 0.3 * play[i] + fl * g.next() + ru * std::sin(synth::kPi2 * 50 * i / kFs)); }
  return out;
}

int main() {
  cal::Plan p; const auto sig = cal::makeSignal(p, kFs);
  CHECK(sig.size() == cal::planFrames(p, kFs));
  CHECK(cal::rmsDb(sig.data(), static_cast<std::size_t>(kFs)) < -100);   // the quiet part is silent
  { const double lv = cal::rmsDb(sig.data() + static_cast<std::size_t>(1.2 * kFs), static_cast<std::size_t>(1.5 * kFs)); std::printf("cal: noise burst %.2f dBFS RMS\n", lv); CHECK(std::fabs(lv - (-20)) < 0.5); }
  { cal::Plan s = p; s.sweep = true; const auto sw = cal::makeSignal(s, kFs); const double lv = cal::rmsDb(sw.data() + static_cast<std::size_t>(1.2 * kFs), static_cast<std::size_t>(1.5 * kFs)); CHECK(std::fabs(lv - (-20)) < 0.5); }
  for (double rt : {0.3, 0.6, 1.2}) {
    const auto rec = room(sig, rt, -70); cal::Result r = cal::analyseRoom(rec.data(), rec.size(), kFs, p);
    std::printf("cal: room RT60 %.2f s -> measured %.2f s (floor %.1f dB, level %.1f dB, range %.0f dB) %s\n", rt, r.rt60, r.noiseFloorDb, r.roomLevelDb, r.decayRangeDb, r.note.c_str());
    CHECK(r.ok); CHECK(std::fabs(r.rt60 - rt) < 0.15 * rt); CHECK(std::fabs(r.noiseFloorDb - (-70)) < 1.0);
  }
  // the sound card's round trip delays the recording by 40 ms: the same RT60
  { auto rec = room(sig, 0.6, -70); rec.insert(rec.begin(), static_cast<std::size_t>(0.04 * kFs), 0.f); rec.resize(sig.size()); cal::Result r = cal::analyseRoom(rec.data(), rec.size(), kFs, p);
    std::printf("cal: 40 ms late recording: RT60 %.2f s\n", r.rt60); CHECK(std::fabs(r.rt60 - 0.6) < 0.09); }
  // rumble: a 50 Hz hum stronger than the hiss -> HPF 120 Hz; a clean floor -> 80 Hz
  { const auto rec = room(sig, 0.5, -72, -62); cal::Result r = cal::analyseRoom(rec.data(), rec.size(), kFs, p); cal::suggest(r); std::printf("cal: rumble share %.2f -> HPF %.0f Hz\n", r.rumbleShare, r.hpfHz); CHECK(r.hpfHz == 120); }
  { const auto rec = room(sig, 0.5, -72); cal::Result r = cal::analyseRoom(rec.data(), rec.size(), kFs, p); cal::suggest(r); CHECK(r.hpfHz == 80); }
  // the voice: peak -24 dBFS -> +12 dB of gain; SNR -> denoise; long RT60 -> de-reverb; the gate over the floor after the gain
  { const auto rec = room(sig, 0.8, -66); cal::Result r = cal::analyseRoom(rec.data(), rec.size(), kFs, p);
    auto v = synth::voice(3.0, 0.02); float pk = 0; for (float x : v) pk = std::max(pk, std::fabs(x)); for (float& x : v) x *= static_cast<float>(std::pow(10.0, -24 / 20.0) / pk);
    cal::analyseVoice(r, v.data(), v.size()); cal::suggest(r);
    std::printf("cal: voice peak %.1f rms %.1f snr %.1f -> gain %+.1f dB, denoise %.1f, dereverb %.1f, gate %.1f dB\n", r.voicePeakDb, r.voiceRmsDb, r.snrDb, r.gainDb, r.denoise, r.dereverb, r.gateDb);
    CHECK(std::fabs(r.voicePeakDb - (-24)) < 0.1); CHECK(std::fabs(r.gainDb - 12) < 0.1); CHECK(r.dereverb == 0.5); CHECK(std::fabs(r.gateDb - std::clamp(r.noiseFloorDb + r.gainDb + 10.0, -70.0, -30.0)) < 1e-9);
    CHECK(r.snrDb > 20 && r.snrDb < 45 && (r.denoise == 0.4 || r.denoise == 0.6)); }
  // the speakers were off: the recording is only the floor
  { std::vector<float> rec = synth::white(4.5, 0.0003); cal::Result r = cal::analyseRoom(rec.data(), rec.size(), kFs, p); CHECK(!r.ok); CHECK(!r.note.empty()); }
  // too short a recording
  { std::vector<float> rec(1000, 0.f); cal::Result r = cal::analyseRoom(rec.data(), rec.size(), kFs, p); CHECK(!r.ok); }
  std::printf("room_cal_test: all passed\n");
  return 0;
}
