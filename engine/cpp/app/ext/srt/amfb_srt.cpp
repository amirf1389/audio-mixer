// The AmF X1 SRT extension (see amfb_srt.h). libsrt does the transport; app/net/ts302.hpp holds the two wire formats.
#include "ext/srt/amfb_srt.h"

#include <srt/srt.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "net/ts302.hpp"

#ifdef _WIN32
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <netdb.h>
#  include <sys/socket.h>
#endif

namespace {
using namespace am::net;
using Clock = std::chrono::steady_clock;

std::once_flag gInit;
void init() { std::call_once(gInit, [] { srt_startup(); srt_setloglevel(2 /* LOG_CRIT */); }); }

// frames of interleaved floats, one writer and one reader
class Ring {
 public:
  void reset(std::size_t frames, int ch) { ch_ = ch; cap_ = frames; buf_.assign(frames * static_cast<std::size_t>(ch), 0.f); w_ = 0; r_ = 0; }
  std::uint64_t fill() const { const std::uint64_t w = w_.load(std::memory_order_acquire), r = r_.load(std::memory_order_acquire); return w > r ? w - r : 0; }
  std::size_t space() const { const std::uint64_t f = fill(); return f >= cap_ ? 0 : static_cast<std::size_t>(cap_ - f); }
  bool write(const float* in, std::size_t frames) {   // all or nothing
    if (space() < frames) return false; std::uint64_t w = w_.load(std::memory_order_relaxed);
    for (std::size_t i = 0; i < frames; ++i, ++w) std::memcpy(&buf_[static_cast<std::size_t>(w % cap_) * static_cast<std::size_t>(ch_)], in + i * static_cast<std::size_t>(ch_), sizeof(float) * static_cast<std::size_t>(ch_));
    w_.store(w, std::memory_order_release); return true; }
  std::size_t read(float* out, std::size_t frames) {
    const std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(fill(), frames)); std::uint64_t r = r_.load(std::memory_order_relaxed);
    for (std::size_t i = 0; i < n; ++i, ++r) std::memcpy(out + i * static_cast<std::size_t>(ch_), &buf_[static_cast<std::size_t>(r % cap_) * static_cast<std::size_t>(ch_)], sizeof(float) * static_cast<std::size_t>(ch_));
    r_.store(r, std::memory_order_release); return n; }
  float at(std::uint64_t frame, int c) const { return buf_[static_cast<std::size_t>(frame % cap_) * static_cast<std::size_t>(ch_) + static_cast<std::size_t>(c)]; }
  std::uint64_t readPos() const { return r_.load(std::memory_order_acquire); }
  void advance(std::uint64_t to) { r_.store(to, std::memory_order_release); }
  void dropAll() { r_.store(w_.load(std::memory_order_acquire), std::memory_order_release); }
  int channels() const { return ch_; }
 private:
  std::vector<float> buf_; std::size_t cap_ = 1; int ch_ = 2; std::atomic<std::uint64_t> w_{0}, r_{0};
};

struct Link {
  amfb_srt_config cfg{}; std::string host, pass, sid;
  std::thread th; std::atomic<bool> run{false};
  Ring ring;
  // shared state for the page
  std::atomic<int> state{0}, rxRate{0}, rxCh{0}, rxBits{0};
  std::atomic<std::uint64_t> packets{0}, lost{0}, dropped{0}, under{0}, bytes{0};
  std::atomic<double> rtt{0}, lossPct{0}, mbps{0}, bufMs{0};
  std::mutex m; std::string peer, note;
  // RECEIVE, audio thread only
  double frac = 0, fillAvg = 0; bool primed = false;
  void say(const std::string& s) { std::lock_guard<std::mutex> g(m); note = s; }
  void setPeer(const std::string& s) { std::lock_guard<std::mutex> g(m); peer = s; }
};

std::string lastErr() { const char* e = srt_getlasterror_str(); return e ? e : "SRT error"; }

