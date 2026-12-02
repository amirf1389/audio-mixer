// STUDIO (1.28): see Studio.h.
#include "Studio.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTime>
#include <QUrl>
#include <algorithm>
#include <cmath>

#include "Apps.h"
#include "Engine.h"
#include "Media.h"
#include "fx/fx.hpp"
#include "samples/padbank.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#ifdef AMIX_CAMERA
#include <QCamera>
#include <QImage>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QVideoFrame>
#include <QVideoSink>
#endif

namespace {
const char* kindOf(const QString& tool) { return tool == QLatin1String("denoise") ? "fx:aidenoise" : tool == QLatin1String("autogain") ? "fx:autogain" : tool == QLatin1String("twostage") ? "fx:twostage" : ""; }
QStringList knobsOf(const QString& tool) {
  if (tool == QLatin1String("denoise")) return {"learn", "reduce", "sense", "dereverb", "rt60", "out"};
  if (tool == QLatin1String("autogain")) return {"target", "speed", "range", "gate"};
  if (tool == QLatin1String("twostage")) return {"mode", "target", "range", "thresh", "ratio", "out"};
  return {};
}
double off(double db) { return db <= -60 ? -60 : db; }
}  // namespace

// the calibration's player and recorder: plays the plan into the master, records the microphone strip as the device delivers it
struct Studio::CalIo final : am::Runtime::Tap, am::Runtime::ExtraSource {
  std::vector<float> play, rec; std::atomic<std::size_t> pos{0}, recN{0}; int strip = 0; bool playing = true;
  void render(float* L, float* R, std::size_t n, double) override {
    std::size_t p = pos.load();
    for (std::size_t i = 0; i < n; ++i) { const float v = playing && p < play.size() ? play[p] : 0.f; L[i] = v; R[i] = v; ++p; }
    pos.store(p);
  }
  void onBlock(const float* const* strips, int nStrips, const float*, const float*, std::size_t n, double) override {
    std::size_t r = recN.load(); if (strip < 0 || strip >= nStrips || !strips[strip]) return;
    for (std::size_t i = 0; i < n && r < rec.size(); ++i) rec[r++] = strips[strip][i];
    recN.store(r);
  }
};

