// "AmF X1 SRT" extension: the mixer's sound over SRT (Secure Reliable Transport, https://github.com/Haivision/srt).
// A library next to the console (AmF X1 SRT.dll); the console loads it only when SRT is switched on, so a console
// without it still starts and only says that the extension is missing. Plain C, so any build of the console can call it.
//
// One LINK = one direction: SEND takes interleaved float frames from the audio thread, RECEIVE gives them back.
// Either end can be the CALLER (connects out to host:port) or the LISTENER (waits on a port); the two choices are independent.
// A lost connection is taken up again by itself. With a passphrase (10 .. 79 characters) the stream is AES-128 encrypted.
#pragma once
#ifdef _WIN32
#  define AMFB_SRT_EXPORT __declspec(dllexport)
#else
#  define AMFB_SRT_EXPORT __attribute__((visibility("default")))
#endif
#ifdef __cplusplus
extern "C" {
#endif
#define AMFB_SRT_API 1
enum { AMFB_SRT_SEND = 0, AMFB_SRT_RECEIVE = 1 };
enum { AMFB_SRT_LINK = 0 /* AmF X1 to AmF X1: 24-bit PCM, any rate */, AMFB_SRT_MPEGTS = 1 /* MPEG-TS with SMPTE 302M PCM, 48 kHz */ };
typedef struct amfb_srt_config {
  int direction;            /* AMFB_SRT_SEND / AMFB_SRT_RECEIVE */
  int listener;             /* 0 = caller (connect to host:port), 1 = listener (wait on port) */
  const char* host;         /* caller: the other end; listener: the local address to bind, "" = all */
  int port;
  const char* passphrase;   /* "" = not encrypted */
  const char* streamId;     /* caller only, optional (some servers route by it) */
  int latencyMs;            /* SRT's own latency: 20 .. 8000 (120 is a good start on the internet, 30 on a LAN) */
  int format;               /* AMFB_SRT_LINK / AMFB_SRT_MPEGTS */
  int rate;                 /* SEND: the mixer's sample rate */
  int channels;             /* SEND: channels in each frame handed to amfb_srt_write (1 or 2) */
} amfb_srt_config;
typedef struct amfb_srt_stats {
  int state;                /* 0 stopped, 1 waiting (listening / calling), 2 connected */
  int rate, channels, bits; /* RECEIVE: what arrives (0 until known) */
  double rttMs, lossPct, mbps, bufferMs;
  unsigned long long packets, lost, dropped, underruns, bytes;
  char peer[64];            /* the other end's address while connected */
  char note[160];           /* the last thing worth telling: an error, or what a stream carries when it cannot be played */
} amfb_srt_stats;
AMFB_SRT_EXPORT int amfb_srt_api(void);
AMFB_SRT_EXPORT const char* amfb_srt_version(void);   /* e.g. "SRT 1.5.4 (Mbed TLS, AES)" */
/* NULL on failure, with the reason in err */
AMFB_SRT_EXPORT void* amfb_srt_start(const amfb_srt_config* cfg, char* err, int errLen);
AMFB_SRT_EXPORT void amfb_srt_stop(void* link);
/* audio thread, never blocks: SEND */
AMFB_SRT_EXPORT void amfb_srt_write(void* link, const float* interleaved, int frames);
/* audio thread, never blocks: RECEIVE. Fills frames * 2 samples (L R) at the mixer's rate; silence while nothing arrives */
AMFB_SRT_EXPORT void amfb_srt_read(void* link, float* stereo, int frames, double mixerRate);
AMFB_SRT_EXPORT void amfb_srt_get_stats(void* link, amfb_srt_stats* out);
#ifdef __cplusplus
}
#endif