bool resolve(const std::string& host, int port, sockaddr_storage& ss, int& len) {
  addrinfo hints{}; hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_DGRAM; addrinfo* res = nullptr;
  if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0 || !res) return false;
  std::memcpy(&ss, res->ai_addr, res->ai_addrlen); len = static_cast<int>(res->ai_addrlen); freeaddrinfo(res); return true;
}
std::string addrText(const sockaddr_storage& ss) {
  char h[64] = ""; int port = 0;
  if (ss.ss_family == AF_INET) { const auto* a = reinterpret_cast<const sockaddr_in*>(&ss); inet_ntop(AF_INET, &a->sin_addr, h, sizeof h); port = ntohs(a->sin_port); }
  else { const auto* a = reinterpret_cast<const sockaddr_in6*>(&ss); inet_ntop(AF_INET6, &a->sin6_addr, h, sizeof h); port = ntohs(a->sin6_port); }
  return std::string(h) + ":" + std::to_string(port);
}

// options that must be set before connect / listen. false + why when one is refused (e.g. a passphrase of the wrong length)
bool preOptions(SRTSOCKET s, const Link& l, std::string& why) {
  const int live = SRTT_LIVE, yes = 1, lat = l.cfg.latencyMs, tmo = 3000;
  srt_setsockflag(s, SRTO_TRANSTYPE, &live, sizeof live);
  srt_setsockflag(s, SRTO_LATENCY, &lat, sizeof lat);
  srt_setsockflag(s, SRTO_CONNTIMEO, &tmo, sizeof tmo);
  srt_setsockflag(s, SRTO_REUSEADDR, &yes, sizeof yes);
  if (!l.pass.empty()) { const int key = 16;
    if (srt_setsockflag(s, SRTO_PASSPHRASE, l.pass.c_str(), static_cast<int>(l.pass.size())) == SRT_ERROR) { why = "the passphrase was refused (10 to 79 characters): " + lastErr(); return false; }
    srt_setsockflag(s, SRTO_PBKEYLEN, &key, sizeof key); }
  if (!l.cfg.listener && !l.sid.empty()) srt_setsockflag(s, SRTO_STREAMID, l.sid.c_str(), static_cast<int>(l.sid.size()));
  return true;
}
void postOptions(SRTSOCKET s, bool send) {
  const int no = 0, yes = 1, tmo = 200;
  if (send) { srt_setsockflag(s, SRTO_SNDSYN, &no, sizeof no); }
  else { srt_setsockflag(s, SRTO_RCVSYN, &yes, sizeof yes); srt_setsockflag(s, SRTO_RCVTIMEO, &tmo, sizeof tmo); }
}
bool alive(SRTSOCKET s) { const SRT_SOCKSTATUS st = srt_getsockstate(s); return st == SRTS_CONNECTED; }

void poll(Link& l, SRTSOCKET s, bool send) {
  SRT_TRACEBSTATS st{}; if (srt_bstats(s, &st, 1) == SRT_ERROR) return;
  l.rtt.store(st.msRTT);
  if (send) { l.mbps.store(st.mbpsSendRate); l.lost.fetch_add(static_cast<std::uint64_t>(st.pktSndLoss)); l.lossPct.store(st.pktSent > 0 ? 100.0 * st.pktSndLoss / st.pktSent : 0.0); l.dropped.fetch_add(static_cast<std::uint64_t>(st.pktSndDrop)); }
  else { l.mbps.store(st.mbpsRecvRate); l.lost.fetch_add(static_cast<std::uint64_t>(st.pktRcvLoss)); l.lossPct.store(st.pktRecv > 0 ? 100.0 * st.pktRcvLoss / st.pktRecv : 0.0); l.dropped.fetch_add(static_cast<std::uint64_t>(st.pktRcvDrop)); }
}

