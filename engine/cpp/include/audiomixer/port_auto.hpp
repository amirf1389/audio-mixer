// XLR AUTO: which input port of the audio interface a channel should listen to, decided from the level of every port.
//
// An application cannot see whether a cable sits in an XLR socket: an audio interface hands over all of its inputs all the time. What it can
// see is which inputs carry a signal. PortAuto watches the peak of every port and answers one question for one channel: "move to another port?"
//   - the channel stays on its port while that port carries a signal;
//   - when its port has been silent for silentMs (1.5 s) and another free port has carried a signal for holdMs (0.3 s), it moves there
//     (the loudest such port); a channel with no port at all moves at once;
//   - a port counts as live from onDb (-45 dBFS) and as silent again below offDb (-55 dBFS): one level would make it flicker.
// Plain arithmetic, no audio thread, no device: tested in test/port_auto_test.cpp.
#pragma once
namespace am {
struct PortAuto {
  static constexpr int kMax = 32;
  double onDb = -45, offDb = -55, holdMs = 300, silentMs = 1500;
  double hotSince[kMax]; double quietSince = -1;
  PortAuto() { reset(); }
  void reset() { for (double& h : hotSince) h = -1; quietSince = -1; }
  // peakDb[n]: the level of each port now. taken[n] (may be null): ports another channel already uses. Returns the port to move to, or -1: stay.
  int step(double nowMs, int current, const double* peakDb, int n, const bool* taken) {
    if (n > kMax) n = kMax;
    for (int c = 0; c < n; ++c) { if (peakDb[c] >= onDb) { if (hotSince[c] < 0) hotSince[c] = nowMs; } else if (peakDb[c] < offDb) hotSince[c] = -1; }
    const bool has = current >= 0 && current < n;
    if (has && peakDb[current] >= offDb) { quietSince = -1; return -1; }
    if (quietSince < 0) quietSince = nowMs;
    if (has && nowMs - quietSince < silentMs) return -1;
    int best = -1;
    for (int c = 0; c < n; ++c) {
      if (c == current || (taken && taken[c]) || hotSince[c] < 0 || nowMs - hotSince[c] < holdMs) continue;
      if (best < 0 || peakDb[c] > peakDb[best]) best = c;
    }
    if (best >= 0) quietSince = -1;
    return best;
  }
};
}  // namespace am
