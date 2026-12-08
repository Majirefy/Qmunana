#include "qq_api.h"

#include <sys/stat.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

#include "../third_party/picojson/picojson.h"

namespace qq {
namespace {

const char* kUa =
    "Mozilla/5.0 (X11; Linux aarch64) AppleWebKit/537.36 (KHTML, like Gecko) "
    "Chrome/131.0.0.0 Safari/537.36";

std::string quote(const std::string& s) {
  std::string out = "'";
  for (char c : s) {
    if (c == '\'') out += "'\\''";
    else out += c;
  }
  out += "'";
  return out;
}

std::string urlEncode(const std::string& s) {
  static const char* hex = "0123456789ABCDEF";
  std::string o;
  for (unsigned char c : s) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
        c == '-' || c == '_' || c == '.' || c == '~')
      o += (char)c;
    else {
      o += '%';
      o += hex[c >> 4];
      o += hex[c & 15];
    }
  }
  return o;
}

long fileSize(const std::string& p) {
  struct stat st;
  return ::stat(p.c_str(), &st) == 0 ? (long)st.st_size : -1;
}

std::string slurp(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

std::string sv(const picojson::value& v) {
  return v.is<std::string>() ? v.get<std::string>() : std::string();
}

const picojson::value* member(const picojson::value& v, const char* key) {
  if (!v.is<picojson::object>()) return nullptr;
  auto& o = v.get<picojson::object>();
  auto it = o.find(key);
  return it == o.end() ? nullptr : &it->second;
}

std::string sfield(const picojson::value& v, const char* key) {
  const picojson::value* m = member(v, key);
  return m ? sv(*m) : std::string();
}

int ifield(const picojson::value& v, const char* key) {
  const picojson::value* m = member(v, key);
  return (m && m->is<double>()) ? (int)m->get<double>() : 0;
}

std::string htmlUnescape(std::string s) {
  struct Pair { const char* a; const char* b; };
  static const Pair pairs[] = {{"&apos;", "'"}, {"&#39;", "'"}, {"&quot;", "\""},
                               {"&amp;", "&"},  {"&lt;", "<"},  {"&gt;", ">"}};
  for (const auto& p : pairs) {
    size_t pos = 0;
    while ((pos = s.find(p.a, pos)) != std::string::npos) {
      s.replace(pos, std::strlen(p.a), p.b);
      pos += std::strlen(p.b);
    }
  }
  return s;
}

}  // namespace

QqClient::~QqClient() { waitPrefetch(); }

void QqClient::prefetch(QqTrack track) {
  waitPrefetch();
  prefetchThread_ = std::thread([this, track = std::move(track)]() mutable { prepare(track); });
}

void QqClient::waitPrefetch() {
  if (prefetchThread_.joinable()) prefetchThread_.join();
}

void QqClient::init(const std::string& dataDir) {
  dataDir_ = dataDir;
  ::mkdir(dataDir_.c_str(), 0755);
  jar_ = dataDir_ + "/qq-cookies.txt";
  readUin();
  std::fprintf(stderr, "[qq] data=%s login=%s uin=%s\n", dataDir_.c_str(),
               haveLogin() ? "yes" : "no", uin_.empty() ? "-" : uin_.c_str());
}

void QqClient::readUin() {
  uin_.clear();
  std::ifstream f(jar_);
  std::string line;
  while (std::getline(f, line)) {
    if (line.empty() || line[0] == '#') continue;
    // Netscape cookie file: domain, flag, path, secure, expiry, name, value
    std::vector<std::string> cols;
    std::stringstream ss(line);
    std::string c;
    while (std::getline(ss, c, '\t')) cols.push_back(c);
    if (cols.size() < 7) continue;
    if (cols[5] != "uin") continue;
    std::string v = cols[6];
    if (!v.empty() && v[0] == 'o') v = v.substr(1);
    bool digits = !v.empty();
    for (char ch : v) digits = digits && ch >= '0' && ch <= '9';
    if (digits) uin_ = v;
  }
}

bool QqClient::getFile(const std::string& url, const std::string& outPath, bool binary) {
  std::string cmd = "curl -sS -L --max-time 25 ";
  if (haveLogin()) cmd += "-b " + quote(jar_) + " -c " + quote(jar_) + " ";
  cmd += "-A " + quote(kUa) + " -e " + quote("https://y.qq.com/") + " ";
  cmd += "-o " + quote(outPath) + " " + quote(url) + " 2>/dev/null";
  int rc = std::system(cmd.c_str());
  if (rc != 0) return false;
  long sz = fileSize(outPath);
  return sz > (binary ? 512 : 2);
}