// the connected part: moves audio until the connection ends or the link is stopped
void sendLoop(Link& l, SRTSOCKET s) {
  const int ch = l.cfg.channels, rate = l.cfg.rate; const bool tsFmt = l.cfg.format == AMFB_SRT_MPEGTS;
  const int block = tsFmt ? rate / 200 /* 5 ms */ : std::min(ts::kLinkMaxFrames, rate / 250 /* 4 ms */);
  std::vector<float> in(static_cast<std::size_t>(block) * static_cast<std::size_t>(ch)), st(static_cast<std::size_t>(block) * 2);
  std::vector<std::uint8_t> au, tsb, msg(ts::kLinkHeader + static_cast<std::size_t>(block) * static_cast<std::size_t>(ch) * 3);
  ts::Mux mux; int framing = 0; std::uint32_t frame = 0; std::uint64_t sent = 0; auto lastStat = Clock::now();
  l.ring.dropAll();   // start from now: what piled up while nobody was connected is old
  while (l.run.load() && alive(s)) {
    if (l.ring.fill() < static_cast<std::uint64_t>(block)) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    else {
      l.ring.read(in.data(), static_cast<std::size_t>(block));
      if (tsFmt) {
        for (int i = 0; i < block; ++i) { st[2 * i] = in[static_cast<std::size_t>(i) * ch]; st[2 * i + 1] = in[static_cast<std::size_t>(i) * ch + (ch > 1 ? 1 : 0)]; }
        ts::s302Pack(au, st.data(), block, framing); tsb.clear();
        mux.write(tsb, au.data(), au.size(), 9000 + sent * 90000ull / static_cast<std::uint64_t>(rate));
        for (std::size_t at = 0; at < tsb.size(); at += 7 * ts::kTs) { const int n = static_cast<int>(std::min<std::size_t>(7 * ts::kTs, tsb.size() - at));
          if (srt_sendmsg2(s, reinterpret_cast<const char*>(tsb.data() + at), n, nullptr) == SRT_ERROR) l.dropped.fetch_add(1); else { l.packets.fetch_add(1); l.bytes.fetch_add(static_cast<std::uint64_t>(n)); } }
      } else {
        const std::size_t n = ts::linkPack(msg.data(), in.data(), block, ch, rate, frame);
        if (srt_sendmsg2(s, reinterpret_cast<const char*>(msg.data()), static_cast<int>(n), nullptr) == SRT_ERROR) l.dropped.fetch_add(1); else { l.packets.fetch_add(1); l.bytes.fetch_add(n); }
      }
      frame += static_cast<std::uint32_t>(block); sent += static_cast<std::uint64_t>(block);
    }
    if (Clock::now() - lastStat > std::chrono::milliseconds(500)) { lastStat = Clock::now(); poll(l, s, true); l.bufMs.store(1000.0 * static_cast<double>(l.ring.fill()) / rate); }
  }
}
void recvLoop(Link& l, SRTSOCKET s) {
  std::vector<char> buf(1500 * 2); std::vector<float> pcm; ts::Demux demux; int fmtRate = 0, fmtCh = 0; auto lastStat = Clock::now(); bool told = false;
  auto shape = [&](int rate, int ch, int bits) { if (rate == fmtRate && ch == fmtCh) return;   // a new stream format: a fresh buffer of 2 seconds
    l.rxRate.store(0); std::this_thread::sleep_for(std::chrono::milliseconds(30)); l.ring.reset(static_cast<std::size_t>(rate) * 2, ch); fmtRate = rate; fmtCh = ch; l.rxCh.store(ch); l.rxBits.store(bits); l.rxRate.store(rate); };
  while (l.run.load() && alive(s)) {
    const int n = srt_recvmsg2(s, buf.data(), static_cast<int>(buf.size()), nullptr);
    if (n == SRT_ERROR) { if (srt_getlasterror(nullptr) == SRT_EASYNCRCV || srt_getlasterror(nullptr) == SRT_ETIMEOUT) { /* nothing for 200 ms */ } else break; }
    else if (n > 0) {
      l.packets.fetch_add(1); l.bytes.fetch_add(static_cast<std::uint64_t>(n)); const auto* p = reinterpret_cast<const std::uint8_t*>(buf.data());
      ts::LinkInfo info; pcm.clear();
      if (l.cfg.format == AMFB_SRT_LINK) {
        if (ts::linkUnpack(p, static_cast<std::size_t>(n), info, pcm)) { shape(info.rate, info.channels, 24); if (!l.ring.write(pcm.data(), static_cast<std::size_t>(info.frames))) l.dropped.fetch_add(1); }
        else if (!told) { told = true; l.say(p[0] == 0x47 ? "this is an MPEG-TS stream: set FORMAT to MPEG-TS" : "not an AmF X1 link stream"); }
      } else {
        demux.feed(p, static_cast<std::size_t>(n), pcm);
        if (!pcm.empty()) { shape(48000, 2, demux.bits()); if (!l.ring.write(pcm.data(), pcm.size() / 2)) l.dropped.fetch_add(1); if (told) { told = false; l.say(""); } }
        else if (!told && !demux.other().empty()) { told = true; l.say("the stream carries " + demux.other() + ": this extension plays SMPTE 302M PCM (and the AmF X1 link) only"); }
        else if (!told && l.packets.load() > 50 && !demux.hasAudio() && p[0] != 0x47) { told = true; l.say(std::memcmp(p, "AMX1", 4) == 0 ? "this is an AmF X1 link stream: set FORMAT to AmF X1 LINK" : "not an MPEG-TS stream"); }
      }
    }
    if (Clock::now() - lastStat > std::chrono::milliseconds(500)) { lastStat = Clock::now(); poll(l, s, false); if (fmtRate) l.bufMs.store(1000.0 * static_cast<double>(l.ring.fill()) / fmtRate); }
  }
}

