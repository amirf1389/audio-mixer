// XLR AUTO (audiomixer/port_auto.hpp): a channel follows the input port that carries the signal.  port_auto_test  (exit 0 = all good)
#include "audiomixer/port_auto.hpp"
#include <cstdio>
static int fails = 0;
#define CHECK(c, w) do { if (!(c)) { std::fprintf(stderr, "FAIL %s (%d)\n", w, __LINE__); ++fails; } } while (0)
int main() {
  const double Q = -90, S = -20;   // a quiet port, a port with a microphone talking
  { am::PortAuto a; double p[4] = {S, Q, Q, Q};   // the signal is on the channel's own port: it stays, however long
    bool moved = false; for (double t = 0; t < 10000; t += 50) moved = moved || a.step(t, 0, p, 4, nullptr) >= 0; CHECK(!moved, "stays on a live port"); }
  { am::PortAuto a; double p[4] = {Q, Q, S, Q};   // the cable is in port 3: after 1.5 s of silence on port 1 the channel moves to 3
    int at = -1; double when = -1; for (double t = 0; t < 5000 && at < 0; t += 50) { at = a.step(t, 0, p, 4, nullptr); when = t; }
    CHECK(at == 2, "moves to the port with the signal"); CHECK(when >= 1500 && when <= 1600, "after 1.5 s of silence on its own port, not sooner"); }
  { am::PortAuto a; double p[4] = {Q, S, Q, Q};   // a channel with no port takes the live one as soon as it has held for 0.3 s
    CHECK(a.step(0, -1, p, 4, nullptr) == -1, "no port yet: a signal seen for 0 ms is not enough"); CHECK(a.step(200, -1, p, 4, nullptr) == -1, "200 ms: still waiting"); CHECK(a.step(300, -1, p, 4, nullptr) == 1, "300 ms: taken"); }
  { am::PortAuto a; double p[4] = {Q, Q, Q, Q};   // nothing anywhere: it never moves
    bool moved = false; for (double t = 0; t < 10000; t += 50) moved = moved || a.step(t, 0, p, 4, nullptr) >= 0; CHECK(!moved, "all silent: stays"); }
  { am::PortAuto a; double p[4] = {Q, S, -30, Q}; bool taken[4] = {false, true, false, false};   // the loudest port belongs to another channel: the next one is taken
    int at = -1; for (double t = 0; t < 5000 && at < 0; t += 50) at = a.step(t, 0, p, 4, taken); CHECK(at == 2, "skips a port another channel uses"); }
  { am::PortAuto a; double p[4] = {Q, -30, -12, Q};   // two live ports: the louder one
    int at = -1; for (double t = 0; t < 5000 && at < 0; t += 50) at = a.step(t, 0, p, 4, nullptr); CHECK(at == 2, "the loudest free port"); }
  { am::PortAuto a; double p[4] = {Q, Q, Q, Q}; int at = -1;   // a click (one 50 ms burst) on port 2 is not a microphone: no move
    for (double t = 0; t < 4000 && at < 0; t += 50) { p[1] = (t == 2000) ? S : Q; at = a.step(t, 0, p, 4, nullptr); } CHECK(at == -1, "a short click does not move the channel"); }
  { am::PortAuto a; double p[4] = {S, Q, Q, Q}; int at = -1;   // pauses in speech shorter than 1.5 s keep the channel where it is
    for (double t = 0; t < 8000 && at < 0; t += 50) { p[0] = (static_cast<int>(t) % 2000) < 1000 ? S : Q; p[1] = S; at = a.step(t, 0, p, 4, nullptr); } CHECK(at == -1, "a pause of one second does not move it, even with another live port"); }
  { am::PortAuto a; double p[4] = {Q, -50, Q, Q}; int at = -1;   // -50 dBFS is between the two thresholds: not live enough to move to
    for (double t = 0; t < 5000 && at < 0; t += 50) at = a.step(t, 0, p, 4, nullptr); CHECK(at == -1, "noise below -45 dBFS is not a signal"); }
  { am::PortAuto a; double p[40]; for (double& v : p) v = Q; p[39] = S; int at = -1;   // more ports than it watches: no reading outside its table
    for (double t = 0; t < 5000 && at < 0; t += 50) at = a.step(t, 0, p, 40, nullptr); CHECK(at == -1, "only the first 32 ports are watched"); }
  if (fails) return 1; std::printf("port_auto_test: ok (stays on a live port, follows the signal after 1.5 s, skips taken ports, ignores clicks and noise)\n"); return 0;
}
