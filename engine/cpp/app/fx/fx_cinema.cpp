// CINEMA 128 (see cinema.hpp): the layouts, the pan law, the renderer with its master section, and CINEMA PAN 3D.
#include "fx/cinema.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace am::fx::cinema {
namespace {
constexpr double kPi = 3.14159265358979323846, kD2R = kPi / 180;
constexpr double kCeiling = 0.8912509381337456;   // -1 dBFS
double lin(double db) { return std::pow(10.0, db / 20.0); }
std::string fmt(const char* f, double v) { char b[40]; std::snprintf(b, sizeof b, f, v); return b; }

// The speaker places follow the usual room: fronts at 30 degrees, wides at 60, sides at 90 (110 without rears), rears at 150 (135 in
// 5.1.x style tops), heights at 45 degrees up (the middle pair straight to the sides at 60 up).
const Layout kLayouts[] = {
  {"2.0", "STEREO 2.0", 2, -1, {{"L", -30, 0}, {"R", 30, 0}}},
  {"5.1", "5.1", 6, 3, {{"L", -30, 0}, {"R", 30, 0}, {"C", 0, 0}, {"LFE", 0, 0}, {"Ls", -110, 0}, {"Rs", 110, 0}}},
  {"5.1.2", "5.1.2", 8, 3, {{"L", -30, 0}, {"R", 30, 0}, {"C", 0, 0}, {"LFE", 0, 0}, {"Ls", -110, 0}, {"Rs", 110, 0}, {"Ltm", -90, 60}, {"Rtm", 90, 60}}},
  {"5.1.4", "5.1.4", 10, 3, {{"L", -30, 0}, {"R", 30, 0}, {"C", 0, 0}, {"LFE", 0, 0}, {"Ls", -110, 0}, {"Rs", 110, 0}, {"Ltf", -45, 45}, {"Rtf", 45, 45}, {"Ltr", -135, 45}, {"Rtr", 135, 45}}},
  {"7.1", "7.1", 8, 3, {{"L", -30, 0}, {"R", 30, 0}, {"C", 0, 0}, {"LFE", 0, 0}, {"Lss", -90, 0}, {"Rss", 90, 0}, {"Lrs", -150, 0}, {"Rrs", 150, 0}}},
  {"7.1.2", "7.1.2", 10, 3, {{"L", -30, 0}, {"R", 30, 0}, {"C", 0, 0}, {"LFE", 0, 0}, {"Lss", -90, 0}, {"Rss", 90, 0}, {"Lrs", -150, 0}, {"Rrs", 150, 0}, {"Ltm", -90, 60}, {"Rtm", 90, 60}}},
  {"7.1.4", "7.1.4", 12, 3, {{"L", -30, 0}, {"R", 30, 0}, {"C", 0, 0}, {"LFE", 0, 0}, {"Lss", -90, 0}, {"Rss", 90, 0}, {"Lrs", -150, 0}, {"Rrs", 150, 0}, {"Ltf", -45, 45}, {"Rtf", 45, 45}, {"Ltr", -135, 45}, {"Rtr", 135, 45}}},
  {"9.1.6", "9.1.6", 16, 3, {{"L", -30, 0}, {"R", 30, 0}, {"C", 0, 0}, {"LFE", 0, 0}, {"Lw", -60, 0}, {"Rw", 60, 0}, {"Lss", -90, 0}, {"Rss", 90, 0}, {"Lrs", -150, 0}, {"Rrs", 150, 0},
                              {"Ltf", -45, 45}, {"Rtf", 45, 45}, {"Ltm", -90, 60}, {"Rtm", 90, 60}, {"Ltr", -135, 45}, {"Rtr", 135, 45}}},
};
constexpr int kLayoutN = static_cast<int>(sizeof kLayouts / sizeof kLayouts[0]);
const Speaker kBedPlaces[kBed] = {{"L", -30, 0}, {"R", 30, 0}, {"C", 0, 0}, {"LFE", 0, 0}, {"Lss", -90, 0}, {"Rss", 90, 0}, {"Lrs", -150, 0}, {"Rrs", 150, 0}, {"Ltm", -90, 60}, {"Rtm", 90, 60}};

void unit(double az, double el, double v[3]) { const double a = az * kD2R, e = el * kD2R; v[0] = std::sin(a) * std::cos(e); v[1] = std::cos(a) * std::cos(e); v[2] = std::sin(e); }
// THE FOCUS of a layout: the power p of ((1 + cos angle) / 2) ^ p at which a sound exactly on a speaker leaves about -12 dB in that
// speaker's nearest neighbour. Close speakers (9.1.6) give a tight p, a sparse room (5.1) a wide one, so a pan never jumps across a gap.
double focusOf(const Layout& l) {
  double sum = 0; int n = 0;
  for (int i = 0; i < l.n; ++i) { if (i == l.lfe) continue; double a[3]; unit(l.spk[i].az, l.spk[i].el, a); double best = -1;
    for (int j = 0; j < l.n; ++j) { if (j == i || j == l.lfe) continue; double b[3]; unit(l.spk[j].az, l.spk[j].el, b); best = std::max(best, a[0] * b[0] + a[1] * b[1] + a[2] * b[2]); }
    sum += std::acos(std::clamp(best, -1.0, 1.0)); ++n; }
  const double c = n ? std::cos(sum / n) : 0, base = (1 + c) / 2;
  return base > 0 && base < 1 ? std::clamp(std::log(0.25) / std::log(base), 2.0, 24.0) : 8.0;
}
}  // namespace

