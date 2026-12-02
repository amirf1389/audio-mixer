// STUDIO (1.28): the creator tools on top of the engine, for the pages VOICE AI, STREAM MIX, SOUNDBOARD, AUTOMATION and FX SENDS and the
// ROOM & MIC CALIBRATION wizard. Each feature reuses what the console already has and adds the measured DSP of the 1.28 engine headers:
//   VOICE AI        AI DENOISE / AUTO-GAIN / 2-STAGE COMP as FX+ inserts in the strip's own plug-in rack (engine.setPlugin)
//   AUTO DUCK       the console's DUCKER with its 1.28 VOICE-CONTROLLED (VAD) and GAME-AWARE modes (engine.setDuck)
//   STREAM MIX      two AUX buses as the STREAM and MONITOR mixes (a post-fader send from every strip to each), voice-chat isolation,
//                   the copyright mute (STREAM SAFE), the BROADCAST DELAY on the STREAM bus (BLEEP / DUMP), the MIX-MINUS matrix
//   SOUNDBOARD      12 pads (am::board::Board) on a SOUNDBOARD strip of their own; the MEDIA PLAYER on a MEDIA strip of its own
//   FX SENDS        two FX buses (HALL REVERB, SYNC DELAY) with per-strip send knobs; ROBOT / HIGH / DEEP voice presets
//   SCENE RULES     am::rules::SceneRuleEngine on the foreground program, a GAME capture, the microphone's silence and the clock
//   PRESENCE        optional, off by default: the camera (a build with Qt Multimedia only) through am::presence::Detector; nothing stored or sent
//   CALIBRATION     am::cal: plays the plan's test signal, records the chosen microphone strip, measures, suggests, applies with one click
// Everything stays on this computer. Settings in QSettings under studio/.
#pragma once
#include <QObject>
#include <QSettings>
#include <QTimer>
#include <QVariant>
#include <atomic>
#include <memory>
#include <vector>

#include "audiomixer/presence.hpp"
#include "audiomixer/room_cal.hpp"
#include "audiomixer/scene_rules.hpp"
#include "audiomixer/stream_mix.hpp"
#include "samples/soundboard.hpp"

class Engine; class Media; class Apps;

class Studio : public QObject {
  Q_OBJECT
  Q_PROPERTY(int tick READ tick NOTIFY changed)                 // goes up on every change: bind "studio.x(studio.tick)" to follow
  Q_PROPERTY(QVariantMap live READ live NOTIFY liveChanged)     // {duckVoice, duckGameLoud, duckGrDb, boardPeakDb, present, motion, skin, bleeped, foreground, micSilentSec}
  Q_PROPERTY(bool presenceAvailable READ presenceAvailable CONSTANT)
 public:
  Studio(Engine* engine, Media* media, Apps* apps, QObject* parent = nullptr);
  ~Studio() override;
  int tick() const { return tick_; }
  QVariantMap live() const { return live_; }
  bool presenceAvailable() const;

