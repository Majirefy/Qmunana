// Minimal runnable top-screen prototype for the Qmunana player.
//
// Renders the now-playing screen (album cover + KTV lyrics + progress) at
// 1024x768.  Mock data demonstrates the two-phase "instant switch" flow:
// a cold song shows its cached bits at once, then fills cover and lyrics from
// a worker after 1.2 s.  No network, no DRM: the point is to lock the visual
// and the lyric timing before wiring the real player.
#include <SDL.h>

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <sys/stat.h>
#include <vector>

#include "lid_guard.h"
#include "lid_watch.h"
#include "mpv_player.h"
#include "qq_api.h"
#include "qq_login.h"
#include "bottom_screen.h"
#include "touch_watch.h"
#include "ampwatch.h"
#include "osd_watch.h"
#include "pad_watch.h"
#include "stb_image_write.h"
#include "top_screen.h"

struct SourcePager {
  std::thread th;
  std::mutex mu;
  std::vector<qq::QqTrack> page;
  std::atomic<bool> stop{false};
  std::atomic<bool> done{false};
  std::atomic<bool> exhausted{false};
  std::atomic<bool> error{false};
  int kind = 0;
  long long playlist = 0;
};

namespace {

struct Args {
  std::string shot;
  double at = 12.0;
  int song = 0;
  std::string assets = "assets";
  std::string font;
  std::string fontKr;
  bool slow = true;
  bool demo = false;
  double seconds = 0;  // auto-quit (a Ports smoke run)
  bool auto_cycle = false;
  bool no_keep_playing = false;
  bool lid_selftest = false;
  bool lid_restore_only = false;
  bool force_lid_closed = false;  // host test: exercise the panel-off path
  bool lid_cycle = false;         // host test: shut at 1 s, open at 3 s
  std::string osd_demo;           // "volume:62" for a screenshot
  std::string toast_demo;         // plain message for a screenshot
  std::string url;                // QQ audio URL for the libmpv streaming test
  bool qq = false;                // fetch the real toplist with the saved login cookie
  bool login = false;             // force the QR login screen at startup
  std::string test_song;          // start with this search result (e.g. 七里香)
  bool no_progress = false;       // screenshots: top without the progress bar
  bool liked_start = false;       // start from QQ "我喜欢" instead of the toplist
  bool daily_start = false;       // start from QQ 每日推荐
  bool queue_demo = false;        // show the queue overlay in a screenshot
  std::string bottom_shot;        // render the bottom panel to a PNG and exit
};

volatile std::sig_atomic_t gQuit = 0, gCont = 0;
void onQuit(int) { gQuit = 1; }
void onCont(int) { gCont = 1; }

Args parseArgs(int argc, char** argv) {
  Args a;
  for (int i = 1; i < argc; ++i) {
    std::string k = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
    if (k == "--shot") a.shot = next();
    else if (k == "--at") a.at = std::atof(next().c_str());
    else if (k == "--song") a.song = std::atoi(next().c_str());
    else if (k == "--assets") a.assets = next();
    else if (k == "--font") a.font = next();
    else if (k == "--font-kr") a.fontKr = next();
    else if (k == "--no-slow") a.slow = false;
    else if (k == "--demo") a.demo = true;
    else if (k == "--seconds") a.seconds = std::atof(next().c_str());
    else if (k == "--auto") a.auto_cycle = true;
    else if (k == "--no-keep-playing") a.no_keep_playing = true;
    else if (k == "--lid-selftest") a.lid_selftest = true;
    else if (k == "--lid-restore-only") a.lid_restore_only = true;
    else if (k == "--force-lid-closed") a.force_lid_closed = true;
    else if (k == "--lid-cycle") a.lid_cycle = true;
    else if (k == "--osd-demo") a.osd_demo = next();
    else if (k == "--toast-demo") a.toast_demo = next();
    else if (k == "--url") a.url = next();
    else if (k == "--qq") a.qq = true;
    else if (k == "--login") a.login = true;
    else if (k == "--test-song") a.test_song = next();
    else if (k == "--no-progress") a.no_progress = true;
    else if (k == "--liked") a.liked_start = true;
    else if (k == "--daily") a.daily_start = true;
    else if (k == "--queue-demo") a.queue_demo = true;
    else if (k == "--bottom-shot") a.bottom_shot = next();
    else if (k == "--help" || k == "-h") {
      std::printf(
          "qmunana [--shot out.png] [--at 12.0] [--song 0] [--assets DIR] [--font PATH] [--no-slow] [--demo]\n"
          "--demo: headless, switches to a cold song at 1.2s, saves shots/cold.png and shots/filled.png\n"
          "--seconds N: quit after N seconds (Ports smoke run)\n"
          "--auto: switch song every 8 s (handheld demo without a keyboard)\n"
          "--no-keep-playing: pause on lid close instead of keeping the lid sleep off\n"
          "--lid-selftest: run the lid-conf tests (temp dirs) and exit\n"
          "--lid-restore-only: undo a leftover lid-restore note and exit\n"
          "--font-kr PATH: Korean/kana fallback font (default assets/fonts/SourceHanSansKR-Regular.otf)\n"
          "--force-lid-closed: host test: treat the lid as shut (pause rendering)\n"
          "--lid-cycle: host test: shut at 1 s, open at 3 s\n"
          "--osd-demo volume:62 | brightness:40: draw the volume/brightness toast\n"
          "--toast-demo TEXT: draw a plain message toast (screenshots)\n"
          "--url URL: play a QQ audio URL through libmpv (streaming audio test)\n"
          "--qq: fetch the real QQ toplist using $QMUNANA_DATA/qq-cookies.txt\n"
          "--login: show the QQ QR login screen at startup\n"
          "--test-song TEXT: prepend a search result (e.g. 七里香) to the test queue\n"
          "--no-progress: hide the top progress bar (screenshots)\n"
          "--liked: start from QQ 我喜欢 instead of the toplist\n"
          "--daily: start from QQ 每日推荐\n"
          "--queue-demo: show the play queue overlay (screenshots)\n"
          "--bottom-shot PATH: render the bottom panel to a PNG and exit\n"
          "keys: SPACE pause  N next  LEFT/RIGHT seek  R restart  ESC quit\n");
      std::exit(0);
    }
  }
  if (a.font.empty()) a.font = a.assets + "/fonts/wqy-microhei.ttc";
  if (a.fontKr.empty()) a.fontKr = a.assets + "/fonts/SourceHanSansKR-Regular.otf";
  if (a.url.empty()) {
    const char* env = std::getenv("QQ_AUDIO_URL");
    if (env) a.url = env;
  }
  if (a.test_song.empty()) {
    const char* env = std::getenv("QQ_TEST_SONG");
    if (env) a.test_song = env;
  }
  return a;
}

// BananaOS powers the bottom panel's backlight down while a Ports game starts, and the
// bottom-idle timer can turn it off later.  Keep it on while the app is actually showing the
// bottom UI; never do this while the lid is shut.
static int gBottomBrightness = 0;

static int readBrightnessPct() {
  std::ifstream f("/sys/class/backlight/backlight1/brightness");
  std::ifstream m("/sys/class/backlight/backlight1/max_brightness");
  int br = 0, max = 0;
  f >> br;
  m >> max;
  if (max <= 0) return 50;
  return std::max(1, std::min(100, br * 100 / max));
}

void setBrightnessPct(int pct) {
  pct = std::max(1, std::min(100, pct));
  for (int i = 0; i < 2; ++i) {
    std::string dir = "/sys/class/backlight/backlight" + std::to_string(i);
    std::ifstream mf(dir + "/max_brightness");
    int max = 0;
    mf >> max;
    if (max <= 0) continue;
    std::ofstream bf(dir + "/brightness");
    bf << (max * pct / 100) << "\n";
    if (i == 0) {
      std::ofstream pf(dir + "/bl_power");
      pf << "0\n";
    }
  }
}

int readSystemVolume() {
  FILE* fp = popen("/usr/libexec/banana/volume get 2>/dev/null", "r");
  if (!fp) return 80;
  int v = -1;
  if (std::fscanf(fp, "%d", &v) != 1) v = -1;
  pclose(fp);
  return v >= 0 ? std::min(100, v) : 80;
}

void setSystemVolume(int pct) {
  pct = std::max(0, std::min(100, pct));
  char cmd[128];
  std::snprintf(cmd, sizeof cmd, "/usr/libexec/banana/volume set %d >/dev/null 2>&1", pct);
  if (FILE* fp = popen(cmd, "r")) pclose(fp);
}

std::string bottomBacklightPath() {
  std::ifstream f("/run/banana/backlight-bottom");
  std::string path;
  if (!std::getline(f, path)) return {};
  if (path.rfind("/sys/class/backlight/", 0) != 0) return {};
  return path;
}

void ensureBottomBacklight(bool forceLog = false) {
  std::string path = bottomBacklightPath();
  if (path.empty()) return;
  int power = -1;
  {
    std::ifstream f(path + "/bl_power");
    f >> power;
  }
  int br = 0;
  {
    std::ifstream f(path + "/brightness");
    f >> br;
  }
  bool changed = false;
  if (power != 0) {
    std::ofstream f(path + "/bl_power");
    f << "0\n";
    changed = true;
  }
  if (br > 0) {
    gBottomBrightness = br;
  } else if (gBottomBrightness > 0) {
    std::ofstream f(path + "/brightness");
    f << gBottomBrightness << "\n";
    changed = true;
  }
  if (changed || forceLog)
    std::fprintf(stderr, "[bottom] backlight %s power=0 brightness=%d%s\n", path.c_str(),
                 gBottomBrightness, changed ? " (restored)" : "");
}

bool savePng(SDL_Renderer* ren, const std::string& path) {
  std::vector<Uint32> pix((size_t)qq::kWidth * qq::kHeight);
  if (SDL_RenderReadPixels(ren, nullptr, SDL_PIXELFORMAT_ARGB8888, pix.data(),
                           qq::kWidth * 4) != 0) {
    std::fprintf(stderr, "[top] read pixels: %s\n", SDL_GetError());
    return false;
  }
  std::vector<unsigned char> rgba((size_t)qq::kWidth * qq::kHeight * 4);
  for (size_t i = 0; i < pix.size(); ++i) {
    Uint32 v = pix[i];  // 0xAARRGGBB
    rgba[i * 4 + 0] = (unsigned char)((v >> 16) & 0xFF);
    rgba[i * 4 + 1] = (unsigned char)((v >> 8) & 0xFF);
    rgba[i * 4 + 2] = (unsigned char)(v & 0xFF);
    rgba[i * 4 + 3] = 255;
  }
  if (!stbi_write_png(path.c_str(), qq::kWidth, qq::kHeight, 4, rgba.data(),
                      qq::kWidth * 4)) {
    std::fprintf(stderr, "[top] write %s failed\n", path.c_str());
    return false;
  }
  std::printf("wrote %s\n", path.c_str());
  return true;
}

}  // namespace