bool QqClient::downloadAudio(const std::string& url, const std::string& outPath) const {
  std::string tmp = outPath + ".part";
  std::string cmd = "curl -sS -L --max-time 180 -A " + quote(kUa) + " -e " +
                    quote("https://y.qq.com/") + " -o " + quote(tmp) + " " + quote(url) +
                    " 2>/dev/null";
  int rc = std::system(cmd.c_str());
  if (rc != 0) {
    std::remove(tmp.c_str());
    return false;
  }
  long sz = fileSize(tmp);
  if (sz < 512) {
    std::remove(tmp.c_str());
    return false;
  }
  return std::rename(tmp.c_str(), outPath.c_str()) == 0;
}

bool QqClient::getJson(const std::string& url, std::string& out) {
  std::string path = dataDir_ + "/_get.json";
  if (!getFile(url, path, false)) return false;
  out = slurp(path);
  return !out.empty();
}

bool QqClient::postJson(const std::string& url, const std::string& body, std::string& out) {
  std::string bodyPath = dataDir_ + "/_body.json";
  {
    std::ofstream f(bodyPath, std::ios::binary);
    f << body;
  }
  std::string cmd = "curl -sS -L --max-time 25 ";
  if (haveLogin()) cmd += "-b " + quote(jar_) + " -c " + quote(jar_) + " ";
  cmd += "-A " + quote(kUa) + " -e " + quote("https://y.qq.com/") + " ";
  cmd += "-H 'Content-Type: application/json' --data-binary @" + quote(bodyPath) + " ";
  std::string outPath = dataDir_ + "/_post.json";
  cmd += "-o " + quote(outPath) + " " + quote(url) + " 2>/dev/null";
  int rc = std::system(cmd.c_str());
  if (rc != 0) return false;
  out = slurp(outPath);
  return !out.empty();
}

bool QqClient::topList(int topid, int limit, std::vector<QqTrack>& out) {
  char url[768];
  std::snprintf(url, sizeof url,
                "https://c.y.qq.com/v8/fcg-bin/fcg_v8_toplist_cp.fcg?topid=%d&format=json"
                "&page=detail&tpl=3&type=top&song_begin=0&song_num=%d&g_tk=5381"
                "&loginUin=0&hostUin=0&inCharset=utf8&outCharset=utf-8&notice=0"
                "&platform=yqq&needNewCode=0",
                topid, limit);
  std::string text;
  if (!getJson(url, text)) {
    std::fprintf(stderr, "[qq] toplist fetch failed\n");
    return false;
  }
  picojson::value v;
  std::string err = picojson::parse(v, text);
  if (!err.empty()) {
    std::fprintf(stderr, "[qq] toplist json: %s\n", err.c_str());
    return false;
  }
  const picojson::value* list = member(v, "songlist");
  if (!list || !list->is<picojson::array>()) return false;
  out.clear();
  for (const auto& item : list->get<picojson::array>()) {
    const picojson::value* d = member(item, "data");
    if (!d) continue;
    QqTrack t;
    t.mid = sfield(*d, "songmid");
    t.songId = (long long)ifield(*d, "id");
    if (t.songId <= 0) t.songId = (long long)ifield(*d, "songid");
    t.mediaMid = sfield(*d, "strMediaMid");
    if (t.mediaMid.empty()) t.mediaMid = t.mid;
    t.title = sfield(*d, "songname");
    t.album = sfield(*d, "albumname");
    t.albumMid = sfield(*d, "albummid");
    t.interval = ifield(*d, "interval");
    const picojson::value* singer = member(*d, "singer");
    if (singer && singer->is<picojson::array>() && !singer->get<picojson::array>().empty()) {
      t.artist = sfield(singer->get<picojson::array>()[0], "name");
    }
    if (t.mid.empty() || t.title.empty()) continue;
    out.push_back(t);
    if ((int)out.size() >= limit) break;
  }
  std::fprintf(stderr, "[qq] toplist %d: %zu tracks\n", topid, out.size());
  return !out.empty();
}

