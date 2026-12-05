#include "Net.h"
#include "Frame.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDateTime>
#include <QThread>

#include "Engine.h"

using namespace am::net;
static constexpr int kNetStrips = am::kMaxStrips;   // the console runs every strip the engine has

Net::Net(Engine* engine, QObject* parent) : QObject(parent), engine_(engine) {
  map_.load(s_.value("net/midiMap").toString().toStdString());
  connect(engine_, &Engine::stateChanged, this, &Net::attach);
  timer_.setInterval(500); connect(&timer_, &QTimer::timeout, this, [this] { emit statsChanged(); }); timer_.start();
}

Net::~Net() {
  patch(false);
  hub_.aesTap.store(nullptr); hub_.aesIn.store(nullptr); hub_.srtTap.store(nullptr); hub_.srtIn.store(nullptr); wire(); QThread::msleep(40);
  tx_.stop(); rx_.stop(); disc_.stop(); ptp_.stop(); rtpMidi_.stop(); ports_.close();
}

QStringList Net::cards() const { QStringList l; for (const std::string& a : localAddresses()) l << QString::fromStdString(a); return l; }

void Net::wire() {
  am::Runtime* rt = engine_->runtime(); if (!rt) return;
  const bool tap = hub_.aesTap.load() || hub_.srtTap.load(), in = hub_.aesIn.load() || hub_.srtIn.load();
  rt->setNetTap(tap ? &hub_ : nullptr); rt->setNetInput(in ? &hub_ : nullptr);
}

// The engine makes a new am::Runtime at every device open and drops it at stop. The sender's rate must be the runtime's: restart it when it changed.
void Net::attach() {
  am::Runtime* rt = engine_->runtime(); const double rate = rt ? rt->sampleRate() : 0;
  if (rt == rt_ && rate == rate_) return;
  rt_ = rt; rate_ = rate;
  if (!rt) return;
  if (txWanted_ && (!tx_.running() || tx_.desc().rate != static_cast<int>(rate + 0.5))) { hub_.aesTap.store(nullptr); tx_.stop(); startSend(); }
  wire();   // the new runtime gets the hub (the AES67 sender / receiver and the SRT extension stay on it)
}

bool Net::startSend() {
  stopSend(); txWanted_ = true;
  am::Runtime* rt = engine_->runtime(); if (!rt) { fail(tr("Start the sound card first: the stream carries the mixer's master.")); return false; }
  StreamDesc d; d.name = txName().toStdString(); d.address = txAddress().toStdString(); d.port = txPort(); d.channels = txChannels(); d.bits = txBits(); d.rate = static_cast<int>(rt->sampleRate() + 0.5);
  d.sessionId = static_cast<std::uint32_t>(QDateTime::currentSecsSinceEpoch());
  std::string err; if (!tx_.start(d, card().toStdString(), true, err)) { txWanted_ = false; fail(QString::fromStdString(err)); return false; }
  hub_.aesTap.store(&tx_); wire(); rt_ = rt; rate_ = rt->sampleRate(); msg_.clear(); emit changed(); return true;
}
void Net::stopSend() { txWanted_ = false; if (!tx_.running()) return; hub_.aesTap.store(nullptr); wire(); QThread::msleep(30); tx_.stop(); emit changed(); }

bool Net::startReceive() {
  stopReceive();
  if (rtpMidi_.running() && portsClash(rxPort(), midiNetPort())) { fail(QStringLiteral("UDP port %1 is already used by NETWORK MIDI (ports %2 and %3): pick another receive port, or move network MIDI.").arg(rxPort()).arg(midiNetPort()).arg(midiNetPort() + 1)); return false; }
  StreamDesc d; d.address = rxAddress().toStdString(); d.port = rxPort(); d.channels = rxChannels(); d.bits = rxBits(); d.rate = rxRate();
  std::string err; if (!rx_.start(d, card().toStdString(), rxLatency(), err)) { fail(QString::fromStdString(err)); return false; }
  hub_.aesIn.store(&rx_); wire();
  patch(true); msg_.clear(); emit changed(); return true;
}
void Net::stopReceive() { if (!rx_.running()) return; patch(false); hub_.aesIn.store(nullptr); wire(); QThread::msleep(30); rx_.stop(); emit changed(); }

