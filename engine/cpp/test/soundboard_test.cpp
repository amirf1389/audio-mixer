// 1.28 INSTANT SOUNDBOARD: a press plays the pad's clip once at its gain (ONE-SHOT, a second press restarts it), LOOP wraps and stops on the
// next press with a short fade, HOLD stops on release, an empty pad does nothing, a clip swapped while playing is safe.
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

#include "samples/soundboard.hpp"

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)
using namespace am;

static std::shared_ptr<const board::Clip> rampClip(std::size_t n) { auto c = std::make_shared<board::Clip>(); c->L.resize(n); c->R.resize(n); for (std::size_t i = 0; i < n; ++i) { c->L[i] = 0.001f * static_cast<float>(i + 1); c->R[i] = -c->L[i]; } return c; }

int main() {
  board::Board b; std::vector<float> L(256), R(256);
  b.setClip(0, rampClip(100)); b.setGainDb(0, -6.0206); CHECK(b.hasClip(0) && !b.hasClip(1));
  // ONE-SHOT: the clip once, at half gain, then silence
  b.press(0); b.render(L.data(), R.data(), 256, 48000);
  for (std::size_t i = 0; i < 100; ++i) { CHECK(std::fabs(L[i] - 0.0005f * (i + 1)) < 1e-6); CHECK(std::fabs(R[i] + 0.0005f * (i + 1)) < 1e-6); }
  for (std::size_t i = 100; i < 256; ++i) CHECK(L[i] == 0.f);
  CHECK(!b.playing(0));
  // a second press restarts from the top
  b.press(0); b.render(L.data(), R.data(), 50, 48000); b.press(0); b.render(L.data(), R.data(), 10, 48000); CHECK(std::fabs(L[0] - 0.0005f) < 1e-6);
  b.render(L.data(), R.data(), 256, 48000);
  // LOOP: wraps around; the next press fades it out within 5 ms
  b.setClip(1, rampClip(64)); b.setMode(1, board::Mode::Loop); b.press(1);
  b.render(L.data(), R.data(), 256, 48000); CHECK(std::fabs(L[64] - 0.001f) < 1e-6 && std::fabs(L[200] - 0.001f * (200 % 64 + 1)) < 1e-6); CHECK(b.playing(1));
  b.press(1); b.render(L.data(), R.data(), 256, 48000); CHECK(!b.playing(1)); for (std::size_t i = 240; i < 256; ++i) CHECK(L[i] == 0.f);
  // HOLD: plays (looping) while held, stops on release
  b.setClip(2, rampClip(1000)); b.setMode(2, board::Mode::Hold); b.press(2); b.render(L.data(), R.data(), 256, 48000); CHECK(b.playing(2) && L[255] > 0.f);
  b.render(L.data(), R.data(), 256, 48000); b.release(2); b.render(L.data(), R.data(), 256, 48000); CHECK(!b.playing(2)); for (std::size_t i = 240; i < 256; ++i) CHECK(L[i] == 0.f);
  // an empty pad: nothing; out of range: ignored
  b.press(5); b.press(-1); b.press(12); b.render(L.data(), R.data(), 256, 48000); for (float v : L) CHECK(v == 0.f);
  // two pads at once add up; the peak meter follows
  b.setMode(0, board::Mode::OneShot); b.setGainDb(0, 0); b.setClip(3, rampClip(100)); b.press(0); b.press(3); b.render(L.data(), R.data(), 256, 48000); CHECK(std::fabs(L[9] - 0.02f) < 1e-6); CHECK(b.peak() > 0.19f);
  // swapping the clip while it plays: the new one starts clean at the next press
  b.setMode(1, board::Mode::Loop); b.press(1); b.render(L.data(), R.data(), 100, 48000); b.setClip(1, rampClip(10)); b.render(L.data(), R.data(), 100, 48000); CHECK(!b.playing(1)); b.press(1); b.render(L.data(), R.data(), 20, 48000); CHECK(std::fabs(L[10] - 0.001f) < 1e-6);
  b.stopAll(); b.render(L.data(), R.data(), 256, 48000); for (int k = 0; k < board::Board::kPads; ++k) CHECK(!b.playing(k));
  std::printf("soundboard_test: all passed\n");
  return 0;
}
