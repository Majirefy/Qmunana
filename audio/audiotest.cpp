// Phase-0 libmpv audio-only probe: streaming, first-sound latency, RSS, CPU, seek.
// Not part of the app; run on the handheld with a fresh QQ vkey URL.
#include <mpv/client.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <sys/resource.h>
#include <unistd.h>

namespace {
double nowMs() {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

long vmRssKb() {
  FILE* f = std::fopen("/proc/self/status", "r");
  if (!f) return -1;
  char line[256];
  long kb = -1;
  while (std::fgets(line, sizeof line, f)) {
    if (std::strncmp(line, "VmRSS:", 6) == 0) {
      std::sscanf(line + 6, "%ld", &kb);
      break;
    }
  }
  std::fclose(f);
  return kb;
}

double cpuMs() {
  struct rusage ru;
  getrusage(RUSAGE_SELF, &ru);
  return (ru.ru_utime.tv_sec + ru.ru_stime.tv_sec) * 1000.0 +
         (ru.ru_utime.tv_usec + ru.ru_stime.tv_usec) / 1000.0;
}

void logProp(const char* name, mpv_event_property* p) {
  if (!p) return;
  if (p->format == MPV_FORMAT_DOUBLE)
    std::fprintf(stderr, "[prop] %s = %.3f\n", name, *(double*)p->data);
  else if (p->format == MPV_FORMAT_FLAG)
    std::fprintf(stderr, "[prop] %s = %d\n", name, *(int*)p->data ? 1 : 0);
  else if (p->format == MPV_FORMAT_INT64)
    std::fprintf(stderr, "[prop] %s = %lld\n", name, (long long)*(int64_t*)p->data);
  else if (p->format == MPV_FORMAT_STRING)
    std::fprintf(stderr, "[prop] %s = %s\n", name, *(char**)p->data);
  else
    std::fprintf(stderr, "[prop] %s (format %d)\n", name, p->format);
}
}  // namespace

int main(int argc, char** argv) {
  std::string url;
  double seconds = 25, seekAt = 5, seekTo = 30;
  int volume = 30;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--url") url = next();
    else if (a == "--seconds") seconds = std::atof(next().c_str());
    else if (a == "--seek-at") seekAt = std::atof(next().c_str());
    else if (a == "--seek-to") seekTo = std::atof(next().c_str());
    else if (a == "--volume") volume = std::atoi(next().c_str());
  }
  if (url.empty()) {
    std::fprintf(stderr, "usage: audiotest --url URL [--seconds 25] [--seek-at 5 --seek-to 30]\n");
    return 2;
  }

  mpv_handle* mpv = mpv_create();
  if (!mpv) return 1;
  auto opt = [&](const char* k, const char* v) { mpv_set_option_string(mpv, k, v); };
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
  opt("user-agent", "Mozilla/5.0 (X11; Linux aarch64) AppleWebKit/537.36 Chrome/131");
  opt("referrer", "https://y.qq.com/");
  for (const char* o : {"ytdl", "load-scripts", "load-stats-overlay", "load-osd-console",
                        "load-auto-profiles", "load-select", "load-commands",
                        "load-context-menu", "load-positioning"})
    opt(o, "no");
  char vol[16];
  std::snprintf(vol, sizeof vol, "%d", volume);
  opt("volume", vol);

  if (mpv_initialize(mpv) < 0) {
    std::fprintf(stderr, "mpv_initialize failed\n");
    return 1;
  }
  mpv_request_log_messages(mpv, "warn");
  mpv_observe_property(mpv, 1, "time-pos", MPV_FORMAT_DOUBLE);
  mpv_observe_property(mpv, 2, "duration", MPV_FORMAT_DOUBLE);
  mpv_observe_property(mpv, 3, "pause", MPV_FORMAT_FLAG);
  mpv_observe_property(mpv, 4, "audio-out-params", MPV_FORMAT_NODE);
  mpv_observe_property(mpv, 5, "current-ao", MPV_FORMAT_STRING);
  mpv_observe_property(mpv, 6, "eof-reached", MPV_FORMAT_FLAG);
  mpv_observe_property(mpv, 7, "demuxer-cache-time", MPV_FORMAT_DOUBLE);
  mpv_observe_property(mpv, 8, "cache-buffering-state", MPV_FORMAT_INT64);

  const double t0 = nowMs();
  bool first = false, seeked = false, sawEnd = false;
  double seekStart = 0, cpu0 = cpuMs(), statAt = t0;
  std::fprintf(stderr, "[test] start url=%.100s...\n", url.c_str());
  const char* cmd[] = {"loadfile", url.c_str(), "replace", nullptr};
  if (mpv_command(mpv, cmd) < 0) return 1;

  for (;;) {
    double t = nowMs();
    if (t - t0 >= seconds * 1000.0) break;
    if (!seeked && seekAt > 0 && t - t0 >= seekAt * 1000.0) {
      seeked = true;
      seekStart = t;
      std::string seekStr = std::to_string((int)seekTo);
      const char* s[] = {"seek", seekStr.c_str(), "absolute", nullptr};
      std::fprintf(stderr, "[test] seek %.0fs at %.0fms\n", seekTo, t - t0);
      mpv_command(mpv, s);
    }
    if (t - statAt >= 5000) {
      double cpu = cpuMs();
      double dt = (t - statAt) / 1000.0;
      std::fprintf(stderr, "[stat] t=%.1fs rss=%ldKB cpu=%.1f%%\n", (t - t0) / 1000.0,
                   vmRssKb(), (cpu - cpu0) / (dt * 10.0));
      cpu0 = cpu;
      statAt = t;
    }
    mpv_event* ev = mpv_wait_event(mpv, 0.05);
    if (!ev) continue;
    switch (ev->event_id) {
      case MPV_EVENT_FILE_LOADED:
        std::fprintf(stderr, "[event] file loaded at %.0fms\n", nowMs() - t0);
        break;
      case MPV_EVENT_PROPERTY_CHANGE: {
        auto* p = (mpv_event_property*)ev->data;
        logProp(p->name, p);
        if (!first && std::strcmp(p->name, "time-pos") == 0 && p->format == MPV_FORMAT_DOUBLE &&
            *(double*)p->data > 0.05) {
          first = true;
          std::fprintf(stderr, "[test] FIRST AUDIO at %.0fms\n", nowMs() - t0);
        }
        if (seeked && std::strcmp(p->name, "time-pos") == 0 && p->format == MPV_FORMAT_DOUBLE &&
            (*(double*)p->data - seekTo) > -1.5) {
          std::fprintf(stderr, "[test] seek done at %.0fms (pos %.1f)\n", nowMs() - seekStart,
                       *(double*)p->data);
          seeked = false;
          seekAt = -1;
        }
        break;
      }
      case MPV_EVENT_END_FILE:
        sawEnd = true;
        std::fprintf(stderr, "[event] end-file\n");
        break;
      case MPV_EVENT_LOG_MESSAGE: {
        auto* m = (mpv_event_log_message*)ev->data;
        std::fprintf(stderr, "[mpv] %s: %s", m->prefix, m->text);
        break;
      }
      default:
        break;
    }
  }
  std::fprintf(stderr, "[test] done: first=%d end=%d rss=%ldKB cpu_total=%.0fms\n", first,
               sawEnd, vmRssKb(), cpuMs());
  mpv_command_string(mpv, "quit");
  mpv_terminate_destroy(mpv);
  return 0;
}