int layouts() { return kLayoutN; }
const Layout& layout(int i) { return kLayouts[i < 0 || i >= kLayoutN ? kLayoutN - 1 : i]; }
int layoutOf(const char* id) { for (int i = 0; i < kLayoutN; ++i) if (id && std::strcmp(id, kLayouts[i].id) == 0) return i; return -1; }
const Speaker& bedPlace(int bed) { return kBedPlaces[bed < 0 || bed >= kBed ? 0 : bed]; }
const char* bedName(int bed) { return bedPlace(bed).name; }

void gains(const Layout& l, double az, double el, double spread, double out[kMaxSpeakers]) {
  double v[3]; unit(az, el, v); const double tight = focusOf(l), p = 1.0 + (tight - 1.0) * (1 - std::clamp(spread, 0.0, 1.0)); double sum = 0;
  for (int i = 0; i < kMaxSpeakers; ++i) out[i] = 0;
  for (int i = 0; i < l.n; ++i) { if (i == l.lfe) continue; double s[3]; unit(l.spk[i].az, l.spk[i].el, s);
    out[i] = std::pow(std::clamp((1 + v[0] * s[0] + v[1] * s[1] + v[2] * s[2]) / 2, 0.0, 1.0), p); sum += out[i] * out[i]; }
  const double g = sum > 0 ? 1 / std::sqrt(sum) : 0; for (int i = 0; i < l.n; ++i) out[i] *= g;
}

// ---------------------------------------------------------------- the renderer
Renderer::Renderer(double fs, int maxBlock) { for (auto& a : slotPk_) a.store(0); for (auto& a : spkPk_) a.store(0); binPk_[0].store(0); binPk_[1].store(0); setSampleRate(fs, maxBlock); }
void Renderer::setSampleRate(double fs, int maxBlock) {
  fs_ = fs > 0 ? fs : 48000; max_ = std::clamp(maxBlock, 16, 1 << 16); const std::size_t n = static_cast<std::size_t>(max_);
  for (auto& b : bus_) b.assign(n, 0.f); bl_.assign(n, 0.f); br_.assign(n, 0.f); sl_.assign(n, 0.f); sr_.assign(n, 0.f);
  ears_.assign(kInputs, Ears()); for (auto& e : ears_) e.setSampleRate(fs_);
  rv_ = std::make_unique<Reverb>(fs_); rv_->setMix(1.0); rvDirty_.store(true); reset();
}
void Renderer::reset() { for (auto& e : ears_) e.reset(); for (auto& s : s_) s = S(); if (rv_) rv_->reset(); dSpk_ = Dyn(); dBin_ = Dyn(); }
void Renderer::setLayout(int i) { layout_.store(std::clamp(i, 0, kLayoutN - 1)); }
void Renderer::setSlot(int i, bool on, double az, double el, double dist, double spread, double room) {
  if (i < 0 || i >= kInputs) return; P& p = p_[i];
  while (az > 180) az -= 360; while (az < -180) az += 360;
  p.on.store(on); p.az.store(az); p.el.store(std::clamp(el, -90.0, 90.0)); p.dist.store(std::clamp(dist, 0.1, 100.0)); p.spread.store(clamp(spread)); p.room.store(clamp(room));
  p.rev.fetch_add(1); int n = 0; for (const P& q : p_) n += q.on.load() ? 1 : 0; active_.store(n);
}
Renderer::Slot Renderer::slot(int i) const { if (i < 0 || i >= kInputs) return {false, 0, 0, 1, 0, 0}; const P& p = p_[i];
  if (i < kBed) return {p.on.load(), kBedPlaces[i].az, kBedPlaces[i].el, 1, 0, p.room.load()};
  return {p.on.load(), p.az.load(), p.el.load(), p.dist.load(), p.spread.load(), p.room.load()}; }

