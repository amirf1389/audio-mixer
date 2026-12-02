// 1.28 VOICE TOOLS on synthetic signals: the spectral denoiser (perfect reconstruction when off, learned noise profile, de-reverb),
// AUTO-GAIN (reaches its LUFS target; FAST faster than SLOW; holds under the gate), the 2-STAGE compressor (static curve, leveler,
// AUTO thresholds from the measured level), the voice-activity detector (voice yes, white / pink noise no), VOICE-CONTROLLED and
// GAME-AWARE ducking in the mixer and through the Runtime's queue, and the FX+ wrappers (catalogue, knobs, latency).
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

#include "audiomixer/engine.hpp"
#include "audiomixer/runtime.hpp"
#include "audiomixer/spectral.hpp"
#include "audiomixer/voice_dyn.hpp"
#include "fx/fx.hpp"
#include "voice_synth.hpp"

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)
using namespace am;
using synth::kFs;

static std::vector<float> run(spec::SpectralDenoiser& d, std::vector<float> x) { for (std::size_t i = 0; i < x.size(); i += 300) d.process(x.data() + i, std::min<std::size_t>(300, x.size() - i)); return x; }
static double lufsOf(const std::vector<float>& x, double t0, double t1) {   // one-channel K-weighted mean square, LUFS
  double pre[5], hp[5]; kWeightCoeffs(kFs, pre, hp); double z[4] = {0, 0, 0, 0}, e = 0; std::size_t n = 0; const std::size_t a = static_cast<std::size_t>(t0 * kFs), b = std::min(x.size(), static_cast<std::size_t>(t1 * kFs));
  for (std::size_t i = 0; i < b; ++i) { const double v = x[i]; const double y1 = pre[0] * v + z[0]; z[0] = pre[1] * v - pre[3] * y1 + z[1]; z[1] = pre[2] * v - pre[4] * y1; const double y2 = hp[0] * y1 + z[2]; z[2] = hp[1] * y1 - hp[3] * y2 + z[3]; z[3] = hp[2] * y1 - hp[4] * y2; if (i >= a) { e += y2 * y2; ++n; } }
  return -0.691 + 10 * std::log10(e / static_cast<double>(n) + 1e-14);
}

