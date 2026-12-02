// 1.28 CONTEXT-AWARE SCENE SWITCHING: each condition, the debounce (a flicker does nothing), edge firing (once per time it becomes true),
// priority, a time window across midnight and the cooldown between switches.
#include <cstdio>

#include "audiomixer/scene_rules.hpp"

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)
using namespace am::rules;

int main() {
  SceneRule game; game.cond = Cond::App; game.app = "valorant"; game.scene = 3; game.priority = 1;
  SceneRule silent; silent.cond = Cond::Silent; silent.seconds = 30; silent.scene = 5;
  SceneRule night; night.cond = Cond::Time; night.fromMin = 22 * 60; night.toMin = 6 * 60; night.scene = 7;
  SceneRule cap; cap.cond = Cond::Game; cap.scene = 9; cap.priority = 2;
  RuleInputs in; in.minuteOfDay = 12 * 60;
  CHECK(ruleHolds(game, RuleInputs{"VALORANT-Win64-Shipping.exe", false, 0, 0})); CHECK(!ruleHolds(game, RuleInputs{"obs64.exe", false, 0, 0}));
  CHECK(ruleHolds(night, RuleInputs{"", false, 0, 23 * 60})); CHECK(ruleHolds(night, RuleInputs{"", false, 0, 3 * 60})); CHECK(!ruleHolds(night, RuleInputs{"", false, 0, 12 * 60}));
  CHECK(ruleHolds(silent, RuleInputs{"", false, 31, 0}) && !ruleHolds(silent, RuleInputs{"", false, 29, 0}));
  SceneRuleEngine e; e.setRules({game, silent, night, cap}); e.setDebounce(2); e.setCooldown(5);
  double t = 0;
  // a flicker of focus (1 s) does nothing
  in.foregroundApp = "Valorant"; CHECK(e.update(in, t) == -1); t += 1; CHECK(e.update(in, t) == -1); in.foregroundApp = "explorer.exe"; t += 0.5; CHECK(e.update(in, t) == -1);
  // held 2 s: fires once
  in.foregroundApp = "Valorant"; t += 0.5; CHECK(e.update(in, t) == -1); t += 2.1; CHECK(e.update(in, t) == 3); t += 1; CHECK(e.update(in, t) == -1); t += 10; CHECK(e.update(in, t) == -1);
  // goes false, true again: fires again (after the debounce, outside the cooldown)
  in.foregroundApp = "obs64"; t += 1; CHECK(e.update(in, t) == -1); in.foregroundApp = "valorant"; t += 0.1; e.update(in, t); t += 2.5; CHECK(e.update(in, t) == 3);
  // two rules at once: the higher priority wins (game capture over app), the loser does not fire later on its own
  in.foregroundApp = "obs64"; t += 1; e.update(in, t); t += 10; in.foregroundApp = "valorant"; in.gameCapture = true; e.update(in, t); t += 2.5; CHECK(e.update(in, t) == 9); t += 6; CHECK(e.update(in, t) == -1);
  // cooldown: a new rule that becomes true right after a switch waits for the cooldown, then fires
  in.micSilentSec = 40; t += 0.1; e.update(in, t); t += 2.1; int got = e.update(in, t); CHECK(got == 5);
  { SceneRuleEngine c; c.setRules({game, silent}); c.setDebounce(0.5); c.setCooldown(5); RuleInputs r; r.foregroundApp = "valorant"; double u = 0; c.update(r, u); u += 0.6; CHECK(c.update(r, u) == 3);
    r.micSilentSec = 31; u += 0.1; c.update(r, u); u += 0.6; CHECK(c.update(r, u) == -1); u += 3; CHECK(c.update(r, u) == -1); u += 1.5; CHECK(c.update(r, u) == 5); }
  // a rule that is off never fires
  { SceneRule off = game; off.on = false; SceneRuleEngine c; c.setRules({off}); c.setDebounce(0); RuleInputs r; r.foregroundApp = "valorant"; CHECK(c.update(r, 0) == -1 && c.update(r, 10) == -1); }
  std::printf("scene_rules_test: all passed\n");
  return 0;
}