void Renderer::render(const float* const* in, const float* gain, float* const* spk, int nSpk, float* binL, float* binR, std::size_t frames) {
  std::size_t off = 0; while (off < frames) { const std::size_t n = std::min(frames - off, static_cast<std::size_t>(max_)); chunk(in, gain, spk, nSpk, binL, binR, off, n); off += n; }
}

void Renderer::master(float* const* ch, int nc, std::size_t frames, Dyn& d, double amt, bool lim, double gMaster, bool meter) {
  const double aAtk = 1 - std::exp(-1.0 / (0.005 * fs_)), aRel = 1 - std::exp(-1.0 / (0.150 * fs_)), aLim = 1 - std::exp(-1.0 / (0.080 * fs_));
  const double thr = lin(-6 - 18 * amt), slope = amt > 0 ? 1 - 1 / (1 + 3 * amt) : 0, makeup = lin(4 * amt); double worst = 1;
  for (std::size_t j = 0; j < frames; ++j) {
    double pk = 0; for (int c = 0; c < nc; ++c) { const double a = std::fabs(ch[c][j]); if (a > pk) pk = a; } pk *= gMaster;
    d.env += (pk > d.env ? aAtk : aRel) * (pk - d.env);
    double g = gMaster;
    if (amt > 0) { const double over = d.env > thr ? d.env / thr : 1; g *= std::pow(over, -slope) * makeup; if (over > 1) worst = std::min(worst, std::pow(over, -slope)); }
    if (lim) { const double p2 = pk / gMaster * g, want = p2 > kCeiling ? kCeiling / p2 : 1; d.lim = want < d.lim ? want : d.lim + aLim * (1 - d.lim); if (d.lim > want) d.lim = want; g *= d.lim; worst = std::min(worst, d.lim); }
    const float gf = static_cast<float>(g); for (int c = 0; c < nc; ++c) ch[c][j] *= gf;
  }
  if (meter) grDb_.store(20 * std::log10(std::max(worst, 1e-6)), std::memory_order_relaxed);
}