Studio::Studio(Engine* engine, Media* media, Apps* apps, QObject* parent) : QObject(parent), engine_(engine), media_(media), apps_(apps) {
  t0_ = QDateTime::currentMSecsSinceEpoch();
  dual_.resize(am::kMaxStrips); fxSend_.assign(am::kMaxStrips, {-60.0, -60.0}); preset_.assign(am::kMaxStrips, QStringLiteral("off"));
  dualOn_ = s_.value("studio/dualOn", false).toBool(); isolate_ = s_.value("studio/isolate", false).toBool(); safe_ = s_.value("studio/safe", false).toBool();
  airOn_ = s_.value("studio/airOn", false).toBool(); airDelay_ = s_.value("studio/airDelay", 3.0).toDouble();
  boardStrip_ = s_.value("studio/boardStrip", -1).toInt(); mediaStrip_ = s_.value("studio/mediaStrip", -1).toInt(); fxOn_ = s_.value("studio/fxOn", false).toBool();
  rulesOn_ = s_.value("studio/rulesOn", false).toBool(); gameNames_ = s_.value("studio/gameNames", QStringLiteral("game, valorant, fortnite, minecraft, cs2, league")).toString();
  presOn_ = s_.value("studio/presOn", false).toBool(); presStrip_ = s_.value("studio/micStrip", 0).toInt(); presence_.setAwaySec(s_.value("studio/awaySec", 20.0).toDouble());
  rules_.setDebounce(s_.value("studio/debounce", 2.0).toDouble()); rules_.setCooldown(s_.value("studio/cooldown", 5.0).toDouble());
  const QJsonObject j = QJsonDocument::fromJson(s_.value("studio/state").toByteArray()).object();
  for (const QJsonValue& v : j.value("dual").toArray()) { const QJsonObject o = v.toObject(); const int i = o.value("strip").toInt(-1); if (i < 0 || i >= am::kMaxStrips) continue; DualUi& d = dual_[static_cast<std::size_t>(i)]; d.streamDb = o.value("s").toDouble(); d.monitorDb = o.value("m").toDouble(); d.chat = o.value("chat").toBool(); d.media = o.value("media").toBool(); }
  for (const QJsonValue& v : j.value("fx").toArray()) { const QJsonObject o = v.toObject(); const int i = o.value("strip").toInt(-1); if (i < 0 || i >= am::kMaxStrips) continue; fxSend_[static_cast<std::size_t>(i)] = {o.value("r").toDouble(-60), o.value("d").toDouble(-60)}; preset_[static_cast<std::size_t>(i)] = o.value("p").toString("off"); }
  { int k = 0; for (const QJsonValue& v : j.value("mm").toArray()) { if (k >= am::smix::MixMinus::kMax) break; const QJsonObject o = v.toObject(); mm_[k].strip = o.value("strip").toInt(-1); mm_[k].db = o.value("db").toDouble(); mm_[k].out = o.value("out").toInt(-1); ++k; } }
  { int k = 0; for (const QJsonValue& v : j.value("pads").toArray()) { if (k >= am::board::Board::kPads) break; const QJsonObject o = v.toObject(); PadUi& p = pads_[k]; p.source = o.value("source").toString(); p.name = o.value("name").toString(); p.mode = o.value("mode").toInt(); p.gainDb = o.value("gain").toDouble();
      board_.setMode(k, static_cast<am::board::Mode>(std::clamp(p.mode, 0, 2))); board_.setGainDb(k, p.gainDb); ++k; } }
  { std::vector<am::rules::SceneRule> l; for (const QJsonValue& v : j.value("rules").toArray()) { const QJsonObject o = v.toObject(); am::rules::SceneRule r; r.on = o.value("on").toBool(true); r.cond = static_cast<am::rules::Cond>(std::clamp(o.value("cond").toInt(), 0, 3)); r.app = o.value("app").toString().toStdString(); r.seconds = o.value("seconds").toDouble(10); r.fromMin = o.value("from").toInt(); r.toMin = o.value("to").toInt(); r.scene = o.value("scene").toInt(); r.priority = o.value("priority").toInt(); l.push_back(r); } rules_.setRules(l); }
  connect(&poll_, &QTimer::timeout, this, &Studio::pollLive); poll_.start(250);
  if (presOn_) startCamera(true);
}
Studio::~Studio() {
  poll_.stop(); if (engine_) { engine_->setCalIo(nullptr, nullptr); if (am::Runtime* rt = engine_->runtime()) { rt->setInternalSource(am::Runtime::kIntSoundboard, nullptr); rt->setInternalSource(am::Runtime::kIntMedia, nullptr); } }
  if (media_ && engine_ && mediaStrip_ >= 0) engine_->setMediaSource(media_->source());
}
void Studio::touch() { ++tick_; save(); emit changed(); }
void Studio::save() {
  s_.setValue("studio/dualOn", dualOn_); s_.setValue("studio/isolate", isolate_); s_.setValue("studio/safe", safe_); s_.setValue("studio/airOn", airOn_); s_.setValue("studio/airDelay", airDelay_);
  s_.setValue("studio/boardStrip", boardStrip_); s_.setValue("studio/mediaStrip", mediaStrip_); s_.setValue("studio/fxOn", fxOn_); s_.setValue("studio/rulesOn", rulesOn_); s_.setValue("studio/gameNames", gameNames_);
  s_.setValue("studio/presOn", presOn_); s_.setValue("studio/micStrip", presStrip_); s_.setValue("studio/awaySec", presence_.awaySec()); s_.setValue("studio/debounce", rules_.debounce());
  QJsonObject j; QJsonArray dual, fx, mm, pads, rules;
  for (int i = 0; i < am::kMaxStrips; ++i) { const DualUi& d = dual_[static_cast<std::size_t>(i)]; if (d.streamDb != 0 || d.monitorDb != 0 || d.chat || d.media) dual << QJsonObject{{"strip", i}, {"s", d.streamDb}, {"m", d.monitorDb}, {"chat", d.chat}, {"media", d.media}};
    const auto& f = fxSend_[static_cast<std::size_t>(i)]; if (f.first > -60 || f.second > -60 || preset_[static_cast<std::size_t>(i)] != QLatin1String("off")) fx << QJsonObject{{"strip", i}, {"r", f.first}, {"d", f.second}, {"p", preset_[static_cast<std::size_t>(i)]}}; }
  for (const MmUi& m : mm_) mm << QJsonObject{{"strip", m.strip}, {"db", m.db}, {"out", m.out}};
  for (const PadUi& p : pads_) pads << QJsonObject{{"source", p.source}, {"name", p.name}, {"mode", p.mode}, {"gain", p.gainDb}};
  for (const auto& r : rules_.rules()) rules << QJsonObject{{"on", r.on}, {"cond", static_cast<int>(r.cond)}, {"app", QString::fromStdString(r.app)}, {"seconds", r.seconds}, {"from", r.fromMin}, {"to", r.toMin}, {"scene", r.scene}, {"priority", r.priority}};
  j["dual"] = dual; j["fx"] = fx; j["mm"] = mm; j["pads"] = pads; j["rules"] = rules; s_.setValue("studio/state", QJsonDocument(j).toJson(QJsonDocument::Compact));
}

// ───────── VOICE AI ─────────
int Studio::toolSlot(int strip, const QString& kind) const { for (const QVariant& v : engine_->plugins(strip)) { const QVariantMap m = v.toMap(); if (m.value("kind").toString() == kind) return m.value("slot").toInt(); } return -1; }
int Studio::freeSlot(int strip) const { for (const QVariant& v : engine_->plugins(strip)) { const QVariantMap m = v.toMap(); if (m.value("kind").toString().isEmpty()) return m.value("slot").toInt(); } return -1; }
QVariantMap Studio::voice(int strip) const {
  QVariantMap out; if (strip < 0 || strip >= am::kMaxStrips) return out;
  for (const QString tool : {QStringLiteral("denoise"), QStringLiteral("autogain"), QStringLiteral("twostage")}) {
    QVariantMap t; const int slot = toolSlot(strip, QString::fromLatin1(kindOf(tool))); t["on"] = slot >= 0; t["slot"] = slot; QVariantMap vals, texts;
    if (slot >= 0) { const QVariantList ps = engine_->pluginParams(strip, slot); const QStringList ids = knobsOf(tool); for (int k = 0; k < ids.size() && k < ps.size(); ++k) { vals[ids[k]] = ps[k].toMap().value("value"); texts[ids[k]] = ps[k].toMap().value("text"); } }
    t["values"] = vals; t["texts"] = texts; out[tool] = t;
  }
  return out;
}
void Studio::setVoiceTool(int strip, const QString& tool, bool on) {
  if (strip < 0 || strip >= am::kMaxStrips) return; const QString kind = QString::fromLatin1(kindOf(tool)); if (kind.isEmpty()) return;
  const int slot = toolSlot(strip, kind);
  if (on && slot < 0) { const int f = freeSlot(strip); if (f >= 0) engine_->setPlugin(strip, f, kind); }
  else if (!on && slot >= 0) engine_->setPlugin(strip, slot, QString());
  touch();
}
void Studio::setVoiceParam(int strip, const QString& tool, const QString& id, double v) {
  const int slot = toolSlot(strip, QString::fromLatin1(kindOf(tool))); const int k = knobsOf(tool).indexOf(id); if (slot < 0 || k < 0) return;
  engine_->setPluginParam(strip, slot, k, std::clamp(v, 0.0, 1.0)); touch();
}
void Studio::learnNoise(int strip, bool on) { setVoiceParam(strip, QStringLiteral("denoise"), QStringLiteral("learn"), on ? 1.0 : 0.0); }

