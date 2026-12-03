#include "Srt.h"

#include <QThread>

#include "Engine.h"
#include "Extension.h"
#include "Net.h"

static const QString kBase = QStringLiteral("AmF X1 SRT");

Srt::Srt(Engine* engine, Net* net, QObject* parent) : QObject(parent), engine_(engine), net_(net) {
  tap_.o = this; in_.o = this;
  connect(engine_, &Engine::stateChanged, this, &Srt::attach);
  timer_.setInterval(500); connect(&timer_, &QTimer::timeout, this, [this] { if (tx_ || rx_) emit statsChanged(); }); timer_.start();
}
Srt::~Srt() { stopSend(); stopReceive(); }

bool Srt::available() const { return lib_.isLoaded() || !Extension::path(kBase).isEmpty(); }

bool Srt::load() {
  if (lib_.isLoaded() && start_) return true;
  const QString p = Extension::path(kBase);
  if (p.isEmpty()) { fail(tr("The SRT extension (AmF X1 SRT) is not installed next to the console.")); return false; }
  lib_.setFileName(p);
  if (!lib_.load()) { fail(tr("The SRT extension could not be loaded: %1").arg(lib_.errorString())); return false; }
  api_ = reinterpret_cast<int (*)()>(lib_.resolve("amfb_srt_api")); ver_ = reinterpret_cast<const char* (*)()>(lib_.resolve("amfb_srt_version"));
  start_ = reinterpret_cast<void* (*)(const amfb_srt_config*, char*, int)>(lib_.resolve("amfb_srt_start")); stop_ = reinterpret_cast<void (*)(void*)>(lib_.resolve("amfb_srt_stop"));
  write_ = reinterpret_cast<void (*)(void*, const float*, int)>(lib_.resolve("amfb_srt_write")); read_ = reinterpret_cast<void (*)(void*, float*, int, double)>(lib_.resolve("amfb_srt_read"));
  stats_ = reinterpret_cast<void (*)(void*, amfb_srt_stats*)>(lib_.resolve("amfb_srt_get_stats"));
  if (!api_ || !ver_ || !start_ || !stop_ || !write_ || !read_ || !stats_ || api_() != AMFB_SRT_API) {
    start_ = nullptr; lib_.unload(); fail(tr("The SRT extension next to the console is another version than this console expects.")); return false; }
  version_ = QString::fromUtf8(ver_()); return true;
}

QString Srt::passphraseProblem(const QString& p) {
  const int n = static_cast<int>(p.toUtf8().size());
  return n == 0 || (n >= 10 && n <= 79) ? QString() : tr("A passphrase is 10 to 79 characters (or empty: not encrypted).");
}

// AUDIO THREAD: the master, interleaved in pieces from the stack
void Srt::Tap::onBlock(const float* const*, int, const float* L, const float* R, std::size_t frames, double) {
  void* l = o->txA_.load(std::memory_order_acquire); if (!l || !o->write_) return;
  float buf[2 * 256];
  for (std::size_t at = 0; at < frames;) { const std::size_t n = std::min<std::size_t>(256, frames - at);
    for (std::size_t i = 0; i < n; ++i) { buf[2 * i] = L[at + i]; buf[2 * i + 1] = R[at + i]; }
    o->write_(l, buf, static_cast<int>(n)); at += n; }
}
void Srt::In::pull(float* const* ch, int channels, std::size_t frames, double rate) {
  void* l = o->rxA_.load(std::memory_order_acquire);
  if (!l || !o->read_ || channels < 2) { for (int c = 0; c < channels; ++c) std::fill(ch[c], ch[c] + frames, 0.f); return; }
  float buf[2 * 256];
  for (std::size_t at = 0; at < frames;) { const std::size_t n = std::min<std::size_t>(256, frames - at);
    o->read_(l, buf, static_cast<int>(n), rate);
    for (std::size_t i = 0; i < n; ++i) { ch[0][at + i] = buf[2 * i]; ch[1][at + i] = buf[2 * i + 1]; }
    at += n; }
}

