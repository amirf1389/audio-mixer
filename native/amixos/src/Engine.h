// Engine: the one object the QML interface talks to. Wraps am::Runtime (engine/cpp): devices, open / start / stop, strip and master control,
// channel DSP (parametric EQ, crossover, delay, polarity, limiter), and the meters published 30 times a second as plain properties.
// Everything here runs on the GUI thread; the audio thread is inside am::Runtime and is never blocked by this object (control goes through
// the runtime's lock-free ring, meters come out of its sequence-counted snapshot). Settings (strip names, levels, DSP) persist with QSettings.
#pragma once
#include <QQuickItem>
#include <QPointer>
#include <algorithm>
#include <bitset>
#include <QElapsedTimer>
#include <QObject>
#include <functional>
#include <QSettings>
#include <QTimer>
#include <QWindow>
#include <QVariantList>
#include <QVariantMap>
#include <QJsonObject>
#include <map>
#include <memory>
#include <optional>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include "audiomixer/onevoice.hpp"
#include "audiomixer/port_auto.hpp"
#include "audiomixer/watchdog.hpp"
#include "audiomixer/device_watch.hpp"
#include "audiomixer/dynamics.hpp"
#include <vector>

#include "audiomixer/dsp.hpp"
#include "audiomixer/runtime.hpp"
#include "audiomixer/master_chain.hpp"
#include "vst3/vst3_host.hpp"
#include "vst2/vst2_host.hpp"
#include "record/recorder.hpp"
#include "measure/measure.hpp"
#include "fx/fx.hpp"
#include "Scope.h"
#include "Replay.h"
#include "Generator.h"

class Engine : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool running READ running NOTIFY stateChanged)
  Q_PROPERTY(QString status READ status NOTIFY stateChanged)
  Q_PROPERTY(QString backend READ backend NOTIFY stateChanged)
  Q_PROPERTY(int strips READ strips NOTIFY licenseChanged)   // the strips this console shows: 32 as ever, more with EXTEND packs, 300 with ULTIMATE
  Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
  Q_PROPERTY(QStringList backends READ backends CONSTANT)
  Q_PROPERTY(QVariantList stripState READ stripState NOTIFY stripsChanged)
  Q_PROPERTY(QVariantList meters READ meters NOTIFY metersChanged)
  Q_PROPERTY(int meterTick READ meterTick NOTIFY metersChanged)
  Q_PROPERTY(int stripTick READ stripTick NOTIFY stripsChanged)   // counts strip changes: bind "engine.stripAt(i, engine.stripTick)" to follow one strip
  Q_PROPERTY(bool anyMute READ anyMute NOTIFY stripsChanged)
  Q_PROPERTY(bool anySolo READ anySolo NOTIFY stripsChanged)
  Q_PROPERTY(QVariantMap telemetry READ telemetry NOTIFY metersChanged)
  Q_PROPERTY(double masterDb READ masterDb WRITE setMaster NOTIFY stripsChanged)
  Q_PROPERTY(QVariantList pages READ pages CONSTANT)
  Q_PROPERTY(QString edition READ edition NOTIFY licenseChanged)
  Q_PROPERTY(QVariantMap license READ license NOTIFY licenseChanged)          // state, plan, planName, channels, source, id, name, serial, expires, machine, message
  // HEADROOM MODE: the master never goes above -3 / -6 / -9 / -12 dBFS (0 = off). The master limiter is held on with its ceiling at
  // that level (or lower, if the user's own ceiling is lower): room is left for whatever comes after the console (a stream encoder, a
  // recorder, an amplifier that clips early). Saved with the console's settings.
  Q_PROPERTY(int headroomDb READ headroomDb WRITE setHeadroomDb NOTIFY stripsChanged)
 public:
  int headroomDb() const { return headroom_; } void setHeadroomDb(int db);
  bool limiterOnNow() const { return masterLim_ || headroom_ > 0; } double ceilingNow() const { return headroom_ > 0 ? std::min(masterCeil_, -double(headroom_)) : masterCeil_; }
 private:
  Q_PROPERTY(int inputCap READ inputCap NOTIFY licenseChanged)
  Q_PROPERTY(int licensedChannels READ licensedChannels NOTIFY licenseChanged)   // strips beyond this are locked (muted in the engine)
  Q_PROPERTY(QVariantList busState READ busState NOTIFY busesChanged)
  Q_PROPERTY(QVariantList dcaState READ dcaState NOTIFY groupsChanged)
  Q_PROPERTY(QVariantMap duckState READ duckState NOTIFY duckChanged)
  Q_PROPERTY(double duckGrDb READ duckGrDb NOTIFY metersChanged)
  Q_PROPERTY(QVariantMap loudState READ loudState NOTIFY loudChanged)
  Q_PROPERTY(QVariantList autoDcaProposal READ autoDcaProposal NOTIFY autoDcaChanged)
  Q_PROPERTY(bool autoDcaBusy READ autoDcaBusy NOTIFY autoDcaChanged)
  Q_PROPERTY(QVariantList muteGroupState READ muteGroupState NOTIFY groupsChanged)
  Q_PROPERTY(QVariantList busMeters READ busMeters NOTIFY metersChanged)
  Q_PROPERTY(QVariantList scenes READ scenes NOTIFY scenesChanged)
  Q_PROPERTY(QVariantList presets READ presets NOTIFY presetsChanged)
  Q_PROPERTY(int selectedStrip READ selectedStrip WRITE setSelectedStrip NOTIFY selectedStripChanged)
  Q_PROPERTY(QVariantList inputRoutes READ inputRoutes NOTIFY routingChanged)     // per strip: the device input it reads (-1 none)
  Q_PROPERTY(QVariantList outputRoutes READ outputRoutes NOTIFY routingChanged)   // per device output: the source index (see outputSources)
  Q_PROPERTY(QVariantList outputSources READ outputSources NOTIFY busesChanged)              // [{index, name, group}] off, master L/R, monitor L/R, bus k L/R
  Q_PROPERTY(int deviceInputs READ deviceInputs NOTIFY stateChanged)
  Q_PROPERTY(QString inputDeviceName READ inputDeviceName NOTIFY stateChanged)    // the open input device, as the driver names it ("" when none)
  Q_PROPERTY(QString outputDeviceName READ outputDeviceName NOTIFY stateChanged)

  Q_PROPERTY(int deviceOutputs READ deviceOutputs NOTIFY stateChanged)
  Q_PROPERTY(QVariantMap monitor READ monitor NOTIFY monitorChanged)                 // control room: source (0 master, 1..16 bus), db, dim, mono, mute
  Q_PROPERTY(bool channelClipboard READ channelClipboard NOTIFY clipboardChanged)   // a channel has been copied (MORE > COPY)
  Q_PROPERTY(int vuRefDb READ vuRefDb WRITE setVuRefDb NOTIFY monitorChanged)         // 0 VU = this many dBFS (-18 EBU, -20 SMPTE, -14 loud)

 public:
  explicit Engine(QObject* parent = nullptr);
  ~Engine() override;

  bool running() const { return rt_ && rt_->running(); }
  bool freshInstall() const { return freshInstall_; }   // the first start after a new install (main runs the full factory reset)
  void markInstallSeen();   // after that reset: this install counts as seen, so it happens once
  QString status() const { return startNote_.isEmpty() ? status_ : status_ + (status_.isEmpty() ? QString() : QStringLiteral(" · ")) + startNote_; }   // the start note rides along until the master is moved
  QString backend() const { return rt_ ? QString::fromStdString(rt_->backendName()) : QString(); }
  int strips() const { return shownStrips(); }
  // THE STRIPS SHOWN: the engine holds 300, the console shows 32 (strips above the licence locked, as always) or, with more licensed
  // channels, exactly those. The lists the interface reads, the meters and the saved console follow this, so a 32-strip console costs
  // what it always did.
  int shownStrips() const { return std::max(32, licensedChannels_); }
  // how many inputs of a device are opened: one per strip shown, 256 at most (the routing table keeps 256 and above for network audio)
  int inputCap() const { return std::min(256, shownStrips()); }
  QVariantList devices() const { return devices_; }
  QStringList backends() const;
  QVariantList stripState() const;
  QVariantList meters() const { return meters_; }
  // ONE strip's meters: a delegate binding to engine.meters[i] converts all 32 strips to JavaScript on every tick (32 delegates x 32 maps,
  // 30 times a second); bind to "engine.meterTick, engine.meterAt(i)" instead, which converts one map.
  Q_INVOKABLE QVariantMap meterAt(int i) const { return i >= 0 && i < meters_.size() ? meters_[i].toMap() : silentMeter(); }
  // a strip the lists do not hold (the moment the licence changes the number of strips shown, a page still asks for the old ones): a
  // silent meter and the strip as it is, never an empty map (a page that reads .peakDb of nothing fills the log with warnings)
  static QVariantMap silentMeter() { static const QVariantMap m{{"peakDb", -120.0}, {"rmsDb", -120.0}, {"holdDb", -120.0}, {"clip", false}, {"compGrDb", 0.0}, {"gateDb", 0.0}, {"inDb", -120.0}, {"vuDb", -120.0}, {"polCorr", 0.0}, {"polInv", false}, {"amGainDb", 0.0}, {"overComp", false}, {"rideDb", 0.0}, {"rideGateDb", 0.0}, {"rideLufs", -120.0}, {"rideSusp", false}}; return m; }
  Q_INVOKABLE int clippedStrips() const { int n = 0; for (const QVariant& v : meters_) if (v.toMap().value("clip").toBool()) ++n; return n; }
  Q_INVOKABLE int clippedBuses() const { int n = 0; for (const QVariant& v : busMeters_) if (v.toMap().value("clip").toBool()) ++n; return n; }
  int meterTick() const { return meterTick_; }
  // FAST READS for the interface: engine.stripState[i] builds and converts all 32 strips (about 40 values each) on every read, and every
  // engine.telemetry.x converts the whole telemetry map; a mixer with 32 strips did that thousands of times per fader move. These read one item
  // from a cache that is rebuilt only after a change (the tick argument makes the binding follow the change).
  Q_INVOKABLE QVariantMap stripAt(int i, int tick = 0) const { Q_UNUSED(tick); const QVariantList& l = stripCache(); return i >= 0 && i < l.size() ? l[i].toMap() : i >= 0 && i < kStrips ? stripMap(i) : QVariantMap{}; }
  Q_INVOKABLE QVariant telv(const QString& key, int tick = 0) const { Q_UNUSED(tick); return telemetry_.value(key); }
  int stripTick() const { return stripTick_; }
  // ONE STRIP REDRAWS, NOT 32: "property int ver: engine.stripVer(index, engine.stripTick)" changes only when that strip changed, and
  // "property var st: { ver; return engine.stripLite(index) }" then converts one small map. QML does not re-run a binding whose input kept its value.
  Q_INVOKABLE int stripVer(int i, int tick = 0) const { Q_UNUSED(tick); stripCache(); return i >= 0 && i < static_cast<int>(stripVer_.size()) ? stripVer_[static_cast<std::size_t>(i)] : 0; }
  Q_INVOKABLE QVariantMap stripLite(int i) const { stripCache(); if (i >= 0 && i < liteCache_.size()) return liteCache_[i].toMap(); if (i < 0 || i >= kStrips) return QVariantMap{}; QVariantMap m = stripMap(i); m.remove("dsp"); return m; }
  bool anyMute() const; bool anySolo() const;
  QVariantMap telemetry() const { return telemetry_; }
  double masterDb() const { return masterDb_; }
  QVariantList pages() const;
  int pageCount() const { return pages().size(); }
  QString edition() const;                      // BASIC / PRO / STUDIO / MASTER, from the licence check
  QVariantMap license() const { return license_; }
  int licensedChannels() const { return licensedChannels_; }
  Q_INVOKABLE void tick();   // one meter poll now (the timer does this every 33 ms; the smoke test calls it directly)
  // LOW-CPU INTERFACE: the meters and everything that follows them redraw at a rate that depends on whether anyone looks: 30 fps in
  // front (15 with ECO), 4 fps behind another app (Chrome, a game), 1 fps minimised. The sound is never throttled: only the screen.
  Q_INVOKABLE void setUiActivity(int level);   // 2 in front, 1 behind another window, 0 minimised / hidden
  Q_PROPERTY(bool ecoUi READ ecoUi WRITE setEcoUi NOTIFY ecoUiChanged)
  // ONE VOICE: when inputs 1 and 2 carry the same mono microphone, CH 1 is set to no input so the voice is heard once (on by default)
  Q_PROPERTY(bool oneVoice READ oneVoice WRITE setOneVoice NOTIFY oneVoiceChanged)
  // WATCHDOG FAILOVER: the sound stops arriving (a stalled driver) or the sound card is unplugged: the engine starts again by itself, on the
  // same device first, else on the best one left (AUTO DETECT). At most three times a minute. watchdogNote says what it did.
  Q_PROPERTY(bool watchdog READ watchdog WRITE setWatchdog NOTIFY watchdogChanged)
  // LIVE MODE (a stream, a guest at the desk): the microphone channel gets the voice chain (VOICE CLEAN, AUTO MIC EQ, VOICE RIDER, PEAK
  // REMOVER), the master is held 3 dB under full scale, the watchdog is on, and the window shows only the LIVE screen until it is unlocked.
  // It is remembered: a console closed in LIVE MODE starts in it again. STOP takes out exactly what START put in.
  Q_PROPERTY(bool liveMode READ liveMode NOTIFY liveChanged)
  Q_PROPERTY(int liveStrip READ liveStrip NOTIFY liveChanged)
  bool liveMode() const { return live_; } int liveStrip() const { return liveStrip_; }
  Q_INVOKABLE QString startLive(int strip);
  Q_INVOKABLE QString stopLive();
  Q_PROPERTY(QString watchdogNote READ watchdogNote NOTIFY watchdogChanged)
  Q_PROPERTY(int failovers READ failovers NOTIFY watchdogChanged)
  Q_PROPERTY(QString oneVoiceNote READ oneVoiceNote NOTIFY oneVoiceChanged)   // what it did on this device ("" = nothing)
  Q_PROPERTY(bool uiAwake READ uiAwake NOTIFY ecoUiChanged)   // the window is in front: animations and fast page polls run only then
  bool uiAwake() const { return uiLevel_ >= 2; }
  bool ecoUi() const { return ecoUi_; }
  void setEcoUi(bool on);
  void setMeterHz(int hz) { meterMs_ = std::clamp(hz > 0 ? 1000 / hz : 33, 8, 100); applyUiRate(); }   // GRAPHICS: the meters follow the display (30 / 60 fps)
  Q_INVOKABLE int uiFps() const { return timer_.interval() > 0 ? 1000 / timer_.interval() : 0; }
  Q_INVOKABLE void refreshLicense();            // re-reads the stored key / edition (also after the date changes)
  // for the Settings system
  void setClipThreshold(double db);             // the meters' clip point in dBFS (default -0.1)
  void setPeakHold(int ms);
  QJsonObject consoleExport() const { return consoleJson(); }
  QJsonArray scenesExport() const; QJsonArray presetsExport() const;
  void consoleImport(const QJsonObject& console, const QJsonArray& scenes, const QJsonArray& presets);
  void factoryReset();                          // the console, scenes, user presets, selection back to a new desk (saved)
  Q_INVOKABLE QVariantMap checkKey(const QString& key) const;   // genuine? which plan? upgrade / same / downgrade; nothing is stored
  Q_INVOKABLE QVariantMap activateKey(const QString& key);      // verifies and stores; {ok, reason, message}
  Q_INVOKABLE bool deactivateKey();