// ───────── STREAM MIX ─────────
QVariantMap Studio::dual() const {
  QVariantList l; const QVariantList st = engine_->stripState(); const int n = std::min<int>(engine_->strips(), static_cast<int>(st.size()));
  for (int i = 0; i < n; ++i) { const DualUi& d = dual_[static_cast<std::size_t>(i)]; l << QVariantMap{{"strip", i}, {"name", st[i].toMap().value("name")}, {"streamDb", d.streamDb}, {"monitorDb", d.monitorDb}, {"chat", d.chat}, {"media", d.media}}; }
  return {{"on", dualOn_}, {"streamBus", streamBus_}, {"monitorBus", monitorBus_}, {"isolateChat", isolate_}, {"streamSafe", safe_}, {"strips", l}, {"streamOut", 2 + 2 * streamBus_}, {"monitorOut", 2 + 2 * monitorBus_}};
}
void Studio::applyDualStrip(int i) {
  if (i < 0 || i >= am::kMaxStrips) return; const DualUi& d = dual_[static_cast<std::size_t>(i)];
  if (!dualOn_) { engine_->setSend(i, streamBus_, -60, false); engine_->setSend(i, monitorBus_, -60, false); return; }
  am::smix::DualStrip ds; ds.streamDb = d.streamDb; ds.monitorDb = d.monitorDb; ds.voiceChat = d.chat; ds.media = d.media; am::smix::DualState st; st.isolateChat = isolate_; st.streamSafe = safe_;
  double a = 0, b = 0; am::smix::dualSends(ds, st, a, b); engine_->setSend(i, streamBus_, off(a), false); engine_->setSend(i, monitorBus_, off(b), false);
}
void Studio::applyDual() { for (int i = 0, n = engine_->strips(); i < n; ++i) applyDualStrip(i); }
void Studio::setDualOn(bool on) {
  dualOn_ = on;
  if (on) { engine_->setBusName(streamBus_, QStringLiteral("STREAM MIX")); engine_->setBusName(monitorBus_, QStringLiteral("MONITOR MIX")); engine_->setBusLevel(streamBus_, 0); engine_->setBusLevel(monitorBus_, 0); engine_->setBusReturn(streamBus_, -60); engine_->setBusReturn(monitorBus_, -60); }
  applyDual(); if (on && airOn_) setAir(true, airDelay_); touch();
}
void Studio::setDualStrip(int i, const QString& key, const QVariant& v) {
  if (i < 0 || i >= am::kMaxStrips) return; DualUi& d = dual_[static_cast<std::size_t>(i)];
  if (key == QLatin1String("streamDb")) d.streamDb = std::clamp(v.toDouble(), -60.0, 10.0); else if (key == QLatin1String("monitorDb")) d.monitorDb = std::clamp(v.toDouble(), -60.0, 10.0);
  else if (key == QLatin1String("chat")) d.chat = v.toBool(); else if (key == QLatin1String("media")) d.media = v.toBool(); else return;
  applyDualStrip(i); touch();
}
void Studio::setIsolateChat(bool on) { isolate_ = on; applyDual(); touch(); }
void Studio::setStreamSafe(bool on) { safe_ = on; applyDual(); touch(); }
QVariantMap Studio::air() const {
  auto* e = dynamic_cast<am::fx::AirDelayFx*>(engine_->busEffect(streamBus_)); QVariantMap m{{"on", airOn_ && e}, {"delaySec", airDelay_}, {"bleeped", e ? static_cast<double>(e->bleepedSamples()) / std::max(1.0, rate_) : 0.0}};
  if (e) for (const auto& p : e->params()) { m[QString::fromStdString(p.id)] = p.value; m[QString::fromStdString(p.id) + "Text"] = QString::fromStdString(e->text(p.id, p.value)); }
  return m;
}
void Studio::setAir(bool on, double sec) {
  airOn_ = on; airDelay_ = std::clamp(sec, 1.0, 5.0);
  if (on) { if (!engine_->busEffect(streamBus_) || engine_->busEffect(streamBus_)->kind() != std::string("airdelay")) engine_->setBusFx(streamBus_, QStringLiteral("airdelay")); engine_->setBusReturn(streamBus_, -60); engine_->setBusFxParam(streamBus_, QStringLiteral("delay"), (airDelay_ - 1) / 4); }
  else if (engine_->busEffect(streamBus_) && engine_->busEffect(streamBus_)->kind() == std::string("airdelay")) engine_->setBusFx(streamBus_, QString());
  touch();
}
void Studio::setAirParam(const QString& id, double v) { if (id == QLatin1String("back") || id == QLatin1String("ahead") || id == QLatin1String("sound")) { engine_->setBusFxParam(streamBus_, id, v); touch(); } }
double Studio::bleep() { auto* e = dynamic_cast<am::fx::AirDelayFx*>(engine_->busEffect(streamBus_)); const double c = e ? e->bleep() : 0.0; touch(); return c; }
double Studio::dump() { auto* e = dynamic_cast<am::fx::AirDelayFx*>(engine_->busEffect(streamBus_)); const double c = e ? e->dump() : 0.0; touch(); return c; }
QVariantList Studio::mixMinus() const { QVariantList l; for (int k = 0; k < am::smix::MixMinus::kMax; ++k) l << QVariantMap{{"member", k}, {"strip", mm_[k].strip}, {"db", mm_[k].db}, {"output", mm_[k].out}}; return l; }
void Studio::applyMixMinus() { if (am::Runtime* rt = engine_->runtime()) for (int k = 0; k < am::smix::MixMinus::kMax; ++k) rt->setMixMinus(k, mm_[k].strip, mm_[k].db); }
void Studio::setMixMinus(int k, int strip, double db) { if (k < 0 || k >= am::smix::MixMinus::kMax) return; mm_[k].strip = strip < 0 || strip >= am::kMaxStrips ? -1 : strip; mm_[k].db = std::clamp(db, -60.0, 10.0); applyMixMinus(); touch(); }
void Studio::routeMixMinus(int k, int out) {
  if (k < 0 || k >= am::smix::MixMinus::kMax) return;
  if (mm_[k].out >= 0) engine_->setOutputRoute(mm_[k].out, am::Runtime::defaultOutputSource(mm_[k].out));
  mm_[k].out = out >= 0 && out < am::Runtime::kMaxOutputs ? out : -1; if (mm_[k].out >= 0) engine_->setOutputRoute(mm_[k].out, am::Runtime::kSrcMixMinus0 + k); touch();
}

