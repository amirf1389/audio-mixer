// CINEMA 128: the pan law, the bed, the objects on the full sphere, the two ears, the master section, and CINEMA PAN 3D.
#include "fx/cinema.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
using namespace am::fx; using namespace am::fx::cinema;
static int fails = 0, checks = 0;
#define CHECK(c, ...) do { ++checks; if (!(c)) { std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); ++fails; } } while (0)
static double db(double v) { return 20 * std::log10(std::max(v, 1e-12)); }
struct Out { std::vector<std::vector<float>> spk; std::vector<float> bl, br; double rms(int k, int from = 0) const { double e = 0; int n = 0; for (std::size_t i = static_cast<std::size_t>(from); i < spk[static_cast<std::size_t>(k)].size(); ++i) { e += spk[static_cast<std::size_t>(k)][i] * spk[static_cast<std::size_t>(k)][i]; ++n; } return std::sqrt(e / std::max(n, 1)); }
  static double rmsOf(const std::vector<float>& v, int from = 0) { double e = 0; int n = 0; for (std::size_t i = static_cast<std::size_t>(from); i < v.size(); ++i) { e += v[i] * v[i]; ++n; } return std::sqrt(e / std::max(n, 1)); } };
// a 440 Hz sine of amplitude amp on the given inputs, for `total` frames in blocks of `block`
static Out run(Renderer& r, const std::vector<int>& inputs, double amp, int total = 24000, int block = 256, const float* gain = nullptr) {
  Out o; o.spk.assign(kMaxSpeakers, std::vector<float>(static_cast<std::size_t>(total), 0.f)); o.bl.assign(static_cast<std::size_t>(total), 0.f); o.br.assign(static_cast<std::size_t>(total), 0.f);
  std::vector<float> x(static_cast<std::size_t>(total)); for (int i = 0; i < total; ++i) x[static_cast<std::size_t>(i)] = static_cast<float>(amp * std::sin(2 * 3.14159265358979 * 440 * i / 48000.0));
  for (int at = 0; at < total; at += block) { const int n = std::min(block, total - at); const float* in[kInputs] = {}; for (int k : inputs) in[k] = x.data() + at;
    float* spk[kMaxSpeakers]; for (int k = 0; k < kMaxSpeakers; ++k) spk[k] = o.spk[static_cast<std::size_t>(k)].data() + at;
    r.render(in, gain, spk, kMaxSpeakers, o.bl.data() + at, o.br.data() + at, static_cast<std::size_t>(n)); }
  return o;
}
int main() {
  CHECK(kBed + kObjects == 128 && kInputs == 128, "128 inputs");
  CHECK(layouts() == 8 && layoutOf("7.1.4") >= 0 && layoutOf("9.1.6") >= 0 && layout(layoutOf("9.1.6")).n == 16 && layoutOf("nope") == -1, "layouts");
  // THE PAN LAW, every layout: energy 1 everywhere on the sphere, nothing in the LFE, left / right mirror, a sound on a speaker is loudest there
  for (int li = 0; li < layouts(); ++li) { const Layout& L = layout(li);
    for (double az = -180; az <= 180; az += 15) for (double el = -90; el <= 90; el += 15) for (double sp : {0.0, 0.5, 1.0}) {
      double g[kMaxSpeakers], m[kMaxSpeakers]; gains(L, az, el, sp, g); gains(L, -az, el, sp, m); double e = 0; for (int k = 0; k < kMaxSpeakers; ++k) { e += g[k] * g[k]; CHECK(g[k] >= 0 && std::isfinite(g[k]), "gain"); }
      CHECK(std::fabs(e - 1) < 1e-9, "%s az %.0f el %.0f: energy %f", L.id, az, el, e); if (L.lfe >= 0) CHECK(g[L.lfe] == 0, "%s: LFE fed by an object", L.id);
      for (int k = 0; k < L.n; ++k) for (int j = 0; j < L.n; ++j) if (k != L.lfe && j != L.lfe && L.spk[j].az == -L.spk[k].az && L.spk[j].el == L.spk[k].el) CHECK(std::fabs(g[k] - m[j]) < 1e-9, "%s: not mirrored", L.id); }
    for (int k = 0; k < L.n; ++k) { if (k == L.lfe) continue; double g[kMaxSpeakers]; gains(L, L.spk[k].az, L.spk[k].el, 0, g);
      for (int j = 0; j < L.n; ++j) if (j != k) CHECK(g[j] < g[k], "%s: on %s, %s is as loud", L.id, L.spk[k].name, L.spk[j].name); } }
  { const Layout& L = layout(layoutOf("7.1.4")); double lo[kMaxSpeakers], hi[kMaxSpeakers], bk[kMaxSpeakers]; gains(L, 0, 0, 0, lo); gains(L, 0, 80, 0, hi); gains(L, 180, 0, 0, bk);
    double topLo = 0, topHi = 0; for (int k = 8; k < 12; ++k) { topLo += lo[k] * lo[k]; topHi += hi[k] * hi[k]; }
    CHECK(topHi > 0.8 && topLo < 0.2, "overhead: tops carry %.2f up, %.2f at ear level", topHi, topLo);
    CHECK(bk[6] * bk[6] + bk[7] * bk[7] > 0.7 && bk[2] < 0.05, "behind: rears %.2f, centre %.3f", bk[6] * bk[6] + bk[7] * bk[7], bk[2]);
    double one[kMaxSpeakers], all[kMaxSpeakers]; gains(L, -30, 0, 0, one); gains(L, -30, 0, 1, all); CHECK(all[0] < one[0] && all[6] > one[6] && all[1] > one[1], "spread widens"); }
  // THE BED: each bed input comes out of its own speaker in 7.1.2; the LFE only from the LFE
  { Renderer r(48000, 512); r.setLayout(layoutOf("7.1.2")); r.setLimiter(false);
    for (int b = 0; b < kBed; ++b) { for (int k = 0; k < kInputs; ++k) r.setSlot(k, k == b, 0, 0, 1, 0, 0); r.reset(); const Out o = run(r, {b}, 0.5, 9600);
      int loud = 0; for (int k = 1; k < 10; ++k) if (o.rms(k, 4800) > o.rms(loud, 4800)) loud = k; CHECK(loud == b, "bed %s came out of speaker %d", bedName(b), loud);
      if (b == kBedLfe) for (int k = 0; k < 10; ++k) if (k != 3) CHECK(o.rms(k, 4800) < 1e-6, "LFE leaked into %d", k); } }
  // AN OBJECT: all 118 work, its energy is kept (-3 dBFS sine in = the same power over the speakers), distance lowers it, the strip gain scales it
  { Renderer r(48000, 512); r.setLayout(layoutOf("7.1.4")); r.setLimiter(false);
    for (int i : {kBed, kBed + 57, kInputs - 1}) { for (int k = 0; k < kInputs; ++k) r.setSlot(k, k == i, 70, 30, 1, 0, 0); r.reset(); const Out o = run(r, {i}, 0.5, 9600);
      double e = 0; for (int k = 0; k < 12; ++k) e += o.rms(k, 4800) * o.rms(k, 4800); CHECK(std::fabs(db(std::sqrt(e)) - db(0.5 / std::sqrt(2.0))) < 0.05, "object %d: power %f dB", i, db(std::sqrt(e)));
      CHECK(o.rms(3, 4800) < 1e-6, "object in the LFE"); CHECK(r.slotPeak(i) > 0.4 && r.active() == 1, "meter %f active %d", r.slotPeak(i), r.active()); }
    r.setSlot(kInputs - 1, true, 70, 30, 4, 0, 0); r.reset(); const Out far = run(r, {kInputs - 1}, 0.5, 9600); double e = 0; for (int k = 0; k < 12; ++k) e += far.rms(k, 4800) * far.rms(k, 4800);
    CHECK(std::fabs(db(std::sqrt(e)) - db(0.5 / std::sqrt(2.0)) + 12.04) < 0.1, "4 m: %f dB", db(std::sqrt(e)) - db(0.5 / std::sqrt(2.0)));
    std::vector<float> g(kInputs, 1.f); g[kInputs - 1] = 0.5f; r.setSlot(kInputs - 1, true, 70, 30, 1, 0, 0); r.reset(); const Out half = run(r, {kInputs - 1}, 0.5, 9600, 256, g.data()); e = 0; for (int k = 0; k < 12; ++k) e += half.rms(k, 4800) * half.rms(k, 4800);
    CHECK(std::fabs(db(std::sqrt(e)) - db(0.5 / std::sqrt(2.0)) + 6.02) < 0.1, "gain 0.5: %f dB", db(std::sqrt(e)) - db(0.5 / std::sqrt(2.0)));
    // an input that is off is silent, and one that moves does not click (no step larger than the sine's own slope allows, plus a small ramp)
    r.setSlot(kInputs - 1, false, 70, 30, 1, 0, 0); r.reset(); const Out off = run(r, {kInputs - 1}, 0.5, 4800); for (int k = 0; k < 12; ++k) CHECK(off.rms(k) < 1e-9, "off input heard"); }
  { Renderer r(48000, 512); r.setLayout(layoutOf("7.1.4")); r.setLimiter(false); r.setSlot(kBed, true, -90, 0, 1, 0, 0);
    Out o; o.spk.assign(kMaxSpeakers, std::vector<float>(48000, 0.f)); std::vector<float> x(48000); for (int i = 0; i < 48000; ++i) x[static_cast<std::size_t>(i)] = static_cast<float>(0.5 * std::sin(2 * 3.14159265358979 * 100 * i / 48000.0));
    for (int at = 0; at < 48000; at += 256) { r.setSlot(kBed, true, -180 + 360.0 * at / 48000, 20, 1, 0, 0);   // a full turn in a second
      const float* in[kInputs] = {}; in[kBed] = x.data() + at; float* spk[kMaxSpeakers]; for (int k = 0; k < kMaxSpeakers; ++k) spk[k] = o.spk[static_cast<std::size_t>(k)].data() + at; r.render(in, nullptr, spk, kMaxSpeakers, nullptr, nullptr, static_cast<std::size_t>(std::min(256, 48000 - at))); }
    double worst = 0; for (int k = 0; k < 12; ++k) for (int i = 1; i < 48000; ++i) worst = std::max(worst, static_cast<double>(std::fabs(o.spk[static_cast<std::size_t>(k)][static_cast<std::size_t>(i)] - o.spk[static_cast<std::size_t>(k)][static_cast<std::size_t>(i - 1)])));
    CHECK(worst < 0.012, "a moving object clicked: step %f", worst); }   // the 100 Hz sine at 0.5 itself steps 0.0065 a sample
  // 128 AT ONCE: every input on, nothing blows up, the limiter holds -1 dBFS on every speaker and both ears
  { Renderer r(48000, 512); r.setLayout(layoutOf("9.1.6")); r.setBinaural(true); r.setLimiter(true); std::vector<int> all;
    for (int i = 0; i < kInputs; ++i) { r.setSlot(i, true, -180 + 360.0 * i / kInputs, -90 + 180.0 * ((i * 37) % kInputs) / kInputs, 1, 0.2, 0.3); all.push_back(i); }
    r.setReverb(0.5, 0.5); r.setCompressor(0.5); CHECK(r.active() == 128, "active %d", r.active()); const Out o = run(r, all, 0.5, 24000);
    double pk = 0; for (int k = 0; k < 16; ++k) for (float v : o.spk[static_cast<std::size_t>(k)]) { CHECK(std::isfinite(v), "not finite"); pk = std::max(pk, static_cast<double>(std::fabs(v))); }
    double pb = 0; for (float v : o.bl) pb = std::max(pb, static_cast<double>(std::fabs(v))); for (float v : o.br) pb = std::max(pb, static_cast<double>(std::fabs(v)));
    CHECK(pk <= 0.8913 && pk > 0.5, "speakers peak %f", pk); CHECK(pb <= 0.8913 && pb > 0.3, "ears peak %f", pb); CHECK(r.gainReductionDb() < -3, "gain reduction %f", r.gainReductionDb()); }
  // THE EARS: right is louder in the right ear and the other way round; in front both the same; below is not the same sound as above
  { Renderer r(48000, 512); r.setSpeakers(false); r.setBinaural(true); r.setLimiter(false);
    r.setSlot(kBed, true, 90, 0, 1, 0, 0); Out o = run(r, {kBed}, 0.5, 9600); CHECK(Out::rmsOf(o.br, 4800) > 1.15 * Out::rmsOf(o.bl, 4800), "right: L %f R %f", Out::rmsOf(o.bl, 4800), Out::rmsOf(o.br, 4800));
    for (int k = 0; k < kMaxSpeakers; ++k) CHECK(o.rms(k) == 0, "speakers fed while off");
    r.setSlot(kBed, true, -90, 0, 1, 0, 0); r.reset(); o = run(r, {kBed}, 0.5, 9600); CHECK(Out::rmsOf(o.bl, 4800) > 1.15 * Out::rmsOf(o.br, 4800), "left");
    r.setSlot(kBed, true, 0, 0, 1, 0, 0); r.reset(); o = run(r, {kBed}, 0.5, 9600); CHECK(std::fabs(db(Out::rmsOf(o.bl, 4800)) - db(Out::rmsOf(o.br, 4800))) < 0.1, "front");
    auto hf = [&r](double el) { r.setSlot(kBed, true, 0, el, 1, 0, 0); r.reset(); std::vector<float> x(9600), l(9600, 0.f), rr(9600, 0.f); for (int i = 0; i < 9600; ++i) x[static_cast<std::size_t>(i)] = static_cast<float>(0.5 * std::sin(2 * 3.14159265358979 * 5800 * i / 48000.0));
      for (int at = 0; at < 9600; at += 256) { const float* in[kInputs] = {}; in[kBed] = x.data() + at; r.render(in, nullptr, nullptr, 0, l.data() + at, rr.data() + at, 256u < 9600u - static_cast<unsigned>(at) ? 256u : 9600u - static_cast<unsigned>(at)); } return db(Out::rmsOf(l, 4800)); };
    CHECK(std::fabs(hf(-80) - hf(80)) > 0.5, "below and above sound the same at 5.8 kHz: %f %f", hf(-80), hf(80));
    r.setSlot(kBedLfe, true, 0, 0, 1, 0, 0); r.setSlot(kBed, false, 0, 0, 1, 0, 0); r.reset(); o = run(r, {kBedLfe}, 0.5, 9600); CHECK(std::fabs(db(Out::rmsOf(o.bl, 4800)) - db(0.5 / std::sqrt(2.0)) + 3.01) < 0.05, "LFE in the ears"); }
  // THE MASTER: level, LFE level, compressor (quieter loud, gain reduction shown), room (a tail after the sound stops, none with ROOM at 0)
  { Renderer r(48000, 512); r.setLayout(layoutOf("5.1")); r.setLimiter(false); r.setSlot(2, true, 0, 0, 1, 0, 0); r.setSlot(kBedLfe, true, 0, 0, 1, 0, 0);
    Out a = run(r, {2, kBedLfe}, 0.25, 9600); r.setMasterDb(-6); r.setLfeDb(-6); r.reset(); Out b = run(r, {2, kBedLfe}, 0.25, 9600);
    CHECK(std::fabs(db(b.rms(2, 4800)) - db(a.rms(2, 4800)) + 6) < 0.05, "master -6: %f", db(b.rms(2, 4800)) - db(a.rms(2, 4800))); CHECK(std::fabs(db(b.rms(3, 4800)) - db(a.rms(3, 4800)) + 12) < 0.05, "LFE -6 and master -6");
    r.setMasterDb(0); r.setLfeDb(0); r.setSlot(kBedLfe, false, 0, 0, 1, 0, 0); r.setCompressor(1.0); r.reset(); Out c = run(r, {2}, 0.9, 24000); r.setCompressor(0); r.reset(); Out d = run(r, {2}, 0.9, 24000);
    CHECK(c.rms(2, 12000) < d.rms(2, 12000) * 0.8 && r.gainReductionDb() == 0, "compressor: %f against %f", c.rms(2, 12000), d.rms(2, 12000));
    r.setCompressor(1.0); r.reset(); run(r, {2}, 0.9, 9600); CHECK(r.gainReductionDb() < -3, "gain reduction meter %f", r.gainReductionDb()); r.setCompressor(0);
    auto tail = [&r](double room, double amt) { r.setSlot(kBed, true, -60, 0, 1, 0, room); r.setSlot(2, false, 0, 0, 1, 0, 0); r.setReverb(amt, 0.6); r.reset(); run(r, {kBed}, 0.5, 9600); Out o = run(r, {}, 0.5, 9600); double e = 0; for (int k = 0; k < 6; ++k) e += o.rms(k, 2400); return e; };
    CHECK(tail(0.8, 0.8) > 1e-4, "no reverb tail: %g", tail(0.8, 0.8)); CHECK(tail(0.0, 0.8) < 1e-7 && tail(0.8, 0.0) < 1e-7, "a tail with the room off: %g %g", tail(0.0, 0.8), tail(0.8, 0.0)); }
  // big and odd blocks give the same sound as small ones (the renderer splits what is larger than its own block)
  { Renderer a(48000, 128), b(48000, 4096); for (Renderer* r : {&a, &b}) { r->setLayout(layoutOf("7.1.4")); r->setSlot(kBed + 3, true, 40, 10, 1.5, 0.1, 0); r->setLimiter(false); }
    const Out x = run(a, {kBed + 3}, 0.5, 6000, 1000), y = run(b, {kBed + 3}, 0.5, 6000, 1000); double worst = 0; for (int k = 0; k < 12; ++k) for (int i = 2000; i < 6000; ++i) worst = std::max(worst, static_cast<double>(std::fabs(x.spk[static_cast<std::size_t>(k)][static_cast<std::size_t>(i)] - y.spk[static_cast<std::size_t>(k)][static_cast<std::size_t>(i)])));
    CHECK(worst < 1e-6, "block size changes the sound: %g", worst); }
  // CINEMA PAN 3D, the effect: in the catalogue, moves the sound, keeps a dry signal at MIX 0, never above -1 dBFS with LIMIT on
  { bool listed = false; for (const auto& k : catalog()) listed = listed || k.first == "cinema"; CHECK(listed, "not in the catalogue"); auto e = make("cinema", 48000); CHECK(e && std::string(e->name()) == "CINEMA PAN 3D" && e->params().size() == 11, "effect");
    auto level = [](Effect& fx, double amp, double* r) { std::vector<float> L(24000), R(24000); for (int i = 0; i < 24000; ++i) L[static_cast<std::size_t>(i)] = R[static_cast<std::size_t>(i)] = static_cast<float>(amp * std::sin(2 * 3.14159265358979 * 440 * i / 48000.0));
      for (int i = 0; i < 24000; i += 480) fx.process(L.data() + i, R.data() + i, 480); double pk = 0; for (float v : L) pk = std::max(pk, static_cast<double>(std::fabs(v))); for (float v : R) pk = std::max(pk, static_cast<double>(std::fabs(v)));
      *r = Out::rmsOf(R, 12000); (void)pk; return Out::rmsOf(L, 12000); };
    double r = 0; e->set("azimuth", 0.75); double l = level(*e, 0.3, &r); CHECK(r > 1.15 * l, "right in the ears: %f %f", l, r);
    e->set("render", 1.0); e->set("azimuth", 0.25); e->set("width", 0); l = level(*e, 0.3, &r); CHECK(l > 3 * r, "left on the speakers: %f %f", l, r);
    e->set("azimuth", 0.5); l = level(*e, 0.3, &r); CHECK(std::fabs(db(l) - db(r)) < 0.1 && std::fabs(db(l) - db(0.3 / std::sqrt(2.0))) < 0.2, "front on the speakers: %f dB against %f", db(l), db(0.3 / std::sqrt(2.0)));
    e->setMix(0); l = level(*e, 0.3, &r); CHECK(std::fabs(l - 0.3 / std::sqrt(2.0)) < 1e-4, "MIX 0 is not dry"); e->setMix(1);
    e->set("master", 1.0); std::vector<float> L(9600, 0.9f), R(9600, 0.9f); e->process(L.data(), R.data(), 9600); double pk = 0; for (float v : L) pk = std::max(pk, static_cast<double>(std::fabs(v))); CHECK(pk <= 0.8913, "limit: %f", pk);
    CHECK(e->text("azimuth", 0.5) == "FRONT" && e->text("elevation", 1.0) == "90° UP" && e->text("elevation", 0.0) == "90° DOWN" && e->text("render", 0) == "BINAURAL" && e->text("render", 1) == "STEREO", "texts");
    e->setBypass(true); std::vector<float> a(256, 0.25f), b2(256, -0.25f); e->process(a.data(), b2.data(), 256); CHECK(a[100] == 0.25f && b2[100] == -0.25f, "bypass"); }
  std::printf("%s: %d checks, %d failed\n", fails ? "FAILED" : "ok", checks, fails); return fails ? 1 : 0;
}