// network channel k -> strip rxFirstStrip + k; switching the receiver off gives those strips their own device input back
void Net::patch(bool on) {
  for (int strip : patched_) engine_->setInputRoute(strip, strip);
  patched_.clear();
  const int first = rxFirstStrip(); if (!on || first < 1 || !rx_.running()) return;
  for (int k = 0; k < std::min(rxChannels(), am::Runtime::kNetInputs); ++k) { const int strip = first - 1 + k; if (strip >= kNetStrips) break; engine_->setInputRoute(strip, am::Runtime::kNetInBase + k); patched_ << strip; }
}
void Net::setRxFirstStrip(int v) { s_.setValue("net/rxFirstStrip", std::clamp(v, 0, kNetStrips)); patch(true); emit changed(); }

QVariantMap Net::stats() const {
  QVariantMap m; const SendStats t = tx_.stats(); const RecvStats r = rx_.stats();
  m["txPackets"] = static_cast<qulonglong>(t.packets); m["txDropped"] = static_cast<qulonglong>(t.droppedFrames); m["txMismatch"] = t.rateMismatch; m["txRate"] = tx_.desc().rate;
  m["rxPackets"] = static_cast<qulonglong>(r.packets); m["rxLost"] = static_cast<qulonglong>(r.lost); m["rxLate"] = static_cast<qulonglong>(r.late); m["rxUnderruns"] = static_cast<qulonglong>(r.underruns);
  m["rxSelfLoop"] = static_cast<qulonglong>(r.selfLoop);   // packets of our own send that came back and were dropped (a feedback loop stopped)
  m["rxFillMs"] = r.fillMs; m["rxIdleMs"] = r.idleMs; m["rxFrom"] = QString::fromStdString(r.from); m["rxLive"] = r.running && r.idleMs >= 0 && r.idleMs < 1000;
  const RtpMidiStats ms = rtpMidi_.stats(); m["midiPeers"] = ms.peers; m["midiPeer"] = QString::fromStdString(ms.lastPeer);
  return m;
}

bool Net::setDiscover(bool on) {
  if (!on) { disc_.stop(); emit changed(); return true; }
  std::string err; if (!disc_.start(card().toStdString(), err)) { fail(QString::fromStdString(err)); return false; }
  msg_.clear(); emit changed(); return true;
}
bool Net::setPtp(bool on) {
  if (!on) { ptp_.stop(); emit changed(); return true; }
  std::string err; if (!ptp_.start(card().toStdString(), err)) { fail(QString::fromStdString(err)); return false; }
  msg_.clear(); emit changed(); return true;
}
QVariantList Net::ptpMasters() const {
  QVariantList l;
  for (const am::net::PtpMaster& m : ptp_.masters()) l << QVariantMap{{"id", QString::fromStdString(m.id)}, {"from", QString::fromStdString(m.from)}, {"domain", m.domain}, {"priority1", m.priority1}, {"priority2", m.priority2},
      {"clockClass", m.clockClass}, {"clockName", QString::fromStdString(am::net::ptpClockName(m.clockClass))}, {"syncPerSec", m.syncPerSec}, {"age", m.lastSeenS}, {"steps", m.stepsRemoved}};
  return l;
}
QVariantList Net::streams() const {
  QVariantList l;
  for (const Found& f : disc_.list()) { QVariantMap m; m["name"] = QString::fromStdString(f.d.name); m["origin"] = QString::fromStdString(f.d.origin); m["address"] = QString::fromStdString(f.d.address); m["port"] = f.d.port;
    m["channels"] = f.d.channels; m["bits"] = f.d.bits; m["rate"] = f.d.rate; m["clock"] = QString::fromStdString(f.d.refClock); m["age"] = f.ageMs / 1000; l << m; }
  return l;
}
void Net::useStream(int index) {
  const std::vector<Found> l = disc_.list(); if (index < 0 || index >= static_cast<int>(l.size())) return;
  const StreamDesc& d = l[static_cast<std::size_t>(index)].d;
  s_.setValue("net/rxAddress", QString::fromStdString(d.address)); s_.setValue("net/rxPort", d.port); s_.setValue("net/rxChannels", std::clamp(d.channels, 1, 16)); s_.setValue("net/rxBits", d.bits == 16 ? 16 : 24); s_.setValue("net/rxRate", d.rate);
  emit changed();
}
QVariantList Net::transports() const { return QJsonDocument::fromJson(QByteArray::fromStdString(transportsJson())).array().toVariantList(); }