bool QqClient::searchOne(const std::string& keyword, QqTrack& out) {
  std::string url = "https://c.y.qq.com/soso/fcgi-bin/client_search_cp?w=" + urlEncode(keyword) +
                    "&format=json&n=10&p=1";
  std::string text;
  if (!getJson(url, text)) {
    std::fprintf(stderr, "[qq] search fetch failed\n");
    return false;
  }
  picojson::value v;
  if (!picojson::parse(v, text).empty()) {
    std::fprintf(stderr, "[qq] daily diss parse failed\n");
    return false;
  }
  const picojson::value* data = member(v, "data");
  const picojson::value* song = data ? member(*data, "song") : nullptr;
  const picojson::value* list = song ? member(*song, "list") : nullptr;
  if (!list || !list->is<picojson::array>() || list->get<picojson::array>().empty()) return false;
  const auto& first = list->get<picojson::array>()[0];
  out = QqTrack{};
  out.mid = sfield(first, "songmid");
  out.songId = (long long)ifield(first, "id");
  if (out.songId <= 0) out.songId = (long long)ifield(first, "songid");
  out.mediaMid = sfield(first, "media_mid");
  if (out.mediaMid.empty()) out.mediaMid = out.mid;
  out.title = sfield(first, "songname");
  out.album = sfield(first, "albumname");
  out.albumMid = sfield(first, "albummid");
  out.interval = ifield(first, "interval");
  const picojson::value* singer = member(first, "singer");
  if (singer && singer->is<picojson::array>() && !singer->get<picojson::array>().empty())
    out.artist = sfield(singer->get<picojson::array>()[0], "name");
  std::fprintf(stderr, "[qq] search %s -> %s / %s\n", keyword.c_str(), out.title.c_str(),
               out.artist.c_str());
  return !out.mid.empty();
}

bool QqClient::liked(int offset, int limit, std::vector<QqTrack>& out) {
  picojson::object param;
  param["disstid"] = picojson::value(0.0);
  param["dirid"] = picojson::value(201.0);
  param["tag"] = picojson::value(true);
  param["song_begin"] = picojson::value((double)offset);
  param["song_num"] = picojson::value((double)limit);
  param["userinfo"] = picojson::value(true);
  param["orderlist"] = picojson::value(true);
  picojson::object req;
  req["module"] = picojson::value("music.srfDissInfo.DissInfo");
  req["method"] = picojson::value("CgiGetDiss");
  req["param"] = picojson::value(param);
  picojson::object comm;
  comm["uin"] = picojson::value(uin_);
  comm["format"] = picojson::value("json");
  comm["ct"] = picojson::value(24.0);
  comm["cv"] = picojson::value(0.0);
  picojson::object body;
  body["req_1"] = picojson::value(req);
  body["comm"] = picojson::value(comm);
  std::string text;
  if (!postJson("https://u.y.qq.com/cgi-bin/musicu.fcg", picojson::value(body).serialize(),
                text)) {
    return false;
  }
  picojson::value v;
  if (!picojson::parse(v, text).empty()) {
    std::fprintf(stderr, "[qq] daily diss parse failed\n");
    return false;
  }
  const picojson::value* r = member(v, "req_1");
  const picojson::value* data = r ? member(*r, "data") : nullptr;
  const picojson::value* list = data ? member(*data, "songlist") : nullptr;
  if (!list || !list->is<picojson::array>()) return false;
  out.clear();
  for (const auto& s : list->get<picojson::array>()) {
    QqTrack t;
    t.mid = sfield(s, "mid");
    t.songId = (long long)ifield(s, "id");
    if (t.songId <= 0) t.songId = (long long)ifield(s, "songid");
    const picojson::value* file = member(s, "file");
    t.mediaMid = file ? sfield(*file, "media_mid") : std::string();
    if (t.mediaMid.empty()) t.mediaMid = t.mid;
    t.title = sfield(s, "name");
    t.interval = ifield(s, "interval");
    const picojson::value* album = member(s, "album");
    if (album) {
      t.album = sfield(*album, "name");
      t.albumMid = sfield(*album, "mid");
    }
    const picojson::value* singer = member(s, "singer");
    if (singer && singer->is<picojson::array>() && !singer->get<picojson::array>().empty())
      t.artist = sfield(singer->get<picojson::array>()[0], "name");
    if (t.mid.empty() || t.title.empty()) continue;
    out.push_back(t);
    if ((int)out.size() >= limit) break;
  }
  std::fprintf(stderr, "[qq] liked[%d..%d]: %zu tracks\n", offset, offset + limit, out.size());
  return !out.empty();
}