// ───────── PRESENCE ─────────
bool Studio::presenceAvailable() const {
#ifdef AMIX_CAMERA
  return !QMediaDevices::videoInputs().isEmpty();
#else
  return false;
#endif
}
QVariantMap Studio::presence() const { return {{"available", presenceAvailable()}, {"on", presOn_}, {"strip", presStrip_}, {"awaySec", presence_.awaySec()}, {"present", presence_.present()}, {"muted", presMuted_}}; }
void Studio::setPresence(bool on, int strip, double awaySec) {
  if (presMuted_ && (!on || strip != presStrip_)) { engine_->setMute(presStrip_, false); presMuted_ = false; }
  presOn_ = on; presStrip_ = std::clamp(strip, 0, am::kMaxStrips - 1); presence_.setAwaySec(awaySec); presence_.reset(); startCamera(on); touch();
}
void Studio::presenceFrame(const std::uint8_t* rgb, int w, int h) {
  presence_.feed(rgb, w, h, static_cast<double>(QDateTime::currentMSecsSinceEpoch() - t0_) / 1000.0);
  if (!presOn_) return;
  if (!presence_.present() && !presMuted_) { engine_->setMute(presStrip_, true); presMuted_ = true; touch(); }
  else if (presence_.present() && presMuted_) { engine_->setMute(presStrip_, false); presMuted_ = false; touch(); }
}
void Studio::startCamera(bool on) {
#ifdef AMIX_CAMERA
  if (!on) { if (camera_) { camera_->deleteLater(); camera_ = nullptr; } return; }
  if (camera_ || QMediaDevices::videoInputs().isEmpty()) return;
  auto* holder = new QObject(this); auto* cam = new QCamera(QMediaDevices::defaultVideoInput(), holder); auto* session = new QMediaCaptureSession(holder); auto* sink = new QVideoSink(holder);
  session->setCamera(cam); session->setVideoSink(sink); auto last = std::make_shared<qint64>(0);
  connect(sink, &QVideoSink::videoFrameChanged, this, [this, last](const QVideoFrame& f) {   // about 4 frames a second, scaled to 64 x 48, read once, dropped
    const qint64 now = QDateTime::currentMSecsSinceEpoch(); if (now - *last < 250) return; *last = now;
    const QImage im = f.toImage().scaled(64, 48, Qt::IgnoreAspectRatio, Qt::FastTransformation).convertToFormat(QImage::Format_RGB888); if (im.isNull()) return;
    std::vector<std::uint8_t> rgb(static_cast<std::size_t>(64 * 48 * 3)); for (int y = 0; y < 48; ++y) std::copy(im.constScanLine(y), im.constScanLine(y) + 64 * 3, rgb.begin() + y * 64 * 3);
    presenceFrame(rgb.data(), 64, 48); });
  cam->start(); camera_ = holder;
#else
  (void)on; camera_ = nullptr;
#endif
}