void run(Link& l) {
  const bool send = l.cfg.direction == AMFB_SRT_SEND;
  while (l.run.load()) {
    l.state.store(1); l.setPeer("");
    SRTSOCKET s = SRT_INVALID_SOCK, lis = SRT_INVALID_SOCK; sockaddr_storage ss{}; int len = 0; std::string why;
    if (l.cfg.listener) {
      const std::string bindTo = l.host.empty() ? "0.0.0.0" : l.host;
      lis = srt_create_socket();
      if (!resolve(bindTo, l.cfg.port, ss, len)) why = "cannot use the address " + bindTo;
      else if (!preOptions(lis, l, why)) {}
      else if (srt_bind(lis, reinterpret_cast<sockaddr*>(&ss), len) == SRT_ERROR || srt_listen(lis, 1) == SRT_ERROR) why = "cannot listen on port " + std::to_string(l.cfg.port) + ": " + lastErr();
      if (why.empty()) { const int no = 0; srt_setsockflag(lis, SRTO_RCVSYN, &no, sizeof no);   // accept without blocking, so that STOP is quick
        while (l.run.load() && s == SRT_INVALID_SOCK) { sockaddr_storage from{}; int fl = sizeof from; s = srt_accept(lis, reinterpret_cast<sockaddr*>(&from), &fl);
          if (s == SRT_INVALID_SOCK) std::this_thread::sleep_for(std::chrono::milliseconds(50)); else l.setPeer(addrText(from)); } }
      srt_close(lis);   // one peer at a time: a second caller is not answered while this one is connected
    } else {
      s = srt_create_socket();
      if (!resolve(l.host, l.cfg.port, ss, len)) why = "cannot find " + l.host;
      else if (!preOptions(s, l, why)) {}
      else if (srt_connect(s, reinterpret_cast<sockaddr*>(&ss), len) == SRT_ERROR) { const int rej = srt_getrejectreason(s);
        why = rej == SRT_REJ_BADSECRET || rej == SRT_REJ_UNSECURE ? "refused: the passphrase does not match the other end" : (rej == SRT_REJ_TIMEOUT ? "no answer from " + l.host + ":" + std::to_string(l.cfg.port) + " (still trying)" : "not connected: " + std::string(srt_rejectreason_str(rej)) + " (still trying)"); }
      else l.setPeer(addrText(ss));
      if (!why.empty()) { srt_close(s); s = SRT_INVALID_SOCK; }
    }
    if (!why.empty()) l.say(why);
    if (s != SRT_INVALID_SOCK && l.run.load()) {
      postOptions(s, send); l.state.store(2); l.say("");
      if (send) sendLoop(l, s); else recvLoop(l, s);
      if (l.run.load()) l.say("the connection ended; waiting for the other end");
    }
    if (s != SRT_INVALID_SOCK) srt_close(s);
    if (!send) { l.rxRate.store(0); }
    for (int i = 0; i < (why.empty() ? 5 : 20) && l.run.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));   // then try again
  }
  l.state.store(0); l.setPeer("");
}
}  // namespace