bool QqClient::daily(int limit, std::vector<QqTrack>& out) {
  picojson::object feedParam;
  feedParam["direction"] = picojson::value(0.0);
  feedParam["page"] = picojson::value(1.0);
  feedParam["v_cache"] = picojson::value(picojson::array{});
  feedParam["v_uniq"] = picojson::value(picojson::array{});
  feedParam["s_num"] = picojson::value(0.0);
  picojson::object req;
  req["module"] = picojson::value("music.recommend.RecommendFeed");
  req["method"] = picojson::value("get_recommend_feed");
  req["param"] = picojson::value(feedParam);
  picojson::object comm;
  comm["uin"] = picojson::value(uin_);
  comm["format"] = picojson::value("json");
  comm["ct"] = picojson::value(24.0);
  comm["cv"] = picojson::value(0.0);
  picojson::object feedBody;
  feedBody["req_1"] = picojson::value(req);
  feedBody["comm"] = picojson::value(comm);
  std::string feedText;
  if (!postJson("https://u.y.qq.com/cgi-bin/musicu.fcg", picojson::value(feedBody).serialize(),
                feedText)) {
    std::fprintf(stderr, "[qq] daily feed request failed\n");
    return false;
  }
  std::fprintf(stderr, "[qq] daily feed bytes=%zu\n", feedText.size());
  picojson::value fv;
  if (!picojson::parse(fv, feedText).empty()) {
    std::fprintf(stderr, "[qq] daily feed parse failed\n");
    return false;
  }
  const picojson::value* fr = member(fv, "req_1");
  const picojson::value* fdata = fr ? member(*fr, "data") : nullptr;
  const picojson::value* shelves = fdata ? member(*fdata, "v_shelf") : nullptr;
  if (!shelves || !shelves->is<picojson::array>()) return false;
  double dailyId = 0;
  for (const auto& shelf : shelves->get<picojson::array>()) {
    const picojson::value* niches = member(shelf, "v_niche");
    if (!niches || !niches->is<picojson::array>()) continue;
    for (const auto& niche : niches->get<picojson::array>()) {
      const picojson::value* cards = member(niche, "v_card");
      if (!cards || !cards->is<picojson::array>()) continue;
      for (const auto& card : cards->get<picojson::array>()) {
        const picojson::value* sub = member(card, "subtype");
        const picojson::value* id = member(card, "id");
        bool is510 = sub && ((sub->is<double>() && (int)sub->get<double>() == 510) ||
                             (sub->is<std::string>() && sub->get<std::string>() == "510"));
        if (is510 && id) {
          if (id->is<double>()) dailyId = id->get<double>();
          else if (id->is<std::string>()) dailyId = std::atof(id->get<std::string>().c_str());
          if (dailyId > 0) break;
        }
      }
      if (dailyId > 0) break;
    }
    if (dailyId > 0) break;
  }
  std::fprintf(stderr, "[qq] daily feed id=%.0f\n", dailyId);
  if (dailyId <= 0) return false;
  picojson::object param;
  param["disstid"] = picojson::value(dailyId);
  param["dirid"] = picojson::value(0.0);
  param["tag"] = picojson::value(true);
  param["song_begin"] = picojson::value(0.0);
  param["song_num"] = picojson::value((double)limit);
  param["userinfo"] = picojson::value(true);
  param["orderlist"] = picojson::value(true);
  req["module"] = picojson::value("music.srfDissInfo.DissInfo");
  req["method"] = picojson::value("CgiGetDiss");
  req["param"] = picojson::value(param);
  picojson::object body;
  body["req_1"] = picojson::value(req);
  body["comm"] = picojson::value(comm);
  std::string text;
  if (!postJson("https://u.y.qq.com/cgi-bin/musicu.fcg", picojson::value(body).serialize(),
                text)) {
    std::fprintf(stderr, "[qq] daily diss request failed\n");
    return false;
  }
  picojson::value v;
  if (!picojson::parse(v, text).empty()) {
    std::fprintf(stderr, "[qq] daily diss parse failed\n");
    return false;
  }
  const picojson::value* r = member(v, "req_1");
  const picojson::value* data = r ? member(*r, "data") : nullptr;
  const picojson::value* list = data ? member(*data, "songlist") : nullptr;
  if (!list || !list->is<picojson::array>()) return false;
  out.clear();
  for (const auto& s : list->get<picojson::array>()) {
    QqTrack t;
    t.mid = sfield(s, "mid");
    t.songId = (long long)ifield(s, "id");
    if (t.songId <= 0) t.songId = (long long)ifield(s, "songid");
    const picojson::value* file = member(s, "file");
    t.mediaMid = file ? sfield(*file, "media_mid") : std::string();
    if (t.mediaMid.empty()) t.mediaMid = t.mid;
    t.title = sfield(s, "name");
    t.interval = ifield(s, "interval");
    const picojson::value* album = member(s, "album");
    if (album) {
      t.album = sfield(*album, "name");
      t.albumMid = sfield(*album, "mid");
    }
    const picojson::value* singer = member(s, "singer");
    if (singer && singer->is<picojson::array>() && !singer->get<picojson::array>().empty())
      t.artist = sfield(singer->get<picojson::array>()[0], "name");
    if (t.mid.empty() || t.title.empty()) continue;
    out.push_back(t);
    if ((int)out.size() >= limit) break;
  }
  std::fprintf(stderr, "[qq] daily: id=%.0f tracks=%zu\n", dailyId, out.size());
  return !out.empty();
}