// ---- MIDI
am::net::MidiSink Net::sink() {   // called on a network or driver thread: hand the message to the interface thread
  return [this](const MidiMsg& m) { const int st = m.status, a = m.d1, b = m.d2; QMetaObject::invokeMethod(this, [this, st, a, b] { midiIn(st, a, b); }, Qt::QueuedConnection); };
}
void Net::setMidiLan(bool v) { s_.setValue("net/midiLan", v); if (rtpMidi_.running()) setMidiNet(true); emit changed(); }
bool Net::setMidiNet(bool on) {
  rtpMidi_.stop(); if (!on) { emit changed(); return true; }
  if (rx_.running() && portsClash(rxPort(), midiNetPort())) { fail(QStringLiteral("NETWORK MIDI needs UDP ports %1 and %2, and the AES67 receiver already listens on %3: pick another MIDI port.").arg(midiNetPort()).arg(midiNetPort() + 1).arg(rxPort())); emit changed(); return false; }
  std::string err; if (!rtpMidi_.start(txName().toStdString(), midiLan() ? std::string() : std::string("127.0.0.1"), midiNetPort(), sink(), err)) { fail(QString::fromStdString(err)); return false; }
  msg_.clear(); emit changed(); return true;
}
QVariantList Net::midiInputs() const { QVariantList l; for (const MidiPortInfo& p : am::net::midiInputs()) { QVariantMap m; m["id"] = QString::fromStdString(p.id); m["name"] = QString::fromStdString(p.name); l << m; } return l; }
bool Net::openMidi(const QString& id) {
  ports_.close(); if (id.isEmpty()) { emit changed(); return true; }
  std::string err; if (!ports_.open(id.toStdString(), sink(), err)) { fail(QString::fromStdString(err)); return false; }
  msg_.clear(); emit changed(); return true;
}
void Net::learn(const QString& kind, int strip) {
  const MidiAction::Kind k = kind == "fader" ? MidiAction::Fader : kind == "pan" ? MidiAction::Pan : kind == "mute" ? MidiAction::Mute : kind == "solo" ? MidiAction::Solo : kind == "master" ? MidiAction::Master : MidiAction::None;
  map_.learn(k, std::clamp(strip, 0, kNetStrips - 1)); emit statsChanged();
}
void Net::clearLearned() { map_.clear(); s_.setValue("net/midiMap", QString()); emit statsChanged(); }

void Net::midiIn(int status, int d1, int d2) {
  const MidiMsg m{static_cast<std::uint8_t>(status), static_cast<std::uint8_t>(d1 & 0x7f), static_cast<std::uint8_t>(d2 & 0x7f)};
  ++midiCount_;
  if (frame_ && frame_->handleMidi(status, d1, d2)) { midiLast_ = QStringLiteral("I/O FRAME %1 %2").arg(d1).arg(d2); emit statsChanged(); return; }   // notes 36..48: GPIO inputs and LOCATE
  const int type = m.type(); const char* tn = type == 0xb0 ? "CC" : type == 0x90 ? "NOTE ON" : type == 0x80 ? "NOTE OFF" : type == 0xe0 ? "BEND" : type == 0xc0 ? "PROGRAM" : "MIDI";
  midiLast_ = QStringLiteral("%1 %2 = %3 · ch %4").arg(QLatin1String(tn)).arg(m.d1).arg(m.d2).arg(m.channel() + 1);
  if (mcuOn_) { mcuIn(m); return; }   // a Mackie Control surface speaks its own protocol
  if (map_.offer(m)) { s_.setValue("net/midiMap", QString::fromStdString(map_.save())); emit statsChanged(); return; }
  const MidiAction a = map_.apply(m);
  if (a.strip < 0 || a.strip >= kNetStrips) return;
  switch (a.kind) {
    case MidiAction::Fader: engine_->setGain(a.strip, a.value); break;
    case MidiAction::Pan: engine_->setPan(a.strip, a.value); break;
    case MidiAction::Master: engine_->setMaster(a.value); break;
    case MidiAction::Mute: engine_->setMute(a.strip, !engine_->stripState()[a.strip].toMap()["mute"].toBool()); break;
    case MidiAction::Solo: engine_->setSolo(a.strip, !engine_->stripState()[a.strip].toMap()["solo"].toBool()); break;
    default: break;
  }
}