#ifdef AMIXOS_TEST_LICENSE
  void setTestChannels(int n) { testChannels_ = n; refreshLicense(); }   // test builds only: the console as it is with n licensed channels
  int testChannels_ = 0;
#endif
  Q_INVOKABLE bool removeExtendPacks();   // forgets the CHANNEL EXTEND packs kept on this computer (the licence itself stays)
  Q_INVOKABLE QVariantMap storeActivation(const QString& activation);   // verifies it for this computer, stores it; {ok, reason, message}
  Q_INVOKABLE bool storeRevocations(const QString& list);               // keeps the vendor's revocation list when genuine and newer
  Q_INVOKABLE QString licenseRequest(const QString& plan, const QString& name, const QString& email) const;   // JSON to send the vendor
  Q_INVOKABLE QString vendorKeyFingerprint() const;
  // AUTO LICENCE: the console writes its key request to <data>/key-request.json on its own and watches the data folder and ~/Downloads for a
  // key file (*.amixkey / *.key / key.txt holding an AMIX1 key) and activates it on sight. Keys are never made here: only the vendor's
  // Key Generator signs them; the console only asks and listens.
  Q_PROPERTY(bool autoLicense READ autoLicense WRITE setAutoLicense NOTIFY licenseChanged)
  Q_PROPERTY(QString autoLicenseStatus READ autoLicenseStatus NOTIFY licenseChanged)
  Q_PROPERTY(QString autoLicenseRequestPath READ autoLicenseRequestPath CONSTANT)
  bool autoLicense() const; void setAutoLicense(bool on);
  QString autoLicenseStatus() const { return autoStatus_; }
  QString autoLicenseRequestPath() const;
  Q_INVOKABLE QString writeLicenseRequest(const QString& plan, const QString& name, const QString& email);   // writes key-request.json; returns the path ("" + status on failure)
  Q_INVOKABLE int scanForKeys();                                                                              // looks now; returns how many files were tried

  Q_INVOKABLE void refreshDevices();
  // HOT-PLUG: a cheap fingerprint of what is plugged in is polled every 1.5 s (no driver is loaded); when it changes the list is rescanned and
  // hotplug(added) fires; main() then auto-starts when the engine is idle and AUTO START is on. The running device vanishing stops the engine with a note.
  Q_PROPERTY(bool hotplugWatch READ hotplugWatch WRITE setHotplugWatch NOTIFY stateChanged)
  bool hotplugWatch() const { return hotplug_.isActive(); } void setHotplugWatch(bool on);
  // NEVER STUCK: device scans and driver starts run on a worker while the interface keeps painting; a driver that does not answer in time is
  // left behind (its thread is abandoned) and the console carries on: a scan falls back to the list without loading ASIO drivers, a start reports it.
  bool guarded(std::function<bool()> work, int timeoutMs);
  void startupScan();
  Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
  bool busy() const { return scanning_ || opening_; }
  Q_INVOKABLE QString busyText() const { return opening_ ? QStringLiteral("starting the sound card") : scanning_ ? QStringLiteral("looking for sound cards") : QString(); }
  Q_SIGNAL void busyChanged();
  Q_INVOKABLE QVariantMap ioInfo() const;   // the running device: {backend, inName, inKind, inputs, outName, outKind, outputs, blockMs}; kinds: headphones, headset, speakers, microphone, line, digital, interface, bluetooth ...
  Q_INVOKABLE void simulateDevices(const QVariantList& devices);   // tests: replace the scanned list with this one (devicesChanged fires; the fingerprint poll is paused)
  Q_INVOKABLE void checkHotplug();                                 // one poll now
  // BLUETOOTH START that does not give up at the first refusal: the endpoint's own sample rate, then without the hands-free microphone (opening
  // it drops a headset to phone quality or fails outright), then the same device on the other Windows path (DirectSound <-> WASAPI shared).
  bool outIsBluetooth(const QString& outDevice) const;
  bool outIsSystemDefault(const QString& outDevice) const;   // the start's output is where Windows plays the apps   // the start's output (named, or the default) is a Bluetooth device
  Q_INVOKABLE bool openBluetooth(const QString& backend, const QString& inId, const QString& outId, int frames);
  Q_INVOKABLE QString bluetoothNote() const { return btNote_; }
  Q_INVOKABLE bool open(const QString& backend, const QString& inDevice, const QString& outDevice, double sampleRate, int frames, int inChannels, int outChannels);
  // DRIVER INTELLIGENCE (engine/cpp/include/audiomixer/driver_intel.hpp): the ladder for an ASIO device, the Realtek pin and the locks learned
  // A MIXER OF ANOTHER MAKER connected through its ASIO driver, used as a multichannel sound card (am::drv::mixerProfile)
  // INPUT / OUTPUT CHECK of the running sound card (an audio interface or a mixer on its ASIO driver): every input channel with the strip that
  // listens to it and the level arriving now, every output channel with what it carries and its level, and whether the engine keeps up in real
  // time (dropouts, load, block time). {running, backend, device, inputs: [{ch, strip, name, db, live}], outputs: [{ch, source, db, live}],
  // liveInputs, sameChannel, xruns, loadPct, blockMs, latencyMs, realtime, verdict}
  Q_INVOKABLE QVariantMap ioCheck() const;
  Q_INVOKABLE QVariantList mixersFound() const;          // [{id, name, maker, model, prefix, note, inChannels, outChannels, running}]
  Q_INVOKABLE bool connectMixer(const QString& id, int frames);   // opens ALL its channels (32 at most) through ASIO and assigns them
  Q_INVOKABLE int assignMixerChannels(const QString& prefix, bool nameStrips);   // desk channel n -> strip n for every input the running device has; the other strips get no input; returns how many
  Q_INVOKABLE bool openSmart(const QString& backend, const QString& inDevice, const QString& outDevice, double sampleRate, int frames, int inChannels, int outChannels);   // walks the plan until a step opens
  Q_INVOKABLE QVariantList driverPlan(const QString& backend, const QString& inDevice, const QString& outDevice) const;   // [{mode, backend, in, out, exclusive, why, fromLock, pinned}]
  Q_INVOKABLE QVariantList driverLocks() const;
  Q_INVOKABLE QVariantList driverPins() const;          // Realtek ASIO drivers seen, with their pin state
  Q_INVOKABLE void setDriverPin(const QString& name, bool on);
  Q_INVOKABLE int forgetDriverLocks(const QString& name);   // "*" = all
  Q_PROPERTY(QString driverFallback READ driverFallback WRITE setDriverFallback NOTIFY devicesChanged)   // after ASIO: "all" (WASAPI exclusive, shared, DirectSound), "dsound" (DirectSound only; WASAPI never a lock), "none"
  QString driverFallback() const; void setDriverFallback(const QString& f);
  Q_PROPERTY(bool openRouting READ openRouting WRITE setOpenRouting NOTIFY devicesChanged)   // the ASIO driver that was picked is opened first: ASIO4ALL although a manufacturer driver is there, the Realtek driver instead of its pin (default on)
  bool openRouting() const; void setOpenRouting(bool on);
  // SYSTEM EFFECTS (APOs), READ ONLY: per active Windows endpoint {id, name, capture, disabled, active, vendors[], effects[{clsid, name, vendor, slot}]};
  // empty elsewhere. openWindowsSound opens the Windows Sound control panel (mmsys.cpl, Playback or Recording) where the user switches them.
  Q_INVOKABLE QVariantList systemEffects() const;
  Q_INVOKABLE bool openWindowsSound(bool capture) const;
  Q_INVOKABLE QVariantList bluetoothDevices() const;        // the devices whose name says Bluetooth (headset, hands-free, A2DP, AirPods...), DirectSound first
  Q_PROPERTY(QString lastRoute READ lastRoute NOTIFY stateChanged)   // what the last start did, in plain words
  QString lastRoute() const { return lastRoute_; }
  Q_INVOKABLE void stop();
  // RECORD (engine/cpp/app/record): the master and armed strips to WAV while the engine runs
  Q_PROPERTY(bool recording READ recording NOTIFY recordChanged)
  Q_PROPERTY(double recordSeconds READ recordSeconds NOTIFY metersChanged)
  Q_PROPERTY(QStringList recordFiles READ recordFiles NOTIFY recordChanged)
  Q_PROPERTY(QString recordFolder READ recordFolder WRITE setRecordFolder NOTIFY recordChanged)
  Q_PROPERTY(bool recordFloat READ recordFloat WRITE setRecordFloat NOTIFY recordChanged)
  Q_PROPERTY(int recordFormat READ recordFormat WRITE setRecordFormat NOTIFY recordChanged)
  Q_PROPERTY(QString hiresSummary READ hiresSummary CONSTANT)   // the hi-res libraries in this build: "r8brain 6.5 · soxr 0.1.3 · libFLAC 1.5.0 · dr_wav 0.14.6 · dr_flac 0.13.4"
  Q_PROPERTY(QString deviceFormat READ deviceFormat NOTIFY stateChanged)
  Q_PROPERTY(bool recordMaster READ recordMaster WRITE setRecordMaster NOTIFY recordChanged)
  Q_PROPERTY(QString recordMessage READ recordMessage NOTIFY recordChanged)
  bool recording() const { return recorder_.recording(); }
  double recordSeconds() const { return recorder_.seconds(); }
  QStringList recordFiles() const { QStringList l; for (const auto& f : recorder_.files()) l << QString::fromStdString(f); return l; }
  QString recordFolder() const; void setRecordFolder(const QString& f) { settings_.setValue("record/folder", f); emit recordChanged(); }
  // record format: 0 = 24-bit PCM, 1 = 32-bit float, 2 = 64-bit float, 3 = 32-bit PCM (the old float32 switch still reads and writes 0 / 1)
  QString hiresSummary() const;
  int recordFormat() const { const int f = settings_.value("record/format", -1).toInt(); if (f >= 0 && f <= 4) return f; return settings_.contains("record/float32") ? (settings_.value("record/float32").toBool() ? 1 : 0) : 2; }   // new installs: 64-bit float
  void setRecordFormat(int f) { f = std::clamp(f, 0, 4);   // 4 = FLAC 24-bit
    settings_.setValue("record/format", f); settings_.setValue("record/float32", f == 1 || f == 2); emit recordChanged(); }
  bool recordFloat() const { const int f = recordFormat(); return f == 1 || f == 2; } void setRecordFloat(bool v) { setRecordFormat(v ? 1 : 0); }
  QString deviceFormat() const;
  // OUTPUT word length (WASAPI exclusive): 32-bit integer first (the device's own word length) or 32-bit float first
  Q_PROPERTY(bool preferInt32 READ preferInt32 WRITE setPreferInt32 NOTIFY recordChanged)
  bool preferInt32() const { return settings_.value("audio/preferInt32", true).toBool(); } void setPreferInt32(bool v) { settings_.setValue("audio/preferInt32", v); emit recordChanged(); }
  // BLUETOOTH AUDIO in the device lists: on (default) or off (hidden from the lists and AUTO DETECT; a device already open stays open)
  // HEADSET MICROPHONE OFF (WASAPI): when on, a headset's own microphone is not opened with headphones / headset / Bluetooth output. Off by default: inputs 1-2 open.
  Q_PROPERTY(bool headsetMicOff READ headsetMicOff WRITE setHeadsetMicOff NOTIFY recordChanged)
  // MIC ACCESS OFF: on Windows' own audio (WASAPI, DirectSound, MME, Bluetooth) no capture device of any kind is opened: built-in microphone
  // array, headset, Bluetooth hands-free, webcam, line-in. Outputs keep playing; Windows shows no "microphone in use". ASIO interfaces are not
  // touched (their inputs are the studio's, chosen on purpose). Takes effect at the next open (the switch re-opens at once).
  Q_PROPERTY(bool micAccessOff READ micAccessOff WRITE setMicAccessOff NOTIFY recordChanged)
  // WINDOWS MICROPHONE PRIVACY: when the user has switched the microphone off in Windows, the console follows by itself: it opens no
  // microphone (outputs only), asks for nothing, and takes the microphone back when Windows allows it again.
  Q_PROPERTY(bool micPrivacyOff READ micPrivacyOff NOTIFY micPrivacyChanged)
  bool micPrivacyOff() const { return privacyOff_; }
  Q_INVOKABLE void checkMicPrivacy();
  std::function<int()> privacyNow;   // 1: Windows denies the microphone, 0: allows it, -1: not known (the tests put their own answer here)
  bool micAccessOff() const { return settings_.value("audio/micAccessOff", false).toBool(); } void setMicAccessOff(bool v) { settings_.setValue("audio/micAccessOff", v); emit recordChanged(); }
  bool headsetMicOff() const { return settings_.value("audio/headsetMicOff", false).toBool(); } void setHeadsetMicOff(bool v) { settings_.setValue("audio/headsetMicOff", v); emit recordChanged(); }
  // SECURE INPUT: only input devices on the allowed list are ever opened (by hand, AUTO DETECT, SMART START, Bluetooth, every driver),
  // and an allowed WASAPI input is opened EXCLUSIVELY (no Windows mixer, no other program can capture or inject on it). A device that
  // is not allowed runs outputs only, with a note saying why. Kept as "backend|id" in audio/allowedInputs.
  Q_PROPERTY(bool secureInput READ secureInput WRITE setSecureInput NOTIFY devicesChanged)
  // MIC AT ENGINE ON (default OFF): whether ENGINE ON / auto start / AUTO DETECT open a microphone by themselves. Off, the engine starts with
  // outputs only and the microphone waits for the person (INPUT: MIC on the mixer, or this switch): no feedback from the speakers at start.
  Q_PROPERTY(bool micAtStart READ micAtStart WRITE setMicAtStart NOTIFY devicesChanged)
  // INPUT SOURCE: "mic" (a capture device), "music" (COMPUTER SOUND: what every other program plays, or an output's loopback), "none"
  Q_PROPERTY(QString inputSource READ inputSource NOTIFY stateChanged)
  Q_PROPERTY(bool computerSoundAvailable READ computerSoundAvailable NOTIFY devicesChanged)
  Q_PROPERTY(QStringList allowedInputs READ allowedInputs NOTIFY devicesChanged)
  bool micAtStart() const { return settings_.value("audio/micAtStart", false).toBool(); } void setMicAtStart(bool v) { settings_.setValue("audio/micAtStart", v); emit devicesChanged(); }
  // whether an input opened BY ITSELF (engine on, auto start) is kept: always for ASIO (an interface's line inputs) and COMPUTER SOUND /
  // APP AUDIO (no microphone); a Windows microphone (WASAPI / DirectSound capture) only with MIC AT ENGINE ON
  Q_INVOKABLE bool keepInputAtStart(const QString& backend, const QString& in) const;
  void noteOutputsOnly() { micOffNote_ = QStringLiteral("Started with outputs only: the microphone is not opened at engine on (no feedback from the speakers). Pick it with INPUT: MIC on the mixer, or switch MICROPHONE ON AT START on (SOUND CARD)."); emit stateChanged(); }
  // MICROPHONE BLOCKED AT START: what an automatic start (ENGINE ON, the remembered device, AUTO DETECT) takes as its input instead of a
  // microphone: COMPUTER SOUND (every app's sound but AmF X1's, on CH 1-2) on WASAPI where Windows has it, else "-" (no input). A
  // microphone opens only when picked on purpose (INPUT: MIC, CONNECTIONS) or with MICROPHONE ON AT START.
  // AUTO INPUT OFF: nothing is captured. (It used to put COMPUTER SOUND on the input instead of the microphone, so "no input" still captured
  // everything the computer played, also on the phones' service.) The input at start is then none; AUTO INPUT ON opens the microphone.
  Q_INVOKABLE QString autoInput(const QString& backend) const { Q_UNUSED(backend); return QStringLiteral("-"); }
  // AUTO INPUT: one switch on the mixer (the same setting as MICROPHONE ON AT START). ON: the input opens by itself, the microphone, or
  // COMPUTER SOUND where no microphone can be opened; OFF: no input at all, now and at every start, here and on the phones' service
  Q_PROPERTY(bool autoInputOn READ micAtStart NOTIFY devicesChanged)
  Q_INVOKABLE QVariantMap setAutoInput(bool on);
  void noteAutoInput(const QString& in) { if (in != "-") { micOffNote_ = QStringLiteral("INPUT: COMPUTER SOUND on CH 1-2 (every app but AmF X1). A microphone is never opened by itself: pick it with INPUT: MIC on the mixer, or switch MICROPHONE ON AT START on (SOUND CARD)."); emit stateChanged(); } else noteOutputsOnly(); }
  bool secureInput() const { return settings_.value("audio/secureInput", false).toBool(); } void setSecureInput(bool v) { settings_.setValue("audio/secureInput", v); emit devicesChanged(); }
  QStringList allowedInputs() const { return settings_.value("audio/allowedInputs").toStringList(); }
  Q_INVOKABLE bool inputAllowed(const QString& backend, const QString& id) const { return allowedInputs().contains(backend + "|" + id); }
  Q_INVOKABLE void setInputAllowed(const QString& backend, const QString& id, bool on);
  Q_INVOKABLE QVariantList inputCandidates() const;
  QString inputSource() const; bool computerSoundAvailable() const;
  Q_INVOKABLE QVariantList appSources();          // APP SOUND: [{id "loopback:app:<pid>", name, current}] of the programs playing now
  Q_INVOKABLE QString appSourceName() const;
  // LIVE ONLY: a source in the mix that must not be recorded (YOUTUBE through APP SOUND): "" = none. While set the recorder refuses.
  void setLiveOnlySource(const QString& name) { liveOnly_ = name; }
  QString liveOnlySource() const { return liveOnly_; }     // the program on the input now ("" when the input is not APP SOUND)
  // the input of the running stream becomes the microphone ("mic") or the computer's sound ("music"); the output stays as it is. Returns
  // the stream that opened as {backend, in, out, rate, frames, inChannels, outChannels} for SETTINGS to remember, or an empty map.
  Q_INVOKABLE QVariantMap setInputSource(const QString& source);
  // while phones are linked the console's engine is stopped and the remote service plays: the input choice goes there (main.cpp sets it)
  std::function<bool(const QString& in)> remoteInput;
  std::string currentInputId() const { return rt_ ? curIn_ : std::string(); }   // the device the sound card stream reads now ("" = the default one or none)
  std::function<QString(int input)> appInputName;   // APP CAPTURE (Apps): the name of a program input, e.g. "Spotify L"
  QString liveOnly_;   // LIVE ONLY source (setLiveOnlySource)
  static int cleanRoute(int input) { return (input >= am::Runtime::kNetInBase && input < am::Runtime::kNetInBase + am::Runtime::kNetInputs) || am::Runtime::isAppInput(input) ? input : std::clamp(input, -1, am::Runtime::kNetInBase - 1); }   // a device input 0 .. 255, a network input, a program input, or -1 (none)
  std::function<bool()> remoteInProcess;   // the network service plays the sound inside this program (phones linked): no working-set trim then
  // SYSTEM OPTIMIZATION (engine/cpp/include/audiomixer/sysopt.hpp): the processor, its core types, an NPU, memory; and the three switches
  //   fastCores: the audio thread asks for the performance cores of a hybrid processor; eco: the interface thread is EcoQoS while the window is
  //   behind another program; trim: memory goes back to Windows 3 s after the window is minimised
  Q_INVOKABLE QVariantMap systemInfo() const;
  // SYSTEM INFORMATION (read only): {maker, model, board, biosVendor, biosVersion, biosDate, os} and the installed sound drivers
  // [{name, provider, version, date}]. Looked up once; the console never changes a driver or the firmware.
  Q_INVOKABLE QVariantMap firmwareInfo() const;
  Q_INVOKABLE QVariantList soundDrivers() const;
  Q_INVOKABLE void setSysOpt(const QString& key, bool on);
  Q_INVOKABLE QVariantMap trimMemoryNow();
  // LOW LATENCY SOUND DETECTION (audiomixer/latency.hpp): the open sound card's latency in plain words, with what would lower it;
  // ROUND TRIP: a click out, back in on input 1 (a loop cable, or the microphone near the speaker), timed by cross-correlation
  Q_INVOKABLE QVariantMap latencyReport() const;
  Q_INVOKABLE QVariantMap startRoundTrip();
  Q_INVOKABLE QVariantMap roundTripResult() const { return lastRoundTrip_; }
  Q_INVOKABLE QVariantMap secureInputPreview(const QString& backend, const QString& in, const QString& out, int inChannels);   // what SECURE INPUT would open: {in, inChannels, exclusive, note}   // every device with inputs, [{backend, id, name, kind, allowed, defaultIn}]
  Q_PROPERTY(bool bluetoothAudio READ bluetoothAudio WRITE setBluetoothAudio NOTIFY devicesChanged)
  bool bluetoothAudio() const { return settings_.value("audio/bluetooth", true).toBool(); } void setBluetoothAudio(bool v) { settings_.setValue("audio/bluetooth", v); refreshDevices(); }
  // LOCAL STORE (CLOUD page): what is installed on this computer and can be switched on or off — the extension libraries next to the console and the
  // built-in rack effects. A switched-off effect leaves the rack chooser (a slot that already holds it keeps working); nothing is downloaded or installed here.
  Q_INVOKABLE QVariantList storeItems() const;   // [{id, name, kind: "extension" | "effect", installed, on, note}]
  Q_INVOKABLE void setStoreEnabled(const QString& id, bool on);
  Q_INVOKABLE QVariantList ratesFor(const QString& backend, const QString& outDevice) const;   // the rates that device takes (44.1 kHz .. 768 kHz), [] when unknown   // what the open device itself carries (16 / 24 / 32-bit integer, 32 / 64-bit float); the engine mixes in 64-bit float
  bool recordMaster() const { return settings_.value("record/master", true).toBool(); } void setRecordMaster(bool v) { settings_.setValue("record/master", v); emit recordChanged(); }
  QString recordMessage() const { return recMsg_; }
  Q_INVOKABLE bool startRecording();
  Q_INVOKABLE void stopRecording();
  // RECORD PAD (SAMPLES page): a short take of the master (strip -1) or one channel into folder, as 24-bit WAV, beside a running
  // master or multitrack recording; stopPadRecording() returns the file ("" when nothing was taken)
  bool startPadRecording(int strip, const QString& folder, QString& err);
  QString stopPadRecording();
  bool padRecording() const { return padRec_.recording(); } double padRecordSeconds() const { return padRec_.seconds(); }
  Q_INVOKABLE void setArmed(int strip, bool on);
  Q_INVOKABLE bool armed(int strip) const { return strip >= 0 && strip < kStrips && armed_.test(static_cast<std::size_t>(strip)); }
  Q_INVOKABLE int armedCount() const { return static_cast<int>(armed_.count()); }
  // EFFECTS: one built-in effect per bus (reverb / delay / chorus / drive), before the bus returns to the master
  Q_INVOKABLE QVariantList fxCatalog() const;                 // [{kind, name}]
  Q_INVOKABLE QVariantMap busFx(int bus) const;               // {kind, name, bypass, mix, params: [{id, title, units, value, text, default}]}
  Q_INVOKABLE void setBusFx(int bus, const QString& kind);    // "" removes
  Q_INVOKABLE void setBusFxParam(int bus, const QString& id, double value);
  Q_INVOKABLE void setBusFxBypass(int bus, bool on);
  Q_INVOKABLE void setBusFxMix(int bus, double wet);
  Q_INVOKABLE QVariantList fxPresets() const;                 // the 600 presets: [{id, name, kind, category, mix}]
  Q_INVOKABLE bool applyFxPreset(int bus, int presetId);      // loads the kind on the bus (if different) and sets every value
  Q_INVOKABLE int busFxPreset(int bus) const { return bus >= 0 && bus < kBuses ? buses_[bus].fxPreset : 0; }
  // WAVEFORM / PHASE: the scope tap
  Q_PROPERTY(double width READ width WRITE setWidth NOTIFY stripsChanged)   // master stereo width 0..2
  double width() const { return width_; } void setWidth(double w);
  // AI MIX: gain-sharing automixer membership per strip and the master AUTO LEVEL (short-term loudness toward a target under the limiter)
  Q_INVOKABLE void setAutomix(int strip, bool on, double weight);
  Q_PROPERTY(bool autoLevelOn READ autoLevelOn WRITE setAutoLevelOn NOTIFY stripsChanged)
  Q_PROPERTY(double autoLevelTarget READ autoLevelTarget WRITE setAutoLevelTarget NOTIFY stripsChanged)   // LUFS, -30 .. -6
  Q_PROPERTY(double autoLevelMax READ autoLevelMax WRITE setAutoLevelMax NOTIFY stripsChanged)         // dB of lift at most, 0 .. 24
  bool autoLevelOn() const { return autoOn_; } void setAutoLevelOn(bool v) { autoOn_ = v; pushAutoLevel(); emit stripsChanged(); }
  double autoLevelTarget() const { return autoTarget_; } void setAutoLevelTarget(double v) { autoTarget_ = std::clamp(v, -30.0, -6.0); pushAutoLevel(); emit stripsChanged(); }
  double autoLevelMax() const { return autoMax_; } void setAutoLevelMax(double v) { autoMax_ = std::clamp(v, 0.0, 24.0); pushAutoLevel(); emit stripsChanged(); }
  void pushAutoLevel() { if (!rt_) return; if (loudUi_.masterOn) { rt_->setAutoLevel(true, loudUi_.masterTarget, 6); rt_->setAutoLevelLimits(-6, 1, 1); } else { rt_->setAutoLevel(autoOn_, autoTarget_, autoMax_); rt_->setAutoLevelLimits(-12, 1, 6); } }   // the LOUDNESS MANAGER's master target takes AUTO LEVEL over while it is on
  Q_INVOKABLE QVariantMap scopeFrame(int channel, double windowMs, int points, bool trigger);   // {samples: [..], vpp, vrms, freq, crest}
  Q_INVOKABLE QVariantList lissajous(int points);                                                // [l0, r0, l1, r1, ...]
  Q_INVOKABLE void setScopeStrip(int strip) { scope_.setStrip(strip); }
  // AUTO DETECT: the best device to start with, without a remembered one: a native ASIO driver (not a wrapper, Realtek pinned) >
  // ASIO4ALL-style wrapper > WASAPI / Core Audio / ALSA default endpoints > nothing (null is never auto-picked)
  // AUTO SELECT: which audio system AUTO DETECT may pick from: "best" (ASIO, then Windows audio, then DirectSound), or only "asio", "wasapi",
  // "dsound" or "bluetooth". When the chosen system has no device, the best of the others is taken and the note says so.
  Q_PROPERTY(QString autoPrefer READ autoPrefer WRITE setAutoPrefer NOTIFY devicesChanged)
  QString autoPrefer() const { return settings_.value("audio/autoPrefer", "wasapi").toString(); }   // AUTO = the system's own WASAPI devices (default speakers + default microphone); ASIO only when picked
  void setAutoPrefer(const QString& p);
  QVariantMap autoDetectFor(const QString& prefer) const;
  void annotateAsio(QVariantMap& m, bool probed);
  bool oneVoice() const { return oneVoice_; } void setOneVoice(bool on); QString oneVoiceNote() const { return oneVoiceNote_; }
  bool watchdog() const { return watchdog_; } void setWatchdog(bool on); void keepSavedWatchdog() { saveWatchdog_ = false; } QString watchdogNote() const { return watchdogNote_; } int failovers() const { return failovers_; }
  Q_INVOKABLE bool failover(const QString& why);   // stop and start again: the same device, else AUTO DETECT (also what the watchdog calls)
  Q_INVOKABLE void undoOneVoice();   // CH 1 back on input 1, and the rule rests until the next device opens
  bool oneVoice_ = true, oneVoiceActed_ = false; QString oneVoiceNote_; am::OneVoice ov_;
  bool saveWatchdog_ = true;   // false in test runs: their watchdog changes are never written to the settings
  bool watchdog_ = true; QString watchdogNote_; int failovers_ = 0; am::Watchdog wd_; QElapsedTimer wdClock_;
  void freshInstallReset();   // install.id changed: clear the console state of an earlier install
  bool freshInstall_ = false; QString installId_;
  QString startNote_;
  int digitalOut_ = -1;        // the first output of the S/PDIF / optical / coaxial pair the driver names (0-based), -1 none
  QVariantList absent_;       // endpoints that exist but are not available now (unplugged / disabled)
  QVariantMap ampUi_[64];     // the AMP page settings per output (with the name), saved with the console         // why the start state differs from what was saved (shown once in the status)   // universal ASIO detection: identity, status, remembered channel counts
  // STEREO PAIR: strips 1+2, 3+4 ... as one stereo channel. matchStereoPair() gives the partner the same channel processing (EQ, gate, compressor,
  // limiter, crossover, delay) and the same rack (every plug-in with its settings and bypass), panned to the other side. While the two are
  // LINKED, a plug-in put in, taken out, bypassed or adjusted on one is done on the other too. Each side runs its own copy of a plug-in
  // (two mono instances): the two sides are not processed together by one stereo plug-in.
  Q_INVOKABLE bool matchStereoPair(int strip);
  Q_INVOKABLE bool testTone() { if (!rt_ || !rt_->running()) return false; rt_->testTone(1.0); return true; }   // one second of 1 kHz at -20 dBFS on outputs 1-2
  Q_INVOKABLE bool testToneActive() const { return rt_ && rt_->toneActive(); }
  Q_PROPERTY(QString micOffNote READ micOffNote NOTIFY stateChanged)   // set when the last open left a headset microphone off (WASAPI)
  QString micOffNote() const { return micOffNote_; }
  Q_INVOKABLE QVariantList dacsFound() const;                    // DAC detection: [{backend, id, name, outChannels, rate, maxRate, current}]
  // outputs only, exactly this DAC; rate 0 = its own rate (any up to 1100 kHz may be asked; the DAC says whether it takes it), bits 0 = automatic,
  // 16 / 24 / 32 integer, -32 float. A chosen rate or word length opens WASAPI exclusively (bit-perfect: Windows' mixer does not convert it).
  Q_INVOKABLE bool openDac(const QString& backend, const QString& id, int frames, double rate = 0, int bits = 0);
  Q_PROPERTY(double dacRate READ dacRate WRITE setDacRate NOTIFY recordChanged)
  double dacRate() const { return settings_.value("audio/dacRate", 0).toDouble(); } void setDacRate(double v) { settings_.setValue("audio/dacRate", std::clamp(v, 0.0, 1100000.0)); emit recordChanged(); }
  Q_PROPERTY(int dacBits READ dacBits WRITE setDacBits NOTIFY recordChanged)
  int dacBits() const { return settings_.value("audio/dacBits", 0).toInt(); } void setDacBits(int v) { settings_.setValue("audio/dacBits", v); emit recordChanged(); }
  // DSP MODE: "digital" = the mix leaves the master exactly as computed; "analog" = a gentle soft saturation on the master and a console
  // channel stage on every strip (Mixer::setAnalogChannels: warmth, transformer roll-off, bus crosstalk) (unity gain for quiet
  // signals, peaks rounded off the way an analogue output stage does), independent of the MASTERING switch
  Q_PROPERTY(QString dspMode READ dspMode WRITE setDspMode NOTIFY masterChainChanged)
  // "engineer" = HI-RES ENGINEER: the clean digital path set up the way a mastering engineer works: 64-bit mix (as always), DC block on,
  // the master limiter on at -1.0 dB (true-peak headroom for codecs), 24-bit output with TPDF dither. Leaving it gives the earlier word length back.
  // "fast" = FAST · TRUE BUFFER: the device's block with nothing re-blocked, a suggested smallest stable block (latencyReport fastBlock,
  // never applied by itself), the master limiter at -1.0 dBTP with a 4x true-peak detector, TRUE BYPASS of switched-off inserts and flat
  // EQ, silent strips skipped, the strips' DSP on a worker pool (bit-identical to one thread), meters at a lower rate (am::Runtime::setFast).
  // Leaving it gives the earlier master limiter back. Off by default.
  bool fastMode() const { return settings_.value("audio/fast", false).toBool(); }
  QString dspMode() const { return mastering()["analog"].toBool() ? QStringLiteral("analog") : settings_.value("audio/engineer", false).toBool() ? QStringLiteral("engineer") : fastMode() ? QStringLiteral("fast") : QStringLiteral("digital"); }
  void setDspMode(const QString& m);
  Q_INVOKABLE QVariantList asioDrivers() const;                 // discovery only: every ASIO driver found {id, name, inChannels, outChannels, rate, kind, current, maker, model, asioType, note, known, own, status, statusText, lastSeen, seenWhen}
  Q_INVOKABLE bool openAsioDriver(const QString& id, int frames);
  Q_INVOKABLE int readAsioChannels(const QString& id);   // input n of the running device -> strip n; returns how many (done by itself after an ASIO open)
  Q_PROPERTY(QString asioNote READ asioNote NOTIFY stateChanged)   // what was read from the device last
  QString asioNote() const { return asioNote_; }
  Q_INVOKABLE int asioFrames(double rate) const;     // 10 ms at this rate
  Q_INVOKABLE QString bestAsioDriver() const;        // the id AUTO DETECT would pick ("" = none)
  Q_INVOKABLE bool autoOpenAsio();                   // picks the best ASIO driver and opens it on a 10 ms buffer   // the manual choice: exactly this driver, no fallback to another
  Q_INVOKABLE QVariantMap autoDetect() const;      // {backend, in, out, name, why, inChannels, outChannels, rate} or empty
  Q_INVOKABLE bool autoStart(int frames);           // detect and SMART START it
  // an extra stereo source summed into the master (the ARRANGE player): attached to every runtime this Engine opens
  void setExtraSource(am::Runtime::ExtraSource* s) { extra_ = s; sources_.a.store(s); }
  void setMediaSource(am::Runtime::ExtraSource* s) { sources_.c.store(s); }
  void setSampleSource(am::Runtime::ExtraSource* s) { sources_.d.store(s); }
  void setMeasureIo(am::Runtime::Tap* t, am::Runtime::ExtraSource* s) { taps_.c.store(t); sources_.e.store(s); }
  ScopeTap& scope() { return scope_; }   // the WATERFALL reads the analyser ring (C++ only)
  // 360 AUDIO: a strip around the head (headphones). az degrees (0 front, 90 right), el -90..90, dist metres, spread 0..1
  // MASTER CHAIN: the PROGRAM EQ (strip index -1 in setEq / eqBand / setGraphicEq: the RTA EQ page's own rack) and MASTERING after it
  // EQUALIZER APO: the filter text that Equalizer APO (the open-source system-wide equaliser for Windows) reads and writes: "Preamp: -3 dB",
  // "Filter 1: ON PK Fc 100 Hz Gain 3 dB Q 1.41" (PK, LSC, HSC, LPQ, HPQ, NO). strip -1 = the PROGRAM EQ. Empty path = equalizer-apo.txt in the data folder.
  Q_INVOKABLE QString exportApo(int strip, const QString& path);   // returns the file written ("" on failure)
  Q_INVOKABLE int importApo(int strip, const QString& path);       // returns how many filters were taken (0 = none / unreadable)
  Q_INVOKABLE QVariantMap mastering() const;                       // {eqOn, on, low, air, thr, ratio, attack, release, makeup, drive, gain, preset}
  Q_INVOKABLE void setMastering(const QVariantMap& m);             // any subset of those keys
  Q_INVOKABLE QStringList masteringPresets() const;
  Q_INVOKABLE void applyMasteringPreset(const QString& name);
  Q_INVOKABLE double masteringReductionDb() const { return master_.reductionDb(); }
  Q_INVOKABLE void setSpatial(int strip, bool on, double az, double el, double dist, double spread);
  Q_INVOKABLE QVariantMap spatial(int strip) const;
  // FRONT 180° · 10 SPEAKERS: ten real speakers in a dome in front (ear level -90 .. +90, three above, two below) on outputs 1-10. While on,
  // buses AUX 1-8 and FX 1-2 are the ten speaker feeds (their earlier sends, names, levels, returns and outputs 1-10 are kept and given back
  // when it is switched off); every strip feeds them by its 360 place (a strip without one sits in the centre), and the binaural stage rests.
  Q_PROPERTY(bool speakerArray READ speakerArray WRITE setSpeakerArray NOTIFY spatialMoved)
  bool speakerArray() const { return spkOn_; }
  void setSpeakerArray(bool on);
  Q_INVOKABLE QVariantList speakerLayout() const;   // [{name, az, el, out}]
  int iamfSlot(int strip) const;   // the rack slot of the strip's IAMF ELEMENT, -1 when it has none
  // 360 AUDIO, THE LISTENER AND A SCENE. HEAD TRACK: the listener's head direction (yaw to the right, pitch up, in degrees) is taken off every
  // object's direction, so the scene stays where it is in the room while the head turns. The angles come from the page (or anything that
  // sets these properties); this program reads no head-tracking sensor by itself.
  // CINEMA HALL: 20 objects on the first 20 strips. Ten FIXED POINTS, the loudspeaker places of a cinema (left, centre, right, two sides,
  // two rear, two overhead, one high centre), and ten MOVING objects that travel around the listener in the background, each on its own
  // path and speed, updated 30 times a second while the engine runs. A hall reverb on FX 8 gives the room.
  Q_PROPERTY(bool headTrack READ headTrack WRITE setHeadTrack NOTIFY spatialMoved)
  Q_PROPERTY(double headYaw READ headYaw WRITE setHeadYaw NOTIFY spatialMoved)
  Q_PROPERTY(double headPitch READ headPitch WRITE setHeadPitch NOTIFY spatialMoved)
  Q_PROPERTY(bool cinemaHall READ cinemaHall WRITE setCinemaHall NOTIFY spatialMoved)
  Q_PROPERTY(int spatialMoving READ spatialMoving NOTIFY spatialMoved)      // how many objects are travelling now
  bool headTrack() const { return headOn_; } void setHeadTrack(bool on);
  double headYaw() const { return headYaw_; } void setHeadYaw(double deg);
  double headPitch() const { return headPitch_; } void setHeadPitch(double deg);
  bool cinemaHall() const { return cinema_; } void setCinemaHall(bool on);
  int spatialMoving() const;
  Q_INVOKABLE void setSpatialOrbit(int strip, double degPerSecond);         // 0 stops the object where it is
  Q_INVOKABLE QVariantList spatialScene() const;                             // every 360 object: [{strip, az, el, dist, orbit, heardAz, heardEl}]
  Q_SIGNAL void spatialMoved();
  // OUTPUT STAGE + PROFILER (SOUND CARD page): DC removal before the limiter, TPDF dither for 16 / 24-bit devices, block-time figures in telemetry
  Q_PROPERTY(bool dcBlock READ dcBlock WRITE setDcBlock NOTIFY stateChanged)
  Q_PROPERTY(int outputBits READ outputBits WRITE setOutputBits NOTIFY stateChanged)   // -1 AUTO (the device's own word length; the default), 0 float / 32-bit, 16, 24
  Q_PROPERTY(int effectiveOutputBits READ effectiveOutputBits NOTIFY stateChanged)   // what AUTO resolved to on the open device
  bool dcBlock() const { return settings_.value("audio/dcBlock", true).toBool(); } void setDcBlock(bool v) { settings_.setValue("audio/dcBlock", v); if (rt_) rt_->setDcBlock(v); emit stateChanged(); }
  int outputBits() const { return settings_.value("audio/outputBitsMode", -1).toInt(); }
  void setOutputBits(int b) { b = b == 16 || b == 24 || b == -1 ? b : 0; settings_.setValue("audio/outputBitsMode", b); if (rt_) rt_->setOutputBits(effectiveOutputBits()); emit stateChanged(); }
  int effectiveOutputBits() const { const int b = outputBits(); return b >= 0 ? b : rt_ ? rt_->deviceOutputBits() : 0; }
  Q_INVOKABLE void resetProfiler() { if (rt_) rt_->resetProfiler(); }
  Q_INVOKABLE void setNullTestInput(bool on) { nullTone_ = on; }   // the null device delivers a -12 dBFS test signal on inputs 1-2 (sine 440 / 660 Hz) instead of silence: meters and faders show something (--shots, demos)
  bool nullTestInput() const { return nullTone_; }
  Q_INVOKABLE QVariantList spectrum(int channel);
  Q_INVOKABLE QVariantMap soundScore();   // SOUND SCORE of the master, 0 .. 100, with its six parts and a tip each (empty "valid" false while silent)
  Q_INVOKABLE QVariantMap roundTrip() const { double ms = 0, db = -120; QVariantMap m; m["ok"] = scope_.roundTrip(ms, db); m["ms"] = ms; m["returnDb"] = db; m["frames"] = blockFrames(); m["rate"] = sampleRate(); return m; }
  Q_PROPERTY(double sampleRate READ sampleRate NOTIFY stateChanged)
  Q_PROPERTY(int blockFrames READ blockFrames NOTIFY stateChanged)
  double sampleRate() const { return rt_ ? rt_->sampleRate() : 0.0; } int blockFrames() const { return rt_ ? blockFrames_ : 0; }    // 31 third-octave bands in dBFS, 20 Hz .. 20 kHz; channel 0 master L, 1 R, 2 the scope strip
  // TOOLS: test generator and metronome, summed into the master (pre master fader) with the ARRANGE player
  Q_PROPERTY(bool testOn READ testOn WRITE setTestOn NOTIFY genChanged)
  Q_PROPERTY(int testType READ testType WRITE setTestType NOTIFY genChanged)        // 0 sine, 1 pink, 2 white, 3 polarity pulse
  Q_PROPERTY(double testFreq READ testFreq WRITE setTestFreq NOTIFY genChanged)
  Q_PROPERTY(double testDb READ testDb WRITE setTestDb NOTIFY genChanged)
  Q_PROPERTY(bool clickOn READ clickOn WRITE setClickOn NOTIFY genChanged)
  Q_PROPERTY(double clickBpm READ clickBpm WRITE setClickBpm NOTIFY genChanged)
  Q_PROPERTY(int clickBeats READ clickBeats WRITE setClickBeats NOTIFY genChanged)
  Q_PROPERTY(double clickDb READ clickDb WRITE setClickDb NOTIFY genChanged)
  Q_PROPERTY(int clickBeat READ clickBeat NOTIFY metersChanged)
  bool testOn() const { return gen_.testOn.load(); } void setTestOn(bool v) { gen_.testOn.store(v); emit genChanged(); }
  int testType() const { return gen_.testType.load(); } void setTestType(int v) { gen_.testType.store(std::clamp(v, 0, 3)); emit genChanged(); }
  double testFreq() const { return gen_.testFreq.load(); } void setTestFreq(double v) { gen_.testFreq.store(std::clamp(v, 10.0, 20000.0)); emit genChanged(); }
  double testDb() const { return gen_.testDb.load(); } void setTestDb(double v) { gen_.testDb.store(std::clamp(v, -60.0, 0.0)); emit genChanged(); }
  bool clickOn() const { return gen_.clickOn.load(); } void setClickOn(bool v) { gen_.clickOn.store(v); emit genChanged(); }
  double clickBpm() const { return gen_.bpm.load(); } void setClickBpm(double v) { gen_.bpm.store(std::clamp(v, 20.0, 300.0)); emit genChanged(); }
  int clickBeats() const { return gen_.beatsPerBar.load(); } void setClickBeats(int v) { gen_.beatsPerBar.store(std::clamp(v, 1, 12)); emit genChanged(); }
  double clickDb() const { return gen_.clickDb.load(); } void setClickDb(double v) { gen_.clickDb.store(std::clamp(v, -60.0, 0.0)); emit genChanged(); }
  int clickBeat() const { return gen_.beat.load(); }
  // MIC EQ: the 10 bands of a strip as a graphic equaliser on the ISO octave centres (31.5 Hz .. 16 kHz)
  Q_INVOKABLE void setGraphicEq(int strip, const QVariantList& gainsDb, bool on);   // 10 gains; on = false keeps them but switches the bands off
  Q_INVOKABLE QVariantList graphicEq(int strip) const;                             // the 10 gains (0 for a band that is not on an octave centre)
  Q_INVOKABLE void copyEqToAll(int strip);
  // EQ PRESETS: slots 1-10 are the factory set (locked: AmiX W Shape, AmiX Golden EQ, ...), slots 11-20 are the user's own (SAVE from a strip, CLEAR).
  // A preset holds the 10 parametric bands and the high-pass / low-pass of the crossover; it is applied to one strip.
  Q_INVOKABLE QVariantList eqPresets() const;                        // [{slot, name, locked, empty, bands: n}]
  Q_INVOKABLE bool applyEqPreset(int slot, int strip);
  Q_INVOKABLE bool saveEqPreset(int slot, const QString& name, int strip);   // user slots only
  Q_INVOKABLE bool clearEqPreset(int slot);
  Q_INVOKABLE int stripEqPreset(int strip) const { return strip >= 0 && strip < kStrips ? strips_[static_cast<std::size_t>(strip)].eqPreset : 0; }   // the last preset applied (0 after an edit)
  Q_INVOKABLE QVariantList eqPresetCurve(int slot, int points) const;        // [{f, db}] the preset's response, for the picker
  // RTA EQ (the beta's "10-band program bus EQ & diamond RTA"): ten custom graphic-EQ slots, each a name + 10 ISO band gains
  Q_INVOKABLE QVariantList geqSlots() const;                                 // [{slot 1..10, name, gains: [10], empty}]
  Q_INVOKABLE bool saveGeqSlot(int slot, const QString& name, const QVariantList& gains);
  Q_INVOKABLE bool clearGeqSlot(int slot);                                          // EQ bands + high-pass of this strip onto every other strip
  am::Runtime* runtime() { return rt_.get(); }
  // strips
  Q_INVOKABLE void setGain(int strip, double db);
  Q_INVOKABLE void setPan(int strip, double pan);
  Q_INVOKABLE void setMute(int strip, bool on);
  // HIGHLIGHT REPLAY (streamer): keep the last 30 .. 300 s of the master in memory; SAVE HIGHLIGHT writes it to <recordings>/highlights
  Q_INVOKABLE bool setReplay(int seconds);                      // 0 switches it off and frees the memory
  Q_INVOKABLE int replayLength() const { return replaySec_; }
  Q_INVOKABLE double replayHeld() const { return replay_.seconds(); }
  Q_INVOKABLE QString saveHighlight(double seconds);            // the WAV written, "" when nothing was held
  // COUGH (streamer): held, it mutes the given strips; released, each goes back to what it was
  Q_INVOKABLE void cough(const QVariantList& strips, bool down);
  Q_INVOKABLE void setSolo(int strip, bool on);
  Q_INVOKABLE void setName(int strip, const QString& name);
  Q_INVOKABLE void setMaster(double db);
  // WINDOWS SOUND SYNC: with the master fader at -inf the console also mutes the Windows default output (the system's own endpoint volume, the
  // documented interface: no driver and no registry are touched), so nothing at all is heard; raising the fader puts the Windows mute back as it was.
  Q_PROPERTY(bool windowsMuteSync READ windowsMuteSync WRITE setWindowsMuteSync NOTIFY systemSoundChanged)
  Q_PROPERTY(bool windowsMuted READ windowsMuted NOTIFY systemSoundChanged)             // the Windows default output is muted now (by the fader or by Windows itself)
  Q_PROPERTY(bool windowsSoundAvailable READ windowsSoundAvailable NOTIFY systemSoundChanged)
  bool windowsMuteSync() const { return winSync_; } void setWindowsMuteSync(bool on);
  bool windowsMuted() const { return winMuted_; } bool windowsSoundAvailable() const { return winAvail_; }
  void setSystemMuteBackend(std::function<bool(bool&)> get, std::function<bool(bool)> set) { sysGet_ = std::move(get); sysSet_ = std::move(set); sysAsync_ = false; }   // tests: synchronous   // tests
  void syncSystemSound();                 // applies the rule and reads the state (called on fader moves and twice a second)
  void restoreSystemSound();              // on exit: a mute the console set is taken back
  // Is this input a microphone (or another capture device)? Computer sound and one program's sound ("loopback:...") and "no input" are not:
  // the microphone rules (ONE VOICE, MIC ACCESS, Windows microphone privacy) never touch them.
  static bool isMicrophoneInput(const QString& inDevice) { return inDevice != QLatin1String("-") && !inDevice.startsWith(QLatin1String("loopback:")); }
  Q_INVOKABLE bool inputMutedBySystem() const;   // over 2 s of exact silence from the system on the input (WASAPI): muted or blocked by privacy
  Q_SIGNAL void systemSoundChanged();
  // WINDOWS VOLUME: the Windows output slider (and the keyboard's volume keys) as a level on the console, both ways.
  //   windowsVolume  0..100 (-1: not available here); setting it moves the Windows slider
  //   GAIN MODE      the Windows level becomes a trim after the MASTER (the fader stays where it is): 100 = 0 dB, 50 = -9 dB, 25 = -18 dB,
  //                  10 = -30 dB, 0 = off. Where Windows itself already turns this output down (WASAPI shared on the default output) the trim
  //                  stays at 0 dB so the level is not cut twice; windowsTrimNote says why.
  Q_PROPERTY(int windowsVolume READ windowsVolume WRITE setWindowsVolume NOTIFY systemSoundChanged)
  Q_PROPERTY(bool windowsGainMode READ windowsGainMode WRITE setWindowsGainMode NOTIFY systemSoundChanged)
  Q_PROPERTY(double windowsTrimDb READ windowsTrimDb NOTIFY systemSoundChanged)
  Q_PROPERTY(QString windowsTrimNote READ windowsTrimNote NOTIFY systemSoundChanged)
  int windowsVolume() const { return winVol_; } void setWindowsVolume(int v);
  bool windowsGainMode() const { return winGain_; } void setWindowsGainMode(bool on);
  double windowsTrimDb() const; QString windowsTrimNote() const;
  static double trimForLevel(double level01);   // the GAIN MODE curve: 30*log10(level), 0 -> -120 (off)
  bool windowsSetsLevel() const;                // this output goes through Windows' own mixer and volume (WASAPI shared, default output)
  void setSystemVolumeBackend(std::function<bool(float&)> get, std::function<bool(float)> set) { volGet_ = std::move(get); volSet_ = std::move(set); volSync_ = true; }   // tests: synchronous
  void syncSystemVolume();                      // reads the Windows slider (twice a second, and after a change); applies the trim
  Q_INVOKABLE void setColor(int strip, int color);           // 0..7 (Theme.stripColors)
  int selectedStrip() const { return selected_; }
  void setSelectedStrip(int i) { if (i < 0 || i >= kStrips || i == selected_) return; selected_ = i; emit selectedStripChanged(); }
  Q_INVOKABLE void setMasterLimiter(bool on, double ceilingDb, double releaseMs = -1);   // releaseMs < 0 keeps the current release
  Q_INVOKABLE QVariantMap masterLimiter() const;                    // {on, ceiling, release}
  Q_INVOKABLE double masterLimiterReductionDb() const { return rt_ ? rt_->limiterReductionDb() : 0.0; }
  Q_INVOKABLE double masteringDeessDb() const { return master_.deessReductionDb(); }
  QVariantMap monitor() const;
  QVariantList inputRoutes() const; QVariantList outputRoutes() const; QVariantList outputSources() const;
  int deviceInputs() const { return devIn_; } int deviceOutputs() const { return devOut_; }
  Q_INVOKABLE QString inputLabel(int input) const;   // "UM2 · IN 3": the short device name + the channel, for a strip's INPUT chip
  QString inputDeviceName() const { return inDevName_; } QString outputDeviceName() const { return outDevName_; }
  Q_INVOKABLE bool deviceEnabled(const QString& backend, const QString& id) const;
  Q_INVOKABLE bool confirmUnsignedAsio(const QString& name);   // UNSIGNED ASIO driver: load it from now on (remembered with its CLSID + DLL path)
  Q_INVOKABLE void setDeviceEnabled(const QString& backend, const QString& id, bool on);   // OFF: never auto-picked, not opened
  Q_INVOKABLE void setInputRoute(int strip, int input);
  // INPUT PORTS of the running device (an audio interface's XLR / line inputs, a sound card's inputs). Nothing tells an application whether a
  // cable is in a socket: what can be read is which ports carry a signal. inputPorts(): [{port, label "XLR 1" | "IN 1", db, live, strip (the
  // first channel on it, -1 none)}]. XLR AUTO per channel: the channel follows the port that carries the signal (audiomixer/port_auto.hpp).
  Q_INVOKABLE bool inputIsInterface() const;   // the open input device is an audio interface (its inputs are named XLR), not a built-in microphone / webcam / headset
  Q_INVOKABLE QString portName(int port) const { return (inputIsInterface() ? QStringLiteral("XLR ") : QStringLiteral("IN ")) + QString::number(port + 1); }
  Q_INVOKABLE QVariantList inputPorts() const;
  Q_INVOKABLE bool xlrAuto(int strip) const { return strip >= 0 && strip < kStrips && xlrAuto_[static_cast<std::size_t>(strip)]; }
  Q_INVOKABLE void setXlrAuto(int strip, bool on);
  Q_INVOKABLE int xlrAutoStep(int strip, double nowMs, const QVariantList& peakDb);   // one decision with the given levels (the tests; tick() calls it with the device's own)
  Q_INVOKABLE void setOutputRoute(int out, int source);
  Q_INVOKABLE QVariantList absentDevices() const { return absent_; }   // [{name, flow, state, kind}]: unplugged headphones, disabled microphones ...
  // AMPLIFIER / SYSTEM PROCESSOR (the AMP page): one stage per device output, after the routing. Map keys: on, gainDb, mute, invert, delayMs,
  // hpOrder, hpHz, lpOrder, lpHz, type (0 Butterworth, 1 Linkwitz-Riley, 2 Bessel), limitOn, limitDb, releaseMs, name
  Q_INVOKABLE QVariantMap ampState(int out) const;
  Q_INVOKABLE void setAmp(int out, const QVariantMap& p);
  Q_INVOKABLE QVariantList ampResponse(int out) const;   // [{hz, db}] of the crossover legs, 20 Hz .. 20 kHz
  Q_INVOKABLE QVariantList ampMeters() const;            // [{pk (dBFS), gr (dB)}] per output
  Q_INVOKABLE int ampOutputs() const;
  Q_INVOKABLE QString setupSystem(const QString& layout, const QString& sub, double xoverHz, bool force = false);
  Q_INVOKABLE QString clearSystem();               // every output stage off, outputs back on master L / R
  Q_INVOKABLE int ampOutputsUsed() const;          // the highest output with a stage that is ON (0 = none)
  //   // SYSTEM SETUP wizard: full / 2way / 3way, sub none / stereo / mono                    // outputs shown: the device's, or 8 when nothing runs
  Q_INVOKABLE void resetRouting();                      // input s -> strip s, monitor on 1-2, bus k on 3+2k / 4+2k
  Q_INVOKABLE void setMonitor(int source, double db, bool dim, bool mono, bool mute);
  Q_INVOKABLE void setMonitorDual(bool on, int sourceB, double blend, int listen);   // DUAL LISTEN: A (the source) + B, blend 0..1, listen 0 blend / 1 A / 2 B
  Q_INVOKABLE void setMonitorAiEq(bool on);   // AI EQ AUTO of the control room: on captures the monitor's EQ mode, off restores it
  Q_INVOKABLE void resetMonitorAiEq();        // the AI EQ's filters back to flat (it learns again)
  Q_INVOKABLE void setMonitorSync(bool on);   // SYNC: master and monitor faders move together by the same dB
  int vuRefDb() const { return vuRef_; }
  void setVuRefDb(int db) { vuRef_ = std::clamp(db, -24, -8); settings_.setValue("ui/vuRef", vuRef_); emit monitorChanged(); }
  // MORE menu on a strip
  Q_INVOKABLE void resetStrip(int strip);            // fader 0, pan centre, unmuted, DSP flat, sends off, no groups; the name and colour stay
  Q_INVOKABLE void resetStripDsp(int strip);         // only the channel DSP
  // UNDO / REDO of console changes (a snapshot after each burst of changes, 100 deep) and A / B compare
  Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
  Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
  Q_PROPERTY(QString abSlot READ abSlot NOTIFY historyChanged)   // "A" or "B"
  bool canUndo() const { return histPos_ > 0; } bool canRedo() const { return histPos_ + 1 < static_cast<int>(history_.size()); } QString abSlot() const { return abSlot_; }
  Q_INVOKABLE void recordHistory();                   // snapshot now (the timer does it 400 ms after a change)
  Q_INVOKABLE void undo();
  Q_INVOKABLE void redo();
  Q_INVOKABLE void toggleAB();                        // swap the console with the other slot (the first toggle copies the current console to B)
  // stereo LINK: strips 2k and 2k+1 follow each other (gain, mute, solo; pan mirrored)
  Q_INVOKABLE void setLink(int strip, bool on);
  Q_INVOKABLE bool linked(int strip) const;
  // input TRIM before the channel DSP (-24 .. +24 dB)
  Q_INVOKABLE void setTrim(int strip, double db);
  Q_INVOKABLE double trim(int strip) const;
  // global mixer actions (the MIXER toolbar)
  Q_INVOKABLE void muteAll(bool on);
  Q_INVOKABLE void toggleMuteAll();
  Q_PROPERTY(bool allMuted READ allMuted NOTIFY stripsChanged)
  bool allMuted() const;
  Q_INVOKABLE void clearSolo();
  Q_INVOKABLE void resetFaders();                     // every strip and the master to 0 dB, pans centre
  Q_INVOKABLE void flattenAllDsp();
  // PLUGIN slots: 10 per strip. A slot holds a built-in stage (gate | eq | xover | comp | limiter | delay | polarity: inserting it switches that
  // stage on, removing it switches it off) or a VST3 reference ("vst3:<path>"), kept for the VST3 host that is not built yet (shown as pending).
  static constexpr int kPluginSlots = 64;   // the rack's capacity; what an edition may fill: pluginSlotLimit() (all editions 64 = unlimited in practice)
  Q_PROPERTY(int pluginSlotLimit READ pluginSlotLimit NOTIFY licenseChanged)
  static constexpr int kPluginsPerChannel = 10;   // TEN PLUG-INS PER CHANNEL: the ten insert slots every strip shows (the storage stays 64 wide)
  int pluginSlotLimit() const { return kPluginsPerChannel; }   // every edition, BASIC included
  Q_INVOKABLE QVariantList plugins(int strip) const;  // [{slot, kind, name, bypass, builtIn, pending}]
  Q_INVOKABLE void setPlugin(int strip, int slot, const QString& kind);   // "" clears the slot
  Q_INVOKABLE int addToRack(int strip, const QString& kind);
  Q_INVOKABLE int playSampleOnStrip(int strip, int sampleId);
  Q_INVOKABLE QString loadSampleFile(int strip, int slot, const QString& pathOrUrl);   // that slot's SAMPLE PLAYER plays the user's file ("" = back to the built-in samples); "" or the error
  Q_INVOKABLE QString sampleFileOf(int strip, int slot) const;   // the SAMPLE PLAYER of that channel (added if needed) set to that sample and started; the slot, or -1   // the slot that holds that kind (already there, or put in the first free slot); -1 = the rack is full
  Q_INVOKABLE void setPluginBypass(int strip, int slot, bool bypass);
  // PHONES AND THE RACKS: the rack inserts (VST3, VST2, built-in fx) handed to the remote service while it plays, and what a phone changed
  // taken back (state and bypass onto the console's own instance, so the plug-in sounds the same when the console plays again)
  QVariantList remoteRack(int strip) const;
  QVariantMap masterChainSeed() const;        // the RTA EQ (program EQ) and mastering, for the remote service to play while phones are linked
  QVariantList programEqGains() const;        // the RTA EQ's 10 gains (ISO octaves) as the console has them   // [{slot, kind, name, bypass, state}] of the inserts the service can play
  void takeRemotePlugin(int strip, int slot, bool bypass, const QString& state);
  Q_INVOKABLE QVariantList pluginCatalog() const;     // the built-in stages, for the chooser
  Q_INVOKABLE void movePlugin(int strip, int from, int to);   // reorder the rack (swap two slots)
  // VST3 (engine/cpp/app/vst3): plug-ins found in the VST3 folders (Settings adds more), loaded into a slot as "vst3:<module path>|<class id>"
  Q_INVOKABLE QVariantList vstCatalog() const;        // [{kind, name, vendor, module, cid, format}] from the last scan: VST3 and VST2
  Q_PROPERTY(int vstCount READ vstCount NOTIFY vstCatalogChanged)          // hosted VST3 / VST2 plug-ins found by the last scan
  Q_PROPERTY(bool vstScanning READ vstScanning NOTIFY vstCatalogChanged)
  int vstCount() const { return static_cast<int>(vstCatalog_.size()); } bool vstScanning() const { return vstScanning_; }
  Q_SIGNAL void vstCatalogChanged();
  Q_INVOKABLE QVariantList rackPresets(const QString& kind) const;       // factory presets of a built-in effect ("fx:reverb" ...): [{id, name, category}]
  Q_INVOKABLE bool applyRackPreset(int strip, int slot, int presetId);   // sets that slot's knobs (not its MIX)
  Q_INVOKABLE int rescanVst(const QStringList& extraDirs);   // scans the platform folders + extraDirs; returns the plug-in count
  Q_INVOKABLE QVariantList pluginParams(int strip, int slot) const;   // [{id, title, units, value (normalized), text, stepCount, bypass, hidden, readOnly}]
  Q_INVOKABLE void setPluginParam(int strip, int slot, int id, double normalized);
  // an effect's editor state saved with it (the W-SHAPE's A / B slots) and the W-SHAPE's live readings {learn 0..1, learning, learned, loud, comp}
  Q_INVOKABLE QString pluginUiState(int strip, int slot) const;
  Q_INVOKABLE void setPluginUiState(int strip, int slot, const QString& ui);
  Q_INVOKABLE QVariantMap wshapeInfo(int strip, int slot) const;
  // AmF DYNAMIC EQ (fx:dyneq): its bands (normalized values, as the parameters), what the dynamics add now, the curve at `points` log-spaced
  // frequencies 20 Hz .. 20 kHz (static and with the dynamics) and the pre / post spectrum at the same points (dBFS)
  Q_INVOKABLE QVariantMap dynEqInfo(int strip, int slot, int points) const;
  Q_INVOKABLE void setDynEqBand(int strip, int slot, int band, int key, double normalized);   // = setPluginParam(band * 13 + key)
  // FABFILTER QUICK-LOAD: the user's own installed Pro-Q from the last plug-in scan ({found, name, vendor, kind}); nothing is bundled or
  // downloaded. addProQ puts it into the channel's rack and returns the slot (-1 rack full, -2 not installed).
  Q_INVOKABLE QVariantMap proQ() const;
  Q_INVOKABLE int addProQ(int strip);
  Q_INVOKABLE QString pluginError(int strip, int slot) const;
  Q_INVOKABLE QString pluginParamText(int strip, int slot, int id, double normalized) const;   // what the plug-in calls that position ("250 ms", "+12 dB"): for a knob's printed scale
  Q_INVOKABLE int pluginCount(int strip) const;
  // A PLUG-IN'S OWN WINDOW: the editor its maker made, in a window of its own that can be moved and closed like any other. True when the
  // plug-in has an editor and it opened (Windows; a plug-in without one, or another system, gets the console's own knob view instead).
  Q_INVOKABLE bool openPluginWindow(int strip, int slot, bool evenHere = false);   // evenHere: also off Windows (the tests)
  Q_INVOKABLE void closePluginWindows();
  // THE PLUG-IN'S OWN INTERFACE INSIDE THE APP: the editor goes into a native child window of the console's own window, kept over a
  // QML item (the PLUG-IN dock): it moves, hides and shows with it. One at a time; POP OUT turns it into the floating window above.
  // Returns {ok, w, h (the editor's size in the dock's units), note}.
  Q_INVOKABLE QVariantMap dockPluginEditor(int strip, int slot, QQuickItem* area, bool evenHere = false);
  Q_INVOKABLE void undockPluginEditor();
  Q_INVOKABLE bool pluginDocked() const { return dock_.win != nullptr; }
  Q_INVOKABLE int pluginWindows() const { return static_cast<int>(pluginWins_.size()); }
  bool eventFilter(QObject* o, QEvent* e) override;
  Q_INVOKABLE int retryPlugins();   // tries again every plug-in slot that is waiting (its file was missing, busy or not scanned yet); returns how many came back
  Q_INVOKABLE void saveNow() { save(); settings_.sync(); }   // the console (faders, DSP, racks and what their plug-ins hold) to the settings, now
  Q_INVOKABLE void copyChannel(int strip);
  Q_INVOKABLE bool pasteChannel(int strip);          // the copied DSP + sends + pan onto this strip (not the name, colour, fader or groups)
  bool channelClipboard() const { return clipboard_.has_value(); }
  Q_INVOKABLE void clearClips();
  // channel DSP; type: 0 off, 1 peaking, 2 low shelf, 3 high shelf, 4 low pass, 5 high pass, 6 notch, 7 all-pass 1st, 8 all-pass 2nd
  Q_INVOKABLE void setEq(int strip, int band, int type, double freq, double q, double gainDb);
  // CHANNEL EQ: three bands of the strip's own (LOW shelf 100 Hz, MID bell with its frequency, HIGH shelf 10 kHz), apart from the ten MIC EQ bands
  Q_INVOKABLE QVariantMap channelEq(int strip) const;                       // {low, mid, midFreq, high, on}
  Q_INVOKABLE void setChannelEq(int strip, double lowDb, double midDb, double midFreq, double highDb, bool on = true);
  Q_INVOKABLE QVariantMap eqBand(int strip, int band) const;
  Q_INVOKABLE void setDelay(int strip, double ms);
  Q_INVOKABLE void setPolarity(int strip, bool invert);
  Q_INVOKABLE void setAutoPolarity(int strip, bool on);   // AUTO PHASE: the engine turns the strip round when it is out of phase with the mix
  Q_INVOKABLE void setCrossover(int strip, int type, int hpOrder, double hpFreq, int lpOrder, double lpFreq);
  Q_INVOKABLE void setChannelLimiter(int strip, bool on, double ceilingDb, double releaseMs);
  Q_INVOKABLE void setCompressor(int strip, bool on, double thresholdDb, double ratio, double kneeDb, double attackMs, double releaseMs, double makeupDb);
  // LIMIT CHANNELS: the channel limiter of every strip on (at each strip's own ceiling, -1 dB when it was never set) or off, in one press
  Q_INVOKABLE void limitAllChannels(bool on);
  Q_INVOKABLE bool allChannelsLimited() const;
  // AUTO -INF: every strip that has no real input on the running sound card (no input picked, or an input the card does not have) gets its
  // fader at -inf, so an unused channel cannot add noise; returns how many were pulled down
  Q_INVOKABLE int infUnused();
  // MASTER MUTE: the master to -inf and back to where it was
  Q_PROPERTY(bool masterMuted READ masterMuted WRITE setMasterMuted NOTIFY stripsChanged)
  bool masterMuted() const { return masterMuted_; } void setMasterMuted(bool on);
  Q_INVOKABLE double closeNoise(int strip);   // with nobody playing: reads the strip's input level now (hum, hiss, room) and sets the gate 6 dB above it; returns the threshold, or 0 when there is no signal to read
  Q_INVOKABLE void setGate(int strip, bool on, double thresholdDb, double rangeDb, double attackMs, double holdMs, double releaseMs);
  Q_INVOKABLE QVariantList compressorCurve(int strip, int points) const;
  // COMPRESSION TARGET: measures the strip's input (10 s) and suggests the threshold / ratio that would bring its spread to the target; it never applies itself
  Q_PROPERTY(double compTargetDb READ compTargetDb WRITE setCompTargetDb NOTIFY compTargetChanged)
  double compTargetDb() const { return compTargetDb_; }
  void setCompTargetDb(double db) { compTargetDb_ = std::clamp(db, 2.0, 30.0); emit compTargetChanged(); }
  Q_INVOKABLE QVariantMap compSuggestion(int strip) const;   // {ready, spreadDb, medianDb, targetDb, thresholdDb, ratio, verdict}
  Q_INVOKABLE bool applyCompSuggestion(int strip);           // the user's click: sets the channel compressor to the suggestion   // [{in, out}] dB, -60..0, the static transfer without make-up
  Q_INVOKABLE QVariantList gateCurve(int strip, int points) const;
  Q_INVOKABLE QVariantMap channelParams(int strip) const;
  Q_INVOKABLE QVariantList responseCurve(int strip, int points) const;   // [{f, db}] 20 Hz .. 20 kHz, log spaced: EQ + crossover of that strip
  // AUX SENDS: 8 stereo buses; each strip sends pre or post fader; a bus has level, mute, RETURN into the master and its own output channels
  QVariantList busState() const;
  QVariantList busMeters() const { return busMeters_; }
  Q_INVOKABLE void setSend(int strip, int bus, double db, bool pre);
  Q_INVOKABLE QVariantMap send(int strip, int bus) const;
  Q_INVOKABLE void setBusLevel(int bus, double db);
  Q_INVOKABLE void setBusMute(int bus, bool on);
  Q_INVOKABLE void setBusReturn(int bus, double db);
  Q_INVOKABLE void setBusName(int bus, const QString& name);
  // GROUP FADERS: 8 DCA groups (a group fader adds to its members' faders, a group mute mutes them) and 8 mute groups
  QVariantList dcaState() const;
  QVariantList muteGroupState() const;
  Q_INVOKABLE void setDca(int strip, int group);               // 0 = none, 1..8
  Q_INVOKABLE void setDcaLevel(int group, double db);
  Q_INVOKABLE void setDcaMute(int group, bool on);
  Q_INVOKABLE void setDcaName(int group, const QString& name);
  Q_INVOKABLE void setDcaColor(int group, int color);           // 0..7, the strip palette
  // WINDOWS VOLUME: this DCA's fader and mute drive the Windows system volume instead of its members (they keep their own gain)
  Q_INVOKABLE void setDcaWinVol(int group, bool on);
  // DCA groups this edition may use (BASIC 1, PRO 4, STUDIO / MASTER 8): groups above it are locked; only the real licence decides
  Q_PROPERTY(int dcaLimit READ dcaLimit NOTIFY licenseChanged)
  int dcaLimit() const;
  void setTestDcaLimit(int n) { testDcaLimit_ = n; emit groupsChanged(); }   // C++ only (the --smoke run's multi-group checks); 0 = the licence
  // DUCKER · VOICE OVER MUSIC (audiomixer/ducker.hpp, in the engine sample by sample): KEY = a DCA (1..8) and / or strips, TARGET the same;
  // keys: on, keyDca, targetDca, keyStrips, targetStrips, threshold, depth, attack, hold, release, lift
  QVariantMap duckState() const;
  Q_INVOKABLE void setDuck(const QVariantMap& changes);
  double duckGrDb() const;                                      // the targets' gain now (<= 0 dB)
  Q_INVOKABLE int duckRole(int strip) const;                    // 1 key, 2 target, 0 neither
  // LOUDNESS MANAGER (audiomixer/loudness_ride.hpp, in the engine block by block): per strip AUTO FADER (ride toward a target) and AUTO ON/OFF
  // (a silent channel fades out after the hold), and the master target (AUTO LEVEL with the preset, +-6 dB at 1 dB/s, the limiter as safety).
  // Gain order on a strip: user fader + DCA (effectiveDb, max +10)  x  ride (fader + ride <= +10)  x  auto on/off  x  automix share  x  ducker.
  // global keys: masterOn, preset (STREAMING / PODCAST / BROADCAST / CUSTOM), masterTarget, range, speed (slow / medium / fast), up, down,
  // gateThr, hold, globalOn, globalTarget, strips [{ride, gate, cls (-1 auto, 0 voice, 1 music, 2 instrument), target}]
  QVariantMap loudState() const;
  Q_INVOKABLE void setLoud(const QVariantMap& changes);
  Q_INVOKABLE void setLoudStrip(int strip, const QVariantMap& changes);   // ride, gate, cls
  Q_INVOKABLE void setLoudAll(const QString& what, bool on);              // what: "ride" or "gate", every shown strip
  Q_INVOKABLE double loudTargetOf(int strip) const;
  // AUTO DCA: listens to every strip for `seconds`, classifies it (audiomixer/classify.hpp: fixed rules, no network) and proposes groups.
  // The proposal is only shown: applyAutoDca() assigns VOICES / MUSIC / INSTRUMENTS (and, if asked, mutes the SILENT strips); cancel drops it.
  QVariantList autoDcaProposal() const { return autoProp_; }   // [{strip, name, cls, why, voice, music, instrument, group}]
  bool autoDcaBusy() const { return autoBusy_; }
  Q_INVOKABLE void startAutoDca(double seconds = 4);
  Q_INVOKABLE void applyAutoDca(bool muteSilent);
  Q_INVOKABLE void cancelAutoDca();
  Q_INVOKABLE void setAutoDcaClass(int strip, const QString& cls);   // the user corrects one row before APPLY
  QVariantList classifyStrips(const std::vector<am::FeatureSummary>& f);   // the proposal from measured features (also the smoke test's way in)
  Q_INVOKABLE void setMuteGroupMember(int strip, int group, bool member);
  Q_INVOKABLE void setMuteGroupActive(int group, bool on);
  Q_INVOKABLE void setBusMuteGroup(int bus, int group, bool member);   // 1.27: AUX / FX buses in the mute groups too
  Q_INVOKABLE void setMuteGroupName(int group, const QString& name);
  Q_INVOKABLE void setMuteGroupColor(int group, int color);
  Q_INVOKABLE void setMonitorOut(int out);          // 0 A, 1 B, 2 A+B
  Q_INVOKABLE void setPhonesDb(double db);
  Q_INVOKABLE void setTalkback(bool on, double db, int dest);   // dest 0 MAIN, 1..16 bus
  Q_INVOKABLE void setMasterSel(const QString& sel);             // the MONITOR column's master strip: MAIN, M1..M4, B1..B16
  Q_INVOKABLE double effectiveDb(int strip) const;
  Q_INVOKABLE bool effectiveMute(int strip) const;
  // SCENES: 16 snapshots of the whole console; RECALL SAFE strips are left alone by a recall
  QVariantList scenes() const;
  Q_INVOKABLE void storeScene(int i, const QString& name);
  Q_INVOKABLE bool recallScene(int i);
  Q_INVOKABLE void clearScene(int i);
  Q_INVOKABLE void renameScene(int i, const QString& name);
  Q_INVOKABLE void setRecallSafe(int strip, bool on);
  Q_INVOKABLE bool recallSafe(int strip) const;
  // PRESETS: a channel's DSP chain by name (factory + user)
  QVariantList presets() const;
  // PRESET PACK: every factory preset the owner tuned (MASTERING, the 600 effect presets, the channel chains and the EQ curves) as one JSON object,
  // taken from the code itself; amixos --dump-presets writes it and the smoke checks releases/presets/presets-pack.json against it
  QJsonObject presetPack();
  Q_INVOKABLE bool applyPreset(const QString& name, int strip);
  Q_INVOKABLE bool savePreset(const QString& name, int strip);
  Q_INVOKABLE bool deletePreset(const QString& name);
  Q_INVOKABLE void save();

 signals:
  void micPrivacyChanged();
  void pluginDockChanged();   // the docked plug-in window closed (its plug-in left the slot, or UNDOCK)
  void ecoUiChanged();
  void watchdogChanged();
  void liveChanged();
  void oneVoiceChanged();
  void compTargetChanged();
  void stateChanged();
  void ampChanged();
  void devicesChanged();
  void hotplug(bool added, const QString& what);   // a device appeared (added) or went away
  void stripsChanged();
  void masterChainChanged();
  void metersChanged();
  void clipsCleared();   // CLEAR CLIPS was pressed (here, in a menu, on a remote): every clip lamp on screen goes out
  void busesChanged();
  void groupsChanged();
  void duckChanged();
  void loudChanged();
  void autoDcaChanged();
  void scenesChanged();
  void selectedStripChanged();
  void presetsChanged();
  void monitorChanged();
  void routingChanged();
  void licenseChanged();
  void historyChanged();
  void recordChanged();
  void genChanged();
  void clipboardChanged();

 private:
  static constexpr int kStrips = am::kMaxStrips;   // 300: the ULTIMATE console. The licence decides how many run (BASIC 10 ... MASTER 32, +30 per EXTEND pack)
  // A STRIP CHANGE: the cache is marked stale and the tick counted BEFORE the signal goes out. (A slot connected to the signal ran too
  // late: Qt tells the interface's bindings first, so they read the strip state and the tick of the change before, one change behind.)
  void stripsTouched() { stripDirty_ = true; ++stripTick_; emit stripsChanged(); }
  int meterTick_ = 0; int stripTick_ = 0; mutable QVariantList stripCache_, liteCache_; mutable bool stripDirty_ = true; mutable std::vector<int> stripVer_ = std::vector<int>(kStrips, 0);
  const QVariantList& stripCache() const {
    if (!stripDirty_) return stripCache_;
    QVariantList fresh = buildStripState(); QVariantList lite;
    for (int i = 0; i < fresh.size(); ++i) { QVariantMap m = fresh[i].toMap(); m.remove("dsp"); lite << m;   // the mixer's view: no EQ / dynamics detail
      if (i >= stripCache_.size() || fresh[i] != stripCache_[i]) ++stripVer_[static_cast<std::size_t>(i)]; }   // only the strips that really changed get a new version
    stripCache_ = fresh; liteCache_ = lite; stripDirty_ = false; return stripCache_; }
  QVariantList buildStripState() const; QVariantMap stripMap(int i) const;
  static constexpr int kBuses = 16, kGroups = 8;   // buses 0-7 AUX, 8-15 FX
  struct SendUi { double db = -60; bool pre = false; };
  struct PluginUi { QString kind; bool bypass = false; std::shared_ptr<am::host::Plugin> vst; QString state, error; };   // vst: loaded instance (null = pending with error)
  std::vector<bool> muteKeep_; QString asioOpenId_, dacOpenId_, micOffNote_, asioNote_; bool asioReread_ = false;
  bool vstScanning_ = false; std::vector<QVariantMap> vstCatalog_; std::vector<std::shared_ptr<am::host::Plugin>> graveyard_; QTimer graveTimer_; QTimer saveTimer_; QTimer motionTimer_; struct PluginWin { QWindow* win; std::shared_ptr<am::host::Plugin> pl; int strip, slot; }; QList<PluginWin> pluginWins_; QTimer pluginIdle_; void closePluginWin(int index); bool mirror_ = false; bool headOn_ = false, cinema_ = false; double headYaw_ = 0, headPitch_ = 0; double orbit_[kStrips] = {0}; qint64 motionAt_ = 0; void pushSpatial(int i); void moveObjects(); bool masterMuted_ = false; double masterKeepDb_ = 0;
  bool loadVst(int strip, int slot);                      // from kind + state at the runtime's rate; false -> error set
  void rebuildInserts(int strip);                         // the strip's VST chain into the runtime
  void reloadAllVst();                                    // after open (new rate / block)
  struct StripUi { bool spOn = false; double spAz = 0, spEl = 0, spDist = 1, spSpread = 0; QString name; double db = 0, pan = 0; bool autoPol = false; int overComp = 0; am::DynamicsTracker dyn; bool mute = false, solo = false; am::dsp::Channel dsp{48000}; SendUi sends[kBuses]; int dca = 0; unsigned muteGroups = 0; int color = 0; PluginUi plugins[kPluginSlots]; bool automix = false; double amWeight = 1; bool link = false; double trimDb = 0; int eqPreset = 0; bool toneOn = true; };   // toneOn: the 3-band channel EQ is in (a flat EQ that is in shows ON)
  std::vector<QJsonObject> history_; int histPos_ = -1; bool restoring_ = false; QTimer histTimer_; QJsonObject abOther_; QString abSlot_ = "A";
  QString btNote_;
  bool scanning_ = false, opening_ = false, timedOut_ = false;
  // THE AUDIO SERVICE WORKER: every call into the Windows audio service (the hot-plug fingerprint, the system mute) runs on this one thread.
  // Those calls block while the service is busy (a Bluetooth headset connecting, an interface arriving, a driver holding the device); on
  // the interface thread they froze the window until Windows called it "Not Responding". Results come back as queued events.
  void svcPost(std::function<void()> job);
  void applySystemSound(bool ok, bool now, const std::function<bool(bool)>& set);
  void applyFingerprint(const std::string& f);
  std::thread svcThread_; std::mutex svcM_; std::condition_variable svcCv_; std::deque<std::function<void()>> svcQ_; bool svcStop_ = false;
  bool sysAsync_ = true, sysBusy_ = false, sysAgain_ = false, fpBusy_ = false;
  double vstRate_ = 0;   // the sample rate the rack plug-ins were last made for (reloadAllVst)
  int winVol_ = -1; bool winGain_ = false, volBusy_ = false, volSync_ = false; std::function<bool(float&)> volGet_; std::function<bool(float)> volSet_; double outMasterDb() const; void pushMasterLevel();
  bool winSync_ = true, winMuted_ = false, winAvail_ = false, weMuted_ = false, winBefore_ = false; std::function<bool(bool&)> sysGet_; std::function<bool(bool)> sysSet_; QTimer sysTimer_;
  am::MasterChain master_; am::MasterChain::Params mp_; QString masterPreset_; void pushMaster();
  int partner(int i) const { return (i ^ 1) < kStrips ? (i ^ 1) : -1; }
  void factoryLayout();
  double compTargetDb_ = 6; int dynTick_ = 0;   // CH 1-2 MAIN, CH 3-4 LIVE (linked pairs), CH 5-7 RESERVE
  void applyPluginStage(int strip, const QString& kind, bool on);   // a built-in stage follows its slot
  struct BusUi { QString name; double db = 0, returnDb = -60; bool mute = false; unsigned muteGroups = 0; QString fxKind; std::unique_ptr<am::fx::Effect> fx; double fxMix = 1; bool fxBypass = false; std::map<QString, double> fxValues; int fxPreset = 0; };
  std::vector<std::unique_ptr<am::fx::Effect>> fxGraveyard_; double width_ = 1.0; ScopeTap scope_; TapFanout taps_; Generator gen_; SourceFanout sources_; int blockFrames_ = 0; bool autoOn_ = false; double autoTarget_ = -16, autoMax_ = 12;
  void makeBusFx(int k);   // (re)creates the bus effect at the runtime's rate from kind + values and attaches it
  struct DcaUi { QString name; double db = 0; bool mute = false; int color = 0; bool winVol = false; };
  struct DuckUi { bool on = false; int keyDca = 0, targetDca = 0; QList<int> keyStrips, targetStrips; double thr = -40, depth = -12, att = 20, hold = 300, rel = 600, lift = 0; } duckUi_;
  void pushDuck(); QJsonObject duckJson() const; void duckFromJson(const QJsonObject& o);
  struct LoudStripUi { bool ride = false, gate = false; int cls = -1; };
  struct LoudUi { bool masterOn = false; QString preset = QStringLiteral("STREAMING"); double masterTarget = -14, range = 10, up = 3, down = 6, gateThr = -50, hold = 4; QString speed = QStringLiteral("medium"); bool globalOn = false; double globalTarget = -18; LoudStripUi strips[kStrips]; } loudUi_;
  void pushLoud(int strip); void pushLoudAll(); QJsonObject loudJson() const; void loudFromJson(const QJsonObject& o);
  QVariantList autoProp_; bool autoBusy_ = false; int autoWait_ = 0;
  struct MuteGroupUi { QString name; bool active = false; int color = 0; };
  struct TalkUi { bool on = false; double db = -10; int dest = 0; } talk_; int monOut_ = 0; double phonesDb_ = 0; QString masterSel_ = QStringLiteral("MAIN");   // 1.27 MONITOR section: output A/B/A+B, PHONES, TALKBACK, the right-hand master strip's source
  bool busGroupMuted(int k) const;
  void pushStrip(int i);   // the strip's effective gain and mute (its own + DCA + mute groups) into the runtime
  static constexpr int kScenes = 16;
  struct SceneUi { QString name, at; QJsonObject data; };
  struct PresetUi { QString name, category; QJsonObject dsp; };
  QJsonObject stripJson(const StripUi& s) const;
  static QJsonObject dspJson(const am::dsp::ChannelParams& p);
  static am::dsp::ChannelParams dspFromJson(const QJsonObject& o);
  static int stripFromJson(StripUi& s, const QJsonObject& o);   // returns how many plug-ins did not fit in the ten slots
  QJsonObject consoleJson() const;
  void applyConsoleJson(const QJsonObject& root, bool respectSafe);
  std::vector<SceneUi> scenes_; int currentScene_ = -1; int selected_ = 0; std::bitset<kStrips> recallSafe_; std::vector<PresetUi> userPresets_;
  void load();
  void pushAll();   // every setting into a freshly opened runtime

  std::unique_ptr<am::Runtime> rt_;
  QString status_ = QStringLiteral("Not connected: choose a sound card on CONNECTIONS");
  QVariantList devices_, meters_, busMeters_;
  std::bitset<am::kMaxStrips> xlrAuto_; std::map<int, am::PortAuto> portAuto_; QElapsedTimer portClock_;   // XLR AUTO: which channels follow the live port, and each one's watcher
  BusUi buses_[kBuses]; DcaUi dcas_[kGroups]; MuteGroupUi muteGroups_[kGroups];
  QVariantMap telemetry_;
  std::vector<StripUi> strips_;
  double masterDb_ = 0; bool masterLim_ = true; double masterCeil_ = -0.5, masterRel_ = 100; int headroom_ = 0;
  static constexpr int kOutputs = 32;
  bool privacyOff_ = false; QTimer privacyTimer_;
  int inRoute_[kStrips] = {}; int outRoute_[kOutputs] = {}; int devIn_ = 0, devOut_ = 0; QString inDevName_, outDevName_; std::string curBackend_, curIn_, curOut_; void rememberDeviceNames(const std::string& backend, const std::string& in, const std::string& out);
  int openBits_ = 0; bool openExclusive_ = false;
  bool spkOn_ = false; QVariantMap spkSaved_; void feedSpeakers(int strip);
  QVariantMap license_; int licensedChannels_ = 10; int testDcaLimit_ = 0; int keepStrips_ = 32;   // keepStrips_: the most strips a loaded console carried, saved again even if the licence now shows fewer (nothing is lost while a key is away)
  struct EqPresetUi { QString name; am::dsp::EqBand bands[10]; int hpOrder = 0; double hpFreq = 80; int lpOrder = 0; double lpFreq = 16000; bool used = false; };
  static const EqPresetUi* factoryEqPreset(int slot); EqPresetUi userEq_[10]; void loadUserEq(); void storeUserEq() const;
  bool nullTone_ = false; void nullInputFor(am::DeviceConfig& cfg) const; void secureInputFor(am::DeviceConfig& cfg);
  QString autoStatus_ = "off"; class QFileSystemWatcher* keyWatch_ = nullptr; QTimer keyScan_;
  QString lastRoute_; am::Runtime::ExtraSource* extra_ = nullptr; am::rec::Recorder recorder_; am::rec::Recorder padRec_; ReplayTap replay_; int replaySec_ = 0; /* HIGHLIGHT REPLAY: 0 = off */ std::bitset<kStrips> armed_; QString recMsg_; double clipDb_ = -0.1; int peakHoldMs_ = 1400;
  struct MonitorUi { int source = 0; double db = 0; bool dim = false, mono = false, mute = false, sync = false; bool dual = false; int sourceB = 1; double blend = 0.5; int listen = 0; } mon_; double monOff_ = 0;   // SYNC is off by default; monOff_ = monitor - master as last set by hand
  am::measure::MonitorEqMode monEq_; int monEqTick_ = 0; void pushMonitorEq();   // the control room's EQ (AI EQ AUTO under DUAL LISTEN)   // sync: the monitor fader moves with the master fader (and back)
  int vuRef_ = -18; double vu_[kStrips] = {}; double vuMaster_ = 0;                     // VU ballistics (300 ms to 99 %), run on the UI timer
  std::optional<QJsonObject> clipboard_;
  int uiLevel_ = 2, meterMs_ = 33; bool ecoUi_ = false; void applyUiRate();
  QVariantMap lastRoundTrip_; std::shared_ptr<struct RoundTripProbe> rtProbe_; void finishRoundTrip(int tries);
  bool sysFast_ = true, sysEco_ = true, sysTrim_ = true; QString lastTrim_; void minimisedTrim();
  bool askedMic_ = false;   // INPUT: MIC pressed: the user asked for the microphone, so the automatic headset rule does not take it away
  struct Dock { QWindow* win = nullptr; std::shared_ptr<am::host::Plugin> pl; int strip = -1, slot = -1; QPointer<QQuickItem> area; } dock_; QTimer dockTimer_; void placeDock();
  QTimer tiktok_; QString loudBefore_; bool tiktokOn_ = false; void watchTikTok();   // TIKTOK AUTO: TikTok LIVE Studio open -> TIKTOK LIVE -15 LUFS
  QTimer timer_; QTimer hotplug_; std::string fingerprint_; bool simulated_ = false;
  // HOT-PLUG WHILE CAPTURING: the system's notifications (devWatch_) mark devMon_ and poll at once (devNotify_ debounces a burst); the
  // fingerprint runs on its own short thread (never behind a stuck audio-service job); a rescan asked during a scan runs right after it
  std::unique_ptr<am::DeviceChangeWatch> devWatch_; am::DeviceMonitor devMon_; QTimer devNotify_; QElapsedTimer fpSince_; bool rescanAgain_ = false;
  bool live_ = false; int liveStrip_ = 0;
  mutable QSettings settings_;
};