bool QqClient::profile(QqProfile& out) {
  std::string url = "https://c.y.qq.com/rsc/fcgi-bin/fcg_get_profile_homepage.fcg"
                    "?cid=205360838&userid=" + uin_ + "&reqfrom=1&tpl=3&format=json";
  std::string text;
  if (!getJson(url, text)) return false;
  picojson::value v;
  if (!picojson::parse(v, text).empty()) return false;
  const picojson::value* data = member(v, "data");
  const picojson::value* creator = data ? member(*data, "creator") : nullptr;
  if (!creator) return false;
  out.nick = sfield(*creator, "nick");
  std::string head = sfield(*creator, "headpic");
  out.avatarPath.clear();
  if (!head.empty() && !uin_.empty()) {
    std::string path = dataDir_ + "/avatar-" + uin_ + ".jpg";
    bool ok = true;
    {
      std::ifstream f(path, std::ios::binary);
      ok = f.good();
    }
    if (!ok) ok = getFile(head, path, true);
    if (ok) out.avatarPath = path;
  }
  std::fprintf(stderr, "[qq] profile: %s avatar=%s\n", out.nick.c_str(),
               out.avatarPath.empty() ? "no" : "yes");
  return !out.nick.empty();
}

bool QqClient::playlists(std::vector<QqPlaylist>& out) {
  if (playlistsLoaded_) {
    out = playlistsCache_;
    return !out.empty();
  }
  std::string url = "https://c.y.qq.com/rsc/fcgi-bin/fcg_get_profile_homepage.fcg"
                    "?cid=205360838&userid=" + uin_ + "&reqfrom=1&tpl=3&format=json";
  std::string text;
  if (!getJson(url, text)) return false;
  picojson::value v;
  if (!picojson::parse(v, text).empty()) return false;
  const picojson::value* data = member(v, "data");
  const picojson::value* diss = data ? member(*data, "mydiss") : nullptr;
  const picojson::value* list = diss ? member(*diss, "list") : nullptr;
  if (!list || !list->is<picojson::array>()) return false;
  out.clear();
  for (const auto& p : list->get<picojson::array>()) {
    QqPlaylist pl;
    const picojson::value* id = member(p, "dissid");
    if (id && id->is<double>()) pl.id = (long long)id->get<double>();
    else if (id && id->is<std::string>()) pl.id = std::atoll(id->get<std::string>().c_str());
    pl.title = sfield(p, "title");
    pl.cover = sfield(p, "picurl");
    if (pl.id <= 0 || pl.title.empty()) continue;
    out.push_back(pl);
  }
  playlistsCache_ = out;
  playlistsLoaded_ = true;
  std::fprintf(stderr, "[qq] playlists: %zu\n", out.size());
  return !out.empty();
}

