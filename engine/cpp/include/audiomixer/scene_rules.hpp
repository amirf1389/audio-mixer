// CONTEXT-AWARE SCENE SWITCHING (1.28): rules that recall a scene when something on the computer changes. Plain rules the user writes,
// evaluated a few times a second on the interface thread; no learning, nothing leaves the computer.
//
//   conditions  APP     a program is in the foreground (its name contains the text, case-insensitive)
//               GAME    a program capture tagged GAME is carrying sound
//               SILENT  the microphone strip has been silent for at least N seconds
//               TIME    the clock is inside [from, to) minutes of the day (may wrap past midnight)
//   debounce    a rule must hold without a break for DEBOUNCE seconds before it fires (a flicker of focus does nothing)
//   edge        it fires once when it becomes true, and again only after it has been false
//   priority    several rules true at once: the highest priority wins (then the first in the list)
//   cooldown    after a switch, no other switch for COOLDOWN seconds (scenes do not ping-pong)
#pragma once
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace am::rules {

enum class Cond { App = 0, Game = 1, Silent = 2, Time = 3 };

struct SceneRule {
  bool on = true;
  Cond cond = Cond::App;
  std::string app;          // APP: part of the program's name
  double seconds = 10;      // SILENT: how long
  int fromMin = 0, toMin = 0;   // TIME: minutes of the day
  int scene = 0;            // the scene slot to recall
  int priority = 0;
};

struct RuleInputs { std::string foregroundApp; bool gameCapture = false; double micSilentSec = 0; int minuteOfDay = 0; };

inline bool containsNoCase(const std::string& hay, const std::string& needle) {
  if (needle.empty()) return false;
  auto lo = [](std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
  return lo(hay).find(lo(needle)) != std::string::npos;
}

inline bool ruleHolds(const SceneRule& r, const RuleInputs& in) {
  switch (r.cond) {
    case Cond::App: return containsNoCase(in.foregroundApp, r.app);
    case Cond::Game: return in.gameCapture;
    case Cond::Silent: return in.micSilentSec >= r.seconds;
    case Cond::Time: { const int f = ((r.fromMin % 1440) + 1440) % 1440, t = ((r.toMin % 1440) + 1440) % 1440, m = ((in.minuteOfDay % 1440) + 1440) % 1440;
      if (f == t) return false; return f < t ? (m >= f && m < t) : (m >= f || m < t); }
  }
  return false;
}

class SceneRuleEngine {
 public:
  void setRules(std::vector<SceneRule> r) { rules_ = std::move(r); since_.assign(rules_.size(), -1.0); fired_.assign(rules_.size(), false); }
  const std::vector<SceneRule>& rules() const { return rules_; }
  void setDebounce(double s) { debounce_ = std::clamp(s, 0.0, 60.0); }
  void setCooldown(double s) { cooldown_ = std::clamp(s, 0.0, 600.0); }
  double debounce() const { return debounce_; }
  int lastRule() const { return last_; }
  // the scene to recall now, or -1
  int update(const RuleInputs& in, double nowSec) {
    int best = -1;
    for (std::size_t k = 0; k < rules_.size(); ++k) {
      const SceneRule& r = rules_[k];
      const bool holds = r.on && ruleHolds(r, in);
      if (!holds) { since_[k] = -1; fired_[k] = false; continue; }
      if (since_[k] < 0) since_[k] = nowSec;
      if (fired_[k] || nowSec - since_[k] < debounce_) continue;
      if (best < 0 || r.priority > rules_[static_cast<std::size_t>(best)].priority) best = static_cast<int>(k);
    }
    if (best < 0) return -1;
    if (lastSwitch_ >= 0 && nowSec - lastSwitch_ < cooldown_) return -1;   // waits (stays un-fired, so it goes once the cooldown is over)
    fired_[static_cast<std::size_t>(best)] = true;
    for (std::size_t k = 0; k < rules_.size(); ++k) if (since_[k] >= 0 && nowSec - since_[k] >= debounce_) fired_[k] = true;   // the others that hold lose to it
    lastSwitch_ = nowSec; last_ = best;
    return rules_[static_cast<std::size_t>(best)].scene;
  }
 private:
  std::vector<SceneRule> rules_; std::vector<double> since_; std::vector<bool> fired_;
  double debounce_ = 2, cooldown_ = 5, lastSwitch_ = -1; int last_ = -1;
};

}  // namespace am::rules