static int denoiser() {
  // 1. both amounts 0: the input, delayed by exactly kN samples
  { spec::SpectralDenoiser d; d.prepare(kFs); spec::DenoiseParams p; p.reduction = 0; p.dereverb = 0; d.set(p);
    const auto x = synth::white(1.0, 0.2); const auto y = run(d, x); const std::size_t L = d.latency(); CHECK(L == 512);
    double err = 0; for (std::size_t i = L + 2048; i < x.size(); ++i) err = std::max(err, static_cast<double>(std::fabs(y[i] - x[i - L]))); CHECK(err < 1e-4); }
  // 2. LEARN the noise (white, -40 dBFS RMS), then a 1 kHz tone (-20 dBFS RMS) on and off over it: the pauses come down by 10 dB or more,
  //    the tone stays within 1.5 dB
  { spec::SpectralDenoiser d; d.prepare(kFs); spec::DenoiseParams p; p.reduction = 0.8; p.sensitivity = 0.5; d.set(p);
    auto noise = synth::white(2.0, 0.01, 31); d.learn(true); run(d, noise); d.learn(false); CHECK(d.learned());
    auto x = synth::white(4.0, 0.01, 32); for (std::size_t i = 0; i < x.size(); ++i) { const double t = i / kFs; if (std::fmod(t, 2.0) < 1.0) x[i] += static_cast<float>(0.1 * std::sqrt(2.0) * std::sin(synth::kPi2 * 1000 * t)); }
    const auto y = run(d, x); const double lat = 512 / kFs;
    const double pauseIn = synth::rmsDb(x, 1.2, 1.9), pauseOut = synth::rmsDb(y, 1.2 + lat, 1.9 + lat);
    const double toneIn = synth::rmsDb(x, 2.2, 2.9), toneOut = synth::rmsDb(y, 2.2 + lat, 2.9 + lat);
    std::printf("denoise: pause %.1f -> %.1f dB, tone %.1f -> %.1f dB, reduction meter %.1f dB\n", pauseIn, pauseOut, toneIn, toneOut, d.reductionDb());
    CHECK(pauseOut < pauseIn - 10); CHECK(std::fabs(toneOut - toneIn) < 1.5); }
  // 3. no learned profile: the floor is tracked, the pauses still come down (less, it has to find the floor first)
  { spec::SpectralDenoiser d; d.prepare(kFs); spec::DenoiseParams p; p.reduction = 0.8; d.set(p);
    auto x = synth::white(4.0, 0.01, 33); for (std::size_t i = 0; i < x.size(); ++i) { const double t = i / kFs; if (t > 3.0) x[i] += static_cast<float>(0.1 * std::sin(synth::kPi2 * 700 * t)); }
    const auto y = run(d, x); const double pin = synth::rmsDb(x, 2.0, 2.9), pout = synth::rmsDb(y, 2.0 + 0.0107, 2.9 + 0.0107), tin = synth::rmsDb(x, 3.3, 3.9), tout = synth::rmsDb(y, 3.3 + 0.0107, 3.9 + 0.0107);
    std::printf("denoise (tracked floor): pause %.1f -> %.1f dB, tone %.1f -> %.1f dB\n", pin, pout, tin, tout);
    CHECK(pout < pin - 6); CHECK(std::fabs(tout - tin) < 2.0); }
  // 4. DE-REVERB: voice syllables in a room (RT60 0.8 s). The tails between syllables come down by 4 dB or more, the syllables' own
  //    level stays within 3 dB
  { std::vector<float> dry(static_cast<std::size_t>(4 * kFs), 0.f); const auto v = synth::voice(4.0, 0.1, 0.25, 0.55);
    for (std::size_t i = 0; i < dry.size(); ++i) dry[i] = v[i];
    const auto wet = synth::reverberate(dry, 0.8, 1.0);
    spec::SpectralDenoiser d; d.prepare(kFs); spec::DenoiseParams p; p.reduction = 0; p.dereverb = 1.0; p.rt60 = 0.8; d.set(p);
    const auto y = run(d, wet); const double lat = 512 / kFs;
    double tailIn = 0, tailOut = 0, bodyIn = 0, bodyOut = 0; int nt = 0;
    for (double t0 = 0.8; t0 + 0.8 < 4.0; t0 += 0.8) { tailIn += synth::rmsDb(wet, t0 + 0.30, t0 + 0.70); tailOut += synth::rmsDb(y, t0 + 0.30 + lat, t0 + 0.70 + lat); bodyIn += synth::rmsDb(wet, t0 + 0.05, t0 + 0.20); bodyOut += synth::rmsDb(y, t0 + 0.05 + lat, t0 + 0.20 + lat); ++nt; }
    tailIn /= nt; tailOut /= nt; bodyIn /= nt; bodyOut /= nt;
    std::printf("dereverb: tail %.1f -> %.1f dB, syllables %.1f -> %.1f dB\n", tailIn, tailOut, bodyIn, bodyOut);
    CHECK(tailOut < tailIn - 4); CHECK(std::fabs(bodyOut - bodyIn) < 3); }
  return 0;
}

static int autogain() {
  // pink noise at about -35 LUFS, target -18: SLOW gets there within 25 s, FAST within 6 s; FAST is further along after 3 s
  auto quiet = synth::pink(30.0, 0.012);
  const double inL = lufsOf(quiet, 5, 30); std::printf("autogain: input %.1f LUFS\n", inL);
  vdyn::AutoGainParams p; p.targetLufs = -18; p.rangeDb = 24;
  vdyn::AutoGain slow; slow.prepare(kFs); p.fast = false; slow.set(p); auto ys = quiet; slow.process(ys.data(), ys.size());
  vdyn::AutoGain fast; fast.prepare(kFs); p.fast = true; fast.set(p); auto yf = quiet; fast.process(yf.data(), yf.size());
  const double sEnd = lufsOf(ys, 26, 30), fEnd = lufsOf(yf, 26, 30), s3 = lufsOf(ys, 2.5, 3.5), f3 = lufsOf(yf, 2.5, 3.5), f6 = lufsOf(yf, 6.5, 8);
  std::printf("autogain: slow %.1f (3 s %.1f), fast %.1f (3 s %.1f, 6.5 s %.1f) LUFS; gain slow %.1f fast %.1f dB\n", sEnd, s3, fEnd, f3, f6, slow.gainDb(), fast.gainDb());
  CHECK(std::fabs(sEnd - (-18)) < 1.0); CHECK(std::fabs(fEnd - (-18)) < 1.0); CHECK(std::fabs(f6 - (-18)) < 1.0); CHECK(f3 > s3 + 3);
  // a loud input comes down; the range holds
  { auto loud = synth::pink(10.0, 0.4); vdyn::AutoGain g; g.prepare(kFs); p.fast = true; p.rangeDb = 6; g.set(p); g.process(loud.data(), loud.size()); CHECK(std::fabs(g.gainDb() + 6) < 0.01); }
  // under the gate nothing moves
  { auto hiss = synth::pink(8.0, 0.0005); vdyn::AutoGain g; g.prepare(kFs); p.rangeDb = 24; p.gateLufs = -50; g.set(p); g.process(hiss.data(), hiss.size()); CHECK(g.gainDb() == 0); }
  return 0;
}

