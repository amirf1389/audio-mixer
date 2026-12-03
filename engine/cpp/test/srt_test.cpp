// The SRT extension: its two wire formats (always), and, when built with the SRT library (AMFB_HAVE_SRT), real links over 127.0.0.1.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

#include "net/ts302.hpp"
#ifdef AMFB_HAVE_SRT
#  include "ext/srt/amfb_srt.h"
#endif

using namespace am::net;
static int fails = 0;
#define CHECK(c, what) do { if (!(c)) { std::printf("FAIL %s (line %d)\n", what, __LINE__); ++fails; } else std::printf("ok   %s\n", what); } while (0)

static std::vector<float> sine(int frames, int ch, double hz, double rate, double phase0 = 0) {
  std::vector<float> v(static_cast<std::size_t>(frames) * ch);
  for (int i = 0; i < frames; ++i) for (int c = 0; c < ch; ++c) v[static_cast<std::size_t>(i) * ch + c] = static_cast<float>(0.5 * std::sin(phase0 + 2 * M_PI * hz * i / rate) * (c ? -1 : 1));
  return v;
}

static void formats() {
  { auto in = sine(192, 2, 1000, 48000); std::vector<std::uint8_t> msg(ts::kLinkHeader + 192 * 6); const std::size_t n = ts::linkPack(msg.data(), in.data(), 192, 2, 44100, 123456);
    ts::LinkInfo info; std::vector<float> out; const bool ok = ts::linkUnpack(msg.data(), n, info, out);
    double err = 0; for (std::size_t i = 0; ok && i < in.size(); ++i) err = std::max(err, std::fabs(static_cast<double>(in[i] - out[i])));
    CHECK(ok && info.channels == 2 && info.rate == 44100 && info.firstFrame == 123456 && info.frames == 192 && err < 1.0 / 8000000.0 * 2, "AmF X1 link: packs and unpacks to 24 bits");
    msg[0] = 'X'; CHECK(!ts::linkUnpack(msg.data(), n, info, out), "AmF X1 link: another message is refused"); }
  { auto in = sine(240, 2, 997, 48000); std::vector<std::uint8_t> au; int framing = 0; ts::s302Pack(au, in.data(), 240, framing);
    std::vector<float> out; int bits = 0; const bool ok = ts::s302Unpack(au.data(), au.size(), out, &bits);
    double err = 0; for (std::size_t i = 0; ok && i < in.size() && i < out.size(); ++i) err = std::max(err, std::fabs(static_cast<double>(in[i] - out[i])));
    CHECK(ok && bits == 24 && out.size() == in.size() && err < 3e-7 && au.size() == 4 + 240 * 7 && framing == 48, "SMPTE 302M: 24-bit stereo round trip"); }
  { // a transport stream of 100 units, fed back in odd-sized pieces
    ts::Mux mux; std::vector<std::uint8_t> tsb, au; int framing = 0; std::vector<float> all;
    for (int u = 0; u < 100; ++u) { auto in = sine(240, 2, 440, 48000, 2 * M_PI * 440 * (u * 240) / 48000.0); all.insert(all.end(), in.begin(), in.end()); ts::s302Pack(au, in.data(), 240, framing); mux.write(tsb, au.data(), au.size(), 9000 + static_cast<std::uint64_t>(u) * 450); }
    bool sync = tsb.size() % 188 == 0; for (std::size_t i = 0; i < tsb.size(); i += 188) sync = sync && tsb[i] == 0x47;
    CHECK(sync && tsb[1] == 0x40 && tsb[2] == 0x00, "MPEG-TS: whole packets, the PAT first");
    ts::Demux d; std::vector<float> out; for (std::size_t at = 0; at < tsb.size();) { const std::size_t n = std::min<std::size_t>(1 + (at * 7) % 1316, tsb.size() - at); d.feed(tsb.data() + at, n, out); at += n; }
    double err = 0; for (std::size_t i = 0; i < out.size() && i < all.size(); ++i) err = std::max(err, std::fabs(static_cast<double>(all[i] - out[i])));
    CHECK(d.hasAudio() && d.bits() == 24 && out.size() == all.size() && err < 3e-7, "MPEG-TS: every sample back, in order, without waiting for a next unit");
    std::vector<std::uint8_t> junk(3, 0x11); junk.insert(junk.end(), tsb.begin(), tsb.end()); ts::Demux d2; std::vector<float> o2; d2.feed(junk.data(), junk.size(), o2);
    CHECK(o2.size() == all.size(), "MPEG-TS: finds the packets after stray bytes"); }
  { // a programme with AAC audio is named, not played
    std::uint8_t pk[188]; std::memset(pk, 0xFF, sizeof pk); ts::Mux mux; std::vector<std::uint8_t> tsb, au(4 + 7, 0); au[1] = 7; au[3] = 0x20; mux.write(tsb, au.data(), au.size(), 9000);
    std::memcpy(pk, tsb.data() + 188, 188); /* the PMT */ pk[5 + 12] = 0x0F; pk[5 + 16] = 0x00; /* AAC, no descriptors */ pk[5 + 2] = 0x12;
    const std::uint32_t c = ts::crc32Mpeg(pk + 5, 17); pk[22] = static_cast<std::uint8_t>(c >> 24); pk[23] = static_cast<std::uint8_t>(c >> 16); pk[24] = static_cast<std::uint8_t>(c >> 8); pk[25] = static_cast<std::uint8_t>(c);
    ts::Demux d; std::vector<float> out; d.feed(tsb.data(), 188, out); d.feed(pk, 188, out); d.feed(tsb.data() + 376, tsb.size() - 376, out);
    CHECK(!d.hasAudio() && d.other() == "AAC" && out.empty(), "MPEG-TS: AAC audio is named and not played"); }
}

