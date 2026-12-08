// Bottom panel: cover, metadata, progress, upcoming queue and the transport buttons.
#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include <unordered_map>

#include <SDL.h>
#include <SDL_ttf.h>

#include "top_screen.h"

namespace qq {

class BottomScreen {
 public:
  struct PlaylistView {
    std::string title;
    std::string subtitle;
    std::string coverPath;
  };
  struct ChartView {
    int topid = 0;
    std::string title;
    std::string subtitle;
    std::string coverPath;
  };
  struct PageModel {
    std::vector<ChartView> charts;
    int selectedPlaylist = -1;
    int selectedChart = -1;
    int pageScroll = 0;
    bool loading = false;
    bool listLoading = false;
    bool about = false;
  };
  ~BottomScreen();
  bool init(SDL_Renderer* ren, const std::string& fontPath, const std::string& krPath);
  void draw(const Song& song, double pos, bool playing, const std::string& mode, int tab,
            const std::vector<PlaylistView>& playlists, int playlistScroll, int brightness,
            int volume, int sleepMinutes, int sleepRemainingSec, double downloadProgress,
            int downloadPending, int downloadRow, double lyricOffset, int audioQuality,
            long long cacheBytes, bool scrubbing, bool loadingMore,
            int queueMenuRow, bool queueMenuOffline, int queueDragRow, bool loggedIn,
            const std::string& accountName, bool logoutConfirm,
            const std::vector<Song>& queue, int cur, const std::vector<char>& offline,
            const PageModel& page);
  void setAvatar(const std::string& path);
  void clearAvatar();
  void setQueueScroll(int first) { queueScroll_ = first; }
  void setTransportPressed(int which) { transportFlash_ = which; }
  void setBattery(int pct, bool charging) { batteryPct_ = pct; batteryCharging_ = charging; }
  void setTranslationOn(bool on) { translationOn_ = on; }
  void setAboutIcon(const std::string& path) { aboutIconPath_ = path; }
  int queueScroll() const { return queueScroll_; }

 private:
  struct Tex { SDL_Texture* t = nullptr; int w = 0, h = 0; };
  SDL_Texture* coverTexture(const std::string& path);
  void drawBatteryBadge(int rightX, int y);
  SDL_Texture* text(const std::string& s, int size);
  int textWidth(const std::string& s, int size);
  std::string fit(const std::string& s, int size, int maxW);
  TTF_Font* font(int size);
  TTF_Font* krFont(int size);
  struct Run { std::string text; TTF_Font* font; };
  void textRuns(const std::string& s, int size, std::vector<Run>& out);

  SDL_Renderer* ren_ = nullptr;
  std::string fontPath_;
  std::string krPath_;
  TTF_Font* base_ = nullptr;
  std::unordered_map<int, TTF_Font*> fonts_;
  std::unordered_map<int, TTF_Font*> krFonts_;
  std::unordered_map<std::string, Tex> texts_;
  std::unordered_map<std::string, SDL_Texture*> covers_;
  SDL_Texture* gearTex_ = nullptr;
  SDL_Texture* userIconTex_ = nullptr;
  SDL_Texture* avatarTex_ = nullptr;
  int queueScroll_ = 0;
  int transportFlash_ = 0;
  int batteryPct_ = -1;
  bool batteryCharging_ = false;
  bool translationOn_ = true;
  std::string aboutIconPath_;
};

}  // namespace qq