static int twostage() {
  // the static curve: stage 2 above its threshold follows the ratio (knee 0 for the check), unity below; both stages for steady levels
  vdyn::TwoStage t; t.prepare(kFs); vdyn::TwoStageParams p; p.autoMode = false; p.targetDb = -20; p.rangeDb = 12; p.gateDb = -60; p.thresholdDb = -14; p.ratio = 4; p.kneeDb = 0; t.set(p);
  CHECK(std::fabs(t.stage2Db(-30) - (-30)) < 1e-9); CHECK(std::fabs(t.stage2Db(-6) - (-14 + 8.0 / 4)) < 1e-9);
  CHECK(std::fabs(t.steadyDb(-30) - (-20)) < 1e-9);   // -30 levelled +10 to -20, under the threshold
  CHECK(std::fabs(t.steadyDb(-40) - (-28)) < 1e-9);   // the range (+12) runs out: -28
  CHECK(std::fabs(t.steadyDb(-70) - (-70)) < 1e-9);   // under the gate: untouched
  // the leveler on a real signal: a voice at -34 dBFS RMS ends near the -20 target
  { auto v = synth::voice(20.0, std::pow(10.0, -34 / 20.0), 0.3, 0.05); vdyn::TwoStage s; s.prepare(kFs); p.thresholdDb = -6; p.ratio = 2; s.set(p); s.process(v.data(), v.size());
    const double out = synth::rmsDb(v, 15, 20); std::printf("2-stage: leveler %.1f dB, out %.1f dBFS RMS\n", s.levelerGainDb(), out); CHECK(std::fabs(s.levelerGainDb() - 12) < 1.5 || std::fabs(out - (-20 - 1.5)) < 3); CHECK(out > -26 && out < -16); }
  // AUTO: noise floor -70 dB, then a voice: the gate goes 10 dB over the floor, stage 2's threshold to target + crest / 2
  { std::vector<float> x = synth::white(2.0, std::pow(10.0, -70 / 20.0)); auto v = synth::voice(16.0, std::pow(10.0, -24 / 20.0), 0.25, 0.1); auto bed = synth::white(16.0, std::pow(10.0, -70 / 20.0), 5);
    for (std::size_t i = 0; i < v.size(); ++i) x.push_back(v[i] + bed[i]);
    vdyn::TwoStage s; s.prepare(kFs); vdyn::TwoStageParams a; a.autoMode = true; a.targetDb = -20; s.set(a); s.process(x.data(), x.size());
    std::printf("2-stage AUTO: floor %.1f dB -> gate %.1f dB; crest %.1f dB -> threshold %.1f dB; gr %.1f dB\n", s.noiseFloorDb(), s.gateDbNow(), s.crestDb(), s.thresholdDbNow(), s.compGainReductionDb());
    CHECK(std::fabs(s.noiseFloorDb() - (-70)) < 3); CHECK(std::fabs(s.gateDbNow() - (s.noiseFloorDb() + 10)) < 0.5);
    CHECK(s.crestDb() > 3 && s.crestDb() < 25); CHECK(std::fabs(s.thresholdDbNow() - std::clamp(-20 + 0.5 * s.crestDb(), -17.0, -3.0)) < 0.5); }
  return 0;
}