// ───────── SOUNDBOARD / MEDIA ─────────
QVariantList Studio::pads() const {
  QVariantList l; for (int k = 0; k < am::board::Board::kPads; ++k) { const PadUi& p = pads_[k]; l << QVariantMap{{"pad", k}, {"name", p.name}, {"source", p.source}, {"mode", p.mode}, {"gainDb", p.gainDb}, {"loaded", board_.hasClip(k)}, {"playing", board_.playing(k)}, {"seconds", board_.seconds(k, rate_)}, {"key", k < 9 ? QString::number(k + 1) : QString()}}; }
  return l;
}
void Studio::loadPads() {
  if (rate_ <= 0) return;
  for (int k = 0; k < am::board::Board::kPads; ++k) {
    const PadUi& p = pads_[k]; if (p.source.isEmpty()) { board_.setClip(k, nullptr); continue; }
    auto c = std::make_shared<am::board::Clip>(); std::string err;
    if (am::pads::loadClip(p.source.toStdString(), rate_, c->L, c->R, err)) board_.setClip(k, c); else board_.setClip(k, nullptr);
  }
}
bool Studio::setPadSource(int k, const QString& source, const QString& name) {
  if (k < 0 || k >= am::board::Board::kPads) return false;
  QString src = source; if (src.startsWith(QLatin1String("file:///")) || src.startsWith(QLatin1String("file://"))) src = QStringLiteral("file:") + QUrl(src).toLocalFile();
  if (!src.isEmpty() && !am::pads::validSource(src.toStdString(), true)) return false;
  PadUi& p = pads_[k]; p.source = src; p.name = !name.isEmpty() ? name : QString::fromStdString(am::pads::sourceName(src.toStdString()));
  if (src.isEmpty()) board_.setClip(k, nullptr);
  else if (rate_ > 0) { auto c = std::make_shared<am::board::Clip>(); std::string err; if (am::pads::loadClip(src.toStdString(), rate_, c->L, c->R, err)) board_.setClip(k, c); }
  touch(); return true;
}
void Studio::setPadMode(int k, int mode) { if (k < 0 || k >= am::board::Board::kPads) return; pads_[k].mode = std::clamp(mode, 0, 2); board_.setMode(k, static_cast<am::board::Mode>(pads_[k].mode)); touch(); }
void Studio::setPadGain(int k, double db) { if (k < 0 || k >= am::board::Board::kPads) return; pads_[k].gainDb = std::clamp(db, -60.0, 12.0); board_.setGainDb(k, pads_[k].gainDb); touch(); }
void Studio::press(int k) { board_.press(k); ++tick_; emit changed(); }
void Studio::release(int k) { board_.release(k); ++tick_; emit changed(); }
void Studio::stopPads() { board_.stopAll(); ++tick_; emit changed(); }
QVariantMap Studio::strips() const { return {{"board", boardStrip_}, {"media", mediaStrip_}}; }
int Studio::freeStrip(int avoid) const {
  const QVariantList routes = engine_->inputRoutes(); am::Runtime* rt = engine_->runtime(); const int devIn = rt ? rt->inputChannels() : 2;
  for (int i = std::min(engine_->licensedChannels(), static_cast<int>(routes.size())) - 1; i >= 0; --i) {
    if (i == avoid || i == boardStrip_ || i == mediaStrip_) continue; const int r = routes[i].toInt();
    if (r < 0 || (r >= devIn && r < am::Runtime::kNetInBase)) return i;
  }
  return -1;
}
void Studio::setBoardStrip(bool on) {
  if (on && boardStrip_ < 0) { const int s = freeStrip(); if (s < 0) return; boardStrip_ = s; engine_->setInputRoute(s, am::Runtime::kIntInBase + 3 * am::Runtime::kIntSoundboard + 2); engine_->setName(s, QStringLiteral("SOUNDBOARD")); engine_->setGain(s, 0); engine_->setMute(s, false); }
  else if (!on && boardStrip_ >= 0) { engine_->setInputRoute(boardStrip_, -1); boardStrip_ = -1; }
  rtSeen_ = nullptr; reattach(); applyDual(); touch();
}
void Studio::setMediaStrip(bool on) {
  if (on && mediaStrip_ < 0) { const int s = freeStrip(); if (s < 0) return; mediaStrip_ = s; engine_->setInputRoute(s, am::Runtime::kIntInBase + 3 * am::Runtime::kIntMedia + 2); engine_->setName(s, QStringLiteral("MEDIA")); engine_->setGain(s, 0); engine_->setMute(s, false);   // "set 100": unity
    dual_[static_cast<std::size_t>(s)].media = true; }
  else if (!on && mediaStrip_ >= 0) { engine_->setInputRoute(mediaStrip_, -1); dual_[static_cast<std::size_t>(mediaStrip_)].media = false; mediaStrip_ = -1; }
  rtSeen_ = nullptr; reattach(); applyDual(); touch();
}
// after the sound card (re)opens: the players go back on their strips, the mix-minus members back into the runtime, the pads at the new rate
void Studio::reattach() {
  am::Runtime* rt = engine_->runtime(); const double rate = rt ? rt->sampleRate() : 0;
  if (rt == rtSeen_ && rate == rate_) return; rtSeen_ = rt;
  if (media_) { if (mediaStrip_ >= 0) engine_->setMediaSource(nullptr); else engine_->setMediaSource(media_->source()); }
  if (rt) { rt->setInternalSource(am::Runtime::kIntSoundboard, boardStrip_ >= 0 ? &board_ : nullptr); rt->setInternalSource(am::Runtime::kIntMedia, mediaStrip_ >= 0 && media_ ? media_->source() : nullptr); applyMixMinus(); }
  if (rate > 0 && rate != rate_) { rate_ = rate; loadPads(); }
}

