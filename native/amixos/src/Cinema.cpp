#include "Cinema.h"

#include <QThread>
#include <algorithm>

#include "Engine.h"

using namespace am::fx::cinema;
namespace { constexpr int kOutputs = 32; }   // the console's device outputs (Engine::kOutputs)

Cinema::Cinema(Engine* engine, QObject* parent) : QObject(parent), engine_(engine) {
  saveTimer_.setSingleShot(true); saveTimer_.setInterval(600); connect(&saveTimer_, &QTimer::timeout, this, &Cinema::save);
  stage_.renderer().setLayout(layoutOf("7.1.4"));
  load();
  // the engine was started, stopped or restarted on another device: the stage follows the runtime that plays now
  connect(engine_, &Engine::stateChanged, this, [this] { if (engine_->runtime() != rt_) { rt_ = nullptr; routed_ = false; if (on_) attach(); } });
  if (on_) attach();
}
Cinema::~Cinema() { save(); detach(); }
void Cinema::say(const QString& s) { if (s != note_) { note_ = s; emit changed(); } }

void Cinema::attach() {
  am::Runtime* rt = engine_->runtime(); if (!rt || rt == rt_) return;
  stage_.setSampleRate(rt->sampleRate(), static_cast<int>(std::max(64u, rt->blockFrames())));   // not yet heard by this runtime: safe to size
  for (int i = 0; i < kInputs; ++i) { const Renderer::Slot s = stage_.renderer().slot(i); Q_UNUSED(s); const int st = stage_.stripOf(i); if (st >= 0) rt->setObjectStrip(st, true); }
  rt->setObjectStage(&stage_); rt_ = rt; routeSpeakers(speakers());
}
void Cinema::detach() {
  if (!rt_ || engine_->runtime() != rt_) { rt_ = nullptr; routed_ = false; return; }
  routeSpeakers(false);
  for (int i = 0; i < kInputs; ++i) { const int st = stage_.stripOf(i); if (st >= 0) rt_->setObjectStrip(st, false); }
  rt_->setObjectStage(nullptr); if (rt_->running()) QThread::msleep(40);   // one more block passes before the stage may go
  rt_ = nullptr;
}
// the layout's speakers on device outputs FIRST OUTPUT .. : what those outputs carried before is kept and given back
void Cinema::routeSpeakers(bool want) {
  if (routed_) { for (int k = 0; k < routedN_ && k < savedOuts_.size(); ++k) engine_->setOutputRoute(routedFirst_ + k, savedOuts_[k].toInt()); routed_ = false; savedOuts_.clear(); }
  if (!want || !on_ || !rt_) return;
  const Layout& L = am::fx::cinema::layout(layout()); const int outs = rt_->outputChannels(); const QVariantList now = engine_->outputRoutes();
  if (outs < firstOut_ + L.n) say(tr("%1 needs %2 outputs from output %3 on; this device has %4. The speakers it has are fed, the rest are not heard: pick a smaller layout or HEADPHONES.").arg(QString::fromLatin1(L.name)).arg(L.n).arg(firstOut_ + 1).arg(outs)); else say({});
  routedFirst_ = firstOut_; routedN_ = std::min(L.n, kOutputs - firstOut_); if (routedN_ < 0) routedN_ = 0;
  for (int k = 0; k < routedN_; ++k) { savedOuts_ << (routedFirst_ + k < now.size() ? now[routedFirst_ + k].toInt() : am::Runtime::defaultOutputSource(routedFirst_ + k)); engine_->setOutputRoute(routedFirst_ + k, am::Runtime::kSrcObj0 + k); }
  routed_ = true;
}
void Cinema::setOn(bool v) { if (v == on_) return; if (v) { on_ = true; attach(); if (!rt_) say(tr("The stage starts with the engine: press START.")); } else { detach(); on_ = false; say({}); } saveTimer_.start(); emit changed(); emit moved(); }
void Cinema::setLayout(int i) { i = std::clamp(i, 0, am::fx::cinema::layouts() - 1); if (i == layout()) return; stage_.renderer().setLayout(i); if (on_ && rt_) routeSpeakers(speakers()); saveTimer_.start(); emit changed(); emit moved(); }
void Cinema::setSpeakers(bool v) { if (v == speakers()) return; stage_.renderer().setSpeakers(v); if (on_ && rt_) routeSpeakers(v); if (!v) say({}); saveTimer_.start(); emit changed(); }
void Cinema::setHeadphones(bool v) { if (v == headphones()) return; stage_.renderer().setBinaural(v); saveTimer_.start(); emit changed(); }
void Cinema::setFirstOutput(int o) { o = std::clamp(o, 0, kOutputs - 2); if (o == firstOut_) return; firstOut_ = o; if (on_ && rt_) routeSpeakers(speakers()); saveTimer_.start(); emit changed(); }
void Cinema::setRoom(double v) { stage_.renderer().setReverb(v, decay()); saveTimer_.start(); emit changed(); }
void Cinema::setDecay(double v) { stage_.renderer().setReverb(room(), v); saveTimer_.start(); emit changed(); }
void Cinema::setCompressor(double v) { stage_.renderer().setCompressor(v); saveTimer_.start(); emit changed(); }
void Cinema::setLimiter(bool v) { stage_.renderer().setLimiter(v); saveTimer_.start(); emit changed(); }
void Cinema::setMasterDb(double v) { stage_.renderer().setMasterDb(v); saveTimer_.start(); emit changed(); }
void Cinema::setLfeDb(double v) { stage_.renderer().setLfeDb(v); saveTimer_.start(); emit changed(); }