bool QqClient::playlistTracks(long long id, int offset, int limit, std::vector<QqTrack>& out) {
  picojson::object param;
  param["disstid"] = picojson::value((double)id);
  param["dirid"] = picojson::value(0.0);
  param["tag"] = picojson::value(true);
  param["song_begin"] = picojson::value((double)offset);
  param["song_num"] = picojson::value((double)limit);
  param["userinfo"] = picojson::value(true);
  param["orderlist"] = picojson::value(true);
  picojson::object req;
  req["module"] = picojson::value("music.srfDissInfo.DissInfo");
  req["method"] = picojson::value("CgiGetDiss");
  req["param"] = picojson::value(param);
  picojson::object comm;
  comm["uin"] = picojson::value(uin_);
  comm["format"] = picojson::value("json");
  comm["ct"] = picojson::value(24.0);
  comm["cv"] = picojson::value(0.0);
  picojson::object body;
  body["req_1"] = picojson::value(req);
  body["comm"] = picojson::value(comm);
  std::string text;
  if (!postJson("https://u.y.qq.com/cgi-bin/musicu.fcg", picojson::value(body).serialize(),
                text))
    return false;
  picojson::value v;
  if (!picojson::parse(v, text).empty()) return false;
  const picojson::value* r = member(v, "req_1");
  const picojson::value* data = r ? member(*r, "data") : nullptr;
  const picojson::value* list = data ? member(*data, "songlist") : nullptr;
  if (!list || !list->is<picojson::array>()) return false;
  out.clear();
  for (const auto& s : list->get<picojson::array>()) {
    QqTrack t;
    t.mid = sfield(s, "mid");
    t.songId = (long long)ifield(s, "id");
    if (t.songId <= 0) t.songId = (long long)ifield(s, "songid");
    const picojson::value* file = member(s, "file");
    t.mediaMid = file ? sfield(*file, "media_mid") : std::string();
    if (t.mediaMid.empty()) t.mediaMid = t.mid;
    t.title = sfield(s, "name");
    t.interval = ifield(s, "interval");
    const picojson::value* album = member(s, "album");
    if (album) {
      t.album = sfield(*album, "name");
      t.albumMid = sfield(*album, "mid");
    }
    const picojson::value* singer = member(s, "singer");
    if (singer && singer->is<picojson::array>() && !singer->get<picojson::array>().empty())
      t.artist = sfield(singer->get<picojson::array>()[0], "name");
    if (t.mid.empty() || t.title.empty()) continue;
    out.push_back(t);
    if ((int)out.size() >= limit) break;
  }
  std::fprintf(stderr, "[qq] playlist %lld [%d..%d]: %zu tracks\n", id, offset, offset + limit,
               out.size());
  return !out.empty();
}

bool QqClient::fetchVkey(QqTrack& track) {
  static const struct {
    const char* q;
    const char* ext;
    const char* label;
  } qualities[] = {{"M800", ".mp3", "HQ 320K"},
                   {"M500", ".mp3", "128K"},
                   {"C400", ".m4a", "AAC"}};
  static const int highOrder[] = {0, 1, 2};
  static const int standardOrder[] = {1, 0, 2};
  static const int aacOrder[] = {2, 0, 1};
  const int* order = quality_ == 1 ? standardOrder : (quality_ == 2 ? aacOrder : highOrder);
  for (int qi = 0; qi < 3; ++qi) {
    const auto& q = qualities[order[qi]];
    std::string filename = std::string(q.q) + track.mediaMid + q.ext;
    picojson::object param;
    param["filename"] = picojson::value(picojson::array{picojson::value(filename)});
    param["guid"] = picojson::value("10000");
    param["songmid"] = picojson::value(picojson::array{picojson::value(track.mid)});
    param["songtype"] = picojson::value(picojson::array{picojson::value(0.0)});
    param["uin"] = picojson::value(uin_);
    param["loginflag"] = picojson::value(1.0);
    param["platform"] = picojson::value("20");
    picojson::object req;
    req["module"] = picojson::value("vkey.GetVkeyServer");
    req["method"] = picojson::value("CgiGetVkey");
    req["param"] = picojson::value(param);
    picojson::object comm;
    comm["uin"] = picojson::value(uin_);
    comm["format"] = picojson::value("json");
    comm["ct"] = picojson::value(24.0);
    comm["cv"] = picojson::value(0.0);
    picojson::object body;
    body["req_1"] = picojson::value(req);
    body["loginUin"] = picojson::value(uin_);
    body["comm"] = picojson::value(comm);
    std::string text;
    if (!postJson("https://u.y.qq.com/cgi-bin/musicu.fcg", picojson::value(body).serialize(),
                  text)) {
      continue;
    }
    picojson::value v;
    if (!picojson::parse(v, text).empty()) continue;
    const picojson::value* r = member(v, "req_1");
    const picojson::value* data = r ? member(*r, "data") : nullptr;
    const picojson::value* mu = data ? member(*data, "midurlinfo") : nullptr;
    if (!mu || !mu->is<picojson::array>() || mu->get<picojson::array>().empty()) continue;
    const auto& info = mu->get<picojson::array>()[0];
    std::string purl = sfield(info, "purl");
    if (purl.empty()) continue;
    std::string sip;
    const picojson::value* sipv = data ? member(*data, "sip") : nullptr;
    if (sipv && sipv->is<picojson::array>() && !sipv->get<picojson::array>().empty())
      sip = sv(sipv->get<picojson::array>()[0]);
    track.audioUrl = (purl.rfind("http", 0) == 0) ? purl : sip + purl;
    track.quality = q.label;
    std::fprintf(stderr, "[qq] vkey %s %s (%s) purl=%zu\n", q.q, track.title.c_str(),
                 q.label, track.audioUrl.size());
    return true;
  }
  std::fprintf(stderr, "[qq] vkey failed for %s\n", track.title.c_str());
  return false;
}

