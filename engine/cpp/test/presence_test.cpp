// 1.28 PRESENCE on synthetic frames: an empty, still room goes AWAY after the away time; a moving block is presence; a still skin-coloured
// face-sized patch in the centre is presence; camera noise alone is not motion.
#include <cstdio>
#include <cstdint>
#include <vector>

#include "audiomixer/presence.hpp"

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)
using namespace am::presence;
static const int W = 64, H = 48;
static std::vector<std::uint8_t> room(unsigned seed) { std::vector<std::uint8_t> f(W * H * 3); for (int i = 0; i < W * H; ++i) { seed = seed * 1664525u + 1013904223u; const int nz = static_cast<int>(seed >> 30); f[i * 3] = static_cast<std::uint8_t>(60 + nz); f[i * 3 + 1] = static_cast<std::uint8_t>(70 + nz); f[i * 3 + 2] = static_cast<std::uint8_t>(90 + nz); } return f; }
static void block(std::vector<std::uint8_t>& f, int x0, int y0, int s, std::uint8_t r, std::uint8_t g, std::uint8_t b) { for (int y = y0; y < y0 + s && y < H; ++y) for (int x = x0; x < x0 + s && x < W; ++x) { std::uint8_t* p = &f[(y * W + x) * 3]; p[0] = r; p[1] = g; p[2] = b; } }

int main() {
  Detector d; d.setAwaySec(10); double t = 0;
  for (int k = 0; k < 20; ++k, t += 0.25) { auto f = room(k); d.feed(f.data(), W, H, t); }   // 5 s of an empty room: not yet away
  CHECK(d.present()); CHECK(d.motion() < Detector::kMotion);
  for (int k = 0; k < 30; ++k, t += 0.25) { auto f = room(100 + k); d.feed(f.data(), W, H, t); }   // 12.5 s: away
  CHECK(!d.present());
  for (int k = 0; k < 4; ++k, t += 0.25) { auto f = room(200 + k); block(f, 5 + k * 6, 10, 14, 30, 30, 30); d.feed(f.data(), W, H, t); }   // something moves
  CHECK(d.present()); CHECK(d.motion() > Detector::kMotion);
  for (int k = 0; k < 60; ++k, t += 0.25) { auto f = room(300 + k); block(f, 24, 14, 18, 200, 140, 110); d.feed(f.data(), W, H, t); }   // a still face in the centre for 15 s
  CHECK(d.present()); CHECK(d.skin() > Detector::kSkin);
  std::printf("presence_test: all passed\n");
  return 0;
}