bool Srt::startSend() {
  stopSend(); txWanted_ = true;
  if (const QString why = passphraseProblem(txPass_); !why.isEmpty()) { txWanted_ = false; fail(why); return false; }
  if (!txListener() && txHost().isEmpty()) { txWanted_ = false; fail(tr("CALLER: type the other end's address (a LISTENER waits for the other end instead).")); return false; }
  if (dryRun) { msg_.clear(); emit changed(); return false; }
  am::Runtime* rt = engine_->runtime(); if (!rt) { fail(tr("Start the sound card first: the stream carries the mixer's master.")); return false; }
  if (!load()) { txWanted_ = false; return false; }
  const QByteArray host = txHost().toUtf8(), pass = txPass_.toUtf8(), sid = txStreamId().toUtf8();
  amfb_srt_config c{}; c.direction = AMFB_SRT_SEND; c.listener = txListener() ? 1 : 0; c.host = txListener() ? "" : host.constData(); c.port = txPort(); c.passphrase = pass.constData(); c.streamId = sid.constData();
  c.latencyMs = txLatency(); c.format = txFormat(); c.rate = static_cast<int>(rt->sampleRate() + 0.5); c.channels = 2;
  char err[200] = ""; tx_ = start_(&c, err, sizeof err);
  if (!tx_) { txWanted_ = false; fail(QString::fromUtf8(err)); return false; }
  txRate_ = c.rate; txA_.store(tx_); net_->setSrtTap(&tap_); msg_.clear(); emit changed(); return true;
}
void Srt::stopSend() {
  txWanted_ = false; if (!tx_) return;
  net_->setSrtTap(nullptr); txA_.store(nullptr); QThread::msleep(40);   // the audio thread has let go of it
  stop_(tx_); tx_ = nullptr; emit changed();
}
bool Srt::startReceive() {
  stopReceive();
  if (const QString why = passphraseProblem(rxPass_); !why.isEmpty()) { fail(why); return false; }
  if (!rxListener() && rxHost().isEmpty()) { fail(tr("CALLER: type the other end's address (a LISTENER waits for the other end instead).")); return false; }
  if (dryRun) { msg_.clear(); emit changed(); return false; }
  if (!load()) return false;
  const QByteArray host = rxHost().toUtf8(), pass = rxPass_.toUtf8(), sid = rxStreamId().toUtf8();
  amfb_srt_config c{}; c.direction = AMFB_SRT_RECEIVE; c.listener = rxListener() ? 1 : 0; c.host = rxListener() ? "" : host.constData(); c.port = rxPort(); c.passphrase = pass.constData(); c.streamId = sid.constData();
  c.latencyMs = rxLatency(); c.format = rxFormat();
  char err[200] = ""; rx_ = start_(&c, err, sizeof err);
  if (!rx_) { fail(QString::fromUtf8(err)); return false; }
  rxA_.store(rx_); net_->setSrtInput(&in_); patch(true); msg_.clear(); emit changed(); return true;
}
void Srt::stopReceive() {
  if (!rx_) return;
  patch(false); net_->setSrtInput(nullptr); rxA_.store(nullptr); QThread::msleep(40);
  stop_(rx_); rx_ = nullptr; emit changed();
}

// a new sound card or sample rate: the sender's rate must be the mixer's
void Srt::attach() {
  am::Runtime* rt = engine_->runtime(); if (!rt || !txWanted_) return;
  const int rate = static_cast<int>(rt->sampleRate() + 0.5);
  if (tx_ && rate != txRate_) { stopSend(); startSend(); } else if (!tx_) startSend();
}

// left -> strip rxStrip, right -> the next one; switching the receiver off gives those strips their own input back
void Srt::patch(bool on) {
  for (int strip : patched_) engine_->setInputRoute(strip, strip);
  patched_.clear();
  const int first = rxStrip(); if (!on || first < 1 || !rx_) return;
  for (int k = 0; k < 2; ++k) { const int strip = first - 1 + k; if (strip >= am::kMaxStrips) break; engine_->setInputRoute(strip, am::Runtime::kNetInBase + NetHub::kSrtFirst + k); patched_ << strip; }
}
void Srt::setRxStrip(int v) { s_.setValue("srt/rxStrip", std::clamp(v, 0, static_cast<int>(am::kMaxStrips) - 1)); patch(true); emit changed(); }

QVariantMap Srt::stats(void* link, bool rx) const {
  QVariantMap m; m["state"] = 0; if (!link || !stats_) return m;
  amfb_srt_stats st{}; stats_(link, &st);
  m["state"] = st.state; m["peer"] = QString::fromUtf8(st.peer); m["note"] = QString::fromUtf8(st.note); m["rttMs"] = st.rttMs; m["lossPct"] = st.lossPct; m["mbps"] = st.mbps; m["bufferMs"] = st.bufferMs;
  m["packets"] = static_cast<qulonglong>(st.packets); m["lost"] = static_cast<qulonglong>(st.lost); m["dropped"] = static_cast<qulonglong>(st.dropped);
  m["rate"] = st.rate; m["channels"] = st.channels; m["bits"] = st.bits; if (rx) m["underruns"] = static_cast<qulonglong>(st.underruns);
  return m;
}
