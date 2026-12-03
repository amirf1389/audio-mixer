// SRT on the NETWORK page: the main mix out, and a stream in, over SRT (Secure Reliable Transport, https://github.com/Haivision/srt).
// The transport is the "AmF X1 SRT" extension, a library next to the console (engine/cpp/app/ext/srt/amfb_srt.h): it is loaded when
// SRT is first switched on, and a console without it only says that the extension is not installed.
//   SEND     the master (left, right) as one stream; the other end receives it
//   RECEIVE  one stereo stream on network channels 15 and 16, patched to two strips next to each other
// Each direction is a CALLER (connects to an address) or a LISTENER (waits on a port), with its own latency and passphrase.
// FORMAT: AmF X1 LINK (24-bit PCM, AmF X1 to AmF X1) or MPEG-TS (SMPTE 302M PCM at 48 kHz, what ffmpeg-based tools read and write).
// The passphrases stay in memory: they are not written to the settings, and are typed again after the console is restarted.
#pragma once
#include <QLibrary>
#include <QObject>
#include <QSettings>
#include <QTimer>
#include <QVariant>

#include "audiomixer/runtime.hpp"
#include "ext/srt/amfb_srt.h"

class Engine;
class Net;

class Srt : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool available READ available NOTIFY changed)          // the extension is next to the console
  Q_PROPERTY(QString version READ version NOTIFY changed)           // "" until it has been loaded
  Q_PROPERTY(QString message READ message NOTIFY changed)
  Q_PROPERTY(bool txOn READ txOn NOTIFY changed)
  Q_PROPERTY(bool rxOn READ rxOn NOTIFY changed)
  Q_PROPERTY(bool txListener READ txListener WRITE setTxListener NOTIFY changed)
  Q_PROPERTY(QString txHost READ txHost WRITE setTxHost NOTIFY changed)
  Q_PROPERTY(int txPort READ txPort WRITE setTxPort NOTIFY changed)
  Q_PROPERTY(int txLatency READ txLatency WRITE setTxLatency NOTIFY changed)
  Q_PROPERTY(int txFormat READ txFormat WRITE setTxFormat NOTIFY changed)       // 0 AmF X1 LINK, 1 MPEG-TS
  Q_PROPERTY(QString txPassphrase READ txPassphrase WRITE setTxPassphrase NOTIFY changed)
  Q_PROPERTY(QString txStreamId READ txStreamId WRITE setTxStreamId NOTIFY changed)
  Q_PROPERTY(bool rxListener READ rxListener WRITE setRxListener NOTIFY changed)
  Q_PROPERTY(QString rxHost READ rxHost WRITE setRxHost NOTIFY changed)
  Q_PROPERTY(int rxPort READ rxPort WRITE setRxPort NOTIFY changed)
  Q_PROPERTY(int rxLatency READ rxLatency WRITE setRxLatency NOTIFY changed)
  Q_PROPERTY(int rxFormat READ rxFormat WRITE setRxFormat NOTIFY changed)
  Q_PROPERTY(QString rxPassphrase READ rxPassphrase WRITE setRxPassphrase NOTIFY changed)
  Q_PROPERTY(QString rxStreamId READ rxStreamId WRITE setRxStreamId NOTIFY changed)
  Q_PROPERTY(int rxStrip READ rxStrip WRITE setRxStrip NOTIFY changed)          // left lands on this strip (1-based), right on the next; 0 = not patched
  Q_PROPERTY(QVariantMap txStats READ txStats NOTIFY statsChanged)              // {state, peer, note, rttMs, lossPct, mbps, bufferMs, packets, lost, dropped}
  Q_PROPERTY(QVariantMap rxStats READ rxStats NOTIFY statsChanged)              // + {rate, channels, bits, underruns}
 public:
  Srt(Engine* engine, Net* net, QObject* parent = nullptr);
  ~Srt() override;
  bool available() const;
  QString version() const { return version_; } QString message() const { return msg_; }
  bool txOn() const { return tx_ != nullptr; } bool rxOn() const { return rx_ != nullptr; }
  bool txListener() const { return s_.value("srt/txListener", false).toBool(); } void setTxListener(bool v) { s_.setValue("srt/txListener", v); emit changed(); }
  QString txHost() const { return s_.value("srt/txHost").toString(); } void setTxHost(const QString& v) { s_.setValue("srt/txHost", v.trimmed().left(200)); emit changed(); }
  int txPort() const { return s_.value("srt/txPort", 9000).toInt(); } void setTxPort(int v) { s_.setValue("srt/txPort", std::clamp(v, 1024, 65535)); emit changed(); }
  int txLatency() const { return s_.value("srt/txLatency", 120).toInt(); } void setTxLatency(int v) { s_.setValue("srt/txLatency", std::clamp(v, 20, 8000)); emit changed(); }
  int txFormat() const { return s_.value("srt/txFormat", 0).toInt() == 1 ? 1 : 0; } void setTxFormat(int v) { s_.setValue("srt/txFormat", v == 1 ? 1 : 0); emit changed(); }
  QString txPassphrase() const { return txPass_; } void setTxPassphrase(const QString& v) { txPass_ = v.left(79); emit changed(); }
  QString txStreamId() const { return s_.value("srt/txStreamId").toString(); } void setTxStreamId(const QString& v) { s_.setValue("srt/txStreamId", v.left(200)); emit changed(); }
  bool rxListener() const { return s_.value("srt/rxListener", true).toBool(); } void setRxListener(bool v) { s_.setValue("srt/rxListener", v); emit changed(); }
  QString rxHost() const { return s_.value("srt/rxHost").toString(); } void setRxHost(const QString& v) { s_.setValue("srt/rxHost", v.trimmed().left(200)); emit changed(); }
  int rxPort() const { return s_.value("srt/rxPort", 9000).toInt(); } void setRxPort(int v) { s_.setValue("srt/rxPort", std::clamp(v, 1024, 65535)); emit changed(); }
  int rxLatency() const { return s_.value("srt/rxLatency", 120).toInt(); } void setRxLatency(int v) { s_.setValue("srt/rxLatency", std::clamp(v, 20, 8000)); emit changed(); }
  int rxFormat() const { return s_.value("srt/rxFormat", 0).toInt() == 1 ? 1 : 0; } void setRxFormat(int v) { s_.setValue("srt/rxFormat", v == 1 ? 1 : 0); emit changed(); }
  QString rxPassphrase() const { return rxPass_; } void setRxPassphrase(const QString& v) { rxPass_ = v.left(79); emit changed(); }
  QString rxStreamId() const { return s_.value("srt/rxStreamId").toString(); } void setRxStreamId(const QString& v) { s_.setValue("srt/rxStreamId", v.left(200)); emit changed(); }
  int rxStrip() const { return s_.value("srt/rxStrip", 0).toInt(); } void setRxStrip(int v);
  QVariantMap txStats() const { return stats(tx_, false); } QVariantMap rxStats() const { return stats(rx_, true); }
  // why a passphrase cannot be used ("" = fine): SRT takes 10 to 79 characters, or none
  Q_INVOKABLE static QString passphraseProblem(const QString& p);
  Q_INVOKABLE bool startSend();
  Q_INVOKABLE void stopSend();
  Q_INVOKABLE bool startReceive();
  Q_INVOKABLE void stopReceive();
  bool dryRun = false;   // --shots / --smoke: the page is shown, nothing is opened on the network
 signals:
  void changed();
  void statsChanged();
 private:
  struct Tap : am::Runtime::Tap { Srt* o = nullptr; void onBlock(const float* const*, int, const float* L, const float* R, std::size_t frames, double) override; };
  struct In : am::Runtime::NetInput { Srt* o = nullptr; void pull(float* const* ch, int channels, std::size_t frames, double rate) override; };
  bool load();
  void attach();
  void patch(bool on);
  void fail(const QString& m) { msg_ = m; emit changed(); }
  QVariantMap stats(void* link, bool rx) const;
  Engine* engine_; Net* net_; QSettings s_; QLibrary lib_; QString version_, msg_, txPass_, rxPass_; QTimer timer_;
  void* tx_ = nullptr; void* rx_ = nullptr; std::atomic<void*> txA_{nullptr}, rxA_{nullptr};   // the audio thread's view of the two links
  Tap tap_; In in_; bool txWanted_ = false; int txRate_ = 0; QList<int> patched_;
  int (*api_)() = nullptr; const char* (*ver_)() = nullptr; void* (*start_)(const amfb_srt_config*, char*, int) = nullptr; void (*stop_)(void*) = nullptr;
  void (*write_)(void*, const float*, int) = nullptr; void (*read_)(void*, float*, int, double) = nullptr; void (*stats_)(void*, amfb_srt_stats*) = nullptr;
};