// ───────── FX SENDS ─────────
QVariantMap Studio::fxSends() const {
  QVariantList l; const QVariantList st = engine_->stripState(); const int n = std::min<int>(engine_->strips(), static_cast<int>(st.size()));
  for (int i = 0; i < n; ++i) l << QVariantMap{{"strip", i}, {"name", st[i].toMap().value("name")}, {"reverbDb", fxSend_[static_cast<std::size_t>(i)].first}, {"delayDb", fxSend_[static_cast<std::size_t>(i)].second}, {"preset", preset_[static_cast<std::size_t>(i)]}};
  return {{"on", fxOn_}, {"reverbBus", reverbBus_}, {"delayBus", delayBus_}, {"strips", l}};
}
void Studio::setFxSendsOn(bool on) {
  fxOn_ = on;
  if (on) { engine_->setBusFx(reverbBus_, QStringLiteral("hall")); engine_->setBusName(reverbBus_, QStringLiteral("FX REVERB")); engine_->setBusReturn(reverbBus_, 0);
            engine_->setBusFx(delayBus_, QStringLiteral("syncdelay")); engine_->setBusName(delayBus_, QStringLiteral("FX DELAY")); engine_->setBusReturn(delayBus_, 0); }
  for (int i = 0, n = engine_->strips(); i < n; ++i) { engine_->setSend(i, reverbBus_, on ? fxSend_[static_cast<std::size_t>(i)].first : -60, false); engine_->setSend(i, delayBus_, on ? fxSend_[static_cast<std::size_t>(i)].second : -60, false); }
  touch();
}
void Studio::setFxSend(int i, const QString& which, double db) {
  if (i < 0 || i >= am::kMaxStrips) return; auto& f = fxSend_[static_cast<std::size_t>(i)]; db = std::clamp(db, -60.0, 10.0);
  if (which == QLatin1String("reverb")) { f.first = db; if (fxOn_) engine_->setSend(i, reverbBus_, db, false); } else { f.second = db; if (fxOn_) engine_->setSend(i, delayBus_, db, false); }
  touch();
}
void Studio::setVoicePreset(int i, const QString& preset) {
  if (i < 0 || i >= am::kMaxStrips) return;
  for (const QString k : {QStringLiteral("fx:robot"), QStringLiteral("fx:pitch")}) { const int s = toolSlot(i, k); if (s >= 0) engine_->setPlugin(i, s, QString()); }
  QString p = preset;
  if (p == QLatin1String("robot")) { const int s = freeSlot(i); if (s >= 0) engine_->setPlugin(i, s, QStringLiteral("fx:robot")); }
  else if (p == QLatin1String("high") || p == QLatin1String("deep")) { const int s = freeSlot(i); if (s >= 0) { engine_->setPlugin(i, s, QStringLiteral("fx:pitch")); engine_->setPluginParam(i, s, 0, p == QLatin1String("high") ? 0.5 + 5.0 / 24 : 0.5 - 5.0 / 24); } }   // +-5 semitones
  else p = QStringLiteral("off");
  preset_[static_cast<std::size_t>(i)] = p; touch();
}

// ───────── SCENE RULES ─────────
QVariantMap Studio::rules() const {
  QVariantList l; for (const auto& r : rules_.rules()) l << QVariantMap{{"on", r.on}, {"cond", static_cast<int>(r.cond)}, {"app", QString::fromStdString(r.app)}, {"seconds", r.seconds}, {"from", r.fromMin}, {"to", r.toMin}, {"scene", r.scene}, {"priority", r.priority}};
  return {{"on", rulesOn_}, {"debounce", rules_.debounce()}, {"gameNames", gameNames_}, {"last", lastRule_}, {"list", l}};
}
void Studio::setRulesOn(bool on) { rulesOn_ = on; touch(); }
void Studio::addRule(const QString& cond) {
  auto l = rules_.rules(); am::rules::SceneRule r; r.cond = cond == QLatin1String("game") ? am::rules::Cond::Game : cond == QLatin1String("silent") ? am::rules::Cond::Silent : cond == QLatin1String("time") ? am::rules::Cond::Time : am::rules::Cond::App;
  if (r.cond == am::rules::Cond::Time) { r.fromMin = 22 * 60; r.toMin = 6 * 60; }
  l.push_back(r); rules_.setRules(l); touch();
}
void Studio::setRule(int i, const QVariantMap& c) {
  auto l = rules_.rules(); if (i < 0 || i >= static_cast<int>(l.size())) return; am::rules::SceneRule& r = l[static_cast<std::size_t>(i)];
  if (c.contains("on")) r.on = c.value("on").toBool(); if (c.contains("cond")) r.cond = static_cast<am::rules::Cond>(std::clamp(c.value("cond").toInt(), 0, 3));
  if (c.contains("app")) r.app = c.value("app").toString().left(120).toStdString(); if (c.contains("seconds")) r.seconds = std::clamp(c.value("seconds").toDouble(), 1.0, 3600.0);
  if (c.contains("from")) r.fromMin = std::clamp(c.value("from").toInt(), 0, 1439); if (c.contains("to")) r.toMin = std::clamp(c.value("to").toInt(), 0, 1439);
  if (c.contains("scene")) r.scene = std::clamp(c.value("scene").toInt(), 0, 15); if (c.contains("priority")) r.priority = std::clamp(c.value("priority").toInt(), 0, 9);
  rules_.setRules(l); touch();
}
void Studio::removeRule(int i) { auto l = rules_.rules(); if (i < 0 || i >= static_cast<int>(l.size())) return; l.erase(l.begin() + i); rules_.setRules(l); touch(); }
void Studio::setRuleTiming(double debounce, double cooldown) { rules_.setDebounce(debounce); rules_.setCooldown(cooldown); s_.setValue("studio/cooldown", cooldown); touch(); }
void Studio::setGameNames(const QString& l) { gameNames_ = l.left(400); touch(); }
QString Studio::foregroundApp() const {
#ifdef _WIN32
  HWND w = GetForegroundWindow(); if (!w) return {}; DWORD pid = 0; GetWindowThreadProcessId(w, &pid); if (!pid) return {};
  HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); if (!h) return {}; wchar_t buf[MAX_PATH]; DWORD n = MAX_PATH; QString name;
  if (QueryFullProcessImageNameW(h, 0, buf, &n)) { name = QString::fromWCharArray(buf, static_cast<int>(n)); name = name.mid(name.lastIndexOf('\\') + 1); }
  CloseHandle(h); return name;
#else
  return {};   // the foreground program is read on Windows; elsewhere APP rules do not fire