static int vad() {
  spec::Vad v; v.prepare(kFs); spec::VadParams p; v.set(p);
  // 1 s of quiet room hiss, then voice syllables: active in the syllables (and their hangover), not in the hiss
  auto hiss = synth::white(1.0, 0.002); auto sp = synth::voice(3.0, 0.05); int actHiss = 0, nHiss = 0, actVoice = 0, nVoice = 0;
  for (std::size_t i = 0; i < hiss.size(); i += 512) { v.push(hiss.data() + i, std::min<std::size_t>(512, hiss.size() - i)); if (i > 4800) { actHiss += v.active(); ++nHiss; } }
  for (std::size_t i = 0; i < sp.size(); i += 512) { std::vector<float> b(sp.begin() + static_cast<long>(i), sp.begin() + static_cast<long>(std::min(sp.size(), i + 512))); for (std::size_t k = 0; k < b.size(); ++k) b[k] += hiss[(i + k) % hiss.size()]; v.push(b.data(), b.size()); actVoice += v.active(); ++nVoice; }
  std::printf("vad: hiss %d/%d frames active, voice %d/%d (flatness now %.2f)\n", actHiss, nHiss, actVoice, nVoice, v.flatness());
  CHECK(actHiss == 0); CHECK(actVoice > nVoice * 7 / 10);
  // loud steady noise (white, then pink) is not a voice, whatever its level
  for (int kind = 0; kind < 2; ++kind) { spec::Vad w; w.prepare(kFs); w.set(p); auto nz = kind == 0 ? synth::white(3.0, 0.1) : synth::pink(3.0, 0.1); int act = 0, n = 0;
    for (std::size_t i = 0; i < nz.size(); i += 512) { w.push(nz.data() + i, std::min<std::size_t>(512, nz.size() - i)); act += w.active(); ++n; }
    std::printf("vad: %s noise at -20 dBFS: %d/%d active, flatness %.2f\n", kind ? "pink" : "white", act, n, w.flatness()); CHECK(act == 0); }
  // the voice stops: inactive after the hangover
  { spec::Vad w; w.prepare(kFs); w.set(p); auto s2 = synth::voice(1.0, 0.05, 0.9, 0.1); for (std::size_t i = 0; i < s2.size(); i += 512) w.push(s2.data() + i, std::min<std::size_t>(512, s2.size() - i)); CHECK(w.active());
    std::vector<float> z(static_cast<std::size_t>(0.6 * kFs), 0.f); w.push(z.data(), z.size()); CHECK(!w.active()); }
  return 0;
}