namespace {
std::string base64Decode(const std::string& in) {
  auto val = [](unsigned char c) -> int {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
  };
  std::string out;
  int buf = 0, bits = 0;
  for (unsigned char c : in) {
    int d = val(c);
    if (d < 0) continue;
    buf = (buf << 6) | d;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out += (char)((buf >> bits) & 0xFF);
    }
  }
  return out;
}
}  // namespace

bool QqClient::fetchLyric(QqTrack& track) {
  std::string path = dataDir_ + "/lyric-" + track.mid + ".lrc";
  std::string transPath = dataDir_ + "/lyric-" + track.mid + ".trans.lrc";
  auto fetchTrans = [&]() {
    if (track.songId <= 0 || fileSize(transPath) > 8) return;
    picojson::object lp;
    lp["songMID"] = picojson::value(track.mid);
    lp["songID"] = picojson::value((double)track.songId);
    lp["type"] = picojson::value(1.0);
    lp["trans"] = picojson::value(1.0);
    picojson::object lr;
    lr["module"] = picojson::value("music.musichallSong.PlayLyricInfo");
    lr["method"] = picojson::value("GetPlayLyricInfo");
    lr["param"] = picojson::value(lp);
    picojson::object lb;
    lb["req_1"] = picojson::value(lr);
    std::string lt;
    if (!postJson("https://u.y.qq.com/cgi-bin/musicu.fcg", picojson::value(lb).serialize(), lt))
      return;
    picojson::value lv;
    if (!picojson::parse(lv, lt).empty()) return;
    const picojson::value* lresp = member(lv, "req_1");
    const picojson::value* ldata = lresp ? member(*lresp, "data") : nullptr;
    if (!ldata) return;
    std::string tr = sfield(*ldata, "trans");
    if (tr.empty()) return;
    if (tr.find('[') == std::string::npos) tr = base64Decode(tr);
    std::ofstream tf(transPath, std::ios::binary);
    tf << tr;
    track.transPath = transPath;
  };
  if (fileSize(path) > 8) {
    track.lyricPath = path;
    if (fileSize(transPath) > 8)
      track.transPath = transPath;
    else
      fetchTrans();
    return true;
  }
  char url[768];
  std::snprintf(url, sizeof url,
                "https://c.y.qq.com/lyric/fcgi-bin/fcg_query_lyric_new.fcg?songmid=%s"
                "&format=json&nobase64=1&g_tk=5381&loginUin=0&hostUin=0&inCharset=utf8"
                "&outCharset=utf-8&notice=0&platform=yqq&needNewCode=0",
                track.mid.c_str());
  std::string text;
  if (!getJson(url, text)) return false;
  picojson::value v;
  if (!picojson::parse(v, text).empty()) {
    std::fprintf(stderr, "[qq] daily diss parse failed\n");
    return false;
  }
  std::string lyric = htmlUnescape(sfield(v, "lyric"));
  if (lyric.empty()) return false;
  {
    std::ofstream f(path, std::ios::binary);
    f << lyric;
  }
  track.lyricPath = path;
  std::string trans = htmlUnescape(sfield(v, "trans"));
  if (trans.empty()) {
    fetchTrans();
  } else {
    if (trans.find('[') == std::string::npos) trans = base64Decode(trans);
    std::ofstream tf(transPath, std::ios::binary);
    tf << trans;
    track.transPath = transPath;
  }
  std::fprintf(stderr, "[qq] lyric %s %zu bytes, trans %lld bytes\n", track.title.c_str(),
               lyric.size(), (long long)fileSize(transPath));
  return true;
}