#endif
}
void Studio::evalRules() {
  am::rules::RuleInputs in; in.foregroundApp = foregroundApp().toStdString(); in.micSilentSec = micSilent_; const QTime t = QTime::currentTime(); in.minuteOfDay = t.hour() * 60 + t.minute();
  if (apps_) { const QStringList names = gameNames_.split(',', Qt::SkipEmptyParts);
    for (const QVariant& v : apps_->captures()) { const QVariantMap m = v.toMap(); if (m.value("state").toString() != QLatin1String("live")) continue; const QString n = m.value("name").toString();
      for (const QString& g : names) if (!g.trimmed().isEmpty() && n.contains(g.trimmed(), Qt::CaseInsensitive)) in.gameCapture = true; } }
  const int scene = rules_.update(in, static_cast<double>(QDateTime::currentMSecsSinceEpoch() - t0_) / 1000.0);
  if (scene >= 0 && rulesOn_) { engine_->recallScene(scene); lastRule_ = QStringLiteral("rule %1 recalled scene %2 at %3").arg(rules_.lastRule() + 1).arg(scene + 1).arg(t.toString("HH:mm:ss")); touch(); }
}

// ───────── live state, polled ─────────
void Studio::pollLive() {
  reattach();
  QVariantMap l; if (am::Runtime* rt = engine_->runtime()) { const am::Snapshot sn = rt->snapshot(); l["duckVoice"] = sn.duckVoice; l["duckGameLoud"] = sn.duckGameLoud; l["duckGrDb"] = sn.duckGrDb; }
  l["boardPeakDb"] = 20.0 * std::log10(board_.peak() + 1e-9);
  { const QVariantList m = engine_->meters(); const double in = presStrip_ < m.size() ? m[presStrip_].toMap().value("inDb").toDouble() : -120; micSilent_ = in < -55 ? micSilent_ + 0.25 : 0; }
  l["micSilentSec"] = micSilent_; l["present"] = presence_.present(); l["motion"] = presence_.motion(); l["skin"] = presence_.skin(); l["foreground"] = foregroundApp();
  if (auto* e = dynamic_cast<am::fx::AirDelayFx*>(engine_->busEffect(streamBus_))) l["bleeped"] = static_cast<double>(e->bleepedSamples()) / std::max(1.0, rate_);
  bool any = false; for (int k = 0; k < am::board::Board::kPads; ++k) any = any || board_.playing(k); l["boardPlaying"] = any;
  live_ = l; emit liveChanged();
  evalRules(); calPoll();
}

// ───────── ROOM & MIC CALIBRATION ─────────
QVariantMap Studio::cal() const {
  const am::cal::Result& r = calRes_; double progress = 0; if (cal_ && !cal_->rec.empty()) progress = static_cast<double>(cal_->recN.load()) / static_cast<double>(cal_->rec.size());
  QVariantMap res{{"ok", r.ok}, {"noiseFloorDb", r.noiseFloorDb}, {"roomLevelDb", r.roomLevelDb}, {"peakDb", r.peakDb}, {"rt60", r.rt60}, {"rumble", r.rumbleShare}, {"voicePeakDb", r.voicePeakDb}, {"voiceRmsDb", r.voiceRmsDb}, {"snrDb", r.snrDb},
                  {"gainDb", r.gainDb}, {"hpfHz", r.hpfHz}, {"denoise", r.denoise}, {"dereverb", r.dereverb}, {"gateDb", r.gateDb}, {"note", QString::fromStdString(r.note)}};
  return {{"state", calState_}, {"progress", progress}, {"strip", calStrip_}, {"note", calNote_}, {"result", res}};
}
bool Studio::calStart(int strip, bool sweep) {
  am::Runtime* rt = engine_->runtime(); if (!rt) { calNote_ = QStringLiteral("start the sound card first"); calState_ = QStringLiteral("failed"); touch(); return false; }
  engine_->setCalIo(nullptr, nullptr); calStrip_ = std::clamp(strip, 0, am::kMaxStrips - 1); calRes_ = {}; calRoom_.clear();
  am::cal::Plan p; p.sweep = sweep; auto io = std::make_unique<CalIo>(); io->play = am::cal::makeSignal(p, rt->sampleRate()); io->rec.assign(io->play.size(), 0.f); io->strip = calStrip_;
  cal_ = std::move(io); rt->setTapRawStrip(calStrip_); engine_->setCalIo(cal_.get(), cal_.get()); calState_ = QStringLiteral("room"); calNote_ = QStringLiteral("playing the test sound: keep the room quiet"); touch(); return true;
}
bool Studio::calVoice() {
  am::Runtime* rt = engine_->runtime(); if (!rt || calState_ != QLatin1String("roomdone")) return false;
  engine_->setCalIo(nullptr, nullptr); auto io = std::make_unique<CalIo>(); io->playing = false; io->rec.assign(static_cast<std::size_t>(3.0 * rt->sampleRate()), 0.f); io->strip = calStrip_;
  cal_ = std::move(io); rt->setTapRawStrip(calStrip_); engine_->setCalIo(cal_.get(), cal_.get()); calState_ = QStringLiteral("voice"); calNote_ = QStringLiteral("speak now as you do on air, 3 seconds"); touch(); return true;
}
void Studio::calPoll() {
  if (!cal_ || (calState_ != QLatin1String("room") && calState_ != QLatin1String("voice"))) return;
  if (cal_->recN.load() < cal_->rec.size()) { ++tick_; emit changed(); return; }
  engine_->setCalIo(nullptr, nullptr); if (am::Runtime* rt = engine_->runtime()) rt->setTapRawStrip(-1);
  const double fs = rate_ > 0 ? rate_ : 48000;
  if (calState_ == QLatin1String("room")) { calRoom_ = cal_->rec; am::cal::Plan p; calRes_ = am::cal::analyseRoom(calRoom_.data(), calRoom_.size(), fs, p);
    calState_ = calRes_.ok ? QStringLiteral("roomdone") : QStringLiteral("failed"); calNote_ = calRes_.ok ? QStringLiteral("room measured: now the voice step") : QString::fromStdString(calRes_.note); }
  else { am::cal::analyseVoice(calRes_, cal_->rec.data(), cal_->rec.size()); am::cal::suggest(calRes_); calState_ = QStringLiteral("done"); calNote_ = QStringLiteral("measured: APPLY sets gain, HPF, denoise and gate on the strip"); }
  touch();   // cal_ stays until the next step: the audio thread may still be in the block that finished it
}
void Studio::calCancel() { engine_->setCalIo(nullptr, nullptr); if (am::Runtime* rt = engine_->runtime()) rt->setTapRawStrip(-1); calState_ = QStringLiteral("idle"); calNote_.clear(); touch(); }
void Studio::calFromRecording(const std::vector<float>& room, const std::vector<float>& voice, int strip) {
  calStrip_ = strip; am::cal::Plan p; calRes_ = am::cal::analyseRoom(room.data(), room.size(), 48000, p); am::cal::analyseVoice(calRes_, voice.data(), voice.size()); am::cal::suggest(calRes_);
  calState_ = QStringLiteral("done"); calNote_ = QStringLiteral("measured: APPLY sets gain, HPF, denoise and gate on the strip"); touch();
}
void Studio::calApply() {
  if (calState_ != QLatin1String("done")) return; const am::cal::Result& r = calRes_; const int s = calStrip_;
  engine_->setTrim(s, std::clamp(r.gainDb, -24.0, 24.0));
  engine_->setCrossover(s, 0, 2, r.hpfHz, 0, 20000);
  engine_->setGate(s, true, r.gateDb, -30, 1, 150, 200);
  setVoiceTool(s, QStringLiteral("denoise"), true); setVoiceParam(s, QStringLiteral("denoise"), QStringLiteral("reduce"), r.denoise); setVoiceParam(s, QStringLiteral("denoise"), QStringLiteral("dereverb"), r.dereverb);
  if (r.rt60 > 0) setVoiceParam(s, QStringLiteral("denoise"), QStringLiteral("rt60"), std::clamp((r.rt60 - 0.2) / 2.8, 0.0, 1.0));
  calNote_ = QStringLiteral("applied to the strip"); calState_ = QStringLiteral("applied"); touch();
}

