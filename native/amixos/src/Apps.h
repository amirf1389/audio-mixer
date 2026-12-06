// APP CAPTURE in the console: several programs at once, each on its own strip (am::app::Capture does the work). A program is picked
// on a strip's INPUT (mono on that strip, or stereo on that strip and the next); the strip then listens to the program's slot and
// shows its name. A slot is given back when no strip listens to it any more. Which program sat on which slot is remembered by name:
// when the console starts, or the program is closed and opened again, the slot waits and takes the program back when it plays.
#pragma once
#include <QObject>
#include <QSettings>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <functional>
#include <memory>
#include <vector>

#include "audiomixer/app_capture.hpp"

class Engine;

class Apps : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantList captures READ captures NOTIFY changed)   // [{slot, name, pid, state: opening | live | silent | waiting | failed, message, test, strips: [strip ...], peakDb, gaps}]
  Q_PROPERTY(int count READ count NOTIFY changed)                  // the slots in use (8 at most)
  Q_PROPERTY(bool available READ available CONSTANT)               // this system can capture a program (Windows 10 2004 and later)
  Q_PROPERTY(QString note READ note NOTIFY changed)                // what the last pick did, or why it could not
 public:
  explicit Apps(Engine* engine, QObject* parent = nullptr);
  ~Apps() override;
  QVariantList captures() const; int count() const; bool available() const { return am::app::Capture::available() || testMode; }
  QString note() const { return note_; }
  // the programs that play sound now: [{id "loopback:app:<pid>", name, pid, slot (-1 = not captured)}]
  Q_INVOKABLE QVariantList programs();
  // put that program on `strip`: mono on the strip, or stereo on the strip (left) and the next one (right, panned apart). {ok, slot, message}
  Q_INVOKABLE QVariantMap capture(const QString& id, const QString& name, int strip, bool stereo);
  Q_INVOKABLE void release(int slot);                              // the slot is given back; its strips go to no input
  Q_INVOKABLE QString inputName(int input) const;                  // "Spotify" / "Spotify L" / "Spotify R" for an app input, "" otherwise
  Q_INVOKABLE int slotOfInput(int input) const;
  // WINDOWS RECORDING DEVICES: every device of Windows' Recording tab, each on its own strip beside the sound card
  Q_PROPERTY(bool devicesAvailable READ devicesAvailable CONSTANT)
  bool devicesAvailable() const { return am::app::Capture::deviceAvailable() || testMode; }
  Q_INVOKABLE QVariantList recordingDevices();                     // [{id, name, kind, isDefault, channels, rate, slot (-1 = not captured)}]
  Q_INVOKABLE QVariantMap captureDevice(const QString& id, const QString& name, int strip, bool stereo);
  Q_INVOKABLE void readProperties(const QString& id);              // asks Windows on a thread of its own; propertiesReady follows
  Q_INVOKABLE bool openWindowsSound(const QString& what);          // "settings" | "recording" | "playback" | "mixer": Windows' own panels
  QString lastPanel;                                               // tests: the panel that would have been opened
  // WINDOWS SOUND SETTINGS: Windows' default devices (playback / recording, and the communications ones) and the shared-mode format of
  // every endpoint, read with the documented IMMDeviceEnumerator / property store only; the defaults are changed in Windows' own panel
  Q_INVOKABLE QVariantMap windowsDefaults();                       // {available, note, playback, recording, commPlayback, commRecording: {id, name, rate, bits, channels} | {}, endpoints: [{id, flow, name, container, rate, bits, channels}]}
  // ONE INTERFACE FOR INPUT AND OUTPUT: the devices of one box (same Windows container id, or the same ALSA card) that have an input and an output
  Q_INVOKABLE QVariantList interfacePairs();                       // [{key, name, backend, in, out, inChannels, outChannels, rate, usb}]
  static QVariantList pairInterfaces(const QVariantList& devices, const QVariantMap& containers);   // pure: devices as Engine::devices(); containers: endpoint id -> container id
  static QString alsaCard(const QString& id);                      // "hw:CARD=Device,DEV=0" -> "Device"; "" when the id names no card
  QVariantMap testWindows;                                         // tests: what windowsDefaults() returns (empty = ask Windows)
  QVariantMap testContainers;                                      // tests: endpoint id -> container id
  QVariantList testDevices;
  // tests and the screenshots: a steady tone in place of a program (the same path from the slot to the strip)
  Q_INVOKABLE QVariantMap captureTest(const QString& name, double hz, int strip, bool stereo);
  bool testMode = false;                                           // tests: programs come from testPrograms, nothing is asked of Windows
  QVariantList testPrograms;
  std::function<std::vector<std::pair<quint32, QString>>()> sessionsNow;   // tests: what "plays now" (pid, name); empty = ask Windows
  void poll();                                                     // what the timer does (tests call it)
  // AUTO LIVE: the console looks at the NAMES of the programs that are running (nothing of what they do, no window, no sound) every few
  // seconds; when a streaming program (TikTok LIVE Studio, OBS Studio, Streamlabs, XSplit, vMix, Twitch Studio, PRISM Live Studio) appears,
  // LIVE MODE starts by itself on the selected channel. Once per run of that program: after UNLOCK AND STOP it does not start again
  // until the program has been closed and opened again.
  Q_PROPERTY(bool autoLive READ autoLive WRITE setAutoLive NOTIFY changed)
  Q_PROPERTY(QString streamApp READ streamApp NOTIFY changed)        // the streaming program seen now ("" = none)
  bool autoLive() const { return s_.value("live/auto", false).toBool(); } void setAutoLive(bool on);
  QString streamApp() const { return streamApp_; }
  /** the streaming program a process name belongs to ("" = not one): "TikTok LIVE Studio.exe" -> "TikTok LIVE Studio" */
  Q_INVOKABLE static QString streamAppOf(const QString& processName);
  std::function<QStringList()> processesNow;
  // YOUTUBE (live only): the sound of the browser or YouTube app window that plays YouTube, through the same per-program capture as
  // APP SOUND. Nothing is downloaded or recorded, no YouTube API or key: the official youtube.com page opens in the default browser,
  // the console captures what that program plays, and while a YouTube strip is in the mix the recorder refuses (streaming guard).
  Q_PROPERTY(QVariantList youtubeStrips READ youtubeStrips NOTIFY changed)   // the strips that listen to a YouTube capture
  Q_PROPERTY(QString youtubeTitle READ youtubeTitle NOTIFY changed)          // the video title (from the window title), "" = none
  QVariantList youtubeStrips() const; QString youtubeTitle() const;
  Q_INVOKABLE bool isYoutubeStrip(int strip) const;
  /** one click: a running browser / YouTube app whose window shows YouTube (else any browser playing) goes on `strip`; with none, the
   *  official youtube.com page is opened and the strip waits for it. {ok, opened, waiting, title, message} */
  Q_INVOKABLE QVariantMap youtube(int strip, bool stereo);
  /** a YouTube link (youtube.com, youtu.be, youtube-nocookie.com) opened as it is; anything else is a search on youtube.com. The URL opened */
  Q_INVOKABLE void youtubeStop();                                   // the YouTube strip released (its capture given back), the guard lifted
  Q_INVOKABLE QString openYoutube(const QString& linkOrSearch);
  static QString youtubeUrl(const QString& linkOrSearch);           // pure: what openYoutube opens ("" = a link to another site, refused)
  static bool isBrowser(const QString& processName);                // chrome, msedge, firefox, brave, opera, vivaldi, the YouTube app
  static QString videoTitle(const QString& windowTitle);            // "Song - YouTube - Google Chrome" -> "Song"; "" = not a YouTube window
  std::function<QString(quint32 pid)> titleOf;                      // the window title of a program (main.cpp: AppWindows)
  QString lastUrl;                                                  // tests: the page that would have been opened                       // tests: the running programs' names; empty = ask the system
  // AUTO CHANNELS (1.27.3.16, on unless apps/autoAssign = false): a music / video / call program that starts playing is put on the next free
  // stereo pair of channels (after the device's own inputs) with the matching preset and its name; once per program per run, never over a
  // channel already in use. presetForProgram is pure (tests).
  Q_PROPERTY(bool autoAssign READ autoAssign WRITE setAutoAssign NOTIFY changed)
  bool autoAssign() const { return s_.value("apps/autoAssign", true).toBool(); } void setAutoAssign(bool on) { s_.setValue("apps/autoAssign", on); autoDone_.clear(); emit changed(); }
  static QString presetForProgram(const QString& name);
  // APP CONTROLS: "prev" | "play" | "next" | "stop" to the program on `slot` (WM_APPCOMMAND to its own windows). false = no such program / window
  Q_INVOKABLE bool mediaKey(int slot, const QString& key);
  QString lastMediaKey;   // tests: what was sent
  void checkStreamApps(const QStringList& names);                  // what a look at the process list leads to (tests call it)
 signals:
  void propertiesReady(const QString& id, const QVariantMap& props);   // {ok, channels, rate, bits, levelPct, muted, enhancements: "on" | "off" | "unknown", error}
  void changed();
 private:
  void attach(); void prune(); void save(); void load(); void place(int slot, int strip, bool stereo); am::app::Capture& cap();
  QVariantMap finish(int slot, const QString& name, int strip, bool stereo, const std::string& err);
  Engine* engine_; QSettings s_; QTimer timer_; std::unique_ptr<am::app::Capture> cap_; am::Runtime* rt_ = nullptr; double rate_ = 0;
  QString waiting_[am::app::Capture::kSlots];                      // the program a free slot waits for ("" = none)
  QString waitingDev_[am::app::Capture::kSlots]; int devTick_ = 0;   // ... or the recording device (its endpoint id; the name is in waiting_)
  QString note_; bool looking_ = false, placing_ = false; QString lastSig_;
  int ytSlot_ = -1, ytWaitStrip_ = -1; bool ytWaitStereo_ = false; QString ytTitle_; int ytTick_ = 0;
  void youtubeLook(); void pushLiveOnly();
  QString streamApp_; bool streamHandled_ = false, procLooking_ = false; int procTick_ = 0;
  int autoTick_ = 0; QStringList autoDone_; void autoChannels();   // AUTO CHANNELS: a known program that plays gets its own stereo channel and preset
};