extern "C" {
int amfb_srt_api(void) { return AMFB_SRT_API; }
const char* amfb_srt_version(void) {
  static char v[64]; const std::uint32_t n = srt_getversion();
  std::snprintf(v, sizeof v, "SRT %u.%u.%u (Mbed TLS, AES-128)", (n >> 16) & 0xFF, (n >> 8) & 0xFF, n & 0xFF); return v;
}
void* amfb_srt_start(const amfb_srt_config* c, char* err, int errLen) {
  auto fail = [&](const char* m) -> void* { if (err && errLen > 0) { std::snprintf(err, static_cast<std::size_t>(errLen), "%s", m); } return nullptr; };
  if (!c) return fail("no settings");
  if (c->port < 1 || c->port > 65535) return fail("the port must be 1 to 65535");
  if (!c->listener && (!c->host || !*c->host)) return fail("a caller needs the other end's address");
  const std::size_t pl = c->passphrase ? std::strlen(c->passphrase) : 0;
  if (pl != 0 && (pl < 10 || pl > 79)) return fail("the passphrase must be 10 to 79 characters (or empty for no encryption)");
  if (c->direction == AMFB_SRT_SEND) {
    if (c->channels < 1 || c->channels > 2) return fail("1 or 2 channels are sent");
    if (c->rate < 8000 || c->rate > 192000) return fail("the mixer is not running (no sample rate)");
    if (c->format == AMFB_SRT_MPEGTS && c->rate != 48000) return fail("MPEG-TS (SMPTE 302M) is 48 kHz only: run the mixer at 48 kHz, or use the AmF X1 LINK format");
  }
  init();
  auto* l = new Link; l->cfg = *c; l->host = c->host ? c->host : ""; l->pass = c->passphrase ? c->passphrase : ""; l->sid = c->streamId ? c->streamId : "";
  l->cfg.latencyMs = std::min(8000, std::max(20, c->latencyMs)); l->cfg.host = l->cfg.passphrase = l->cfg.streamId = nullptr;
  if (c->direction == AMFB_SRT_SEND) l->ring.reset(static_cast<std::size_t>(c->rate), c->channels);   // one second
  else l->ring.reset(96000, 2);
  l->run.store(true); l->state.store(1); l->th = std::thread([l] { run(*l); });
  return l;
}
void amfb_srt_stop(void* h) { auto* l = static_cast<Link*>(h); if (!l) return; l->run.store(false); if (l->th.joinable()) l->th.join(); delete l; }
void amfb_srt_write(void* h, const float* in, int frames) {
  auto* l = static_cast<Link*>(h); if (!l || frames <= 0 || l->cfg.direction != AMFB_SRT_SEND) return;
  if (l->state.load(std::memory_order_relaxed) != 2) return;                // nobody listens: nothing is kept
  if (!l->ring.write(in, static_cast<std::size_t>(frames))) l->dropped.fetch_add(1, std::memory_order_relaxed);
}
// The sender's clock is not ours: the buffer is kept near its target by playing a few parts per thousand faster or slower.
void amfb_srt_read(void* h, float* out, int frames, double mixerRate) {
  auto* l = static_cast<Link*>(h); std::memset(out, 0, sizeof(float) * 2 * static_cast<std::size_t>(frames > 0 ? frames : 0));
  if (!l || frames <= 0 || l->cfg.direction != AMFB_SRT_RECEIVE) return;
  const int rate = l->rxRate.load(std::memory_order_acquire); if (rate <= 0 || mixerRate <= 0) { l->primed = false; return; }
  const int ch = l->ring.channels(); const double target = rate * 0.040;    // 40 ms on top of SRT's own latency
  const double fill = static_cast<double>(l->ring.fill());
  double fill0 = fill;
  // starting, or more than a quarter second behind (a burst after a gap): begin exactly one target behind the newest sample
  if (!l->primed || fill0 > target + rate * 0.25) { if (fill0 < target) return; l->ring.advance(l->ring.readPos() + static_cast<std::uint64_t>(fill0 - target)); fill0 = target; l->primed = true; l->frac = 0; l->fillAvg = target; }
  l->fillAvg += (fill0 - l->fillAvg) * 0.002;
  double adj = (l->fillAvg - target) / rate * 0.05;   // 20 ms too full = 0.1 % faster
  adj = adj > 0.002 ? 0.002 : (adj < -0.002 ? -0.002 : adj);
  const double step = rate / mixerRate * (1.0 + adj);
  std::uint64_t pos = l->ring.readPos(); const std::uint64_t end = pos + static_cast<std::uint64_t>(fill0); double frac = l->frac;
  for (int i = 0; i < frames; ++i) {
    if (pos + 1 >= end) { l->under.fetch_add(1, std::memory_order_relaxed); l->primed = false; break; }   // ran dry: silence until it has filled again
    const float f = static_cast<float>(frac);
    const float a0 = l->ring.at(pos, 0), b0 = l->ring.at(pos + 1, 0); out[2 * i] = a0 + (b0 - a0) * f;
    if (ch > 1) { const float a1 = l->ring.at(pos, 1), b1 = l->ring.at(pos + 1, 1); out[2 * i + 1] = a1 + (b1 - a1) * f; } else out[2 * i + 1] = out[2 * i];
    frac += step; const double whole = static_cast<double>(static_cast<std::uint64_t>(frac)); pos += static_cast<std::uint64_t>(whole); frac -= whole;
    if (pos > end) pos = end;
  }
  l->frac = frac; l->ring.advance(pos);
}
void amfb_srt_get_stats(void* h, amfb_srt_stats* o) {
  if (!o) return; std::memset(o, 0, sizeof *o); auto* l = static_cast<Link*>(h); if (!l) return;
  o->state = l->state.load(); o->rate = l->cfg.direction == AMFB_SRT_SEND ? l->cfg.rate : l->rxRate.load(); o->channels = l->cfg.direction == AMFB_SRT_SEND ? l->cfg.channels : l->rxCh.load();
  o->bits = l->cfg.direction == AMFB_SRT_SEND ? 24 : l->rxBits.load();
  o->rttMs = l->rtt.load(); o->lossPct = l->lossPct.load(); o->mbps = l->mbps.load(); o->bufferMs = l->bufMs.load();
  o->packets = l->packets.load(); o->lost = l->lost.load(); o->dropped = l->dropped.load(); o->underruns = l->under.load(); o->bytes = l->bytes.load();
  std::lock_guard<std::mutex> g(l->m); std::snprintf(o->peer, sizeof o->peer, "%s", l->peer.c_str()); std::snprintf(o->note, sizeof o->note, "%s", l->note.c_str());
}
}
