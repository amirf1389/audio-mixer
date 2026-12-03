// CINEMA 128 inside the console: object strips leave the stereo mix, come out of the speaker sources, follow their fader / mute / solo,
// keep their meter; the two-ear render joins the master; with no stage the console is exactly as before.
#include "fx/cinema_stage.hpp"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
using namespace am; using namespace am::fx::cinema;
static int fails = 0;
static void expect(bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
static double rms(const std::vector<float>& v) { double a = 0; for (float x : v) a += double(x) * x; return std::sqrt(a / static_cast<double>(v.size())); }
int main() {
  Runtime rt(4); DeviceConfig c; c.backend = "null"; c.frames = 256; c.outChannels = 8; std::string err; expect(rt.open(c, err), "open null");
  const std::size_t n = 256; std::vector<float> a(n), b(n); double ph = 0;
  std::vector<std::vector<float>> o(8, std::vector<float>(n)); const float* ins[4] = {a.data(), b.data(), nullptr, nullptr}; float* outs[8]; for (int k = 0; k < 8; ++k) outs[k] = o[static_cast<std::size_t>(k)].data();
  auto run = [&](int blocks) { for (int i = 0; i < blocks; ++i) { for (std::size_t j = 0; j < n; ++j) { a[j] = static_cast<float>(0.5 * std::sin(ph)); b[j] = static_cast<float>(0.25 * std::sin(ph * 1.5)); ph += 2 * 3.14159265358979 * 440 / 48000; } rt.onBlock(ins, outs, n); } };
  for (int s = 0; s < 4; ++s) { rt.setGainDb(s, 0); rt.setPan(s, 0); } rt.setLimiter(false);
  rt.setOutputRoute(0, Runtime::kSrcMasterL); rt.setOutputRoute(1, Runtime::kSrcMasterR);
  for (int k = 0; k < 6; ++k) rt.setOutputRoute(2 + k, Runtime::kSrcObj0 + k);   // outputs 3-8: the 5.1 speakers L R C LFE Ls Rs
  auto meas = [&](int out) { double e = 0; for (int i = 0; i < 64; ++i) { run(1); const double r = rms(o[static_cast<std::size_t>(out)]); e += r * r; } return std::sqrt(e / 64); };   // over 64 blocks: one block is not a whole number of cycles
  run(40); const double before = meas(0); expect(before > 0.1, "both strips in the stereo mix");
  expect(rms(o[2]) == 0 && rms(o[4]) == 0, "no stage: the speaker sources are silent");
  Stage st; st.setSampleRate(48000, 256); st.renderer().setLayout(layoutOf("5.1")); st.renderer().setLimiter(false);
  st.assign(kBed, 0); st.renderer().setSlot(kBed, true, 110, 0, 1, 0, 0);   // strip 1 = an object at the right surround
  rt.setObjectStage(&st); rt.setObjectStrip(0, true); run(40);
  expect(rms(o[7]) > 0.2 && rms(o[7]) > 4 * rms(o[2]), "the object comes out of the right surround speaker");
  expect(rms(o[5]) == 0, "nothing in the LFE");
  { const double m = rms(o[0]); expect(m > 0.05 && m < before * 0.6, "the object left the stereo mix, the other strip stayed"); }
  expect(rt.snapshot().strips[0].pk > 0.4, "the object strip's meter still moves");
  const double full = meas(7); rt.setGainDb(0, -6); run(40); expect(std::fabs(20 * std::log10(meas(7) / full) + 6) < 0.1, "the strip's fader sets the object's level");
  rt.setMute(0, true); run(40); expect(rms(o[7]) < 1e-6, "mute silences the object"); rt.setMute(0, false);
  rt.setSolo(1, true); run(40); expect(rms(o[7]) < 1e-6, "another strip's solo silences the object"); rt.setSolo(1, false); rt.setGainDb(0, 0); run(40);
  expect(std::fabs(meas(7) / full - 1) < 0.01, "and back");
  st.renderer().setSpeakers(false); st.renderer().setBinaural(true); run(40);
  expect(rms(o[7]) == 0, "ears only: the speakers rest"); { const double l = meas(0), r = meas(1); expect(r > l * 1.1 && r > before * 0.5, "the object is in the master, more in the right ear"); }
  rt.setMasterDb(-60); run(40); expect(rms(o[1]) < 1e-3, "the master fader takes the ears down with the mix"); rt.setMasterDb(0);
  rt.setObjectStrip(0, false); rt.setObjectStage(nullptr); run(40);
  expect(std::fabs(meas(0) / before - 1) < 0.01 && rms(o[7]) == 0, "stage off: the console as before");
  rt.stop(); std::printf("%s\n", fails ? "FAILED" : "cinema_stage_test: all passed"); return fails ? 1 : 0;
}
