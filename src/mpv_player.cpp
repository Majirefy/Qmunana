#include "mpv_player.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>

#ifdef HAVE_MPV
#include <mpv/client.h>
#endif

namespace qq {
#ifdef HAVE_MPV
namespace {
double nowMs() {
  using namespace std::chrono;
  return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}
}  // namespace
#endif

#ifdef HAVE_MPV

MpvAudioPlayer::~MpvAudioPlayer() { shutdown(); }

bool MpvAudioPlayer::init() {
  if (mpv_) return true;
  mpv_ = mpv_create();
  if (!mpv_) return false;
  auto opt = [&](const char* k, const char* v) { mpv_set_option_string(mpv_, k, v); };
  opt("vo", "null");
  opt("ao", "alsa");
  opt("audio-display", "no");
  opt("config", "no");
  opt("terminal", "no");
  opt("idle", "yes");
  opt("audio-channels", "stereo");
  opt("audio-stream-silence", "yes");
  opt("cache", "yes");
  opt("demuxer-max-bytes", "32MiB");
  opt("demuxer-max-back-bytes", "8MiB");
  opt("volume", "100");
  opt("user-agent", "Mozilla/5.0 (X11; Linux aarch64) AppleWebKit/537.36 Chrome/131");
  opt("referrer", "https://y.qq.com/");
  for (const char* o : {"ytdl", "load-scripts", "load-stats-overlay", "load-osd-console",
                        "load-auto-profiles", "load-select", "load-commands",
                        "load-context-menu", "load-positioning"})
    opt(o, "no");
  if (mpv_initialize(mpv_) < 0) {
    std::fprintf(stderr, "[mpv] initialize failed\n");
    mpv_terminate_destroy(mpv_);
    mpv_ = nullptr;
    return false;
  }
  mpv_request_log_messages(mpv_, "warn");
  mpv_observe_property(mpv_, 1, "time-pos", MPV_FORMAT_DOUBLE);
  mpv_observe_property(mpv_, 2, "duration", MPV_FORMAT_DOUBLE);
  mpv_observe_property(mpv_, 3, "pause", MPV_FORMAT_FLAG);
  mpv_observe_property(mpv_, 4, "eof-reached", MPV_FORMAT_FLAG);
  mpv_observe_property(mpv_, 5, "cache-buffering-state", MPV_FORMAT_INT64);
  std::fprintf(stderr, "[mpv] audio-only initialized (vo=null, ao=alsa)\n");
  return true;
}

bool MpvAudioPlayer::load(const std::string& url, bool startPaused) {
  if (!mpv_) return false;
  pos_ = 0.0;
  dur_ = 0.0;
  loaded_ = false;
  paused_ = startPaused;
  eof_ = false;
  firstAudio_ = false;
  buffering_ = 0;
  loadAtMs_ = nowMs();
  mpv_set_property_string(mpv_, "pause", startPaused ? "yes" : "no");
  const char* cmd[] = {"loadfile", url.c_str(), "replace", nullptr};
  if (mpv_command(mpv_, cmd) < 0) {
    std::fprintf(stderr, "[mpv] loadfile failed\n");
    return false;
  }
  mpv_set_property_string(mpv_, "pause", startPaused ? "yes" : "no");
  std::fprintf(stderr, "[mpv] load %.80s...\n", url.c_str());
  return true;
}

void MpvAudioPlayer::poll() {
  if (!mpv_) return;
  for (int n = 0; n < 64; ++n) {
    mpv_event* ev = mpv_wait_event(mpv_, 0);
    if (!ev || ev->event_id == MPV_EVENT_NONE) break;
    switch (ev->event_id) {
      case MPV_EVENT_FILE_LOADED:
        loaded_ = true;
        std::fprintf(stderr, "[mpv] file loaded at %.0fms\n", nowMs() - loadAtMs_);
        break;
      case MPV_EVENT_PROPERTY_CHANGE: {
        auto* p = static_cast<mpv_event_property*>(ev->data);
        if (!p || !p->data) break;
        if (std::strcmp(p->name, "time-pos") == 0 && p->format == MPV_FORMAT_DOUBLE) {
          pos_ = *(double*)p->data;
          if (!firstAudio_ && pos_ > 0.05) {
            firstAudio_ = true;
            std::fprintf(stderr, "[mpv] first audio at %.0fms\n", nowMs() - loadAtMs_);
          }
        } else if (std::strcmp(p->name, "duration") == 0 && p->format == MPV_FORMAT_DOUBLE) {
          dur_ = *(double*)p->data;
        } else if (std::strcmp(p->name, "pause") == 0 && p->format == MPV_FORMAT_FLAG) {
          paused_ = *(int*)p->data != 0;
        } else if (std::strcmp(p->name, "eof-reached") == 0 && p->format == MPV_FORMAT_FLAG) {
          eof_ = *(int*)p->data != 0;
        } else if (std::strcmp(p->name, "cache-buffering-state") == 0 &&
                   p->format == MPV_FORMAT_INT64) {
          buffering_ = (int)*(int64_t*)p->data;
        }
        break;
      }
      case MPV_EVENT_END_FILE: {
        auto* e = static_cast<mpv_event_end_file*>(ev->data);
        const int reason = e ? e->reason : -1;
        std::fprintf(stderr, "[mpv] end-file reason=%d\n", reason);
        // A loadfile replacing the current file also produces end-file(STOP); only EOF means
        // the song actually ended.
        if (reason == MPV_END_FILE_REASON_EOF) {
          eof_ = true;
          paused_ = true;
        }
        break;
      }
      case MPV_EVENT_LOG_MESSAGE: {
        auto* m = static_cast<mpv_event_log_message*>(ev->data);
        if (m) std::fprintf(stderr, "[mpv] %s: %s", m->prefix, m->text);
        break;
      }
      default:
        break;
    }
  }
}

void MpvAudioPlayer::togglePause() { setPaused(!paused_); }

void MpvAudioPlayer::setVolume(int volume) {
  if (!mpv_) return;
  volume = std::max(0, std::min(100, volume));
  char b[16];
  std::snprintf(b, sizeof b, "%d", volume);
  mpv_set_property_string(mpv_, "volume", b);
}

void MpvAudioPlayer::setPaused(bool paused) {
  if (!mpv_) return;
  paused_ = paused;
  mpv_set_property_string(mpv_, "pause", paused ? "yes" : "no");
  std::fprintf(stderr, "[mpv] %s\n", paused ? "pause" : "play");
}

void MpvAudioPlayer::seek(double seconds) {
  if (!mpv_) return;
  if (seconds < 0) seconds = 0;
  char b[32];
  std::snprintf(b, sizeof b, "%.3f", seconds);
  const char* cmd[] = {"seek", b, "absolute", nullptr};
  mpv_command(mpv_, cmd);
  pos_ = seconds;
  eof_ = false;
  std::fprintf(stderr, "[mpv] seek %.1f\n", seconds);
}

void MpvAudioPlayer::reloadAudio() {
  if (!mpv_) return;
  mpv_command_string(mpv_, "ao-reload");
  std::fprintf(stderr, "[mpv] ao-reload\n");
}

void MpvAudioPlayer::shutdown() {
  if (!mpv_) return;
  mpv_command_string(mpv_, "quit");
  mpv_terminate_destroy(mpv_);
  mpv_ = nullptr;
}

#else  // host stub: the prototype still runs, without sound

MpvAudioPlayer::~MpvAudioPlayer() = default;
bool MpvAudioPlayer::init() { return false; }
bool MpvAudioPlayer::load(const std::string&, bool) { return false; }
void MpvAudioPlayer::poll() {}
void MpvAudioPlayer::togglePause() {}
void MpvAudioPlayer::setPaused(bool) {}
void MpvAudioPlayer::setVolume(int) {}
void MpvAudioPlayer::seek(double) {}
void MpvAudioPlayer::reloadAudio() {}

void MpvAudioPlayer::shutdown() {}

#endif

}  // namespace qq
