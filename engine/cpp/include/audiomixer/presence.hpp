// PRESENCE (1.28, optional, OFF by default): is somebody at the desk? From small camera frames (the console scales each frame down to
// 64 x 48 RGB, about 4 a second, and hands it here); no frame is stored, sent or written anywhere: each is read once and dropped.
//   motion    the mean absolute difference from the previous frame (grey), over a noise threshold
//   skin      the share of the centre of the picture whose colour is skin-like (the classic RGB rule: R > 95, G > 40, B > 20, R > G, R > B,
//             |R - G| > 15, max - min > 15); a person sitting still still shows a face
//   present   motion within the last AWAY seconds, or enough skin in the centre now. AWAY seconds of neither = away (the console then
//             mutes the chosen microphone; it opens again as soon as the person is back)
// Not face recognition: nobody is identified, the picture is never kept.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace am::presence {

class Detector {
 public:
  void setAwaySec(double s) { away_ = std::clamp(s, 2.0, 600.0); }
  double awaySec() const { return away_; }
  void reset() { prev_.clear(); lastSeen_ = -1; motion_ = 0; skin_ = 0; }
  // rgb: w * h * 3 bytes, row by row
  void feed(const std::uint8_t* rgb, int w, int h, double nowSec) {
    if (!rgb || w <= 0 || h <= 0) return;
    const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h); std::vector<std::uint8_t> g(n);
    int sk = 0, cn = 0;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
      const std::uint8_t* p = rgb + (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 3; const int r = p[0], gg = p[1], b = p[2];
      g[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)] = static_cast<std::uint8_t>((r * 77 + gg * 150 + b * 29) >> 8);
      if (x >= w / 4 && x < w - w / 4 && y >= h / 6 && y < h - h / 6) { ++cn; const int mx = std::max({r, gg, b}), mn = std::min({r, gg, b});
        if (r > 95 && gg > 40 && b > 20 && r > gg && r > b && std::abs(r - gg) > 15 && mx - mn > 15) ++sk; }
    }
    skin_ = cn ? static_cast<double>(sk) / cn : 0;
    if (prev_.size() == n) { long d = 0; for (std::size_t i = 0; i < n; ++i) d += std::abs(static_cast<int>(g[i]) - static_cast<int>(prev_[i])); motion_ = static_cast<double>(d) / static_cast<double>(n); } else motion_ = 0;
    prev_.swap(g);
    if (motion_ > kMotion || skin_ > kSkin) lastSeen_ = nowSec;
    if (first_ < 0) first_ = nowSec;
    now_ = nowSec;
  }
  bool present() const { const double since = lastSeen_ < 0 ? (first_ < 0 ? 0 : now_ - first_) : now_ - lastSeen_; return since < away_; }
  double motion() const { return motion_; }
  double skin() const { return skin_; }
  static constexpr double kMotion = 3.0, kSkin = 0.08;
 private:
  std::vector<std::uint8_t> prev_; double away_ = 20, lastSeen_ = -1, first_ = -1, now_ = 0, motion_ = 0, skin_ = 0;
};

}  // namespace am::presence