// ---- MOTORIZED FADERS (MACKIE CONTROL)
QVariantList Net::midiOutputs() const { QVariantList l; for (const auto& p : am::net::midiOutputs()) l << QVariantMap{{"id", QString::fromStdString(p.id)}, {"name", QString::fromStdString(p.name)}}; return l; }
bool Net::openMcu(const QString& inId, const QString& outId) {
  mcuTimer_.stop(); mcuOut_.close(); mcuOn_ = false;
  if (inId.isEmpty() && outId.isEmpty()) { ports_.close(); emit changed(); return true; }
  if (!openMidi(inId)) return false;
  std::string err; if (!outId.isEmpty() && !mcuOut_.open(outId.toStdString(), err)) { fail(QString::fromStdString(err)); return false; }
  mcuOn_ = true; mcuBank_ = 0; for (bool& t : mcuTouch_) t = false; for (int& l : mcuLight_) l = -1; mcuRecall();
  if (!mcuTimer_.isActive()) { mcuTimer_.setInterval(33); disconnect(&mcuTimer_, nullptr, this, nullptr); connect(&mcuTimer_, &QTimer::timeout, this, &Net::mcuFeedback); }
  mcuTimer_.start(); msg_ = tr("MACKIE CONTROL on: the surface's faders follow the console (bank 1-8)."); emit changed(); return true;
}
void Net::mcuIn(const am::net::MidiMsg& m) {
  using am::net::mcu::Event; const Event e = am::net::mcu::parse(m); const int strip = mcuBank_ * 8 + e.ch;
  const int banks = std::max(1, (std::min(kNetStrips, engine_->licensedChannels()) + 7) / 8);
  switch (e.kind) {
    case Event::Fader: if (strip < kNetStrips) { engine_->setGain(strip, am::net::mcu::travelToDb(e.value)); mcuSent_[e.ch] = static_cast<int>(am::net::mcu::travelTo14(e.value)); } break;
    case Event::Master: engine_->setMaster(am::net::mcu::travelToDb(e.value)); mcuMasterSent_ = static_cast<int>(am::net::mcu::travelTo14(e.value)); break;
    case Event::Touch: if (e.ch >= 0 && e.ch <= 8) mcuTouch_[e.ch] = e.down; if (!e.down) { if (e.ch < 8) mcuSent_[e.ch] = -1; else mcuMasterSent_ = -1; } break;   // let go: the motor takes the console's value again
    case Event::Mute: if (strip < kNetStrips) engine_->setMute(strip, !engine_->stripState()[strip].toMap()["mute"].toBool()); break;
    case Event::Solo: if (strip < kNetStrips) engine_->setSolo(strip, !engine_->stripState()[strip].toMap()["solo"].toBool()); break;
    case Event::BankLeft: case Event::ChanLeft: if (mcuBank_ > 0) { --mcuBank_; mcuRecall(); } break;
    case Event::BankRight: case Event::ChanRight: if (mcuBank_ + 1 < banks) { ++mcuBank_; mcuRecall(); } break;
    default: break;
  }
  midiLast_ = QStringLiteral("MCU bank %1-%2").arg(mcuBank_ * 8 + 1).arg(mcuBank_ * 8 + 8); emit statsChanged();
}
void Net::mcuFeedback() {
  if (!mcuOn_ || !mcuOut_.isOpen()) return;
  const QVariantList st = engine_->stripState();
  for (int ch = 0; ch < 8; ++ch) {
    const int strip = mcuBank_ * 8 + ch; const QVariantMap m = strip < st.size() ? st[strip].toMap() : QVariantMap();
    if (!mcuTouch_[ch]) { const int v = m.isEmpty() ? 0 : am::net::mcu::travelTo14(am::net::mcu::dbToTravel(m["db"].toDouble()));
      if (v != mcuSent_[ch]) { mcuOut_.send(static_cast<std::uint8_t>(0xe0 | ch), static_cast<std::uint8_t>(v & 0x7f), static_cast<std::uint8_t>(v >> 7)); mcuSent_[ch] = v; } }
    const int mute = m["mute"].toBool() ? 127 : 0, solo = m["solo"].toBool() ? 127 : 0;
    if (mute != mcuLight_[ch]) { mcuOut_.send(0x90, static_cast<std::uint8_t>(16 + ch), static_cast<std::uint8_t>(mute)); mcuLight_[ch] = mute; }
    if (solo != mcuLight_[8 + ch]) { mcuOut_.send(0x90, static_cast<std::uint8_t>(8 + ch), static_cast<std::uint8_t>(solo)); mcuLight_[8 + ch] = solo; }
  }
  if (!mcuTouch_[8]) { const int v = am::net::mcu::travelTo14(am::net::mcu::dbToTravel(engine_->masterDb()));
    if (v != mcuMasterSent_) { mcuOut_.send(0xe8, static_cast<std::uint8_t>(v & 0x7f), static_cast<std::uint8_t>(v >> 7)); mcuMasterSent_ = v; } }
}
