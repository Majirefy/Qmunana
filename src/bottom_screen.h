// Bottom panel: cover, metadata, progress, upcoming queue and the transport buttons.
#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include <SDL.h>
#include <SDL_ttf.h>

#include "top_screen.h"

namespace qq {

class BottomScreen {
 public:
  struct PlaylistView {
    std::string title;
    std::string subtitle;
  };
  ~BottomScreen();
  bool init(SDL_Renderer* ren, const std::string& fontPath, const std::string& krPath);
  void draw(const Song& song, double pos, bool playing, const std::string& mode, int tab,
            const std::vector<PlaylistView>& playlists, int playlistScroll, int brightness,
            int volume, int sleepMinutes, double lyricOffset, bool loadingMore,
            int queueMenuRow, int queueDragRow, bool loggedIn,
            const std::string& accountName, bool logoutConfirm,
            const std::vector<Song>& queue, int cur);
  void setAvatar(const std::string& path);
  void clearAvatar();
  void setQueueScroll(int first) { queueScroll_ = first; }
  int queueScroll() const { return queueScroll_; }

 private:
  struct Tex { SDL_Texture* t = nullptr; int w = 0, h = 0; };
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
  SDL_Texture* gearTex_ = nullptr;
  SDL_Texture* userIconTex_ = nullptr;
  SDL_Texture* avatarTex_ = nullptr;
  int queueScroll_ = 0;
};

}  // namespace qq
