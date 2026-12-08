// Minimal QQ Music web API client for Qmunana: toplist, vkey, lyric, cover.
// Uses the system curl binary and the cookie jar written by the QR-login flow.
#pragma once

#include <string>
#include <thread>
#include <vector>

namespace qq {

struct QqProfile {
  std::string nick;
  std::string avatarPath;
};

struct QqPlaylist {
  long long id = 0;
  std::string title;
  std::string cover;
};

struct QqTrack {
  std::string mid;
  long long songId = 0;
  std::string mediaMid;
  std::string title;
  std::string artist;
  std::string album;
  std::string albumMid;
  int interval = 0;
  std::string audioUrl;
  std::string lyricPath;
  std::string coverPath;
  std::string transPath;
  std::string quality;  // optional translated LRC
};

class QqClient {
 public:
  ~QqClient();
  void init(const std::string& dataDir);
  void setQuality(int q) { quality_ = q < 0 ? 0 : (q > 2 ? 2 : q); }
  bool haveLogin() const { return !uin_.empty(); }
  bool topList(int topid, int limit, std::vector<QqTrack>& out);
  bool searchOne(const std::string& keyword, QqTrack& out);
  bool liked(int offset, int limit, std::vector<QqTrack>& out);
  bool daily(int limit, std::vector<QqTrack>& out);
  bool profile(QqProfile& out);
  bool playlists(std::vector<QqPlaylist>& out);
  bool playlistTracks(long long id, int offset, int limit, std::vector<QqTrack>& out);
  void invalidatePlaylists() { playlistsLoaded_ = false; }
  bool prepare(QqTrack& track);  // vkey (M800->M500->C400) + lyric + cover
  bool refreshSession();         // music.login.LoginServer/Login (refresh_token)
  bool downloadAudio(const std::string& url, const std::string& outPath) const;
  void prefetch(QqTrack track); // background prepare on a copy
  void waitPrefetch();

 private:
  bool fetchVkey(QqTrack& track);
  bool fetchLyric(QqTrack& track);
  bool fetchCover(QqTrack& track);
  bool getFile(const std::string& url, const std::string& outPath, bool binary);
  bool getJson(const std::string& url, std::string& out);
  bool postJson(const std::string& url, const std::string& body, std::string& out);
  void readUin();

  std::string dataDir_ = "/data/qqtest/data";
  std::string jar_;
  std::string uin_;
  int quality_ = 0;
  std::thread prefetchThread_;
  bool playlistsLoaded_ = false;
  std::vector<QqPlaylist> playlistsCache_;
};

}  // namespace qq