void Renderer::chunk(const float* const* in, const float* gain, float* const* spk, int nSpk, float* binL, float* binR, std::size_t off, std::size_t n) {
  const int li = layout_.load(); const Layout& L = layout(li);
  const bool wantSpk = spkOn_.load() && spk && nSpk > 0, wantBin = binOn_.load() && binL && binR;
  const double rvAmt = rvAmt_.load(), lfeG = lin(lfeDb_.load()), inv = 1.0 / static_cast<double>(n);
  for (int k = 0; k < L.n; ++k) std::fill(bus_[k].begin(), bus_[k].begin() + static_cast<std::ptrdiff_t>(n), 0.f);
  std::fill(bl_.begin(), bl_.begin() + static_cast<std::ptrdiff_t>(n), 0.f); std::fill(br_.begin(), br_.begin() + static_cast<std::ptrdiff_t>(n), 0.f);
  std::fill(sl_.begin(), sl_.begin() + static_cast<std::ptrdiff_t>(n), 0.f); std::fill(sr_.begin(), sr_.begin() + static_cast<std::ptrdiff_t>(n), 0.f);
  bool anyRoom = false;
  for (int i = 0; i < kInputs; ++i) {
    P& p = p_[i]; S& s = s_[i]; const bool on = p.on.load(std::memory_order_relaxed) && in && in[i];
    if (!on && !s.wasOn) { const double pk = slotPk_[i].load(std::memory_order_relaxed); if (pk > 1e-6) slotPk_[i].store(pk * 0.8, std::memory_order_relaxed); continue; }
    const unsigned rev = p.rev.load(std::memory_order_relaxed);
    if (rev != s.seen || s.layout != li) {   // the place changed (or the room did): this input's share of every speaker, and its ears
      s.seen = rev; s.layout = li; const bool bed = i < kBed; const double az = bed ? kBedPlaces[i].az : p.az.load(), el = bed ? kBedPlaces[i].el : p.el.load();
      if (i == kBedLfe) { for (double& g : s.g) g = 0; if (L.lfe >= 0) s.g[L.lfe] = 1; else { s.g[0] = s.g[1] = 0.5; } s.dg = 1; s.pan = 0; }   // no LFE speaker: quietly into the fronts
      else { gains(L, az, el, bed ? 0 : p.spread.load(), s.g); s.dg = bed ? 1 : std::min(1.0, 1.0 / p.dist.load()); s.pan = std::sin(az * kD2R) * std::cos(el * kD2R); ears_[static_cast<std::size_t>(i)].place(az, el); }
      s.room = p.room.load(); if (!s.placed) { for (int k = 0; k < kMaxSpeakers; ++k) s.cur[k] = 0; s.placed = true; }
    }
    const float* x = in && in[i] ? in[i] + off : nullptr; if (!x) { s.wasOn = false; s.level = 0; for (double& c : s.cur) c = 0; continue; }
    const double gi = on ? (gain ? gain[i] : 1.0) * s.dg : 0.0; double tgt[kMaxSpeakers];
    for (int k = 0; k < kMaxSpeakers; ++k) tgt[k] = gi * s.g[k];
    float pk = 0; for (std::size_t j = 0; j < n; ++j) { const float a = std::fabs(x[j]); if (a > pk) pk = a; }
    { const double shown = pk * gi, prev = slotPk_[i].load(std::memory_order_relaxed) * 0.8; slotPk_[i].store(shown > prev ? shown : prev, std::memory_order_relaxed); }
    if (wantSpk) for (int k = 0; k < L.n; ++k) { const double a = s.cur[k], b = tgt[k]; if (a == 0 && b == 0) continue; float* o = bus_[k].data(); const double d = (b - a) * inv;
      for (std::size_t j = 0; j < n; ++j) o[j] += static_cast<float>(x[j] * (a + d * static_cast<double>(j + 1))); }
    for (int k = 0; k < kMaxSpeakers; ++k) s.cur[k] = tgt[k];
    const double la = s.wasOn ? s.level : 0;
    const double lb = gi, ld = (lb - la) * inv;
    if (wantBin && (la != 0 || lb != 0)) {
      if (i == kBedLfe) { for (std::size_t j = 0; j < n; ++j) { const float v = static_cast<float>(x[j] * (la + ld * static_cast<double>(j + 1)) * 0.7071 * lfeG); bl_[j] += v; br_[j] += v; } }
      else { Ears& e = ears_[static_cast<std::size_t>(i)]; for (std::size_t j = 0; j < n; ++j) { float l, r; e.run(static_cast<float>(x[j] * (la + ld * static_cast<double>(j + 1))), l, r); bl_[j] += l; br_[j] += r; } }
    }
    if (rvAmt > 0 && s.room > 0 && i != kBedLfe && (la != 0 || lb != 0)) { anyRoom = true; const double gl = s.room * std::sqrt(0.5 * (1 - s.pan)), gr = s.room * std::sqrt(0.5 * (1 + s.pan));
      for (std::size_t j = 0; j < n; ++j) { const double v = x[j] * (la + ld * static_cast<double>(j + 1)); sl_[j] += static_cast<float>(v * gl); sr_[j] += static_cast<float>(v * gr); } }
    s.level = lb; s.wasOn = on;
  }
  // THE ROOM: one plate for the whole stage, heard from the speakers of each side (not the centre, not the LFE) and around both ears
  if (rvAmt > 0 && rv_) {
    if (rvDirty_.exchange(false)) { rv_->set("decay", rvDecay_.load()); rv_->set("damp", 0.45); rv_->set("pre", 0.08); rv_->set("width", 1.0); }
    (void)anyRoom; rv_->process(sl_.data(), sr_.data(), n);   // always runs while ROOM is up, so its tail rings out
    if (wantSpk) { int nl = 0, nr = 0; for (int k = 0; k < L.n; ++k) { if (k == L.lfe) continue; if (L.spk[k].az < -1) ++nl; else if (L.spk[k].az > 1) ++nr; }
      const float gl = nl ? static_cast<float>(rvAmt / std::sqrt(static_cast<double>(nl))) : 0.f, gr = nr ? static_cast<float>(rvAmt / std::sqrt(static_cast<double>(nr))) : 0.f;
      for (int k = 0; k < L.n; ++k) { if (k == L.lfe) continue; float* o = bus_[k].data(); if (L.spk[k].az < -1) for (std::size_t j = 0; j < n; ++j) o[j] += sl_[j] * gl; else if (L.spk[k].az > 1) for (std::size_t j = 0; j < n; ++j) o[j] += sr_[j] * gr; } }
    if (wantBin) { const float g = static_cast<float>(rvAmt); for (std::size_t j = 0; j < n; ++j) { bl_[j] += sl_[j] * g; br_[j] += sr_[j] * g; } }
  }
  const double amt = comp_.load(), gM = lin(masterDb_.load()); const bool lim = limOn_.load();
  if (wantSpk) {
    if (L.lfe >= 0 && lfeG != 1.0) { float* o = bus_[L.lfe].data(); const float g = static_cast<float>(lfeG); for (std::size_t j = 0; j < n; ++j) o[j] *= g; }
    float* ch[kMaxSpeakers]; for (int k = 0; k < L.n; ++k) ch[k] = bus_[k].data(); master(ch, L.n, n, dSpk_, amt, lim, gM, true);
    for (int k = 0; k < L.n; ++k) { float pk = 0; const float* o = bus_[k].data(); for (std::size_t j = 0; j < n; ++j) { const float a = std::fabs(o[j]); if (a > pk) pk = a; }
      const double prev = spkPk_[k].load(std::memory_order_relaxed) * 0.8; spkPk_[k].store(pk > prev ? pk : prev, std::memory_order_relaxed); }
    for (int k = L.n; k < kMaxSpeakers; ++k) spkPk_[k].store(0, std::memory_order_relaxed);
  }
  if (spk) for (int k = 0; k < nSpk; ++k) { if (!spk[k]) continue; if (wantSpk && k < L.n) std::memcpy(spk[k] + off, bus_[k].data(), n * sizeof(float)); else std::memset(spk[k] + off, 0, n * sizeof(float)); }
  if (wantBin) {
    float* ch[2] = {bl_.data(), br_.data()}; master(ch, 2, n, dBin_, amt, lim, gM, !wantSpk);
    for (int c = 0; c < 2; ++c) { float pk = 0; for (std::size_t j = 0; j < n; ++j) { const float a = std::fabs(ch[c][j]); if (a > pk) pk = a; } const double prev = binPk_[c].load(std::memory_order_relaxed) * 0.8; binPk_[c].store(pk > prev ? pk : prev, std::memory_order_relaxed); }
    for (std::size_t j = 0; j < n; ++j) { binL[off + j] += bl_[j]; binR[off + j] += br_[j]; }
  }
}

