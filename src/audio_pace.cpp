// audio_pace.cpp - see audio_pace.h.
#include "audio_pace.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "volume.h"

namespace audio_pace {
namespace {

constexpr double kMaxSpeed = 0.005;   // the most the playback speed is nudged (0.5%)
constexpr double kStepMs = 10, kMaxMs = 120;
constexpr uint64_t kGapNs = 150000000;   // no sound for this long = it stopped (menu, pause): prime again

SDL_AudioStream* g_s = nullptr;
double g_rate = 48000;
double g_target = 0.030;     // the cushion (s)
double g_smooth = -1;        // the queue, low-passed (s)
double g_ratio = 1;
bool g_pace = true, g_log = false, g_priming = true;
uint64_t g_last_put = 0;
SDL_AtomicInt g_under, g_under_bytes, g_asks;
int g_dropped = 0, g_raised = 0;
double g_qmin = 1e9, g_qmax = 0;
uint64_t g_log_at = 0;
int g_under_seen = 0;   // g_under at the last Put

double Queued() { return std::max(0, SDL_GetAudioStreamQueued(g_s)) / (g_rate * 4.0); }

void SDLCALL OnAsk(void*, SDL_AudioStream*, int additional, int) {
  SDL_AddAtomicInt(&g_asks, 1);
  if (additional > 0) {
    SDL_AddAtomicInt(&g_under, 1);
    SDL_AddAtomicInt(&g_under_bytes, additional);
  }
}

}  // namespace

SDL_AudioStream* Open(double rate) {
  g_rate = rate;
  SDL_AudioSpec spec{SDL_AUDIO_S16, 2, int(std::lround(rate))};
  g_s = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
  if (!g_s) return nullptr;
  g_pace = !(std::getenv("SOUND_PACE") && std::atoi(std::getenv("SOUND_PACE")) == 0);
  g_log = std::getenv("SOUND_LOG") != nullptr;
  SDL_AudioSpec dev{};
  int period = 0;
  SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(g_s), &dev, &period);
  const double period_s = dev.freq > 0 && period > 0 ? double(period) / dev.freq : 0.01;
  g_target = std::max(0.030, 1.5 * period_s);
  if (const char* t = std::getenv("SOUND_TARGET_MS")) g_target = std::clamp(std::atof(t), 5.0, kMaxMs) / 1000.0;
  SDL_SetAudioStreamGetCallback(g_s, OnAsk, nullptr);
  std::fprintf(stderr, "sound: device %d Hz, period %d frames (%.1f ms), cushion %.0f ms%s\n", dev.freq, period,
               period_s * 1000, g_target * 1000, g_pace ? "" : " (pacing off)");
  if (!g_pace) SDL_ResumeAudioStreamDevice(g_s);   // (the old way: playing from the start)
  return g_s;
}

void Put(const int16_t* d, size_t n) {
  if (!g_s || n == 0) return;
  const uint64_t now = SDL_GetTicksNS();
  double q = Queued();
  const double q_before = q;
  g_qmin = std::min(g_qmin, q);
  g_qmax = std::max(g_qmax, q);
  if (!g_pace) {   // the old behaviour
    if (q < 0.1) volume::Put(g_s, d, n);
    else ++g_dropped;
    return;
  }
  const bool fresh = g_last_put == 0 || now - g_last_put > kGapNs;
  if (g_log && g_last_put && now - g_last_put > 40000000)   // a hitch: the game sent nothing for a while
    std::fprintf(stderr, "sound: %.0f ms without new sound (at %.2f s), %.1f ms was queued\n",
                 (now - g_last_put) / 1e6, now / 1e9, q * 1000);
  g_last_put = now;
  const int under = SDL_GetAtomicInt(&g_under);
  if (fresh && !g_priming) {   // sound stopped a while (menu, pause, a long stall): let it fill before playing on
    SDL_PauseAudioStreamDevice(g_s);
    g_priming = true;
  } else if (!fresh && !g_priming && under != g_under_seen && g_target < kMaxMs / 1000.0) {
    // ran dry during play: a bigger cushion, and fill it before going on
    g_target = std::min(kMaxMs / 1000.0, g_target + kStepMs / 1000.0);
    ++g_raised;
    SDL_PauseAudioStreamDevice(g_s);
    g_priming = true;
    if (g_log) std::fprintf(stderr, "sound: ran dry, cushion now %.0f ms\n", g_target * 1000);
  }
  g_under_seen = under;
  if (q > g_target + 0.2) {   // far too much (should not happen: a long catch-up): drop this frame
    ++g_dropped;
    return;
  }
  volume::Put(g_s, d, n);
  q = Queued();
  if (g_priming) {
    if (q >= g_target + 0.012) {   // (about the low point's target: a frame on top)
      g_priming = false;
      g_smooth = q - 0.012;
      g_under_seen = SDL_GetAtomicInt(&g_under);
      SDL_ResumeAudioStreamDevice(g_s);
    }
    return;
  }
  // Hold the cushion: the queue just BEFORE a frame's sound goes in (its low point; it swings by a frame and a device
  // period) low-passed, and the speed nudged in proportion to how far it is from the target.
  g_smooth += 0.03 * (q_before - g_smooth);
  const double err = (g_smooth - g_target) / g_target;
  const double ratio = 1.0 + std::clamp(kMaxSpeed * err, -kMaxSpeed, kMaxSpeed);
  if (std::fabs(ratio - g_ratio) > 0.0001) {
    g_ratio = ratio;
    SDL_SetAudioStreamFrequencyRatio(g_s, float(ratio));
  }
}

void Tick() {
  if (!g_log || !g_s) return;
  const uint64_t now = SDL_GetTicksNS();
  if (now < g_log_at) return;
  if (g_log_at) {
    const double ms = 1000.0 / (g_rate * 4);
    std::fprintf(stderr,
                 "sound: under %d (%.1f ms), asks %d, dropped %d, queued %.1f..%.1f ms, cushion %.0f ms, speed %+.2f%%%s\n",
                 SDL_SetAtomicInt(&g_under, 0), SDL_SetAtomicInt(&g_under_bytes, 0) * ms, SDL_SetAtomicInt(&g_asks, 0),
                 g_dropped, g_qmin > 1e8 ? 0 : g_qmin * 1000, g_qmax * 1000, g_target * 1000, (g_ratio - 1) * 100,
                 g_priming ? " (priming)" : "");
    g_under_seen = 0;
  }
  g_dropped = 0, g_qmin = 1e9, g_qmax = 0;
  g_log_at = now + 1000000000ull;
}

void Close() {
  if (g_s) SDL_DestroyAudioStream(g_s);
  g_s = nullptr;
}

}  // namespace audio_pace
