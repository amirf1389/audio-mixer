// HIGHLIGHT REPLAY BUFFER: the last 30 .. 300 seconds of the master, always kept in memory while it is on, so a moment that already
// happened can be saved after the fact (SAVE HIGHLIGHT / its key). The audio thread only copies samples into a ring that was allocated
// when the buffer was switched on (no allocation, no lock); saving copies the ring out on the interface thread and writes a 24-bit WAV.
// Nothing is written to disk until SAVE is pressed.
#pragma once
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QString>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

#include "audiomixer/runtime.hpp"

class ReplayTap : public am::Runtime::Tap {
 public:
  // allocates (interface thread, with the tap detached from the runtime)
  void prepare(int seconds, double fs) { fs_ = fs > 0 ? fs : 48000; cap_ = static_cast<std::size_t>(std::clamp(seconds, 10, 600) * fs_); buf_.assign(cap_ * 2, 0.0f); w_.store(0); filled_.store(0); }
  void release() { std::vector<float>().swap(buf_); cap_ = 0; w_.store(0); filled_.store(0); }
  bool ready() const { return cap_ > 0; }
  double seconds() const { return fs_ > 0 ? static_cast<double>(filled_.load()) / fs_ : 0; }
  void onBlock(const float* const*, int, const float* L, const float* R, std::size_t frames, double) override {
    if (!cap_ || !L) return;
    std::size_t w = w_.load(std::memory_order_relaxed);
    for (std::size_t i = 0; i < frames; ++i) { buf_[2 * w] = L[i]; buf_[2 * w + 1] = R ? R[i] : L[i]; if (++w == cap_) w = 0; }
    w_.store(w, std::memory_order_release); const std::size_t f = filled_.load(std::memory_order_relaxed); if (f < cap_) filled_.store(std::min(cap_, f + frames), std::memory_order_relaxed);
  }
  // the last `seconds` (0 = all that is held) to <folder>/highlight-<time>.wav; "" when nothing is held or the file could not be written
  QString save(const QString& folder, double seconds) const {
    if (!cap_) return QString();
    const std::size_t have = filled_.load(), want = seconds > 0 ? std::min(have, static_cast<std::size_t>(seconds * fs_)) : have; if (want < 64) return QString();
    const std::size_t w = w_.load(std::memory_order_acquire); std::vector<float> pcm(want * 2);
    for (std::size_t i = 0; i < want; ++i) { const std::size_t k = (w + cap_ - want + i) % cap_; pcm[2 * i] = buf_[2 * k]; pcm[2 * i + 1] = buf_[2 * k + 1]; }
    QDir().mkpath(folder);
    const QString path = QDir(folder).filePath(QStringLiteral("highlight-%1.wav").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"))));
    QFile f(path); if (!f.open(QIODevice::WriteOnly)) return QString();
    const std::uint32_t rate = static_cast<std::uint32_t>(std::lround(fs_)), dataBytes = static_cast<std::uint32_t>(want * 2 * 3);
    auto u32 = [&f](std::uint32_t v) { char b[4] = {char(v), char(v >> 8), char(v >> 16), char(v >> 24)}; f.write(b, 4); };
    auto u16 = [&f](std::uint16_t v) { char b[2] = {char(v), char(v >> 8)}; f.write(b, 2); };
    f.write("RIFF", 4); u32(36 + dataBytes); f.write("WAVEfmt ", 8); u32(16); u16(1); u16(2); u32(rate); u32(rate * 6); u16(6); u16(24); f.write("data", 4); u32(dataBytes);
    std::vector<char> out(dataBytes);
    for (std::size_t i = 0; i < want * 2; ++i) { const double v = std::clamp(static_cast<double>(pcm[i]), -1.0, 1.0); const std::int32_t s = static_cast<std::int32_t>(std::lround(v * 8388607.0));
      out[3 * i] = char(s); out[3 * i + 1] = char(s >> 8); out[3 * i + 2] = char(s >> 16); }
    f.write(out.data(), static_cast<qint64>(out.size())); return f.error() == QFile::NoError ? path : QString();
  }
 private:
  double fs_ = 48000; std::size_t cap_ = 0; std::vector<float> buf_; std::atomic<std::size_t> w_{0}, filled_{0};
};