struct ResumeState {
  int kind = 0;
  long long playlist = 0;
  std::string title;
  std::string mid;
  double pos = 0.0;
  bool valid = false;
};

static ResumeState readResume(const std::string& dataDir) {
  ResumeState r;
  std::ifstream f(dataDir + "/resume.txt");
  std::string line;
  while (std::getline(f, line)) {
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    if (k == "kind") r.kind = std::atoi(v.c_str());
    else if (k == "playlist") r.playlist = std::atoll(v.c_str());
    else if (k == "title") r.title = v;
    else if (k == "mid") r.mid = v;
    else if (k == "pos") r.pos = std::atof(v.c_str());
    else if (k == "valid") r.valid = std::atoi(v.c_str()) != 0;
  }
  if (r.kind < 0 || r.kind > 3) r.valid = false;
  if (r.mid.empty()) r.valid = false;
  return r;
}

int main(int argc, char** argv) {
  Args args = parseArgs(argc, argv);

  const char* envState = std::getenv("QQ_STATE_DIR");
  const std::string stateDir = (envState && *envState) ? envState : "data";
  const char* envData = std::getenv("QMUNANA_DATA");
  const std::string dataDir = (envData && *envData) ? envData : "/data/qqtest/data";
  mkdir(stateDir.c_str(), 0755);
  mkdir(dataDir.c_str(), 0755);

  if (args.lid_selftest) return qq::lidSelftest() ? 0 : 1;
  if (args.lid_restore_only) {
    qq::LidGuard g;
    g.configure(stateDir);
    g.recover();
    return 0;
  }

  const bool shot = !args.shot.empty();
  const bool headless = shot || args.demo || !args.bottom_shot.empty();
  if (headless) SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    std::fprintf(stderr, "[top] SDL_Init: %s\n", SDL_GetError());
    return 1;
  }
  const char* drv = SDL_GetCurrentVideoDriver();
  const bool kms = drv && std::strcmp(drv, "kmsdrm") == 0;
  std::fprintf(stderr, "[top] video driver=%s\n", drv ? drv : "?");
  Uint32 winFlags = headless ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN;
  if (kms) winFlags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
  int wx = kms ? SDL_WINDOWPOS_UNDEFINED_DISPLAY(0)
               : (headless ? SDL_WINDOWPOS_CENTERED : SDL_WINDOWPOS_CENTERED);
  int wy = kms ? SDL_WINDOWPOS_UNDEFINED_DISPLAY(0) : SDL_WINDOWPOS_CENTERED;
  SDL_Window* win = SDL_CreateWindow("Qmunana — top screen", wx, wy, qq::kWidth,
                                     qq::kHeight, winFlags);
  if (!win) {
    std::fprintf(stderr, "[top] window: %s\n", SDL_GetError());
    return 1;
  }
  Uint32 renFlags = headless ? SDL_RENDERER_SOFTWARE
                             : (SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  SDL_Renderer* ren = SDL_CreateRenderer(win, -1, renFlags);
  if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
  if (!ren) {
    std::fprintf(stderr, "[top] renderer: %s\n", SDL_GetError());
    return 1;
  }
  SDL_RendererInfo info{};
  SDL_GetRendererInfo(ren, &info);
  std::fprintf(stderr, "[top] renderer=%s flags=0x%x\n", info.name ? info.name : "?",
               info.flags);

  std::vector<qq::Song> songs;
  songs.push_back({"夜色落在窗台", "林间电台", "夜航", args.assets + "/covers/cover-a.png",
                   args.assets + "/lyrics/night.lrc", 252.0, "HQ 320K"});
  songs.push_back({"风把城市吹成海", "海岸线", "潮汐", args.assets + "/covers/cover-b.png",
                   args.assets + "/lyrics/tide.lrc", 238.0, "HQ 320K"});
  qq::TopScreen top;
  if (!top.init(ren, args.font, args.fontKr)) {
    std::fprintf(stderr, "[top] init failed (font %s)\n", args.font.c_str());
    return 1;
  }
  top.setBrandIcon(args.assets + "/icon-64.png");

  SDL_Window* bwin = nullptr;
  SDL_Renderer* bren = nullptr;
  std::unique_ptr<qq::BottomScreen> bottom;
  auto createBottom = [&]() {
    if (headless || bottom) return;
    ensureBottomBacklight(true);
    const int nd = SDL_GetNumVideoDisplays();
    std::fprintf(stderr, "[bottom] displays=%d\n", nd);
    if (nd <= 1) return;
    bwin = SDL_CreateWindow("Qmunana — bottom", SDL_WINDOWPOS_UNDEFINED_DISPLAY(1), 0,
                            qq::kWidth, qq::kHeight, SDL_WINDOW_SHOWN);
    if (bwin) {
      bren = SDL_CreateRenderer(bwin, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
      if (!bren) bren = SDL_CreateRenderer(bwin, -1, SDL_RENDERER_SOFTWARE);
      if (bren) {
        bottom = std::make_unique<qq::BottomScreen>();
        if (!bottom->init(bren, args.font, args.fontKr)) bottom.reset();
      }
    }
    std::fprintf(stderr, "[bottom] window=%s renderer=%s\n", bwin ? "yes" : "NO",
                 bren ? "yes" : "NO");
  };
  auto destroyBottom = [&]() {
    if (bottom) bottom.reset();
    if (bren) {
      SDL_DestroyRenderer(bren);
      bren = nullptr;
    }
    if (bwin) {
      SDL_DestroyWindow(bwin);
      bwin = nullptr;
    }
  };
  createBottom();
  top.setProgressVisible(!bottom && !args.no_progress);

  std::vector<qq::QqTrack> qqTracks;
  std::vector<std::string> qqAudio;
  qq::QqClient qqClient;
  bool useQq = false;
  if (args.qq || args.login) qqClient.init(dataDir);

  if (!headless && (args.login || (args.qq && !qqClient.haveLogin()))) {
    std::fprintf(stderr, "[login] starting QR login screen\n");
    qq::QqLogin login;
    login.start(dataDir);
    int loginSong = std::max(0, std::min(args.song, (int)songs.size() - 1));
    const std::string loginKey = "s" + std::to_string(loginSong);
    top.load(loginKey, songs[loginSong]);
    qq::PadWatch loginPad;
    loginPad.init();
    bool skip = false;
    Uint64 start = SDL_GetTicks64();
    while (!skip) {
      if (gQuit) break;
      SDL_Event e;
      while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) skip = true;
        if (e.type == SDL_KEYDOWN && (e.key.keysym.sym == SDLK_ESCAPE ||
                                      e.key.keysym.sym == SDLK_b || e.key.keysym.sym == SDLK_q))
          skip = true;
      }
      std::vector<qq::PadAction> acts;
      loginPad.poll(acts);
      for (auto a : acts)
        if (a == qq::PadAction::B || a == qq::PadAction::Quit) skip = true;
      top.showLogin(login.qrPath(), login.status());
      top.draw(loginKey, songs[loginSong], 0.0, false);
      SDL_RenderPresent(ren);
      int st = login.state();
      if (st == qq::QqLogin::kSuccess || st == qq::QqLogin::kError ||
          st == qq::QqLogin::kExpired)
        break;
      if (SDL_GetTicks64() - start > 150000) {
        top.notify("登录超时");
        break;
      }
      SDL_Delay(50);
    }
    int st = login.state();
    login.stop();
    top.hideLogin();
    if (st == qq::QqLogin::kSuccess) {
      top.notify("登录成功");
      std::fprintf(stderr, "[login] overlay closed, continuing\n");
    } else if (skip) {
      top.notify("已跳过登录");
      std::fprintf(stderr, "[login] skipped\n");
    } else {
      top.notify("登录未完成");
      std::fprintf(stderr, "[login] failed/expired\n");
    }
  }

  ResumeState resume = readResume(dataDir);
  bool useResume = resume.valid && !args.daily_start && !args.liked_start;
  int loadedKind = args.daily_start ? 2 : args.liked_start ? 1 : useResume ? resume.kind : 0;
  long long loadedPlaylist = loadedKind == 3 ? resume.playlist : 0;
  std::string loadedTitle = loadedKind == 2 ? "每日推荐"
                            : loadedKind == 1 ? "我喜欢"
                            : loadedKind == 3 ? (resume.title.empty() ? "收藏歌单" : resume.title)
                                              : "热歌榜";
  double loadedPos = useResume ? std::max(0.0, resume.pos) : 0.0;
  int loadedIndex = 0;
  int loadedLikedOffset = 0;
  bool loadedLikedPartial = false;
  bool resumeDeepPending = false;
  std::string resumeDeepMid;
  double resumeDeepPos = 0.0;

  if (args.qq) {
    qqClient.init(dataDir);
    if (qqClient.haveLogin()) qqClient.refreshSession();
    bool fetched = false;
    if (qqClient.haveLogin()) {
      if (loadedKind == 3 && loadedPlaylist > 0)
        fetched = qqClient.playlistTracks(loadedPlaylist, 0, 30, qqTracks);
      else if (loadedKind == 2)
        fetched = qqClient.daily(30, qqTracks);
      else if (loadedKind == 1)
        fetched = qqClient.liked(0, 30, qqTracks);
      else
        fetched = qqClient.topList(26, 12, qqTracks);
      if (!fetched && loadedKind != 0) {
        loadedKind = 0;
        loadedPlaylist = 0;
        loadedTitle = "热歌榜";
        loadedPos = 0.0;
        fetched = qqClient.topList(26, 12, qqTracks);
      }
    }
    if (fetched) {
      if (loadedKind == 1) {
        loadedLikedOffset = (int)qqTracks.size();
        loadedLikedPartial = qqTracks.empty();
      }
      if (!args.test_song.empty()) {
        qq::QqTrack test;
        if (qqClient.searchOne(args.test_song, test)) {
          qqClient.prepare(test);
          qqTracks.insert(qqTracks.begin(), test);
          std::fprintf(stderr, "[qq] test song at front: %s\n", test.title.c_str());
        }
      }
      int chosen = (args.song >= 0 && args.song < (int)qqTracks.size()) ? args.song : 0;
      bool resumeFound = false;
      if (useResume && !resume.mid.empty()) {
        for (int i = 0; i < (int)qqTracks.size(); ++i) {
          if (qqTracks[i].mid == resume.mid) {
            chosen = i;
            resumeFound = true;
            break;
          }
        }
      }
      if (useResume && !resumeFound) {
        loadedPos = 0.0;
        if (!resume.mid.empty() && (loadedKind == 1 || loadedKind == 3)) {
          resumeDeepPending = true;
          resumeDeepMid = resume.mid;
          resumeDeepPos = resume.pos;
        }
      }
      loadedIndex = chosen;
      args.song = chosen;
      qqClient.prepare(qqTracks[chosen]);
      songs.clear();
      qqAudio.assign(qqTracks.size(), "");
      for (size_t i = 0; i < qqTracks.size(); ++i) {
        const auto& t = qqTracks[i];
        qq::Song s;
        s.title = t.title;
        s.artist = t.artist;
        s.album = t.album;
        s.coverPath = t.coverPath.empty() ? args.assets + "/covers/cover-a.png" : t.coverPath;
        s.lrcPath = t.lyricPath.empty() ? args.assets + "/lyrics/night.lrc" : t.lyricPath;
      s.transPath = t.transPath;
        s.duration = t.interval > 0 ? (double)t.interval : 240.0;
        s.quality = "VIP 320K";
        songs.push_back(s);
      }
      qqAudio[chosen] = qqTracks[chosen].audioUrl;
      if (chosen + 1 < (int)qqTracks.size()) qqClient.prefetch(qqTracks[chosen + 1]);
      useQq = true;
      std::fprintf(stderr, "[qq] real playlist ready, first=%s index=%d resume=%d/%s audio=%s\n",
                   songs[chosen].title.c_str(), chosen, useResume ? 1 : 0, resume.mid.c_str(),
                   qqAudio[chosen].empty() ? "MISSING" : "yes");
    } else {
      std::fprintf(stderr, "[qq] no login or toplist; staying on mock songs\n");
    }
  }
  if (args.song < 0 || args.song >= (int)songs.size()) args.song = 0;

  if (!args.bottom_shot.empty()) {
    SDL_Window* bw = SDL_CreateWindow("bottom-shot", SDL_WINDOWPOS_CENTERED,
                                      SDL_WINDOWPOS_CENTERED, qq::kWidth, qq::kHeight,
                                      SDL_WINDOW_HIDDEN);
    SDL_Renderer* br = bw ? SDL_CreateRenderer(bw, -1, SDL_RENDERER_SOFTWARE) : nullptr;
    if (br) {
      qq::BottomScreen bs;
      if (bs.init(br, args.font, args.fontKr)) {
        double d = args.at;
        if (songs[args.song].duration > 0.1) d = std::min(d, songs[args.song].duration);
        bs.draw(songs[args.song], d, true, "顺序播放", 0, {}, 0, 76, 80, 0, 0.0, false, -1, -1,
                false, "未登录", false, songs, args.song);
        SDL_RenderPresent(br);
        bool ok = savePng(br, args.bottom_shot);
        SDL_DestroyRenderer(br);
        if (bw) SDL_DestroyWindow(bw);
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return ok ? 0 : 1;
      }
    }
    if (br) SDL_DestroyRenderer(br);
    if (bw) SDL_DestroyWindow(bw);
  }

  std::string audioUrl = args.url;
  if (useQq && args.song >= 0 && args.song < (int)qqAudio.size() && !qqAudio[args.song].empty())
    audioUrl = qqAudio[args.song];
  bool useAudio = false;
  qq::MpvAudioPlayer player;
  std::atomic<bool> ampReloaded{false};
  qq::AmpWatch ampWatch;
  bool ampWatching = false;
  if (!headless && (useQq || !audioUrl.empty())) {
    if (player.init()) {
      useAudio = true;
      ampWatching = ampWatch.start([&](const std::string& chip) {
        std::fprintf(stderr, "[amp] %s start failed -> ao-reload\n", chip.c_str());
        player.reloadAudio();
        ampReloaded = true;
      });
      if (ampWatching) std::fprintf(stderr, "[amp] watching aw88166 (kmsg)\n");
      if (!audioUrl.empty()) player.load(audioUrl, true);
      if (!audioUrl.empty() && loadedPos > 0.0) player.seek(loadedPos);
      std::fprintf(stderr, "[mpv] %s mode; audio is live\n",
                   useQq ? "QQ toplist" : "single-URL test");
    } else {
      std::fprintf(stderr, "[mpv] init failed, falling back to the mock clock\n");
    }
  }

  if (args.no_progress) top.setProgressVisible(false);
  if (!args.osd_demo.empty()) {
    size_t colon = args.osd_demo.find(':');
    std::string what = args.osd_demo.substr(0, colon);
    int pct = colon == std::string::npos ? 50 : std::atoi(args.osd_demo.c_str() + colon + 1);
    if (what == "brightness") {
      char b[64];
      std::snprintf(b, sizeof b, "亮度 %d%%", pct);
      top.notify(b, pct);
    } else {
      char b[64];
      std::snprintf(b, sizeof b, "音量 %d%%", pct);
      top.notify(b, pct);
    }
  }

  if (!args.toast_demo.empty()) top.notify(args.toast_demo);
  const std::string key0 = "s" + std::to_string(args.song);
  if (shot) {
    top.load(key0, songs[args.song]);
    if (args.queue_demo) top.showQueue(songs, args.song, args.song);
    if (!args.osd_demo.empty() || !args.toast_demo.empty())
      SDL_Delay(170);  // let the toast finish its fade-in
    top.draw(key0, songs[args.song], args.at, true);
    SDL_RenderPresent(ren);
    bool ok = savePng(ren, args.shot);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return ok ? 0 : 1;
  }

  qq::LidGuard lid;
  qq::LidWatch watch;
  bool keepPlaying = !args.no_keep_playing;
  bool lidPrev = false, hpPrev = false, lidNowState = false, renderPaused = false;
  Uint64 lastPoll = 0;
  if (!headless) {
    lid.configure(stateDir);
    lid.recover();
    watch.init();
    lidPrev = watch.lidClosed();
    lidNowState = args.force_lid_closed || lidPrev;
    hpPrev = watch.headphonesIn();
    lastPoll = SDL_GetTicks64();
    std::signal(SIGTERM, onQuit);
    std::signal(SIGINT, onQuit);
    std::signal(SIGCONT, onCont);
    std::fprintf(stderr, "[lid] keep playing: %s\n", keepPlaying ? "yes" : "no");
  }

  enum class PlayMode { Sequence = 0, RepeatOne, RepeatAll };
  PlayMode playMode = PlayMode::Sequence;
  auto modeName = [](PlayMode m) -> const char* {
    switch (m) {
      case PlayMode::RepeatOne: return "单曲循环";
      case PlayMode::RepeatAll: return "列表循环";
      default: return "顺序播放";
    }
  };
  top.setPlayMode(modeName(playMode));

  qq::OsdWatch osdWatch;
  if (!headless) osdWatch.init();
  Uint64 lastOsdPoll = 0;

  qq::PadWatch pad;
  if (!headless) {
    if (pad.init()) {
      std::fprintf(stderr, "[pad] %d gamepad device(s); START/X play, L/R skip, Y mode\n",
                   pad.deviceCount());
    } else {
      std::fprintf(stderr, "[pad] no gamepad (keyboard only)\n");
    }
  }
  qq::TouchWatch touch;
  if (!headless) {
    if (!touch.init()) std::fprintf(stderr, "[touch] no touchscreen\n");
  }
  bool scrubbing = false, touchMoved = false;
  bool listDragging = false;
  int listStartScroll = 0, listStartY = 0;

  int cur = args.song;
  std::string key = key0;
  int tab = 0;  // startup always opens Now Playing, regardless of the restored source
  std::string sourceName = useQq ? loadedTitle : "本地试听";
  int sourceKind = loadedKind;
  long long sourcePlaylistId = loadedPlaylist;
  std::string sourceTitle = sourceName;
  int likedOffset = loadedKind == 1 ? loadedLikedOffset : 0;
  bool likedExhausted = loadedKind == 1 && loadedLikedPartial;
  int playlistOffset = loadedKind == 3 ? (int)qqTracks.size() : 0;
  bool playlistExhausted = loadedKind == 3 && qqTracks.empty();
  bool moreLoading = false, moreRequested = false;
  int moreKind = 0;
  std::shared_ptr<SourcePager> sourcePager;
  top.setSource(sourceName);
  std::vector<qq::QqPlaylist> playlists;
  std::vector<qq::BottomScreen::PlaylistView> playlistViews;
  int playlistScroll = 0;
  bool playlistDragging = false;
  int playlistStartY = 0, playlistStartScroll = 0;
  bool qqLoggedIn = qqClient.haveLogin();
  qq::QqProfile qqProfile;
  std::string accountName = "QQ 用户";
  bool logoutConfirm = false;
  if (qqLoggedIn && qqClient.profile(qqProfile)) {
    if (!qqProfile.nick.empty()) accountName = qqProfile.nick;
    if (bottom) bottom->setAvatar(qqProfile.avatarPath);
  }
  int brightnessPct = readBrightnessPct();
  int volumePct = readSystemVolume();
  int sleepMinutes = 0;
  double lyricOffset = 0.0;
  Uint64 sleepUntil = 0;
  int settingsDrag = 0;  // 1 brightness, 2 volume
  top.setLyricOffset(0.0);
  top.load(key, songs[cur]);
  double pos = loadedPos;
  bool playing = false;  // restore the list/position, but never auto-play on launch
  bool running = true;
  bool audioEnded = false;
  bool queueOpen = false;
  int queueCursor = cur;
  int queueMenuRow = -1;
  int queuePressRow = -1;
  Uint64 queuePressAt = 0;
  bool queueLongPress = false;
  bool queueDragMode = false;
  int queueDragRow = -1;
  int queueDragLastY = 0;
  bool queueDragMoved = false;
  Uint64 lastBottomDraw = 0;
  Uint64 lastBottomKeep = 0;
  bool bottomForce = false;
  int lastBottomCur = -1;
  bool lastBottomPlaying = false;
  std::string lastBottomMode;
  auto appendTracks = [&](const std::vector<qq::QqTrack>& more) {
    for (const auto& t : more) {
      qqTracks.push_back(t);
      qqAudio.emplace_back();
      qq::Song s;
      s.title = t.title;
      s.artist = t.artist;
      s.album = t.album;
      s.coverPath = t.coverPath.empty() ? args.assets + "/covers/cover-a.png" : t.coverPath;
      s.lrcPath = t.lyricPath.empty() ? args.assets + "/lyrics/night.lrc" : t.lyricPath;
      s.transPath = t.transPath;
      s.duration = t.interval > 0 ? (double)t.interval : 240.0;
      s.quality = "VIP 320K";
      songs.push_back(s);
    }
  };

  auto stopPager = [&]() {
    if (sourcePager) {
      sourcePager->stop = true;
      sourcePager.reset();
    }
    moreLoading = false;
  };

  auto startPager = [&](int kind, long long pid, int offset) {
    stopPager();
    if (!useQq || (kind != 1 && kind != 3) || offset <= 0) return;
    auto p = std::make_shared<SourcePager>();
    p->kind = kind;
    p->playlist = pid;
    sourcePager = p;
    moreLoading = true;
    moreRequested = false;
    p->th = std::thread([p, kind, pid, offset, dataDir]() {
      try {
        qq::QqClient client;
        client.init(dataDir);
        int off = offset;
        int failures = 0;
        while (!p->stop) {
          std::vector<qq::QqTrack> page;
          bool ok = kind == 1 ? client.liked(off, 30, page)
                              : client.playlistTracks(pid, off, 30, page);
          if (!ok) {
            if (p->stop) break;
            if (++failures <= 5) {
              std::fprintf(stderr, "[qq] pager retry off=%d (%d)\n", off, failures);
              std::this_thread::sleep_for(std::chrono::milliseconds(400 * failures));
              continue;
            }
            if (page.empty()) {
              p->exhausted = true;
              std::fprintf(stderr, "[qq] pager end off=%d\n", off);
            } else {
              p->error = true;
              std::fprintf(stderr, "[qq] pager failed off=%d\n", off);
            }
            break;
          }
          failures = 0;
          if (page.empty()) {
            p->exhausted = true;
            break;
          }
          {
            std::lock_guard<std::mutex> lock(p->mu);
            p->page.insert(p->page.end(), page.begin(), page.end());
          }
          off += (int)page.size();
          std::this_thread::sleep_for(std::chrono::milliseconds(150));
        }
      } catch (...) {
        p->error = true;
      }
      p->done = true;
    });
    p->th.detach();
    std::fprintf(stderr, "[qq] full pager start kind=%d offset=%d\n", kind, offset);
  };

  if (useQq && (sourceKind == 1 || sourceKind == 3) && qqTracks.size() >= 30)
    startPager(sourceKind, sourcePlaylistId, (int)qqTracks.size());

  int pending = -1;
  auto fetchMore = [&]() {
    if (!moreRequested) return;
    moreRequested = false;
    qqClient.waitPrefetch();
    std::vector<qq::QqTrack> more;
    bool ok = false;
    if (moreKind == 1)
      ok = qqClient.liked(likedOffset, 30, more);
    else if (moreKind == 2)
      ok = qqClient.playlistTracks(sourcePlaylistId, playlistOffset, 30, more);
    if (!ok || more.empty()) {
      if (moreKind == 1) likedExhausted = true;
      else if (moreKind == 2) playlistExhausted = true;
    } else {
      appendTracks(more);
      if (moreKind == 1) {
        likedOffset += (int)more.size();
      } else {
        playlistOffset += (int)more.size();
      }
      std::fprintf(stderr, "[qq] more page kind=%d -> %zu total\n", moreKind, songs.size());
    }
    moreLoading = false;
    bottomForce = true;
    lastBottomDraw = 0;
  };

  auto requestMore = [&]() {
    if (!useQq || moreLoading || moreRequested || sourcePager) return;
    if (sourceKind == 1 && !likedExhausted)
      moreKind = 1;
    else if (sourceKind == 3 && !playlistExhausted && sourcePlaylistId > 0)
      moreKind = 2;
    else
      return;
    moreLoading = true;
    moreRequested = true;
    bottomForce = true;
    lastBottomDraw = 0;
  };

  auto saveResume = [&]() {
    if (!useQq || songs.empty() || cur < 0 || cur >= (int)qqTracks.size()) return;
    std::string title = sourceTitle;
    for (char& ch : title)
      if (ch == '\n' || ch == '\r' || ch == '=') ch = ' ';
    std::ofstream f(dataDir + "/resume.txt", std::ios::trunc);
    if (!f) return;
    f << "valid=1\nkind=" << sourceKind << "\nplaylist=" << sourcePlaylistId << "\ntitle=" << title
      << "\nmid=" << qqTracks[cur].mid << "\npos=" << pos << "\n";
  };
  auto curDur = [&]() {
    return (useAudio && player.duration() > 0.5) ? player.duration() : songs[cur].duration;
  };
  auto seekTo = [&](double t) {
    double d = curDur();
    t = std::max(0.0, std::min(d, t));
    if (useAudio) {
      player.seek(t);
      pos = player.position();
      audioEnded = false;
    } else {
      pos = t;
    }
  };
  Uint64 switchAt = SDL_GetTicks64();
  Uint64 enrichAt = 0;
  bool firstFrameLogged = false;
  Uint64 last = SDL_GetTicks64();
  bool simLid = false, simLidPrev = false;
  Uint64 beatAt = 0;

  auto keepQueueVisible = [&](int idx) {
    if (!bottom) return;
    int rows = 11;
    int maxStart = std::max(0, (int)songs.size() - rows);
    int first = std::max(0, std::min(bottom->queueScroll(), maxStart));
    if (idx < first) first = idx;
    else if (idx >= first + rows) first = idx - rows + 1;
    first = std::max(0, std::min(first, maxStart));
    bottom->setQueueScroll(first);
  };
  auto switchTo = [&](int idx, bool startPaused = false) {
    if (useQq) {
      if (idx < 0 || idx >= (int)songs.size()) return;
      qqClient.waitPrefetch();
      cur = idx;
      queueCursor = idx;
      keepQueueVisible(idx);
      key = "s" + std::to_string(idx);
      pos = 0.0;
      playing = !startPaused;
      audioEnded = false;
      if (qqAudio[idx].empty() && qqClient.prepare(qqTracks[idx]))
        qqAudio[idx] = qqTracks[idx].audioUrl;
      const qq::QqTrack& nt = qqTracks[idx];
      songs[idx].album = nt.album;
      songs[idx].artist = nt.artist;
      songs[idx].coverPath = nt.coverPath.empty() ? args.assets + "/covers/cover-a.png" : nt.coverPath;
      songs[idx].lrcPath = nt.lyricPath.empty() ? args.assets + "/lyrics/night.lrc" : nt.lyricPath;
      songs[idx].transPath = nt.transPath;
      songs[idx].duration = nt.interval > 0 ? (double)nt.interval : songs[idx].duration;
      if (player.valid() && !qqAudio[idx].empty()) player.load(qqAudio[idx], startPaused);
      top.beginTransition();
      // force: the song object may have been built before its metadata/vkey was prepared.
      top.load(key, songs[idx], true);
      if (!qqTracks.empty()) qqClient.prefetch(qqTracks[(idx + 1) % qqTracks.size()]);
      std::fprintf(stderr, "[qq] switch -> %s (audio %s)\n", songs[idx].title.c_str(),
                   qqAudio[idx].empty() ? "missing" : "yes");
      return;
    }
    if (useAudio) {
      top.notify("测试模式：单曲");
      std::fprintf(stderr, "[mpv] switch ignored (single URL)\n");
      return;
    }
    switchAt = SDL_GetTicks64();
    firstFrameLogged = false;
    cur = idx;
    queueCursor = idx;
    keepQueueVisible(idx);
    key = "s" + std::to_string(idx);
    pos = 0.0;
    playing = true;
    if (top.has(key)) {
      pending = -1;
      std::fprintf(stderr, "[top] switch -> %s (cached)\n", songs[cur].title.c_str());
    } else {
      pending = idx;
      enrichAt = switchAt + (args.slow ? 1200 : 0);
      std::fprintf(stderr, "[top] switch -> %s (cold, media in %dms)\n",
                   songs[cur].title.c_str(), args.slow ? 1200 : 0);
    }
  };

  auto applyTracks = [&](std::vector<qq::QqTrack> tracks, const std::string& name, int kind,
                         long long pid) -> bool {
    if (tracks.empty()) return false;
    qqClient.prepare(tracks[0]);
    qqTracks = tracks;
    qqAudio.assign(tracks.size(), "");
    songs.clear();
    for (const auto& t : tracks) {
      qq::Song s;
      s.title = t.title;
      s.artist = t.artist;
      s.album = t.album;
      s.coverPath = t.coverPath.empty() ? args.assets + "/covers/cover-a.png" : t.coverPath;
      s.lrcPath = t.lyricPath.empty() ? args.assets + "/lyrics/night.lrc" : t.lyricPath;
      s.transPath = t.transPath;
      s.duration = t.interval > 0 ? (double)t.interval : 240.0;
      s.quality = "VIP 320K";
      songs.push_back(s);
    }
    qqAudio[0] = tracks[0].audioUrl;
    if (qqTracks.size() > 1) qqClient.prefetch(qqTracks[1]);
    sourceName = name;
    sourceKind = kind;
    sourcePlaylistId = pid;
    sourceTitle = name;
    moreLoading = false;
    moreRequested = false;
    if (kind == 1) {
      likedOffset = (int)tracks.size();
      likedExhausted = tracks.empty();
      playlistOffset = 0;
      playlistExhausted = true;
    } else if (kind == 3) {
      playlistOffset = (int)tracks.size();
      playlistExhausted = tracks.empty();
      likedOffset = 0;
      likedExhausted = true;
    } else {
      likedOffset = 0;
      likedExhausted = true;
      playlistOffset = 0;
      playlistExhausted = true;
    }
    top.beginTransition();
    top.clearMedia();
    top.setSource(sourceName);
    cur = 0;
    queueCursor = 0;
    if (bottom) bottom->setQueueScroll(0);
    key = "s0";
    pos = 0.0;
    playing = true;
    audioEnded = false;
    top.load(key, songs[0]);
    if (player.valid() && !qqAudio[0].empty()) player.load(qqAudio[0]);
    top.notify(sourceName);
    resumeDeepPending = false;
    resumeDeepMid.clear();
    if (kind == 1 || kind == 3) startPager(kind, pid, (int)qqTracks.size());
    std::fprintf(stderr, "[qq] source -> %s (%zu tracks)\n", sourceName.c_str(), songs.size());
    return true;
  };

  auto reloadSource = [&](int kind) -> bool {
    if (!useQq) return false;
    qqClient.waitPrefetch();
    std::vector<qq::QqTrack> tracks;
    bool ok = kind == 2 ? qqClient.daily(30, tracks)
              : kind == 1 ? qqClient.liked(0, 30, tracks)
                          : qqClient.topList(26, 12, tracks);
    if (!ok || tracks.empty()) {
      const char* what = kind == 2 ? "每日推荐" : kind == 1 ? "我喜欢" : "热歌榜";
      top.notify(std::string(what) + "加载失败");
      std::fprintf(stderr, "[qq] source switch failed (%s)\n", what);
      return false;
    }
    return applyTracks(tracks, kind == 2 ? "每日推荐" : kind == 1 ? "我喜欢" : "热歌榜", kind, 0);
  };

  auto logoutQQ = [&]() {
    const char* files[] = {"/qq-cookies.txt", "/qq-login.json", "/qq-cookies.good",
                           "/qq-login.good.json"};
    for (const char* f : files) remove((dataDir + f).c_str());
    qqClient.init(dataDir);
    qqClient.invalidatePlaylists();
    qqLoggedIn = false;
    accountName = "未登录";
    logoutConfirm = false;
    if (bottom) bottom->clearAvatar();
    top.notify("已退出登录");
    std::fprintf(stderr, "[qq] logged out (session files removed)\n");
  };

  auto runLogin = [&]() -> bool {
    std::fprintf(stderr, "[qq] starting in-app QR login\n");
    qq::QqLogin login;
    login.start(dataDir);
    qq::PadWatch loginPad;
    loginPad.init();
    bool skip = false;
    Uint64 start = SDL_GetTicks64();
    while (!skip) {
      if (gQuit) break;
      SDL_Event e;
      while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) skip = true;
        if (e.type == SDL_KEYDOWN && (e.key.keysym.sym == SDLK_ESCAPE ||
                                      e.key.keysym.sym == SDLK_b || e.key.keysym.sym == SDLK_q))
          skip = true;
      }
      std::vector<qq::PadAction> acts;
      loginPad.poll(acts);
      for (auto a : acts)
        if (a == qq::PadAction::B || a == qq::PadAction::Quit) skip = true;
      top.showLogin(login.qrPath(), login.status());
      top.draw(key, songs[cur], pos, false);
      SDL_RenderPresent(ren);
      int st = login.state();
      if (st == qq::QqLogin::kSuccess || st == qq::QqLogin::kError ||
          st == qq::QqLogin::kExpired)
        break;
      if (SDL_GetTicks64() - start > 150000) {
        top.notify("登录超时");
        break;
      }
      SDL_Delay(50);
    }
    int st = login.state();
    login.stop();
    top.hideLogin();
    if (st == qq::QqLogin::kSuccess) {
      qqClient.init(dataDir);
      qqClient.refreshSession();
      qqClient.invalidatePlaylists();
      qqLoggedIn = qqClient.haveLogin();
      if (qqLoggedIn && qqClient.profile(qqProfile)) {
        if (!qqProfile.nick.empty()) accountName = qqProfile.nick;
        if (bottom) bottom->setAvatar(qqProfile.avatarPath);
      }
      useQq = true;
      top.notify("登录成功");
      if (reloadSource(0)) tab = 0;
      std::fprintf(stderr, "[qq] in-app login success\n");
      return true;
    }
    top.notify(skip ? "已取消登录" : "登录未完成");
    return false;
  };

  auto loadPlaylists = [&]() -> bool {
    if (!useQq) return false;
    std::vector<qq::QqPlaylist> pls;
    if (!qqClient.playlists(pls) || pls.empty()) {
      top.notify("歌单加载失败");
      return false;
    }
    playlists = pls;
    playlistViews.clear();
    for (const auto& pl : playlists)
      playlistViews.push_back({pl.title, "QQ 音乐歌单"});
    playlistScroll = 0;
    return true;
  };

  auto clampQueueScroll = [&]() {
    if (!bottom) return;
    int maxStart = std::max(0, (int)songs.size() - 11);
    bottom->setQueueScroll(std::max(0, std::min(bottom->queueScroll(), maxStart)));
  };

  auto moveQueueRow = [&](int from, int to) {
    if (from < 0 || from >= (int)songs.size() || to < 0 || to >= (int)songs.size() ||
        from == to)
      return;
    qqClient.waitPrefetch();
    auto moveOne = [&](auto& v) {
      if (from < (int)v.size() && to < (int)v.size()) {
        auto item = std::move(v[from]);
        v.erase(v.begin() + from);
        v.insert(v.begin() + to, std::move(item));
      }
    };
    int oldCur = cur;
    moveOne(songs);
    moveOne(qqTracks);
    moveOne(qqAudio);
    if (oldCur == from)
      cur = to;
    else if (from < oldCur && to >= oldCur)
      --cur;
    else if (from > oldCur && to <= oldCur)
      ++cur;
    if (queueCursor == from)
      queueCursor = to;
    else if (from < queueCursor && to >= queueCursor)
      --queueCursor;
    else if (from > queueCursor && to <= queueCursor)
      ++queueCursor;
    clampQueueScroll();
    if (queueOpen) top.showQueue(songs, cur, queueCursor);
  };

  auto eraseQueueRow = [&](int idx) {
    if (idx < 0 || idx >= (int)songs.size()) return;
    qqClient.waitPrefetch();
    bool wasCur = idx == cur;
    songs.erase(songs.begin() + idx);
    if (idx < (int)qqTracks.size()) qqTracks.erase(qqTracks.begin() + idx);
    if (idx < (int)qqAudio.size()) qqAudio.erase(qqAudio.begin() + idx);
    if (idx < cur) --cur;
    if (idx < queueCursor) --queueCursor;
    if (queueCursor >= (int)songs.size())
      queueCursor = std::max(0, (int)songs.size() - 1);
    if (wasCur) {
      if (songs.empty()) {
        running = false;
        return;
      }
      int next = std::min(idx, (int)songs.size() - 1);
      switchTo(next);
    }
    clampQueueScroll();
    if (queueOpen && !songs.empty()) top.showQueue(songs, cur, queueCursor);
  };

  Uint64 demoStart = SDL_GetTicks64();
  bool demoSwitched = false, demoCold = false, demoFilled = false;
  Uint64 autoNextAt = demoStart + 6000;
  Uint64 statStart = demoStart;
  int statFrames = 0;
  double statRenderMs = 0;

  while (running) {
    if (sleepUntil && SDL_GetTicks64() >= sleepUntil) {
      sleepUntil = 0;
      sleepMinutes = 0;
      if (useAudio) player.setPaused(true);
      playing = false;
      top.notify("睡眠定时已到，已暂停");
      std::fprintf(stderr, "[sleep] timer expired, paused\n");
      bottomForce = true;
      lastBottomDraw = 0;
    }
    if (sourcePager) {
      std::vector<qq::QqTrack> batch;
      {
        std::lock_guard<std::mutex> lock(sourcePager->mu);
        batch.swap(sourcePager->page);
      }
      if (!batch.empty()) {
        appendTracks(batch);
        if (sourcePager->kind == 1)
          likedOffset += (int)batch.size();
        else if (sourcePager->kind == 3)
          playlistOffset += (int)batch.size();
        bottomForce = true;
        lastBottomDraw = 0;
        if (resumeDeepPending) {
          for (int i = 0; i < (int)qqTracks.size(); ++i) {
            if (qqTracks[i].mid == resumeDeepMid) {
              resumeDeepPending = false;
              switchTo(i, true);
              pos = resumeDeepPos;
              if (useAudio) player.seek(pos);
              top.notify("已恢复上次歌曲");
              std::fprintf(stderr, "[qq] deep resume found at %d\n", i);
              break;
            }
          }
        }
      }
      if (sourcePager->done) {
        if (sourcePager->exhausted) {
          if (sourcePager->kind == 1)
            likedExhausted = true;
          else if (sourcePager->kind == 3)
            playlistExhausted = true;
        }
        std::fprintf(stderr, "[qq] full pager done kind=%d total=%zu\n", sourcePager->kind,
                     songs.size());
        sourcePager->stop = true;
        sourcePager.reset();
        moreLoading = false;
        moreRequested = false;
        bottomForce = true;
        lastBottomDraw = 0;
      }
    }
    if (moreRequested) fetchMore();
    if (!songs.empty() && (cur >= (int)songs.size() - 3 ||
                           (bottom && bottom->queueScroll() + 11 >= (int)songs.size() - 2))) {
      requestMore();
    }
    if (ampReloaded.exchange(false)) {
      top.notify("音频输出重启");
      std::fprintf(stderr, "[amp] output reloaded\n");
    }
    static Uint64 lastResumeSave = 0;
    if (useQq && SDL_GetTicks64() - lastResumeSave >= 5000) {
      lastResumeSave = SDL_GetTicks64();
      saveResume();
    }
    if (useAudio) {
      player.poll();
      pos = player.position();
      playing = !player.paused() && !player.eof();
      if (player.eof() && !audioEnded) {
        audioEnded = true;
        if (playMode == PlayMode::RepeatOne) {
          player.seek(0.0);
          audioEnded = false;
          std::fprintf(stderr, "[mpv] eof -> repeat one\n");
        } else if (useQq && cur + 1 < (int)songs.size()) {
          std::fprintf(stderr, "[mpv] eof -> next\n");
          switchTo(cur + 1);
        } else if (useQq && playMode == PlayMode::RepeatAll) {
          std::fprintf(stderr, "[mpv] eof -> wrap\n");
          switchTo(0);
        } else {
          playing = false;
          top.notify("播放结束");
          std::fprintf(stderr, "[mpv] eof\n");
        }
      }
    }
    if (gQuit) running = false;
    if (gCont) {
      gCont = 0;
      if (playing) {
        if (useAudio) player.setPaused(true);
        playing = false;
        std::fprintf(stderr, "[lid] SIGCONT: paused\n");
      }
    }
    if (!headless) touch.poll();
    std::vector<qq::PadAction> acts;
    if (!headless) pad.poll(acts);
    for (qq::PadAction a : acts) {
      if (queueOpen) {
        switch (a) {
          case qq::PadAction::Up:
          case qq::PadAction::L1:
            queueCursor = std::max(0, queueCursor - 1);
            std::fprintf(stderr, "[ui] queue cursor %d\n", queueCursor);
            break;
          case qq::PadAction::Down:
          case qq::PadAction::R1:
            queueCursor = std::min((int)songs.size() - 1, queueCursor + 1);
            std::fprintf(stderr, "[ui] queue cursor %d\n", queueCursor);
            break;
          case qq::PadAction::A: {
            int idx = queueCursor;
            queueOpen = false;
            top.hideQueue();
            std::fprintf(stderr, "[ui] queue select %d\n", idx);
            switchTo(idx);
            break;
          }
          case qq::PadAction::B:
          case qq::PadAction::Select:
            queueOpen = false;
            top.hideQueue();
            std::fprintf(stderr, "[ui] queue close\n");
            break;
          default:
            break;
        }
        continue;
      }
      if (a == qq::PadAction::Select) {
        queueOpen = true;
        queueCursor = cur;
        top.showQueue(songs, cur, queueCursor);
        std::fprintf(stderr, "[ui] queue open at %d\n", cur);
        continue;
      }
      switch (a) {
        case qq::PadAction::Start:
        case qq::PadAction::X:
          if (useAudio) {
            player.togglePause();
            playing = !player.paused();
            top.notify(playing ? "播放" : "已暂停");
            std::fprintf(stderr, "[pad] %s: mpv %s\n",
                         a == qq::PadAction::Start ? "START" : "X", playing ? "play" : "pause");
          } else {
            playing = !playing;
            top.notify(playing ? "播放" : "已暂停");
            std::fprintf(stderr, "[pad] %s: %s\n", a == qq::PadAction::Start ? "START" : "X",
                         playing ? "play" : "pause");
          }
          break;
        case qq::PadAction::L1:
          if (useAudio && !useQq) {
            top.notify("测试模式：单曲");
          } else {
            switchTo((cur + (int)songs.size() - 1) % (int)songs.size());
            std::fprintf(stderr, "[pad] L1: previous\n");
          }
          break;
        case qq::PadAction::R1:
          if (useAudio && !useQq) {
            top.notify("测试模式：单曲");
          } else {
            switchTo((cur + 1) % (int)songs.size());
            std::fprintf(stderr, "[pad] R1: next\n");
          }
          break;
        case qq::PadAction::L2:
          if (useAudio) {
            player.seek(std::max(0.0, pos - 10.0));
            pos = player.position();
            audioEnded = false;
          } else {
            pos = std::max(0.0, pos - 10.0);
          }
          std::fprintf(stderr, "[pad] L2: seek -10 -> %.0fs\n", pos);
          break;
        case qq::PadAction::R2:
          if (useAudio) {
            player.seek(std::min(curDur(), pos + 10.0));
            pos = player.position();
            audioEnded = false;
          } else {
            pos = std::min(curDur(), pos + 10.0);
          }
          std::fprintf(stderr, "[pad] R2: seek +10 -> %.0fs\n", pos);
          break;
        case qq::PadAction::Y:
          playMode = (PlayMode)(((int)playMode + 1) % 3);
          top.setPlayMode(modeName(playMode));
          top.notify(std::string("循环模式：") + modeName(playMode));
          std::fprintf(stderr, "[pad] Y: mode = %s\n", modeName(playMode));
          break;
        case qq::PadAction::B:
        case qq::PadAction::Quit:
          std::fprintf(stderr, "[pad] %s: quit\n", a == qq::PadAction::B ? "B" : "MODE");
          running = false;
          break;
        default:
          break;
      }
    }
    if (!headless) {
      const int tx = touch.x(), ty = touch.y();
      if (touch.down() && (std::abs(tx - touch.startX()) > 12 ||
                           std::abs(ty - touch.startY()) > 12))
        touchMoved = true;
      if (touch.pressed()) {
        touchMoved = false;
        listDragging = false;
        playlistDragging = false;
        queuePressRow = -1;
        queueLongPress = false;
        if (queueMenuRow >= 0) {
          // action sheet owns the touch
        } else if (logoutConfirm) {
          // modal owns the touch
        } else if (tab == 4 && tx >= 200 && tx <= 940 && ty >= 132 && ty <= 168) {
          settingsDrag = 1;
          brightnessPct = std::max(1, std::min(100, (tx - 260) * 100 / 640));
          setBrightnessPct(brightnessPct);
          bottomForce = true;
          lastBottomDraw = 0;
        } else if (tab == 4 && tx >= 200 && tx <= 940 && ty >= 242 && ty <= 278) {
          settingsDrag = 2;
          volumePct = std::max(0, std::min(100, (tx - 260) * 100 / 640));
          setSystemVolume(volumePct);
          bottomForce = true;
          lastBottomDraw = 0;
        } else if (tab == 3 && tx >= 100 && tx <= 960 && ty >= 150 && ty <= 700) {
          playlistDragging = true;
          playlistStartY = ty;
          playlistStartScroll = playlistScroll;
        } else if ((tab <= 2 || tab == 5) && tx >= 610 && tx <= 966 && ty >= 140 && ty <= 736 && bottom) {
          listDragging = true;
          listStartScroll = bottom->queueScroll();
          listStartY = ty;
          int row = (ty - 148) / 52;
          int idx = listStartScroll + row;
          if (row >= 0 && row < 11 && idx >= 0 && idx < (int)songs.size()) {
            queuePressRow = idx;
            queuePressAt = SDL_GetTicks64();
          }
        } else if ((tab <= 2 || tab == 5) && ty >= 110 && ty <= 178 && tx >= 76 && tx <= 570) {
          scrubbing = true;
          double frac = std::max(0.0, std::min(1.0, (tx - 76) / 484.0));
          seekTo(frac * curDur());
          std::fprintf(stderr, "[touch] seek %.1f%% (%.0fs)\n", frac * 100, pos);
        }
      }
      if (touch.down() && queueMenuRow < 0 && listDragging && bottom && !touchMoved &&
          !queueLongPress && queuePressRow >= 0 &&
          SDL_GetTicks64() - queuePressAt >= 550) {
        queueDragMode = true;
        queueDragRow = queuePressRow;
        queueDragLastY = ty;
        queueDragMoved = false;
        queueLongPress = true;
        listDragging = false;
        bottomForce = true;
        lastBottomDraw = 0;
      }
      if (touch.down() && queueDragMode && queueDragRow >= 0) {
        int steps = (ty - queueDragLastY) / 52;
        if (steps != 0) {
          int target = std::max(0, std::min((int)songs.size() - 1, queueDragRow + steps));
          if (target != queueDragRow) {
            moveQueueRow(queueDragRow, target);
            queueDragRow = target;
            queueDragMoved = true;
            bottomForce = true;
            lastBottomDraw = 0;
          }
          queueDragLastY += steps * 52;
        }
      }
      if (touch.down() && listDragging && bottom) {
        int maxStart = std::max(0, (int)songs.size() - 11);
        int delta = (listStartY - ty) / 52;
        int first = std::max(0, std::min(listStartScroll + delta, maxStart));
        if (first != bottom->queueScroll()) {
          bottom->setQueueScroll(first);
          bottomForce = true;
          lastBottomDraw = 0;
        }
      }
      if (touch.down() && settingsDrag) {
        if (settingsDrag == 1) {
          brightnessPct = std::max(1, std::min(100, (tx - 260) * 100 / 640));
          setBrightnessPct(brightnessPct);
        } else {
          volumePct = std::max(0, std::min(100, (tx - 260) * 100 / 640));
          setSystemVolume(volumePct);
        }
        bottomForce = true;
        lastBottomDraw = 0;
      }
      if (touch.down() && playlistDragging) {
        int maxStart = std::max(0, (int)playlistViews.size() - 8);
        int delta = (playlistStartY - ty) / 62;
        int ns = std::max(0, std::min(playlistStartScroll + delta, maxStart));
        if (ns != playlistScroll) {
          playlistScroll = ns;
          bottomForce = true;
          lastBottomDraw = 0;
        }
      }
      if (touch.down() && scrubbing) {
        double frac = std::max(0.0, std::min(1.0, (tx - 76) / 484.0));
        seekTo(frac * curDur());
      }
      if (touch.released()) {
        if (queueDragMode) {
          queueDragMode = false;
          if (!queueDragMoved && queueDragRow >= 0) queueMenuRow = queueDragRow;
          queueDragRow = -1;
          queueLongPress = false;
          bottomForce = true;
          lastBottomDraw = 0;
          touch.clearEdges();
          goto touch_done;
        }
        if (queueMenuRow >= 0) {
          int action = -1;
          int mx = 648, my = 250, mw = 320;
          if (tx >= mx + 20 && tx <= mx + mw - 20 && ty >= my + 78 && ty <= my + 78 + 5 * 45 - 7) {
            action = (ty - (my + 78)) / 45;
            if (action < 0 || action > 4) action = -1;
          }
          int row = queueMenuRow;
          queueMenuRow = -1;
          queueLongPress = false;
          if (action == 0) {
            if (row == cur) {
              top.notify("当前歌曲正在播放");
            } else {
              int to = row < cur ? cur : cur + 1;
              moveQueueRow(row, to);
              top.notify("已设为下一首播放");
            }
          } else if (action == 1) {
            moveQueueRow(row, row - 1);
            top.notify("已上移");
          } else if (action == 2) {
            moveQueueRow(row, row + 1);
            top.notify("已下移");
          } else if (action == 3) {
            eraseQueueRow(row);
            top.notify("已从队列删除");
          }
          bottomForce = true;
          lastBottomDraw = 0;
          touch.clearEdges();
          goto touch_done;
        }
        if (settingsDrag) {
          settingsDrag = 0;
          touch.clearEdges();
          goto touch_done;
        }
        int hitTab = -1;
        // The visual rail is only 56 px wide.  Use a 76 px invisible target and
        // contiguous 80 px vertical slots so near-misses still register.
        if (tx < 76) {
          if (ty >= 56 && ty < 136) hitTab = 0;
          else if (ty >= 136 && ty < 216) hitTab = 1;
          else if (ty >= 216 && ty < 296) hitTab = 2;
          else if (ty >= 296 && ty < 376) hitTab = 3;
          else if (ty >= 376 && ty < 456) hitTab = 5;
          else if (ty >= 660 && ty < 744) hitTab = 4;
        }
        if (tab == 4 && logoutConfirm) {
          if (tx >= 348 && tx <= 498 && ty >= 366 && ty <= 410) {
            logoutConfirm = false;
          } else if (tx >= 526 && tx <= 676 && ty >= 366 && ty <= 410) {
            logoutQQ();
          }
          bottomForce = true;
          lastBottomDraw = 0;
          touch.clearEdges();
          goto touch_done;
        } else if (tab == 4 && ty >= 622 && ty <= 670 && tx >= 76 && tx <= 976) {
          static const int opts[] = {0, 15, 30, 60, 90, 120};
          int idx = (tx - 76) / 151;
          idx = std::max(0, std::min(5, idx));
          sleepMinutes = opts[idx];
          sleepUntil = sleepMinutes > 0 ? SDL_GetTicks64() + (Uint64)sleepMinutes * 60000 : 0;
          top.notify(sleepMinutes > 0 ? "睡眠定时 " + std::to_string(sleepMinutes) + " 分钟"
                                      : "睡眠定时已关闭");
          bottomForce = true;
          lastBottomDraw = 0;
        } else if (tab == 4 && tx >= 596 && tx <= 776 && ty >= 356 && ty <= 400) {
          logoutQQ();
          runLogin();
          bottomForce = true;
          lastBottomDraw = 0;
        } else if (tab == 4 && tx >= 796 && tx <= 976 && ty >= 356 && ty <= 400) {
          if (qqLoggedIn)
            logoutConfirm = true;
          else
            top.notify("当前未登录");
          bottomForce = true;
          lastBottomDraw = 0;
        } else if (hitTab >= 0) {
          if (hitTab == 1) {
            if (reloadSource(2)) tab = 1;
          } else if (hitTab == 2) {
            if (reloadSource(1)) tab = 2;
          } else if (hitTab == 5) {
            if (reloadSource(0)) tab = 5;
          } else {
            tab = hitTab;
            if (tab == 3) loadPlaylists();
          }
          bottomForce = true;
          lastBottomDraw = 0;
          std::fprintf(stderr, "[touch] tab %d\n", tab);
        } else if (tab == 3 && playlistDragging) {
          if (!touchMoved) {
            int row = (ty - 160) / 62 + playlistScroll;
            if (row >= 0 && row < (int)playlists.size() && row < playlistScroll + 8) {
              std::fprintf(stderr, "[touch] user playlist %d: %s\n", row,
                           playlists[row].title.c_str());
              qqClient.waitPrefetch();
              std::vector<qq::QqTrack> tracks;
              if (qqClient.playlistTracks(playlists[row].id, 0, 30, tracks)) {
                if (applyTracks(tracks, playlists[row].title, 3, playlists[row].id)) {
                  tab = 0;
                  playlistScroll = 0;
                }
              }
            }
          }
          playlistDragging = false;
          bottomForce = true;
          lastBottomDraw = 0;
        } else if ((tab <= 2 || tab == 5) && listDragging) {
          if (!touchMoved && bottom) {
            int start = bottom->queueScroll();
            int row = (ty - 148) / 52;
            int idx = start + row;
            if (row >= 0 && row < 11 && idx >= 0 && idx < (int)songs.size()) {
              std::fprintf(stderr, "[touch] playlist %d\n", idx);
              switchTo(idx);
            }
          }
          listDragging = false;
        } else if ((tab <= 2 || tab == 5) && !touchMoved && ty >= 450 && ty <= 486) {
          bool changed = false;
          if (tx >= 200 && tx <= 268) {
            lyricOffset = std::max(-10.0, lyricOffset - 0.5);
            changed = true;
          } else if (tx >= 356 && tx <= 424) {
            lyricOffset = std::min(10.0, lyricOffset + 0.5);
            changed = true;
          } else if (tx >= 278 && tx <= 346) {
            lyricOffset = 0.0;
            changed = true;
          }
          if (changed) {
            top.setLyricOffset(lyricOffset);
            char b[32];
            std::snprintf(b, sizeof b, "歌词偏移 %+.1fs", lyricOffset);
            top.notify(b);
            bottomForce = true;
            lastBottomDraw = 0;
          }
        } else if (scrubbing) {
          scrubbing = false;
        } else if ((tab <= 2 || tab == 5) && !touchMoved) {
          int dx = tx - 332, dy = ty - 270;
          if (dx * dx + dy * dy <= 58 * 58) {
            if (useAudio) {
              player.togglePause();
              playing = !player.paused();
            } else {
              playing = !playing;
            }
            top.notify(playing ? "播放" : "已暂停");
            std::fprintf(stderr, "[touch] play/pause %s\n", playing ? "play" : "pause");
          } else {
            dx = tx - 232;
            dy = ty - 270;
            bool prevHit = dx * dx + dy * dy <= 44 * 44;
            dx = tx - 432;
            bool nextHit = dx * dx + dy * dy <= 44 * 44;
            if (prevHit || nextHit) {
              int n = (int)songs.size();
              switchTo((cur + (nextHit ? 1 : n - 1)) % n);
              std::fprintf(stderr, "[touch] %s\n", nextHit ? "next" : "prev");
            } else if (ty >= 366 && ty <= 414) {
              PlayMode next = PlayMode::Sequence;
              if (tx >= 76 && tx <= 229) next = PlayMode::Sequence;
              else if (tx >= 241 && tx <= 394) next = PlayMode::RepeatOne;
              else if (tx >= 406 && tx <= 560) next = PlayMode::RepeatAll;
              else next = playMode;
              if (next != playMode) {
                playMode = next;
                top.setPlayMode(modeName(playMode));
                top.notify(std::string("循环模式：") + modeName(playMode));
                std::fprintf(stderr, "[touch] mode %s\n", modeName(playMode));
              }
            }
          }
        }
        touch.clearEdges();
      }
    }
  touch_done:
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_KEYDOWN && queueOpen) {
        if (e.key.keysym.sym == SDLK_UP || e.key.keysym.sym == SDLK_LEFT)
          queueCursor = std::max(0, queueCursor - 1);
        else if (e.key.keysym.sym == SDLK_DOWN || e.key.keysym.sym == SDLK_RIGHT)
          queueCursor = std::min((int)songs.size() - 1, queueCursor + 1);
        else if (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_KP_ENTER) {
          int idx = queueCursor;
          queueOpen = false;
          top.hideQueue();
          switchTo(idx);
        } else if (e.key.keysym.sym == SDLK_ESCAPE || e.key.keysym.sym == SDLK_b ||
                   e.key.keysym.sym == SDLK_TAB) {
          queueOpen = false;
          top.hideQueue();
        }
        continue;
      }
      if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_TAB) {
        queueOpen = true;
        queueCursor = cur;
        top.showQueue(songs, cur, queueCursor);
        continue;
      }
      if (e.type == SDL_QUIT) running = false;
      else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) running = false;
      else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_q) running = false;
      else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_SPACE) {
        if (useAudio) {
          player.togglePause();
          playing = !player.paused();
        } else {
          playing = !playing;
        }
        top.notify(playing ? "播放" : "已暂停");
      }
      else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_n) {
        if (useAudio && !useQq) top.notify("测试模式：单曲");
        else switchTo((cur + 1) % (int)songs.size());
      }
      else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_LEFT) {
        if (useAudio) {
          player.seek(std::max(0.0, pos - 5.0));
          pos = player.position();
          audioEnded = false;
        } else {
          pos = std::max(0.0, pos - 5.0);
        }
      }
      else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_RIGHT) {
        if (useAudio) {
          player.seek(std::min(curDur(), pos + 5.0));
          pos = player.position();
          audioEnded = false;
        } else {
          pos = std::min(curDur(), pos + 5.0);
        }
      }
      else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_r) {
        if (useAudio) {
          player.seek(0.0);
          pos = 0.0;
          audioEnded = false;
        } else {
          pos = 0.0;
        }
      }
      else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_m) {
        playMode = (PlayMode)(((int)playMode + 1) % 3);
        top.setPlayMode(modeName(playMode));
        top.notify(std::string("循环模式：") + modeName(playMode));
        std::fprintf(stderr, "[key] M: mode = %s\n", modeName(playMode));
      }
    }
    Uint64 now = SDL_GetTicks64();
    if (args.lid_cycle) {
      Uint64 t = now - demoStart;
      simLid = (t >= 1000 && t < 3000);
      if (simLid != simLidPrev) {
        simLidPrev = simLid;

      }
    }
    double dt = (double)(now - last) / 1000.0;
    last = now;
    if (!useAudio && playing) {
      pos += dt;
      if (pos > songs[cur].duration) {
        if (playMode == PlayMode::RepeatOne) {
          pos = 0.0;
        } else if (playMode == PlayMode::RepeatAll) {
          switchTo((cur + 1) % (int)songs.size());
        } else if (cur + 1 < (int)songs.size()) {
          switchTo(cur + 1);
        } else {
          pos = songs[cur].duration;
          playing = false;
        }
      }
    }
    if (!headless && now - lastOsdPoll >= 150) {
      lastOsdPoll = now;
      int kind = 0, pct = 0;
      if (osdWatch.poll(kind, pct)) {
        char b[64];
        std::snprintf(b, sizeof b, "%s %d%%", kind == 0 ? "音量" : "亮度", pct);
        top.notify(b, pct);
        std::fprintf(stderr, "[osd] %s %d%%\n", kind == 0 ? "volume" : "brightness", pct);
      }
    }
    if (!headless && now - lastPoll >= 250) {
      lastPoll = now;
      watch.poll();
      bool lidNow = watch.lidClosed();
      lidNowState = args.force_lid_closed || simLid || lidNow;
      if (lidNow != lidPrev) {
        lidPrev = lidNow;
        if (lidNow) {
          if (keepPlaying && playing) {
            std::fprintf(stderr, "[lid] closed: keeps playing\n");
          } else {
            if (useAudio) player.setPaused(true);
            playing = false;
            std::fprintf(stderr, "[lid] closed: paused\n");
          }
        } else {
          std::fprintf(stderr, "[lid] opened\n");
        }
      }
      bool hpNow = watch.headphonesIn();
      if (hpPrev && !hpNow && playing) {
        if (useAudio) player.setPaused(true);
        playing = false;
        std::fprintf(stderr, "[lid] headphones out: paused\n");
      }
      hpPrev = hpNow;
      lid.tick((unsigned)now, playing && keepPlaying, lidNow);
    }
    if (pending >= 0 && now >= enrichAt) {
      top.load("s" + std::to_string(pending), songs[pending]);
      std::fprintf(stderr, "[top] media ready %llums\n",
                   (unsigned long long)(now - switchAt));
      pending = -1;
    }
    // The panel is off while the lid is shut: stop presenting frames (the last one stays on
    // the CRTC) and run the loop at 10 Hz.  The clock keeps moving, so opening the lid shows
    // the progress/lyrics where they should be.  The lid guard still ticks below.
    if (!headless && lidNowState) {
      if (!renderPaused) {
        renderPaused = true;
        beatAt = SDL_GetTicks64();
        std::fprintf(stderr, "[render] lid closed: rendering paused (panel off)\n");
        statStart = SDL_GetTicks64();
        statFrames = 0;
        statRenderMs = 0;
      }
      if (SDL_GetTicks64() - beatAt >= 10000) {
        beatAt = SDL_GetTicks64();
        std::fprintf(stderr, "[lid] closed: still playing (%ds)\n", (int)pos);
      }
      if (args.seconds > 0 &&
          (double)(SDL_GetTicks64() - demoStart) / 1000.0 >= args.seconds) {
        std::fprintf(stderr, "[top] --seconds done, quitting\n");
        running = false;
      }
      SDL_Delay(100);
      continue;
    }
    if (renderPaused) {
      renderPaused = false;
      std::fprintf(stderr, "[render] lid open: resuming\n");
      // The system powers the bottom backlight down on lid close; re-enable it and force a
      // frame.  Do NOT recreate the window: SDL KMSDRM refuses a second renderer after a
      // destroy/create cycle.
      ensureBottomBacklight(true);
      bottomForce = true;
      lastBottomDraw = 0;
      std::fprintf(stderr, "[bottom] resume: force redraw\n");
      statStart = SDL_GetTicks64();
      statFrames = 0;
      statRenderMs = 0;
    }
    if (!headless && !lidNowState && now - lastBottomKeep >= 1000) {
      lastBottomKeep = now;
      ensureBottomBacklight(false);
    }
    if (!useAudio && args.auto_cycle && now >= autoNextAt) {
      switchTo((cur + 1) % (int)songs.size());
      autoNextAt = now + 8000;
    }
    if (args.demo) {
      Uint64 t = SDL_GetTicks64() - demoStart;
      if (!demoSwitched && t >= 1200) {
        switchTo(1);
        demoSwitched = true;
      }
      if (demoSwitched && !demoCold && t >= 1280) {
        SDL_RenderPresent(ren);
        savePng(ren, "shots/cold.png");
        demoCold = true;
      }
      if (demoSwitched && !demoFilled && t >= 2900) {
        SDL_RenderPresent(ren);
        savePng(ren, "shots/filled.png");
        demoFilled = true;
        running = false;
      }
    }
    if (queueOpen) top.showQueue(songs, cur, queueCursor);
    Uint64 r0 = SDL_GetPerformanceCounter();
    qq::Song shown = songs[cur];
    if (useAudio && player.duration() > 0.5) shown.duration = player.duration();
    top.draw(key, shown, pos, playing);
    SDL_RenderPresent(ren);
    if (bottom && bren) {
      const std::string bmode = modeName(playMode);
      const bool changed = cur != lastBottomCur || playing != lastBottomPlaying ||
                           bmode != lastBottomMode;
      const Uint64 nowBottom = SDL_GetTicks64();
      if (bottomForce || changed || nowBottom - lastBottomDraw >= 250) {
        bottom->draw(shown, pos, playing, bmode, tab, playlistViews, playlistScroll,
                     brightnessPct, volumePct, sleepMinutes, lyricOffset, moreLoading,
                     queueMenuRow, queueDragRow, qqLoggedIn, accountName, logoutConfirm,
                     songs, cur);
        SDL_RenderPresent(bren);
        bottomForce = false;
        lastBottomDraw = nowBottom;
        lastBottomCur = cur;
        lastBottomPlaying = playing;
        lastBottomMode = bmode;
      }
    }
    double rms = (double)(SDL_GetPerformanceCounter() - r0) * 1000.0 /
                 (double)SDL_GetPerformanceFrequency();
    ++statFrames;
    statRenderMs += rms;
    Uint64 statNow = SDL_GetTicks64();
    if (statNow - statStart >= 2000) {
      double secs = (double)(statNow - statStart) / 1000.0;
      std::fprintf(stderr, "[top] %.1f fps, draw+present %.2f ms\n",
                   statFrames / secs, statRenderMs / statFrames);
      statStart = statNow;
      statFrames = 0;
      statRenderMs = 0;
    }
    if (!firstFrameLogged) {
      firstFrameLogged = true;
      std::fprintf(stderr, "[top] first frame %llums\n",
                   (unsigned long long)(SDL_GetTicks64() - switchAt));
    }
    if (args.seconds > 0 && (double)(SDL_GetTicks64() - demoStart) / 1000.0 >= args.seconds) {
      std::fprintf(stderr, "[top] --seconds done, quitting\n");
      running = false;
    }
    Uint64 spent = SDL_GetTicks64() - now;
    if (spent < 16) SDL_Delay((Uint32)(16 - spent));
  }
  saveResume();
  ampWatch.stop();
  if (useAudio) player.shutdown();
  if (!headless) lid.release(watch.lidClosed());
  destroyBottom();
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
