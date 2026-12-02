// 1.28 STREAM MIX TOOLS: the MIX-MINUS MATRIX against the plain N x N sum (and through the Runtime's output routing), the DUAL-STREAM send
// rules (voice-chat isolation, copyright mute), the BROADCAST DELAY (exact delay, BLEEP and DUMP land before air, what aired is untouched),
// and the INTERNAL SOURCES on strips of their own (media player / soundboard).
#include <cmath>
#include <cstdio>
#include <vector>

#include "audiomixer/runtime.hpp"
#include "audiomixer/stream_mix.hpp"

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)
using namespace am;

static int mixminus() {
  const int N = 8; const std::size_t F = 1000; std::vector<std::vector<float>> in(N, std::vector<float>(F)), out(N, std::vector<float>(F));
  unsigned s = 1; for (auto& v : in) for (float& x : v) { s = s * 1664525u + 1013904223u; x = static_cast<float>(static_cast<int>(s >> 9) % 2000 - 1000) / 1000.f; }
  float g[N]; for (int j = 0; j < N; ++j) g[j] = 0.25f + 0.1f * j;
  const float* ip[N]; float* op[N]; for (int j = 0; j < N; ++j) { ip[j] = in[static_cast<std::size_t>(j)].data(); op[j] = out[static_cast<std::size_t>(j)].data(); }
  ip[5] = nullptr;   // a member with nothing plugged in
  smix::MixMinus mm; mm.prepare(F); mm.process(ip, g, N, op, F);
  double worst = 0;
  for (int i = 0; i < N; ++i) for (std::size_t t = 0; t < F; ++t) { double ref = 0; for (int j = 0; j < N; ++j) if (j != i && ip[j]) ref += static_cast<double>(g[j]) * ip[j][t]; worst = std::max(worst, std::fabs(ref - out[static_cast<std::size_t>(i)][t])); }
  std::printf("mix-minus: %d x %d, worst error %.2e\n", N, N, worst); CHECK(worst < 1e-5);
  // a member alone: its own feed is silent, everyone else hears it
  { std::vector<float> one(F, 0.5f), z(F, 0.f); const float* a[3] = {one.data(), nullptr, nullptr}; float gg[3] = {1, 1, 1}; std::vector<float> o0(F), o1(F), o2(F); float* oo[3] = {o0.data(), o1.data(), o2.data()};
    mm.process(a, gg, 3, oo, F); CHECK(o0[10] == 0.f && o1[10] == 0.5f && o2[10] == 0.5f); }
  // through the Runtime: strips 0..2 on inputs 0..2, members 0..2; output 2 carries "all but member 0"
  { Runtime rt(3); DeviceConfig c; c.backend = "null"; c.frames = 64; c.inChannels = 3; c.outChannels = 4; std::string err; CHECK(rt.open(c, err));
    for (int k = 0; k < 3; ++k) rt.setMixMinus(k, k, 0.0); rt.setOutputRoute(2, Runtime::kSrcMixMinus0 + 0); rt.setOutputRoute(3, Runtime::kSrcMixMinus0 + 2);
    std::vector<float> a(64, 0.1f), b(64, 0.2f), cc(64, 0.4f), o[4] = {std::vector<float>(64), std::vector<float>(64), std::vector<float>(64), std::vector<float>(64)};
    const float* in3[3] = {a.data(), b.data(), cc.data()}; float* out4[4] = {o[0].data(), o[1].data(), o[2].data(), o[3].data()};
    rt.onBlock(in3, out4, 64); rt.onBlock(in3, out4, 64);
    std::printf("mix-minus via runtime: out3 %.3f (want 0.6), out4 %.3f (want 0.3)\n", o[2][5], o[3][5]); CHECK(std::fabs(o[2][5] - 0.6f) < 1e-6 && std::fabs(o[3][5] - 0.3f) < 1e-6);
    rt.setMixMinus(1, 1, -80); rt.onBlock(in3, out4, 64); CHECK(std::fabs(o[2][5] - 0.4f) < 1e-6); }
  return 0;
}

static int dual() {
  smix::DualStrip chat; chat.voiceChat = true; chat.streamDb = -3; chat.monitorDb = -6; smix::DualStrip music; music.media = true; smix::DualStrip mic;
  smix::DualState st; double a = 0, b = 0;
  smix::dualSends(chat, st, a, b); CHECK(a == -3 && b == -6);
  st.isolateChat = true; smix::dualSends(chat, st, a, b); CHECK(a <= -60 && b == -6);   // voice chat: MONITOR only
  smix::dualSends(music, st, a, b); CHECK(a == 0 && b == 0);
  st.streamSafe = true; smix::dualSends(music, st, a, b); CHECK(a <= -60 && b == 0);     // copyright mute: off the STREAM, still heard
  smix::dualSends(mic, st, a, b); CHECK(a == 0 && b == 0);                                // the microphone is untouched
  return 0;
}