  // VOICE AI: tool = "denoise" | "autogain" | "twostage"
  Q_INVOKABLE QVariantMap voice(int strip) const;               // {denoise: {on, slot, values: {id: 0..1}}, autogain: ..., twostage: ...}
  Q_INVOKABLE void setVoiceTool(int strip, const QString& tool, bool on);
  Q_INVOKABLE void setVoiceParam(int strip, const QString& tool, const QString& id, double value01);
  Q_INVOKABLE void learnNoise(int strip, bool on);
  // STREAM MIX
  Q_INVOKABLE QVariantMap dual() const;                         // {on, streamBus, monitorBus, isolateChat, streamSafe, strips: [{strip, name, streamDb, monitorDb, chat, media}]}
  Q_INVOKABLE void setDualOn(bool on);
  Q_INVOKABLE void setDualStrip(int strip, const QString& key, const QVariant& value);   // streamDb | monitorDb | chat | media
  Q_INVOKABLE void setIsolateChat(bool on);
  Q_INVOKABLE void setStreamSafe(bool on);
  Q_INVOKABLE QVariantMap air() const;                          // {on, delaySec, tone, backSec, aheadSec, bleeped}
  Q_INVOKABLE void setAir(bool on, double delaySec);
  Q_INVOKABLE void setAirParam(const QString& id, double value01);   // back | ahead | sound
  Q_INVOKABLE double bleep();                                   // the hotkey: seconds covered (0 = no delay running)
  Q_INVOKABLE double dump();
  Q_INVOKABLE QVariantList mixMinus() const;                    // [{member, strip, db, output}]
  Q_INVOKABLE void setMixMinus(int member, int strip, double db);
  Q_INVOKABLE void routeMixMinus(int member, int output);        // output 0-based (-1 = none)
  // PRESENCE (camera)
  Q_INVOKABLE QVariantMap presence() const;                     // {available, on, strip, awaySec, present, muted}
  Q_INVOKABLE void setPresence(bool on, int strip, double awaySec);
  void presenceFrame(const std::uint8_t* rgb, int w, int h);     // from the camera (a frame scaled to 64 x 48 RGB; dropped after)
  // SOUNDBOARD and the MEDIA strip
  Q_INVOKABLE QVariantList pads() const;                        // [{pad, name, source, mode, gainDb, loaded, playing, seconds}]
  Q_INVOKABLE bool setPadSource(int pad, const QString& source, const QString& name);   // "sample:N", "sfx:N", "file:<path>" or a file URL; "" empties it
  Q_INVOKABLE void setPadMode(int pad, int mode);               // 0 one-shot, 1 loop, 2 hold
  Q_INVOKABLE void setPadGain(int pad, double db);
  Q_INVOKABLE void press(int pad);
  Q_INVOKABLE void release(int pad);
  Q_INVOKABLE void stopPads();
  Q_INVOKABLE QVariantMap strips() const;                       // {board: strip | -1, media: strip | -1}
  Q_INVOKABLE void setBoardStrip(bool on);
  Q_INVOKABLE void setMediaStrip(bool on);
  // FX SENDS
  Q_INVOKABLE QVariantMap fxSends() const;                      // {on, reverbBus, delayBus, strips: [{strip, name, reverbDb, delayDb, preset}]}
  Q_INVOKABLE void setFxSendsOn(bool on);
  Q_INVOKABLE void setFxSend(int strip, const QString& which, double db);   // which: reverb | delay
  Q_INVOKABLE void setVoicePreset(int strip, const QString& preset);        // off | robot | high | deep
  // SCENE RULES
  Q_INVOKABLE QVariantMap rules() const;                        // {on, debounce, cooldown, gameNames, last, list: [{on, cond, app, seconds, from, to, scene, priority}]}
  Q_INVOKABLE void setRulesOn(bool on);
  Q_INVOKABLE void addRule(const QString& cond);
  Q_INVOKABLE void setRule(int i, const QVariantMap& changes);
  Q_INVOKABLE void removeRule(int i);
  Q_INVOKABLE void setRuleTiming(double debounce, double cooldown);
  Q_INVOKABLE void setGameNames(const QString& commaList);
  // ROOM & MIC CALIBRATION
  Q_INVOKABLE QVariantMap cal() const;                          // {state: idle | room | voice | done | failed, progress 0..1, strip, result: {...}, note}
  Q_INVOKABLE bool calStart(int strip, bool sweep);
  Q_INVOKABLE bool calVoice();
  Q_INVOKABLE void calApply();
  Q_INVOKABLE void calCancel();
  void calFromRecording(const std::vector<float>& room, const std::vector<float>& voice, int strip);   // tests and the screenshots: analyse a given recording
  void demo();                                                  // the screenshots: a populated studio on the null device

 signals:
  void changed();
  void liveChanged();
 private:
  struct CalIo;
  int toolSlot(int strip, const QString& kind) const; int freeSlot(int strip) const; int freeStrip(int avoid = -1) const;
  void applyDual(); void applyDualStrip(int strip); void applyMixMinus(); void reattach(); void loadPads(); void save(); void touch();
  void pollLive(); void evalRules(); void calPoll();
  QString foregroundApp() const;
  Engine* engine_; Media* media_; Apps* apps_; QSettings s_; QTimer poll_; int tick_ = 0; QVariantMap live_; double rate_ = 0; void* rtSeen_ = nullptr;
  // STREAM MIX
  struct DualUi { double streamDb = 0, monitorDb = 0; bool chat = false, media = false; };
  bool dualOn_ = false, isolate_ = false, safe_ = false; int streamBus_ = 6, monitorBus_ = 7; std::vector<DualUi> dual_;
  bool airOn_ = false; double airDelay_ = 3;
  struct MmUi { int strip = -1; double db = 0; int out = -1; }; MmUi mm_[am::smix::MixMinus::kMax];
  // SOUNDBOARD / MEDIA
  am::board::Board board_; struct PadUi { QString source, name; int mode = 0; double gainDb = 0; }; PadUi pads_[am::board::Board::kPads];
  int boardStrip_ = -1, mediaStrip_ = -1;
  // FX SENDS
  bool fxOn_ = false; int reverbBus_ = 8, delayBus_ = 9; std::vector<std::pair<double, double>> fxSend_; std::vector<QString> preset_;
  // RULES
  am::rules::SceneRuleEngine rules_; bool rulesOn_ = false; QString gameNames_; QString lastRule_; double micSilent_ = 0; qint64 t0_ = 0;
  // PRESENCE
  am::presence::Detector presence_; bool presOn_ = false, presMuted_ = false; int presStrip_ = 0; QObject* camera_ = nullptr; void startCamera(bool on);
  // CALIBRATION
  std::unique_ptr<CalIo> cal_; QString calState_ = QStringLiteral("idle"), calNote_; int calStrip_ = 0; am::cal::Result calRes_; std::vector<float> calRoom_;
};