// the mixer: strip 0 = microphone (key), strip 1 = game (target)
static double duckRun(Mixer& m, const std::vector<float>& mic, const std::vector<float>& game, double t0, double t1, double* worst = nullptr) {
  std::vector<float> L(256), R(256); double gmin = 0, acc = 0; int n = 0;
  for (std::size_t i = 0; i + 256 <= mic.size(); i += 256) { const float* in[2] = {mic.data() + i, game.data() + i}; m.process(in, 256, L.data(), R.data());
    const double t = i / kFs; if (t >= t0 && t < t1) { acc += m.duckGainDb(); ++n; gmin = std::min(gmin, m.duckGainDb()); } }
  if (worst) *worst = gmin; return n ? acc / n : 0;
}
static int ducking() {
  const auto talk = synth::voice(3.0, 0.05, 0.25, 0.05); const auto fan = synth::white(3.0, 0.05, 9); const auto music = synth::pink(3.0, 0.2, 10);
  std::vector<float> silence(talk.size(), 0.f), quietGame = synth::pink(3.0, 0.003, 11);
  DuckParams p; p.on = true; p.depthDb = -15; p.attackMs = 20; p.holdMs = 200; p.releaseMs = 300; p.thresholdDb = -40;
  // VOICE-CONTROLLED: a voice ducks the game by the depth; a fan just as loud does not (the level ducker would)
  { Mixer m(2, kFs); m.setDuckRole(0, 1); m.setDuckRole(1, 2); p.vad = true; m.setDucker(p);
    double worst = 0; const double avg = duckRun(m, talk, music, 1.0, 3.0, &worst); std::printf("duck VAD voice: mean %.1f dB, deepest %.1f dB\n", avg, worst); CHECK(worst < -14.5 && worst > -15.01); CHECK(avg < -10); }
  { Mixer m(2, kFs); m.setDuckRole(0, 1); m.setDuckRole(1, 2); p.vad = true; m.setDucker(p); const double avg = duckRun(m, fan, music, 0.5, 3.0); std::printf("duck VAD fan: %.2f dB\n", avg); CHECK(avg > -0.5); }
  { Mixer m(2, kFs); m.setDuckRole(0, 1); m.setDuckRole(1, 2); p.vad = false; m.setDucker(p); const double avg = duckRun(m, fan, music, 0.5, 3.0); CHECK(avg < -14); }   // the plain level ducker reacts to the fan
  // GAME-AWARE: a voice over a loud game ducks it; over a quiet game (under GAME LEVEL) nothing moves
  { Mixer m(2, kFs); m.setDuckRole(0, 1); m.setDuckRole(1, 2); p.vad = true; p.gameAware = true; p.gameDb = -30; m.setDucker(p);
    double worst = 0; duckRun(m, talk, music, 1.0, 3.0, &worst); CHECK(worst < -14.5); CHECK(m.duckGameLoud()); }
  { Mixer m(2, kFs); m.setDuckRole(0, 1); m.setDuckRole(1, 2); m.setDucker(p); double worst = 0; duckRun(m, talk, quietGame, 0.5, 3.0, &worst); std::printf("duck game-aware quiet game: %.2f dB\n", worst); CHECK(worst > -0.5); }
  // the voice stops: the game comes back (release)
  { Mixer m(2, kFs); m.setDuckRole(0, 1); m.setDuckRole(1, 2); p.gameAware = false; m.setDucker(p); std::vector<float> mic = talk; for (std::size_t i = static_cast<std::size_t>(1.5 * kFs); i < mic.size(); ++i) mic[i] = 0;
    duckRun(m, mic, music, 0, 3); CHECK(m.duckGainDb() > -0.5); }
  // through the Runtime's queue (the vad / game-aware fields travel as a second command)
  { Runtime rt(2); std::string err; DeviceConfig c; c.backend = "null"; c.frames = 256; c.inChannels = 2; c.outChannels = 2;
    CHECK(rt.open(c, err)); p.vad = true; p.gameAware = true; p.gameDb = -33; rt.setDuckRole(0, 1); rt.setDuckRole(1, 2); rt.setDucker(p);
    std::vector<float> a(256, 0.f), b(256, 0.f), o0(256), o1(256); const float* in[2] = {a.data(), b.data()}; float* out[2] = {o0.data(), o1.data()};
    rt.onBlock(in, out, 256); rt.onBlock(in, out, 256);
    const DuckParams& q = rt.mixerForTest().ducker(); CHECK(q.vad && q.gameAware && std::fabs(q.gameDb + 33) < 1e-9 && q.on && std::fabs(q.depthDb + 15) < 1e-9); }
  return 0;
}

static int wrappers() {
  for (const char* k : {"aidenoise", "autogain", "twostage", "robot", "airdelay"}) { auto e = fx::make(k, kFs); CHECK(e != nullptr); CHECK(!e->params().empty()); for (const auto& pr : e->params()) CHECK(!e->text(pr.id, pr.value).empty()); }
  { auto e = fx::make("aidenoise", kFs); CHECK(e->latencySamples() == 512); auto e2 = fx::make("airdelay", kFs); CHECK(e2->latencySamples() == 0); }
  // the robot: a different signal from the input, finite, about as loud
  { auto e = fx::make("robot", kFs); auto x = synth::voice(1.0, 0.1); auto l = x, r = x; e->process(l.data(), r.data(), l.size()); double diff = 0; for (std::size_t i = 0; i < l.size(); ++i) { CHECK(std::isfinite(l[i])); diff += std::fabs(l[i] - x[i]); }
    CHECK(diff / l.size() > 0.005); const double lo = synth::db(synth::rms(l.data(), l.size())), li = synth::db(synth::rms(x.data(), x.size())); CHECK(std::fabs(lo - li) < 12); }
  // the 2-stage effect reports what AUTO chose
  { auto e = fx::make("twostage", kFs); auto* t = dynamic_cast<fx::TwoStageFx*>(e.get()); CHECK(t); auto x = synth::voice(4.0, 0.05); auto y = x; e->process(x.data(), y.data(), x.size()); CHECK(t->thresholdDb() < 0 && t->thresholdDb() > -40); }
  return 0;
}

int main() {
  if (int r = denoiser()) return r;
  if (int r = autogain()) return r;
  if (int r = twostage()) return r;
  if (int r = vad()) return r;
  if (int r = ducking()) return r;
  if (int r = wrappers()) return r;
  std::printf("voice_dsp_test: all passed\n");
  return 0;
}