static int airdelay() {
  const double fs = 48000; smix::AirDelay d; d.prepare(fs); d.setDelaySec(2.0);
  // an impulse comes out exactly 2 s later
  { std::vector<float> L(static_cast<std::size_t>(3 * fs), 0.f), R = L; L[1000] = 1.f; R[1000] = -1.f; for (std::size_t i = 0; i < L.size(); i += 480) d.process(L.data() + i, R.data() + i, 480);
    std::size_t at = 0; for (std::size_t i = 0; i < L.size(); ++i) if (L[i] == 1.f) at = i; CHECK(at == 1000 + 96000); CHECK(R[at] == -1.f); }
  // BLEEP: 0.5 s back (still in the delay) is replaced as it leaves; what aired before is untouched; the tone is -20 dBFS peak
  { smix::AirDelay e; e.prepare(fs); e.setDelaySec(2.0); e.setTone(true); const std::size_t blk = 480; std::vector<float> ramp(static_cast<std::size_t>(6 * fs)); for (std::size_t i = 0; i < ramp.size(); ++i) ramp[i] = 0.5f;
    std::vector<float> L = ramp, R = ramp; std::size_t i = 0;
    for (; i < static_cast<std::size_t>(3 * fs); i += blk) e.process(L.data() + i, R.data() + i, blk);   // 3 s written, 1 s aired
    const double covered = e.bleep(0.5, 0.0); CHECK(std::fabs(covered - 0.5) < 1e-9);
    for (; i < L.size(); i += blk) e.process(L.data() + i, R.data() + i, blk);
    // input 2.5 .. 3.0 s leaves at 4.5 .. 5.0 s: tone there, 0.5 elsewhere
    float pk = 0; for (std::size_t k = static_cast<std::size_t>(4.52 * fs); k < static_cast<std::size_t>(4.98 * fs); ++k) { pk = std::max(pk, std::fabs(L[k])); CHECK(L[k] != 0.5f); }
    CHECK(pk > 0.09f && pk < 0.11f); CHECK(L[static_cast<std::size_t>(4.4 * fs)] == 0.5f && L[static_cast<std::size_t>(5.1 * fs)] == 0.5f);
    std::printf("air delay: bleep covered %.2f s, %ld samples replaced\n", covered, e.bleepedSamples()); CHECK(std::labs(e.bleepedSamples() - 24000) <= 480); }
  // asking further back than the delay covers only what is still waiting; DUMP silences everything waiting
  { smix::AirDelay e; e.prepare(fs); e.setDelaySec(1.0); e.setTone(false); std::vector<float> L(static_cast<std::size_t>(4 * fs), 0.25f), R = L; std::size_t i = 0;
    for (; i < static_cast<std::size_t>(2 * fs); i += 480) e.process(L.data() + i, R.data() + i, 480);
    CHECK(std::fabs(e.bleep(3.0, 0) - 1.0) < 1e-9); e.dump();
    for (; i < L.size(); i += 480) e.process(L.data() + i, R.data() + i, 480);
    for (std::size_t k = static_cast<std::size_t>(2 * fs) + 10; k < static_cast<std::size_t>(3 * fs) - 10; ++k) CHECK(L[k] == 0.f);
    CHECK(L[static_cast<std::size_t>(3.5 * fs)] == 0.25f); CHECK(L[static_cast<std::size_t>(1.9 * fs)] == 0.25f); }
  // a delay change empties the line (nothing aired twice)
  { smix::AirDelay e; e.prepare(fs); e.setDelaySec(1.0); std::vector<float> L(48000, 0.7f), R = L; e.process(L.data(), R.data(), L.size()); e.setDelaySec(3.0); std::vector<float> M(48000, 0.f), N = M; e.process(M.data(), N.data(), M.size()); for (float v : M) CHECK(v == 0.f); }
  return 0;
}

struct Tone final : Runtime::ExtraSource { float l = 0.3f, r = 0.1f; int calls = 0; void render(float* L, float* R, std::size_t n, double) override { ++calls; for (std::size_t i = 0; i < n; ++i) { L[i] = l; R[i] = r; } } };
static int internal() {
  Runtime rt(4); DeviceConfig c; c.backend = "null"; c.frames = 64; c.inChannels = 2; c.outChannels = 2; std::string err; CHECK(rt.open(c, err));
  Tone media, board; rt.setInternalSource(Runtime::kIntMedia, &media); rt.setInternalSource(Runtime::kIntSoundboard, &board); board.l = 0.5f; board.r = 0.5f;
  CHECK(Runtime::kIntInBase == 296 && Runtime::isIntInput(301) && !Runtime::isIntInput(302) && !Runtime::isAppInput(296));
  rt.setInputRoute(2, Runtime::kIntInBase + 3 * Runtime::kIntMedia + 2); rt.setInputRoute(3, Runtime::kIntInBase + 3 * Runtime::kIntSoundboard);
  for (int s = 0; s < 2; ++s) rt.setMute(s, true);
  rt.setPan(2, -1); rt.setPan(3, 1);
  std::vector<float> z(64, 0.f), oL(64), oR(64); const float* in[2] = {z.data(), z.data()}; float* out[2] = {oL.data(), oR.data()};
  for (int k = 0; k < 3; ++k) rt.onBlock(in, out, 64);
  const Snapshot sn = rt.snapshot(); std::printf("internal sources: media strip %.3f, soundboard strip %.3f (inPk), media renders %d\n", sn.strips[2].inPk, sn.strips[3].inPk, media.calls);
  CHECK(std::fabs(sn.strips[2].inPk - 0.2) < 1e-6); CHECK(std::fabs(sn.strips[3].inPk - 0.5) < 1e-6); CHECK(media.calls == 3);
  CHECK(oL[10] > 0.15f && oR[10] > 0.4f);   // the media strip (panned left) on L, the soundboard strip (right) on R
  rt.setInternalSource(Runtime::kIntMedia, nullptr); rt.onBlock(in, out, 64); rt.onBlock(in, out, 64); CHECK(rt.snapshot().strips[2].inPk == 0);
  return 0;
}

int main() {
  if (int r = mixminus()) return r;
  if (int r = dual()) return r;
  if (int r = airdelay()) return r;
  if (int r = internal()) return r;
  std::printf("stream_mix_test: all passed\n");
  return 0;
}
