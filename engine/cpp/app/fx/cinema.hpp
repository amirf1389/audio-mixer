// CINEMA 128: an object-based 3D pan stage. 128 inputs: a 7.1.2 BED (10 channels with fixed places: L R C LFE Lss Rss Lrs Rrs Ltm Rtm)
// and 118 OBJECTS, each placed anywhere on the full sphere around the listener (azimuth -180 .. 180, 0 in front, + to the right;
// elevation -90 .. 90: all the way round and all the way over and under, "720 degrees"), with distance, spread and a room send.
// Rendered to a SPEAKER layout (2.0 .. 9.1.6, up to 16 channels) and / or to two ears (BINAURAL, the ear model of fx.hpp), then a
// MASTER section on what comes out: room REVERB, a linked COMPRESSOR, the master level and a linked LIMITER (ceiling -1 dBFS).
// Our own renderer: it is laid out like the object formats of cinema, it is not a licensed Dolby Atmos renderer and it writes no
// Dolby Atmos master. Audio thread: render() only; everything else is the interface thread and reaches it through atomics.
#pragma once
#include <atomic>
#include <cmath>
#include <cstddef>
#include <string>
#include <memory>
#include <vector>

#include "fx/fx.hpp"
#include "fx/speakers.hpp"

namespace am::fx::cinema {

inline constexpr int kInputs = 128, kBed = 10, kObjects = kInputs - kBed, kMaxSpeakers = 16, kBedLfe = 3;
struct Layout { const char* id; const char* name; int n; int lfe; Speaker spk[kMaxSpeakers]; };   // lfe: the index of the LFE channel, -1 = none
int layouts();
const Layout& layout(int i);          // 0 .. layouts() - 1 (out of range: the last)
int layoutOf(const char* id);         // -1 = unknown
const Speaker& bedPlace(int bed);     // where each of the 10 bed channels sits (the LFE has no direction)
const char* bedName(int bed);

// how much of a sound at that direction each speaker of the layout gets: power-normalised (the squares sum to 1) over the speakers
// with a direction; the LFE gets nothing. spread 0 = as tight as the layout allows, 1 = the whole room.
void gains(const Layout& l, double azDeg, double elDeg, double spread, double out[kMaxSpeakers]);

class Renderer {
 public:
  explicit Renderer(double fs = 48000, int maxBlock = 4096);
  void setSampleRate(double fs, int maxBlock = 4096);   // not while render() runs
  void reset();
  // the stage
  void setLayout(int i);
  int layoutIndex() const { return layout_.load(); }
  void setSpeakers(bool on) { spkOn_.store(on); }   // feed the speaker channels
  void setBinaural(bool on) { binOn_.store(on); }   // feed the two ears
  bool speakers() const { return spkOn_.load(); }
  bool binaural() const { return binOn_.load(); }
  // an input (0 .. 9 the bed: only `on` and `room` count, the place is the bed's own; 10 .. 127 the objects)
  void setSlot(int i, bool on, double azDeg, double elDeg, double distM, double spread, double room);
  struct Slot { bool on; double az, el, dist, spread, room; };
  Slot slot(int i) const;
  // the master section (0 .. 1 knobs)
  void setReverb(double amount, double decay) { rvAmt_.store(clamp(amount)); rvDecay_.store(clamp(decay)); rvDirty_.store(true); }
  void setCompressor(double amount) { comp_.store(clamp(amount)); }     // 0 = off .. 1 = threshold -24 dB, ratio 4
  void setLimiter(bool on) { limOn_.store(on); }
  void setMasterDb(double db) { masterDb_.store(db < -60 ? -60 : db > 12 ? 12 : db); }
  void setLfeDb(double db) { lfeDb_.store(db < -60 ? -60 : db > 12 ? 12 : db); }
  double reverbAmount() const { return rvAmt_.load(); }
  double reverbDecay() const { return rvDecay_.load(); }
  double compressor() const { return comp_.load(); }
  bool limiter() const { return limOn_.load(); }
  double masterDb() const { return masterDb_.load(); }
  double lfeDb() const { return lfeDb_.load(); }
  // AUDIO THREAD. in: kInputs pointers (nullptr = nothing on that input); gain: kInputs linear gains or nullptr (all 1).
  // spk: nSpk blocks, overwritten (channels beyond the layout are cleared); binL / binR: the ears are ADDED to them (nullptr = not wanted).
  void render(const float* const* in, const float* gain, float* const* spk, int nSpk, float* binL, float* binR, std::size_t frames);
  // meters (peaks decay; read from any thread)
  double slotPeak(int i) const { return i >= 0 && i < kInputs ? slotPk_[i].load(std::memory_order_relaxed) : 0; }
  double speakerPeak(int k) const { return k >= 0 && k < kMaxSpeakers ? spkPk_[k].load(std::memory_order_relaxed) : 0; }
  double earPeak(int side) const { return binPk_[side ? 1 : 0].load(std::memory_order_relaxed); }
  double gainReductionDb() const { return grDb_.load(std::memory_order_relaxed); }   // of the speakers' compressor + limiter (<= 0)
  int active() const { return active_.load(std::memory_order_relaxed); }            // inputs that are on
 private:
  static double clamp(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
  struct P { std::atomic<bool> on{false}; std::atomic<double> az{0}, el{0}, dist{1}, spread{0}, room{0}; std::atomic<unsigned> rev{1}; };
  struct S { unsigned seen = 0; int layout = -1; double g[kMaxSpeakers] = {}, cur[kMaxSpeakers] = {}, dg = 1, room = 0, pan = 0, level = 0; bool placed = false, wasOn = false; };
  struct Dyn { double env = 0, lim = 1; };   // one linked compressor + limiter
  void chunk(const float* const* in, const float* gain, float* const* spk, int nSpk, float* binL, float* binR, std::size_t off, std::size_t n);
  void master(float* const* ch, int n, std::size_t frames, Dyn& d, double amt, bool lim, double gMaster, bool meter);
  double fs_ = 48000; int max_ = 4096;
  P p_[kInputs]; S s_[kInputs]; std::vector<Ears> ears_;
  std::atomic<int> layout_{0}, active_{0}; std::atomic<bool> spkOn_{true}, binOn_{false}, limOn_{true}, rvDirty_{true};
  std::atomic<double> rvAmt_{0}, rvDecay_{0.4}, comp_{0}, masterDb_{0}, lfeDb_{0};
  std::unique_ptr<Reverb> rv_; Dyn dSpk_, dBin_;
  std::vector<float> bus_[kMaxSpeakers], bl_, br_, sl_, sr_;
  std::atomic<double> slotPk_[kInputs], spkPk_[kMaxSpeakers], binPk_[2], grDb_{0};
};

// CINEMA PAN 3D: the same stage as one effect for a channel's rack and as a VST3 plug-in (AmF CINEMA PAN): the stereo that comes in is
// two objects WIDTH apart around AZIMUTH / ELEVATION, with DISTANCE, SPREAD, ROOM (reverb), COMP, LIMIT and MASTER; RENDER: BINAURAL
// (headphones) or STEREO (two speakers at -30 / +30).
class CinemaPan final : public Multi { public: explicit CinemaPan(double fs); const char* kind() const override { return "cinema"; } const char* name() const override { return "CINEMA PAN 3D"; }
  std::string text(const std::string& id, double v) const override; void reset() override; void setSampleRate(double fs) override; void process(float* L, float* R, std::size_t n) override;
  static double azOf(double v) { return (v - 0.5) * 360; } static double elOf(double v) { return (v - 0.5) * 180; } static double distOf(double v) { return 0.5 * std::pow(40.0, v); }
  const Renderer& renderer() const { return r_; }
 private: void apply(); Renderer r_; std::vector<float> a_, b_, ol_, or_; };

}  // namespace am::fx::cinema