// ───────── the screenshots ─────────
void Studio::demo() {
  setDualOn(true); if (engine_->strips() > 1) { setDualStrip(1, QStringLiteral("chat"), true); setDualStrip(1, QStringLiteral("streamDb"), -3.0); }
  setIsolateChat(true); setMediaStrip(true); setBoardStrip(true); setStreamSafe(true); setAir(true, 3.0);
  static const char* names[] = {"AIRHORN", "APPLAUSE", "DRUM ROLL", "LASER", "RIMSHOT", "WHOOSH", "BELL", "CHIME", "INTRO", "OUTRO", "BREAK", "BUZZER"};
  for (int k = 0; k < am::board::Board::kPads; ++k) { setPadSource(k, QStringLiteral("sample:%1").arg(k + 1), QString::fromLatin1(names[k])); setPadMode(k, k == 8 ? 1 : k == 11 ? 2 : 0); }
  setPadGain(0, -3);
  setVoiceTool(0, QStringLiteral("denoise"), true); setVoiceTool(0, QStringLiteral("autogain"), true); setVoiceTool(0, QStringLiteral("twostage"), true); setVoiceParam(0, QStringLiteral("denoise"), QStringLiteral("dereverb"), 0.4);
  setFxSendsOn(true); setFxSend(0, QStringLiteral("reverb"), -14); setFxSend(0, QStringLiteral("delay"), -20); if (engine_->strips() > 1) setVoicePreset(1, QStringLiteral("robot"));
  setMixMinus(0, 0, 0); if (engine_->strips() > 1) setMixMinus(1, 1, 0);
  if (rules_.rules().empty()) { addRule(QStringLiteral("app")); setRule(0, {{"app", "valorant"}, {"scene", 2}}); addRule(QStringLiteral("silent")); setRule(1, {{"seconds", 30}, {"scene", 4}}); addRule(QStringLiteral("time")); setRule(2, {{"scene", 7}}); }
  setRulesOn(true);
  QVariantMap d = engine_->duckState(); Q_UNUSED(d); engine_->setDuck({{"on", true}, {"vad", true}, {"gameAware", true}, {"gameDb", -30}, {"depth", -15}, {"keyStrips", QVariantList{0}}, {"targetStrips", QVariantList{1}}});
  // the wizard's result page from a synthetic room (RT60 0.6 s, floor -64 dBFS) and a synthetic voice (peak -22 dBFS)
  am::cal::Plan p; const auto sig = am::cal::makeSignal(p, 48000); std::vector<float> room(sig.size()); std::uint32_t g = 7; const double dk = std::exp(-std::log(1e6) / (0.6 * 48000)); double e = 0;
  for (std::size_t i = 0; i < sig.size(); ++i) { g = g * 1664525u + 1013904223u; const double w = static_cast<double>(g >> 8) / 8388608.0 - 1.0; e = dk * e + (1 - dk) * static_cast<double>(sig[i]) * sig[i]; room[i] = static_cast<float>(0.5 * std::sqrt(e) * w * 1.73 + 0.3 * sig[i] + 0.0011 * w); }
  std::vector<float> voice(144000); for (std::size_t i = 0; i < voice.size(); ++i) { const double t = static_cast<double>(i) / 48000; const double env = std::fmod(t, 0.3) < 0.2 ? std::sin(3.14159 * std::fmod(t, 0.3) / 0.2) : 0; voice[i] = static_cast<float>(0.079 * env * (0.6 * std::sin(6.2832 * 150 * t) + 0.3 * std::sin(6.2832 * 700 * t) + 0.1 * std::sin(6.2832 * 1300 * t))); }
  calFromRecording(room, voice, 0);
}