#ifdef AMFB_HAVE_SRT
struct Result { bool connected = false; double rms = 0, hz = 0; int rate = 0, bits = 0; std::string note, sendNote; unsigned long long under = 0; };
// one link each way on 127.0.0.1: the receiver listens, the sender calls. 2 seconds of a 1 kHz sine at the given mixer rates.
static Result link(int format, const char* passTx, const char* passRx, int txRate, int rxRate, int port) {
  Result r; char err[200] = "";
  amfb_srt_config rc{}; rc.direction = AMFB_SRT_RECEIVE; rc.listener = 1; rc.host = "127.0.0.1"; rc.port = port; rc.passphrase = passRx; rc.latencyMs = 20; rc.format = format;
  amfb_srt_config sc{}; sc.direction = AMFB_SRT_SEND; sc.listener = 0; sc.host = "127.0.0.1"; sc.port = port; sc.passphrase = passTx; sc.latencyMs = 20; sc.format = format; sc.rate = txRate; sc.channels = 2;
  void* rx = amfb_srt_start(&rc, err, sizeof err); void* tx = amfb_srt_start(&sc, err, sizeof err);
  if (!rx || !tx) { r.note = err; amfb_srt_stop(tx); amfb_srt_stop(rx); return r; }
  const int tb = txRate / 100, rb = rxRate / 100; std::vector<float> got; std::vector<float> out(static_cast<std::size_t>(rb) * 2); double ph = 0;
  auto t0 = std::chrono::steady_clock::now(); amfb_srt_stats st{};
  for (int k = 0; k < 400; ++k) {   // 4 seconds, 10 ms blocks
    auto blk = sine(tb, 2, 1000, txRate, ph); ph += 2 * M_PI * 1000 * tb / static_cast<double>(txRate);
    amfb_srt_write(tx, blk.data(), tb); amfb_srt_read(rx, out.data(), rb, rxRate);
    if (k >= 200) got.insert(got.end(), out.begin(), out.end());   // the last two seconds
    std::this_thread::sleep_until(t0 + std::chrono::milliseconds(10 * (k + 1)));
  }
  amfb_srt_get_stats(rx, &st); r.connected = st.state == 2; r.rate = st.rate; r.bits = st.bits; r.note = st.note; r.under = st.underruns;
  amfb_srt_stats ss{}; amfb_srt_get_stats(tx, &ss); r.sendNote = ss.note;
  double sum = 0; int cross = 0; const std::size_t n = got.size() / 2;
  for (std::size_t i = 0; i < n; ++i) { sum += static_cast<double>(got[2 * i]) * got[2 * i]; if (i && got[2 * (i - 1)] < 0 && got[2 * i] >= 0) ++cross; }
  r.rms = n ? std::sqrt(sum / static_cast<double>(n)) : 0; r.hz = n ? cross * static_cast<double>(rxRate) / static_cast<double>(n) : 0;
  amfb_srt_stop(tx); amfb_srt_stop(rx); return r;
}
static void links() {
  std::printf("%s\n", amfb_srt_version());
  CHECK(amfb_srt_api() == AMFB_SRT_API, "the extension answers with its interface version");
  char err[200] = ""; amfb_srt_config bad{}; bad.direction = AMFB_SRT_SEND; bad.host = "127.0.0.1"; bad.port = 9000; bad.passphrase = "short"; bad.rate = 48000; bad.channels = 2;
  CHECK(amfb_srt_start(&bad, err, sizeof err) == nullptr && std::strstr(err, "10 to 79"), "a passphrase under 10 characters is refused with the reason");
  bad.passphrase = ""; bad.format = AMFB_SRT_MPEGTS; bad.rate = 44100;
  CHECK(amfb_srt_start(&bad, err, sizeof err) == nullptr && std::strstr(err, "48 kHz"), "MPEG-TS at 44.1 kHz is refused with the reason");
  Result a = link(AMFB_SRT_LINK, "", "", 48000, 48000, 39101);
  std::printf("     link 48k: connected %d rms %.3f hz %.1f under %llu note '%s'\n", a.connected, a.rms, a.hz, a.under, a.note.c_str());
  CHECK(a.connected && std::fabs(a.rms - 0.3536) < 0.02 && std::fabs(a.hz - 1000) < 3 && a.rate == 48000, "AmF X1 link: a 1 kHz sine arrives whole (48 kHz)");
  Result b = link(AMFB_SRT_LINK, "a long enough passphrase", "a long enough passphrase", 44100, 48000, 39102);
  std::printf("     link 44.1k->48k, encrypted: rms %.3f hz %.1f under %llu\n", b.rms, b.hz, b.under);
  CHECK(b.connected && std::fabs(b.rms - 0.3536) < 0.02 && std::fabs(b.hz - 1000) < 3 && b.rate == 44100, "AmF X1 link: encrypted, 44.1 kHz sender into a 48 kHz mixer");
  Result c = link(AMFB_SRT_MPEGTS, "", "", 48000, 48000, 39103);
  std::printf("     mpeg-ts: rms %.3f hz %.1f bits %d under %llu note '%s'\n", c.rms, c.hz, c.bits, c.under, c.note.c_str());
  CHECK(c.connected && std::fabs(c.rms - 0.3536) < 0.02 && std::fabs(c.hz - 1000) < 3 && c.bits == 24, "MPEG-TS (SMPTE 302M): a 1 kHz sine arrives whole");
  Result d = link(AMFB_SRT_LINK, "the sender's passphrase", "another passphrase!", 48000, 48000, 39104);
  std::printf("     wrong passphrase: connected %d rms %.4f sender says '%s'\n", d.connected, d.rms, d.sendNote.c_str());
  CHECK(!d.connected && d.rms < 1e-4 && d.sendNote.find("passphrase") != std::string::npos, "a wrong passphrase: no sound, and the sender says why");
  Result e = link(AMFB_SRT_MPEGTS, "", "", 48000, 48000, 39105); (void)e;
  amfb_srt_config rc{}; rc.direction = AMFB_SRT_RECEIVE; rc.listener = 1; rc.host = "127.0.0.1"; rc.port = 39106; rc.passphrase = ""; rc.latencyMs = 20; rc.format = AMFB_SRT_MPEGTS;
  amfb_srt_config sc = rc; sc.direction = AMFB_SRT_SEND; sc.listener = 0; sc.format = AMFB_SRT_LINK; sc.rate = 48000; sc.channels = 2;
  void* rx = amfb_srt_start(&rc, err, sizeof err); void* tx = amfb_srt_start(&sc, err, sizeof err); auto blk = sine(480, 2, 1000, 48000);
  for (int k = 0; k < 150; ++k) { amfb_srt_write(tx, blk.data(), 480); std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
  amfb_srt_stats st{}; amfb_srt_get_stats(rx, &st); amfb_srt_stop(tx); amfb_srt_stop(rx);
  CHECK(std::strstr(st.note, "AmF X1 LINK") != nullptr, "the wrong FORMAT on the receiver is named");
}
#endif

int main() {
  formats();
#ifdef AMFB_HAVE_SRT
  links();
#else
  std::printf("(built without the SRT library: the links are not tested)\n");
#endif
  std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails); return fails ? 1 : 0;
}
