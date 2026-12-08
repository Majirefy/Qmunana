// Top-screen renderer for the Qmunana player — minimal runnable prototype.
//
// Layout follows the first design pass: blurred cover ground, a rounded album
// cover on the left, title/artist plus KTV lyrics on the right, progress and
// quality badges below.  SDL2 + SDL2_ttf only, so the same source can be
// cross-compiled for the RG DS Plus later.
#pragma once

#include <SDL.h>
#include <SDL_ttf.h>

#include <cstdint>
#include <list>
#include <string>
#include <unordered_map>
#include <vector>

namespace qq {

constexpr int kWidth = 1024;
constexpr int kHeight = 768;

struct LyricLine {
  double t = 0;  // seconds
  std::string text;
  std::string trans;
};

struct Song {
  std::string title;
  std::string artist;
  std::string album;
  std::string coverPath;  // resolved path, may be empty
  std::string lrcPath;    // resolved path, may be empty
  double duration = 0;
  std::string quality = "HQ 320K";
  std::string transPath;  // optional translated LRC
};

class TopScreen {
 public:
  TopScreen() = default;
  ~TopScreen();

  bool init(SDL_Renderer* ren, const std::string& fontPath,
            const std::string& krFontPath = "");
  bool ok() const { return ren_ && fontPath_.size() && font_; }

  // Load cover + lyrics for `key`.  Idempotent; safe to call on a worker later.
  void load(const std::string& key, const Song& song, bool force = false);
  void clearMedia();
  void beginTransition();
  bool inTransition() const { return transActive_; }
  bool setBrandIcon(const std::string& path);
  void setSource(const std::string& source) { sourceName_ = source; }
  void setLyricOffset(double seconds) { lyricOffset_ = seconds; }
  void setTranslationVisible(bool v) { translationVisible_ = v; }
  void setDownloadProgress(double progress) { downloadProgress_ = progress; }
  bool has(const std::string& key) const { return media_.count(key) != 0; }

  void draw(const std::string& key, const Song& song, double pos, bool playing);
  void setPlayMode(const std::string& mode) { playMode_ = mode; }
  void setProgressVisible(bool visible) { progressVisible_ = visible; }
  // One transient message at the top centre, between the title and the clock.  percent >= 0
  // adds a thin progress line (volume/brightness); -1 is a plain message.
  void notify(const std::string& text, int percent = -1);

  // QR login overlay (drawn on top of the player).  Empty qrPath = status only.
  void showLogin(const std::string& qrPath, const std::string& status);
  void setLoginStatus(const std::string& status);
  void hideLogin();
  bool loginActive() const { return loginActive_; }

  // Play queue overlay.
  void showQueue(const std::vector<Song>& songs, int current, int cursor);
  void hideQueue();
  bool queueActive() const { return queueActive_; }

  // Diagnostics: what the last draw used.
  int lastLyricIndex() const { return lastLyric_; }

 private:
  struct Media {
    SDL_Texture* cover = nullptr;
    SDL_Texture* blur = nullptr;
    SDL_Texture* border = nullptr;
    SDL_Texture* shadow = nullptr;
    std::vector<LyricLine> lyrics;
    std::vector<LyricLine> trans;
  };

  struct TextTex {
    SDL_Texture* tex = nullptr;
    int w = 0;
    int h = 0;
  };

  struct Run {
    std::string text;
    TTF_Font* font = nullptr;
  };
  SDL_Texture* text(const std::string& s, int size);
  int textWidth(const std::string& s, int size);
  int textHeight(const std::string& s, int size);
  void textRuns(const std::string& s, int size, std::vector<Run>& out);
  void drawText(const std::string& s, int x, int y, int size, SDL_Color c, bool shadow,
                int alpha = 255);
  void drawTextRight(const std::string& s, int right, int y, int size, SDL_Color c);
  int fitSize(const std::string& s, int maxW, const std::vector<int>& sizes);
  std::string ellipsize(const std::string& s, int size, int maxW);

  void drawBackground(const Media* m);
  void drawCover(const Media* m);
  void drawHeader(double pos, bool playing);
  void drawInfo(const Song& s);
  void drawLyrics(const Media* m, double pos);
  void drawProgress(const Song& s, double pos, bool playing);
  void drawBadges(const Song& s);
  void drawToast();
  void drawLogin();
  void drawQueue();

  TTF_Font* font(int size);
  TTF_Font* krFont(int size);
  void freeMedia(Media& m);

  SDL_Renderer* ren_ = nullptr;
  std::string fontPath_;
  std::string krFontPath_;
  TTF_Font* font_ = nullptr;
  std::unordered_map<int, TTF_Font*> fonts_;
  std::unordered_map<int, TTF_Font*> krFonts_;
  std::unordered_map<std::string, TextTex> texts_;
  std::unordered_map<std::string, Media> media_;
  std::list<std::string> mediaOrder_;
  std::string currentKey_;
  double lyricOffset_ = 0.0;
  bool translationVisible_ = true;
  double downloadProgress_ = -1.0;
  std::string sourceName_ = "热歌榜";
  SDL_Texture* trans_ = nullptr;
  SDL_Texture* brand_ = nullptr;
  Uint64 transStart_ = 0;
  bool transActive_ = false;
  std::string lastKey_;
  Song lastSong_;
  double lastPos_ = 0.0;
  bool lastPlaying_ = false;
  bool hasFrame_ = false;
  void drawTransition();
  SDL_Texture* scrim_ = nullptr;
  SDL_Texture* fallback_ = nullptr;
  std::string playMode_;
  bool progressVisible_ = true;
  SDL_Texture* toastBg_ = nullptr;
  std::string toastText_;
  int toastW_ = 0, toastH_ = 0, toastTextH_ = 0, toastX_ = 0, toastY_ = 0;
  int toastPercent_ = -1;
  Uint64 notifyStart_ = 0, notifyUntil_ = 0;
  SDL_Texture* loginQr_ = nullptr;
  std::string loginQrPath_, loginStatus_;
  bool loginActive_ = false;
  std::vector<Song> queueSongs_;
  int queueCurrent_ = 0, queueCursor_ = 0;
  bool queueActive_ = false;
  int lastLyric_ = -1;
};

}  // namespace qq