QVariantList Cinema::layouts() const {
  QVariantList l; for (int i = 0; i < am::fx::cinema::layouts(); ++i) { const Layout& L = am::fx::cinema::layout(i); QVariantList sp;
    for (int k = 0; k < L.n; ++k) sp << QVariantMap{{"name", QString::fromLatin1(L.spk[k].name)}, {"az", L.spk[k].az}, {"el", L.spk[k].el}, {"lfe", k == L.lfe}};
    l << QVariantMap{{"id", QString::fromLatin1(L.id)}, {"name", QString::fromLatin1(L.name)}, {"channels", L.n}, {"speakers", sp}}; }
  return l;
}
QVariantMap Cinema::input(int i) const {
  if (i < 0 || i >= kInputs) return {}; const Renderer::Slot s = stage_.renderer().slot(i); const bool bed = i < kBed;
  return {{"input", i}, {"bed", bed}, {"name", bed ? QStringLiteral("BED ") + QString::fromLatin1(bedName(i)) : QStringLiteral("OBJ %1").arg(i - kBed + 1)}, {"strip", stage_.stripOf(i)}, {"on", s.on},
          {"az", s.az}, {"el", s.el}, {"dist", s.dist}, {"spread", s.spread}, {"room", s.room}, {"lfe", i == kBedLfe}};
}
QVariantList Cinema::used() const { QVariantList l; for (int i = 0; i < kInputs; ++i) if (stage_.stripOf(i) >= 0) l << input(i); return l; }
void Cinema::assign(int i, int strip) {
  if (i < 0 || i >= kInputs) return; if (strip >= am::kMaxStrips) return; if (strip < 0) strip = -1;
  const int was = stage_.stripOf(i); if (was == strip) return;
  if (strip >= 0) { const int other = stage_.inputOf(strip); if (other >= 0) assign(other, -1); }   // a strip is one input
  const Renderer::Slot s = stage_.renderer().slot(i);
  stage_.assign(i, strip); stage_.renderer().setSlot(i, strip >= 0, s.az, s.el, s.dist, s.spread, s.room);
  if (rt_ && engine_->runtime() == rt_) { if (was >= 0) rt_->setObjectStrip(was, false); if (strip >= 0) rt_->setObjectStrip(strip, true); }
  saveTimer_.start(); emit changed(); emit moved();
}
int Cinema::addObject(int strip) {
  if (strip < 0 || strip >= am::kMaxStrips) return -1; const int has = stage_.inputOf(strip); if (has >= 0) return has;
  for (int i = kBed; i < kInputs; ++i) if (stage_.stripOf(i) < 0) { assign(i, strip); return i; }
  return -1;
}
void Cinema::place(int i, double az, double el, double dist, double spread, double room) {
  if (i < 0 || i >= kInputs) return; stage_.renderer().setSlot(i, stage_.stripOf(i) >= 0, az, el, dist, spread, room); saveTimer_.start(); emit moved();
}
void Cinema::clearAll() { for (int i = 0; i < kInputs; ++i) if (stage_.stripOf(i) >= 0) assign(i, -1); }
QVariantMap Cinema::meters() const {
  QVariantList in, sp; const Renderer& r = stage_.renderer(); for (int i = 0; i < kInputs; ++i) in << r.slotPeak(i); for (int k = 0; k < kMaxSpeakers; ++k) sp << r.speakerPeak(k);
  return {{"inputs", in}, {"speakers", sp}, {"ears", QVariantList{r.earPeak(0), r.earPeak(1)}}, {"gr", r.gainReductionDb()}};
}