bool QqClient::fetchCover(QqTrack& track) {
  std::string path = dataDir_ + "/cover-" + track.mid + ".jpg";
  if (fileSize(path) > 2048) {
    track.coverPath = path;
    return true;
  }
  if (track.albumMid.empty()) return false;
  std::string url =
      "https://y.qq.com/music/photo_new/T002R500x500M000" + track.albumMid + ".jpg";
  if (!getFile(url, path, true) || fileSize(path) < 2048) {
    ::remove(path.c_str());
    return false;
  }
  track.coverPath = path;
  std::fprintf(stderr, "[qq] cover %s %ld bytes\n", track.title.c_str(), fileSize(path));
  return true;
}

bool QqClient::refreshSession() {
  const std::string loginPath = dataDir_ + "/qq-login.json";
  std::string raw = slurp(loginPath);
  if (raw.empty()) return false;
  picojson::value root;
  if (!picojson::parse(root, raw).empty()) return false;
  const picojson::value* d = member(root, "req_1");
  d = d ? member(*d, "data") : nullptr;
  if (!d) d = member(root, "data");
  if (!d) return false;
  std::string oldKey = sfield(*d, "musickey");
  if (oldKey.empty()) return false;
  picojson::object param;
  param["openid"] = picojson::value(sfield(*d, "openid"));
  param["access_token"] = picojson::value(sfield(*d, "access_token"));
  param["refresh_token"] = picojson::value(sfield(*d, "refresh_token"));
  param["expired_in"] = picojson::value((double)ifield(*d, "expired_at"));
  param["musicid"] = picojson::value((double)ifield(*d, "musicid"));
  param["musickey"] = picojson::value(oldKey);
  param["refresh_key"] = picojson::value(sfield(*d, "refresh_key"));
  param["loginMode"] = picojson::value(2.0);
  picojson::object req;
  req["module"] = picojson::value("music.login.LoginServer");
  req["method"] = picojson::value("Login");
  req["param"] = picojson::value(param);
  picojson::object comm;
  comm["tmeLoginType"] = picojson::value(2.0);
  comm["uin"] = picojson::value(uin_);
  comm["format"] = picojson::value("json");
  comm["ct"] = picojson::value(24.0);
  comm["cv"] = picojson::value(0.0);
  picojson::object body;
  body["req_1"] = picojson::value(req);
  body["comm"] = picojson::value(comm);
  std::string text;
  if (!postJson("https://u.y.qq.com/cgi-bin/musicu.fcg", picojson::value(body).serialize(),
                text)) {
    std::fprintf(stderr, "[qq] session refresh request failed\n");
    return false;
  }
  picojson::value resp;
  if (!picojson::parse(resp, text).empty()) return false;
  const picojson::value* nd = member(resp, "req_1");
  nd = nd ? member(*nd, "data") : nullptr;
  if (!nd) nd = member(resp, "data");
  if (!nd) return false;
  std::string newKey = sfield(*nd, "musickey");
  if (newKey.empty()) {
    std::fprintf(stderr, "[qq] session refresh returned no musickey\n");
    return false;
  }
  // Rewrite the cookie jar values that the vkey request uses.
  std::string jarText = slurp(jar_);
  std::stringstream in(jarText), out;
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line[0] != '#') {
      std::vector<std::string> cols;
      std::stringstream ss(line);
      std::string c;
      while (std::getline(ss, c, '\t')) cols.push_back(c);
      if (cols.size() >= 7) {
        if (cols[5] == "qqmusic_key" || cols[5] == "qm_keyst") cols[6] = newKey;
        if (cols[5] == "psrf_musickey_createtime")
          cols[6] = std::to_string((long long)time(nullptr));
        std::string rebuilt;
        for (size_t i = 0; i < cols.size(); ++i) {
          if (i) rebuilt += '\t';
          rebuilt += cols[i];
        }
        out << rebuilt << "\n";
        continue;
      }
    }
    out << line << "\n";
  }
  {
    std::ofstream f(jar_, std::ios::binary);
    f << out.str();
  }
  {
    std::ofstream f(loginPath, std::ios::binary);
    f << text;
  }
  std::fprintf(stderr, "[qq] session refreshed (%zu -> %zu)\n", oldKey.size(),
               newKey.size());
  return true;
}

bool QqClient::prepare(QqTrack& track) {
  if (!haveLogin()) return false;
  bool ok = true;
  if (track.audioUrl.empty()) {
    ok = fetchVkey(track) && ok;
    if (!ok && refreshSession()) {
      track.audioUrl.clear();
      ok = fetchVkey(track);
    }
  }
  if (track.lyricPath.empty()) fetchLyric(track);
  if (track.coverPath.empty()) fetchCover(track);
  return ok;
}

}  // namespace qq