// ---------------------------------------------------------------- CINEMA PAN 3D
namespace { const Multi::Def kCp[] = {{"azimuth", "AZIMUTH", 0.5}, {"elevation", "ELEVATION", 0.5}, {"distance", "DISTANCE", 0.19}, {"spread", "SPREAD", 0.0}, {"width", "WIDTH", 0.17},
  {"room", "ROOM", 0.0}, {"decay", "DECAY", 0.4}, {"comp", "COMP", 0.0}, {"limit", "LIMIT", 1.0}, {"master", "MASTER", 0.5}, {"render", "RENDER", 0.0}}; }
CinemaPan::CinemaPan(double fs) : Multi(fs, kCp, 11), r_(fs_, 4096) { a_.assign(4096, 0.f); b_.assign(4096, 0.f); ol_.assign(4096, 0.f); or_.assign(4096, 0.f); r_.setLayout(layoutOf("2.0")); }
void CinemaPan::setSampleRate(double fs) { fs_ = fs > 0 ? fs : 48000; r_.setSampleRate(fs_, 4096); dirty_ = true; }
void CinemaPan::reset() { r_.reset(); dirty_ = true; }
std::string CinemaPan::text(const std::string& id, double v) const { v = v < 0 ? 0 : v > 1 ? 1 : v; const int i = index(id);
  if (i == 0) { const double a = azOf(v); return std::fabs(a) < 0.5 ? "FRONT" : std::fabs(std::fabs(a) - 180) < 0.5 ? "BEHIND" : fmt(a > 0 ? "%.0f° R" : "%.0f° L", std::fabs(a)); }
  if (i == 1) { const double e = elOf(v); return std::fabs(e) < 0.5 ? "EAR LEVEL" : fmt(e > 0 ? "%.0f° UP" : "%.0f° DOWN", std::fabs(e)); }
  if (i == 2) return fmt("%.1f m", distOf(v)); if (i == 4) return fmt("%.0f°", v * 180); if (i == 6) return fmt("%.1f s", 0.3 + v * v * 11.7);
  if (i == 8) return v < 0.5 ? "OFF" : "ON"; if (i == 9) return fmt("%+.1f dB", (v - 0.5) * 24); if (i == 10) return v < 0.5 ? "BINAURAL" : "STEREO"; return fmt("%.0f %%", v * 100); }
