// CINEMA 128 on the console (engine/cpp/app/fx/cinema.hpp): an object pan stage beside the stereo mix. 128 inputs, each listening to one
// strip: 10 BED inputs with fixed places (7.1.2: L R C LFE Lss Rss Lrs Rrs Ltm Rtm) and 118 OBJECTS placed anywhere on the sphere.
// A strip that is an input leaves the stereo mix (its fader, mute, solo, rack, meter and sends work as ever) and is heard from the
// SPEAKERS (the layout's channels on device outputs from FIRST OUTPUT on) and / or on HEADPHONES (two ears, into the master).
// MASTER of the stage: ROOM reverb, COMPRESSOR, LIMITER, level, LFE level. Our own renderer, laid out like cinema object audio; it is
// not a Dolby Atmos renderer and writes no Dolby Atmos files.
#pragma once
#include <QObject>
#include <QSettings>
#include <QTimer>
#include <QVariant>

#include "fx/cinema_stage.hpp"

class Engine;

class Cinema : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool on READ on WRITE setOn NOTIFY changed)
  Q_PROPERTY(int layout READ layout WRITE setLayout NOTIFY changed)
  Q_PROPERTY(bool speakers READ speakers WRITE setSpeakers NOTIFY changed)
  Q_PROPERTY(bool headphones READ headphones WRITE setHeadphones NOTIFY changed)
  Q_PROPERTY(int firstOutput READ firstOutput WRITE setFirstOutput NOTIFY changed)   // 0-based device output of the layout's first speaker
  Q_PROPERTY(double room READ room WRITE setRoom NOTIFY changed)          // 0 .. 1
  Q_PROPERTY(double decay READ decay WRITE setDecay NOTIFY changed)       // 0 .. 1 (0.3 .. 12 s)
  Q_PROPERTY(double compressor READ compressor WRITE setCompressor NOTIFY changed)
  Q_PROPERTY(bool limiter READ limiter WRITE setLimiter NOTIFY changed)
  Q_PROPERTY(double masterDb READ masterDb WRITE setMasterDb NOTIFY changed)
  Q_PROPERTY(double lfeDb READ lfeDb WRITE setLfeDb NOTIFY changed)
  Q_PROPERTY(int active READ active NOTIFY changed)                       // inputs in use
  Q_PROPERTY(QString note READ note NOTIFY changed)                       // why something is not as asked ("" = fine)
 public:
  explicit Cinema(Engine* engine, QObject* parent = nullptr);
  ~Cinema() override;
  static constexpr int kInputs = am::fx::cinema::kInputs, kBed = am::fx::cinema::kBed;
  bool on() const { return on_; } void setOn(bool v);
  int layout() const { return stage_.renderer().layoutIndex(); } void setLayout(int i);
  bool speakers() const { return stage_.renderer().speakers(); } void setSpeakers(bool v);
  bool headphones() const { return stage_.renderer().binaural(); } void setHeadphones(bool v);
  int firstOutput() const { return firstOut_; } void setFirstOutput(int o);
  double room() const { return stage_.renderer().reverbAmount(); } void setRoom(double v);
  double decay() const { return stage_.renderer().reverbDecay(); } void setDecay(double v);
  double compressor() const { return stage_.renderer().compressor(); } void setCompressor(double v);
  bool limiter() const { return stage_.renderer().limiter(); } void setLimiter(bool v);
  double masterDb() const { return stage_.renderer().masterDb(); } void setMasterDb(double v);
  double lfeDb() const { return stage_.renderer().lfeDb(); } void setLfeDb(double v);
  int active() const { return stage_.renderer().active(); }
  QString note() const { return note_; }
  Q_INVOKABLE QVariantList layouts() const;                 // [{id, name, channels, speakers: [{name, az, el, lfe}]}]
  Q_INVOKABLE QVariantMap input(int i) const;               // {input, bed, name, strip (-1 = free), on, az, el, dist, spread, room}
  Q_INVOKABLE QVariantList used() const;                    // the inputs that listen to a strip (for the room view)
  Q_INVOKABLE void assign(int input, int strip);            // -1 frees the input; a strip is on one input only
  Q_INVOKABLE int addObject(int strip);                     // the strip on the first free object; the input, or -1 when all 118 are in use (or the strip's own input if it has one)
  Q_INVOKABLE int inputOfStrip(int strip) const { return stage_.inputOf(strip); }
  Q_INVOKABLE void place(int input, double az, double el, double dist, double spread, double room);
  Q_INVOKABLE void clearAll();
  Q_INVOKABLE QVariantMap meters() const;                   // {inputs: [128 peaks], speakers: [16 peaks], ears: [2], gr: dB}
  am::fx::cinema::Stage& stage() { return stage_; }
 signals:
  void changed();
  void moved();                                             // an input was assigned or placed
 private:
  void attach(); void detach(); void routeSpeakers(bool on); void save(); void load(); void say(const QString& s);
  Engine* engine_; am::fx::cinema::Stage stage_; QSettings settings_; QTimer saveTimer_;
  am::Runtime* rt_ = nullptr; bool on_ = false, routed_ = false; int firstOut_ = 0, routedFirst_ = 0, routedN_ = 0; QVariantList savedOuts_; QString note_;
};