void Cinema::save() {
  settings_.setValue("cinema/on", on_); settings_.setValue("cinema/layout", QString::fromLatin1(am::fx::cinema::layout(layout()).id)); settings_.setValue("cinema/speakers", speakers()); settings_.setValue("cinema/headphones", headphones());
  settings_.setValue("cinema/firstOutput", firstOut_); settings_.setValue("cinema/room", room()); settings_.setValue("cinema/decay", decay()); settings_.setValue("cinema/compressor", compressor());
  settings_.setValue("cinema/limiter", limiter()); settings_.setValue("cinema/masterDb", masterDb()); settings_.setValue("cinema/lfeDb", lfeDb());
  QStringList rows; for (int i = 0; i < kInputs; ++i) { const int st = stage_.stripOf(i); const Renderer::Slot s = stage_.renderer().slot(i); if (st < 0 && (i < kBed || (s.az == 0 && s.el == 0 && s.dist == 1 && s.spread == 0 && s.room == 0))) continue;
    rows << QStringLiteral("%1,%2,%3,%4,%5,%6,%7").arg(i).arg(st).arg(s.az, 0, 'f', 2).arg(s.el, 0, 'f', 2).arg(s.dist, 0, 'f', 3).arg(s.spread, 0, 'f', 3).arg(s.room, 0, 'f', 3); }
  settings_.setValue("cinema/inputs", rows);
}
void Cinema::load() {
  Renderer& r = stage_.renderer(); const int li = layoutOf(settings_.value("cinema/layout", "7.1.4").toString().toLatin1().constData()); r.setLayout(li >= 0 ? li : layoutOf("7.1.4"));
  r.setSpeakers(settings_.value("cinema/speakers", false).toBool()); r.setBinaural(settings_.value("cinema/headphones", true).toBool());
  firstOut_ = std::clamp(settings_.value("cinema/firstOutput", 0).toInt(), 0, kOutputs - 2);
  r.setReverb(settings_.value("cinema/room", 0.25).toDouble(), settings_.value("cinema/decay", 0.4).toDouble()); r.setCompressor(settings_.value("cinema/compressor", 0.0).toDouble());
  r.setLimiter(settings_.value("cinema/limiter", true).toBool()); r.setMasterDb(settings_.value("cinema/masterDb", 0.0).toDouble()); r.setLfeDb(settings_.value("cinema/lfeDb", 0.0).toDouble());
  for (const QString& row : settings_.value("cinema/inputs").toStringList()) { const QStringList f = row.split(','); if (f.size() != 7) continue; const int i = f[0].toInt(), st = f[1].toInt(); if (i < 0 || i >= kInputs || st >= am::kMaxStrips) continue;
    if (st >= 0 && stage_.inputOf(st) >= 0) continue; stage_.assign(i, st); r.setSlot(i, st >= 0, f[2].toDouble(), f[3].toDouble(), f[4].toDouble(), f[5].toDouble(), f[6].toDouble()); }
  on_ = settings_.value("cinema/on", false).toBool();
}