void CinemaPan::apply() { const double az = azOf(k_[0]), el = elOf(k_[1]), d = distOf(k_[2]), w = k_[4] * 180 / 2; const bool bin = k_[10] < 0.5;
  r_.setSlot(kBed, true, az - w, el, d, k_[3], k_[5]); r_.setSlot(kBed + 1, true, az + w, el, d, k_[3], k_[5]);
  r_.setReverb(k_[5] > 0 ? 1.0 : 0.0, k_[6]); r_.setCompressor(k_[7]); r_.setLimiter(k_[8] >= 0.5); r_.setMasterDb((k_[9] - 0.5) * 24); r_.setBinaural(bin); r_.setSpeakers(!bin); }
void CinemaPan::process(float* L, float* R, std::size_t n) {
  if (bypass_.load()) return;
  if (dirty_.exchange(false)) apply();
  const double wet = mix_.load(); const bool bin = r_.binaural(); std::size_t off = 0;
  while (off < n) { const std::size_t m = std::min<std::size_t>(n - off, a_.size());
    for (std::size_t j = 0; j < m; ++j) { a_[j] = L[off + j] * 0.7071f; b_[j] = R[off + j] * 0.7071f; ol_[j] = or_[j] = 0.f; }   // two objects carrying one programme: -3 dB each
    const float* in[kInputs] = {}; in[kBed] = a_.data(); in[kBed + 1] = b_.data(); float* spk[2] = {ol_.data(), or_.data()};
    if (bin) r_.render(in, nullptr, nullptr, 0, ol_.data(), or_.data(), m); else r_.render(in, nullptr, spk, 2, nullptr, nullptr, m);
    for (std::size_t j = 0; j < m; ++j) { L[off + j] = static_cast<float>(L[off + j] + (ol_[j] - L[off + j]) * wet); R[off + j] = static_cast<float>(R[off + j] + (or_[j] - R[off + j]) * wet); }
    off += m; }
}

}  // namespace am::fx::cinema
