#include "bottom_screen.h"
#include "gear_icon.h"
#include "stb_image.h"
#include "user_icon.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <tuple>


namespace qq {
namespace {
const SDL_Color kBg{10, 11, 16, 255};
const SDL_Color kPanel{17, 19, 25, 255};
const SDL_Color kLine{255, 255, 255, 26};
const SDL_Color kText{238, 241, 243, 255};
const SDL_Color kDim{150, 156, 165, 255};
const SDL_Color kAccent{92, 225, 160, 255};

void fillRect(SDL_Renderer* r, SDL_Rect b, SDL_Color c) {
  SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
  SDL_RenderFillRect(r, &b);
}

// Anti-aliased rounded shapes.  The mask is supersampled 4x4 once per shape and
// cached; the white RGBA texture is tinted per draw.
SDL_Texture* roundedMask(SDL_Renderer* r, int w, int h, int rad, int thickness) {
  static std::map<std::tuple<int, int, int, int>, SDL_Texture*> cache;
  if (w <= 0 || h <= 0) return nullptr;
  rad = std::max(0, std::min(rad, std::min(w, h) / 2));
  auto key = std::make_tuple(w, h, rad, thickness);
  auto it = cache.find(key);
  if (it != cache.end()) return it->second;
  SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
  if (!s) return nullptr;
  SDL_LockSurface(s);
  const float hw = w * 0.5f, hh = h * 0.5f, rr = (float)rad;
  for (int y = 0; y < h; ++y) {
    Uint32* row = (Uint32*)((Uint8*)s->pixels + (size_t)y * s->pitch);
    for (int x = 0; x < w; ++x) {
      int hit = 0;
      for (int sy = 0; sy < 4; ++sy) {
        for (int sx = 0; sx < 4; ++sx) {
          float px = x + (sx + 0.5f) * 0.25f;
          float py = y + (sy + 0.5f) * 0.25f;
          float qx = std::fabs(px - hw) - (hw - rr);
          float qy = std::fabs(py - hh) - (hh - rr);
          float ax = std::max(qx, 0.0f), ay = std::max(qy, 0.0f);
          float d = std::sqrt(ax * ax + ay * ay) + std::min(std::max(qx, qy), 0.0f) - rr;
          bool in = thickness <= 0 ? (d <= 0.35f)
                                   : (d <= 0.35f && d >= -(float)thickness - 0.35f);
          if (in) ++hit;
        }
      }
      int a = (hit * 255 + 8) / 16;
      row[x] = SDL_MapRGBA(s->format, 255, 255, 255, (Uint8)a);
    }
  }
  SDL_UnlockSurface(s);
  SDL_Texture* tex = SDL_CreateTextureFromSurface(r, s);
  SDL_FreeSurface(s);
  if (tex) SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
  cache[key] = tex;
  return tex;
}

void roundRect(SDL_Renderer* r, SDL_Rect b, int rad, SDL_Color c) {
  SDL_Texture* tex = roundedMask(r, b.w, b.h, rad, 0);
  if (!tex) return;
  SDL_SetTextureColorMod(tex, c.r, c.g, c.b);
  SDL_SetTextureAlphaMod(tex, c.a);
  SDL_RenderCopy(r, tex, nullptr, &b);
}

void roundOutline(SDL_Renderer* r, SDL_Rect b, int rad, SDL_Color c, int alpha = 255,
                  int thickness = 2) {
  SDL_Texture* tex = roundedMask(r, b.w, b.h, rad, thickness);
  if (!tex) return;
  SDL_SetTextureColorMod(tex, c.r, c.g, c.b);
  SDL_SetTextureAlphaMod(tex, (Uint8)std::max(0, std::min(255, alpha)));
  SDL_RenderCopy(r, tex, nullptr, &b);
}

uint32_t nextCp(const std::string& s, size_t& i) {
  unsigned char c = static_cast<unsigned char>(s[i++]);
  if (c < 0x80) return c;
  int extra = (c >= 0xF0) ? 3 : (c >= 0xE0) ? 2 : 1;
  uint32_t cp = c & (uint32_t)(0x3F >> extra);
  for (int k = 0; k < extra && i < s.size(); ++k) cp = (cp << 6) | (s[i++] & 0x3F);
  return cp;
}

bool needKr(uint32_t cp) {
  return (cp >= 0x1100 && cp <= 0x11FF) || (cp >= 0x3130 && cp <= 0x318F) ||
         (cp >= 0xA960 && cp <= 0xA97F) || (cp >= 0xAC00 && cp <= 0xD7A3) ||
         (cp >= 0x3040 && cp <= 0x30FF) || (cp >= 0x31F0 && cp <= 0x31FF) ||
         (cp >= 0x3190 && cp <= 0x319F) || (cp >= 0xFF66 && cp <= 0xFF9F);
}

void circle(SDL_Renderer* r, int cx, int cy, int rad, SDL_Color c) {
  SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
  for (int y = -rad; y <= rad; ++y) {
    int w = (int)std::lround(std::sqrt((double)(rad * rad - y * y)));
    SDL_Rect row{cx - w, cy + y, w * 2 + 1, 1};
    SDL_RenderFillRect(r, &row);
  }
}

// Scanline fill for the heart/gear icons (concave polygons included).
void fillPoly(SDL_Renderer* r, const std::vector<std::pair<int, int>>& pts, SDL_Color c) {
  if (pts.size() < 3) return;
  int minY = pts[0].second, maxY = pts[0].second;
  for (auto& p : pts) {
    minY = std::min(minY, p.second);
    maxY = std::max(maxY, p.second);
  }
  SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
  std::vector<int> xs;
  for (int y = minY; y <= maxY; ++y) {
    xs.clear();
    for (size_t i = 0; i < pts.size(); ++i) {
      auto a = pts[i];
      auto b = pts[(i + 1) % pts.size()];
      if (a.second == b.second) continue;
      int lo = std::min(a.second, b.second), hi = std::max(a.second, b.second);
      if (y < lo || y >= hi) continue;
      double t = (double)(y - a.second) / (double)(b.second - a.second);
      xs.push_back((int)std::lround(a.first + t * (b.first - a.first)));
    }
    std::sort(xs.begin(), xs.end());
    for (size_t i = 0; i + 1 < xs.size(); i += 2) {
      SDL_Rect row{xs[i], y, xs[i + 1] - xs[i] + 1, 1};
      SDL_RenderFillRect(r, &row);
    }
  }
}
}  // namespace

BottomScreen::~BottomScreen() {
  for (auto& kv : texts_)
    if (kv.second.t) SDL_DestroyTexture(kv.second.t);
  for (auto& kv : fonts_)
    if (kv.second) TTF_CloseFont(kv.second);
  for (auto& kv : krFonts_)
    if (kv.second) TTF_CloseFont(kv.second);
  if (base_) TTF_CloseFont(base_);
  if (gearTex_) SDL_DestroyTexture(gearTex_);
  if (userIconTex_) SDL_DestroyTexture(userIconTex_);
  if (avatarTex_) SDL_DestroyTexture(avatarTex_);
}

bool BottomScreen::init(SDL_Renderer* ren, const std::string& fontPath,
                        const std::string& krPath) {
  ren_ = ren;
  fontPath_ = fontPath;
  krPath_ = krPath;
  base_ = TTF_OpenFont(fontPath_.c_str(), 24);
  if (!base_) {
    std::fprintf(stderr, "[bottom] font failed: %s\n", fontPath_.c_str());
    return false;
  }
  {
    std::vector<unsigned char> rgba(48 * 48 * 4);
    for (int i = 0; i < 48 * 48; ++i) {
      rgba[i * 4 + 0] = 255;
      rgba[i * 4 + 1] = 255;
      rgba[i * 4 + 2] = 255;
      rgba[i * 4 + 3] = kGearMask[i];
    }
    gearTex_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, 48,
                                 48);
    if (gearTex_) {
      SDL_UpdateTexture(gearTex_, nullptr, rgba.data(), 48 * 4);
      SDL_SetTextureBlendMode(gearTex_, SDL_BLENDMODE_BLEND);
    }
  }
  {
    std::vector<unsigned char> rgba(64 * 64 * 4);
    for (int i = 0; i < 64 * 64; ++i) {
      rgba[i * 4 + 0] = 255;
      rgba[i * 4 + 1] = 255;
      rgba[i * 4 + 2] = 255;
      rgba[i * 4 + 3] = kUserMask[i];
    }
    userIconTex_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, 64,
                                     64);
    if (userIconTex_) {
      SDL_UpdateTexture(userIconTex_, nullptr, rgba.data(), 64 * 4);
      SDL_SetTextureBlendMode(userIconTex_, SDL_BLENDMODE_BLEND);
    }
  }
  return true;
}

TTF_Font* BottomScreen::font(int size) {
  auto it = fonts_.find(size);
  if (it != fonts_.end()) return it->second;
  TTF_Font* f = TTF_OpenFont(fontPath_.c_str(), size);
  if (!f) return base_;
  fonts_[size] = f;
  return f;
}

TTF_Font* BottomScreen::krFont(int size) {
  if (krPath_.empty()) return font(size);
  auto it = krFonts_.find(size);
  if (it != krFonts_.end()) return it->second ? it->second : font(size);
  TTF_Font* f = TTF_OpenFont(krPath_.c_str(), size);
  if (!f) {
    krPath_.clear();
    return font(size);
  }
  krFonts_[size] = f;
  return f;
}

void BottomScreen::textRuns(const std::string& s, int size, std::vector<Run>& out) {
  out.clear();
  size_t i = 0;
  while (i < s.size()) {
    size_t start = i;
    uint32_t cp = nextCp(s, i);
    TTF_Font* f = needKr(cp) ? krFont(size) : font(size);
    if (!f) f = font(size);
    if (!f) return;
    if (!out.empty() && out.back().font == f) out.back().text.append(s, start, i - start);
    else out.push_back({s.substr(start, i - start), f});
  }
}

SDL_Texture* BottomScreen::text(const std::string& s, int size) {
  std::string key = std::to_string(size) + "|" + s;
  auto it = texts_.find(key);
  if (it != texts_.end()) return it->second.t;
  std::vector<Run> rs;
  textRuns(s, size, rs);
  if (rs.empty()) return nullptr;
  SDL_Surface* composed = nullptr;
  if (rs.size() == 1) {
    composed = TTF_RenderUTF8_Blended(rs[0].font, rs[0].text.c_str(), kText);
  } else {
    struct Part { SDL_Surface* surf; TTF_Font* font; };
    std::vector<Part> parts;
    int totalW = 0, maxH = 0, maxAscent = 0;
    for (const Run& r : rs) {
      SDL_Surface* p = TTF_RenderUTF8_Blended(r.font, r.text.c_str(), kText);
      if (!p) continue;
      parts.push_back({p, r.font});
      totalW += p->w;
      maxH = std::max(maxH, p->h);
      maxAscent = std::max(maxAscent, TTF_FontAscent(r.font));
    }
    if (!parts.empty()) {
      composed = SDL_CreateRGBSurfaceWithFormat(0, totalW, maxH, 32, SDL_PIXELFORMAT_RGBA32);
      if (composed) {
        SDL_FillRect(composed, nullptr, 0);
        int x = 0;
        for (const Part& part : parts) {
          int y = std::max(0, maxAscent - TTF_FontAscent(part.font));
          SDL_Rect dst{x, y, part.surf->w, part.surf->h};
          SDL_BlitSurface(part.surf, nullptr, composed, &dst);
          x += part.surf->w;
          SDL_FreeSurface(part.surf);
        }
      } else {
        for (const Part& part : parts) SDL_FreeSurface(part.surf);
      }
    }
  }
  if (!composed) return nullptr;
  Tex t;
  t.w = composed->w;
  t.h = composed->h;
  t.t = SDL_CreateTextureFromSurface(ren_, composed);
  SDL_FreeSurface(composed);
  if (!t.t) return nullptr;
  if (texts_.size() > 256) {
    for (auto& kv : texts_) SDL_DestroyTexture(kv.second.t);
    texts_.clear();
  }
  texts_[key] = t;
  return t.t;
}

int BottomScreen::textWidth(const std::string& s, int size) {
  std::vector<Run> rs;
  textRuns(s, size, rs);
  int w = 0;
  for (const Run& r : rs) {
    int rw = 0, rh = 0;
    if (TTF_SizeUTF8(r.font, r.text.c_str(), &rw, &rh) == 0) w += rw;
  }
  return w;
}

std::string BottomScreen::fit(const std::string& s, int size, int maxW) {
  if (textWidth(s, size) <= maxW) return s;
  std::string out = s;
  while (!out.empty() && textWidth(out + "…", size) > maxW) out.pop_back();
  return out + "…";
}

void BottomScreen::clearAvatar() {
  if (avatarTex_) SDL_DestroyTexture(avatarTex_);
  avatarTex_ = nullptr;
}

void BottomScreen::setAvatar(const std::string& path) {
  clearAvatar();
  if (path.empty()) return;
  int w = 0, h = 0, n = 0;
  unsigned char* data = stbi_load(path.c_str(), &w, &h, &n, 4);
  if (!data) return;
  int side = std::min(w, h);
  int ox = (w - side) / 2, oy = (h - side) / 2;
  std::vector<unsigned char> out((size_t)side * side * 4);
  for (int y = 0; y < side; ++y) {
    for (int x = 0; x < side; ++x) {
      const unsigned char* p = data + ((size_t)(y + oy) * w + (x + ox)) * 4;
      float dx = (x - side / 2.0f) / (side / 2.0f);
      float dy = (y - side / 2.0f) / (side / 2.0f);
      float d = dx * dx + dy * dy;
      int a = p[3];
      if (d > 1.0f) a = 0;
      else if (d > 0.86f) a = (int)(a * (1.0f - (d - 0.86f) / 0.14f));
      size_t o = ((size_t)y * side + x) * 4;
      out[o + 0] = p[0];
      out[o + 1] = p[1];
      out[o + 2] = p[2];
      out[o + 3] = (unsigned char)std::max(0, std::min(255, a));
    }
  }
  stbi_image_free(data);
  avatarTex_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, side,
                                side);
  if (avatarTex_) {
    SDL_UpdateTexture(avatarTex_, nullptr, out.data(), side * 4);
    SDL_SetTextureBlendMode(avatarTex_, SDL_BLENDMODE_BLEND);
  }
}

void BottomScreen::draw(const Song& song, double pos, bool playing, const std::string& mode,
                        int tab, const std::vector<PlaylistView>& playlists,
                        int playlistScroll, int brightness, int volume, int sleepMinutes,
                        double lyricOffset, bool loadingMore, int queueMenuRow, int queueDragRow,
                        bool loggedIn, const std::string& accountName, bool logoutConfirm,
                        const std::vector<Song>& queue, int cur) {
  fillRect(ren_, SDL_Rect{0, 0, kWidth, kHeight}, kBg);

  // Left icon tab bar.  The header strip keeps the normal page background; the bar starts
  // below the header rule.  Active tabs use only a slim accent bar + accent icon (no fill).
  {
    const int tbW = 56;
    const SDL_Color tabBg{22, 25, 34, 255};
    fillRect(ren_, SDL_Rect{0, 64, tbW, kHeight - 64}, tabBg);
    fillRect(ren_, SDL_Rect{tbW, 64, 1, kHeight - 64}, kLine);
    auto tabTri = [&](int cx, int cy, int s, SDL_Color c) {
      SDL_SetRenderDrawColor(ren_, c.r, c.g, c.b, c.a);
      for (int dy = -s; dy <= s; ++dy) {
        int right = cx + s - 2 * std::abs(dy);
        SDL_Rect row{cx - s, cy + dy, right - (cx - s), 1};
        SDL_RenderFillRect(ren_, &row);
      }
    };
    // Every icon lives in a 24x24 box: x=16..40, so the left/right margins are both 16px.
    auto heart = [&](int cx, int cy, SDL_Color c) {
      const std::vector<std::pair<int, int>> pts = {
          {cx, cy - 8},     {cx - 4, cy - 12}, {cx - 8, cy - 12},  {cx - 11, cy - 9},
          {cx - 12, cy - 4}, {cx - 10, cy + 1}, {cx - 6, cy + 6},   {cx, cy + 12},
          {cx + 6, cy + 6},  {cx + 10, cy + 1}, {cx + 12, cy - 4},  {cx + 11, cy - 9},
          {cx + 8, cy - 12}, {cx + 4, cy - 12}};
      fillPoly(ren_, pts, c);
    };
    // First icon's top edge (y=86) aligns with the quality/format capsules' top edge.
    const int ys[4] = {98, 178, 258, 338};
    for (int i = 0; i < 4; ++i) {
      const int cy = ys[i];
      SDL_Color c = tab == i ? kAccent : kDim;
      if (i == 0) {
        tabTri(28, cy, 12, c);
      } else if (i == 1) {
        SDL_Rect cal{16, cy - 10, 24, 21};
        SDL_SetRenderDrawColor(ren_, c.r, c.g, c.b, c.a);
        SDL_RenderDrawRect(ren_, &cal);
        fillRect(ren_, SDL_Rect{16, cy - 10, 24, 6}, c);
        fillRect(ren_, SDL_Rect{20, cy - 12, 2, 6}, c);
        fillRect(ren_, SDL_Rect{34, cy - 12, 2, 6}, c);
        fillRect(ren_, SDL_Rect{22, cy + 1, 3, 3}, c);
        fillRect(ren_, SDL_Rect{30, cy + 1, 3, 3}, c);
      } else if (i == 2) {
        heart(28, cy, c);
      } else {
        for (int k = 0; k < 3; ++k) {
          fillRect(ren_, SDL_Rect{16, cy - 9 + k * 8, 5, 2}, c);
          fillRect(ren_, SDL_Rect{24, cy - 9 + k * 8, 16, 2}, c);
        }
        circle(ren_, 34, cy + 8, 3, c);
        fillRect(ren_, SDL_Rect{36, cy - 2, 2, 11}, c);
        fillRect(ren_, SDL_Rect{36, cy - 2, 4, 2}, c);
      }
    }
    // 热歌榜 tab: bar-chart icon, above the bottom settings gear.
    {
      const int cy = 418;
      SDL_Color hc = tab == 5 ? kAccent : kDim;
      const int h[3] = {10, 20, 14};
      for (int i = 0; i < 3; ++i)
        fillRect(ren_, SDL_Rect{17 + i * 8, cy + 10 - h[i], 5, h[i]}, hc);
    }

    // Proper toothed gear, bottom exactly at 736 (same as playlist/status bar).
    // The reference gear, rendered from a 48x48 alpha mask into the same 24x24 box.
    const bool gearActive = tab == 4;
    SDL_Color gc = gearActive ? kAccent : kDim;
    if (gearTex_) {
      SDL_SetTextureColorMod(gearTex_, gc.r, gc.g, gc.b);
      SDL_SetTextureAlphaMod(gearTex_, 255);
      SDL_Rect dst{16, 700, 24, 24};
      SDL_RenderCopy(ren_, gearTex_, nullptr, &dst);
      SDL_SetTextureColorMod(gearTex_, 255, 255, 255);
    } else {
      circle(ren_, 28, 712, 9, gc);
      circle(ren_, 28, 712, 4, tabBg);
    }
  }

  // Full-page tabs: playlists / settings (the tab bar stays visible).
  if (tab == 3 || tab == 4) {
    auto labelPage = [&](const std::string& t, int x, int y, int size, SDL_Color c) {
      auto* tex = text(t, size);
      if (!tex) return;
      int w = 0, h = 0;
      SDL_QueryTexture(tex, nullptr, nullptr, &w, &h);
      SDL_SetTextureColorMod(tex, c.r, c.g, c.b);
      SDL_Rect dst{x, y, w, h};
      SDL_RenderCopy(ren_, tex, nullptr, &dst);
      SDL_SetTextureColorMod(tex, 255, 255, 255);
    };
    labelPage(tab == 3 ? "收藏歌单" : "设置", 76, 22, 22, kText);
    labelPage("RG DS Plus", kWidth - 48 - textWidth("RG DS Plus", 14), 25, 14, kDim);
    fillRect(ren_, SDL_Rect{0, 63, kWidth, 1}, kLine);
    if (tab == 3) roundRect(ren_, SDL_Rect{88, 88, 888, 600}, 18, kPanel);
    if (tab == 3) {
      labelPage("收藏歌单", 120, 112, 26, kText);
      char pc[32];
      std::snprintf(pc, sizeof pc, "%zu 个", playlists.size());
      labelPage(pc, 956 - textWidth(pc, 14), 122, 14, kDim);
      if (playlists.empty()) {
        labelPage("暂无歌单，或加载失败", 120, 172, 18, kDim);
      } else {
        const int rows = 8, rowH = 62;
        int maxStart = std::max(0, (int)playlists.size() - rows);
        int start = std::max(0, std::min(playlistScroll, maxStart));
        int y = 160;
        for (int i = start; i < (int)playlists.size() && i < start + rows; ++i, y += rowH) {
          SDL_Rect row{108, y, 848, rowH - 8};
          roundRect(ren_, row, 12, SDL_Color{23, 26, 34, 255});
          char idx[8];
          std::snprintf(idx, sizeof idx, "%02d", i + 1);
          labelPage(idx, 128, y + 17, 14, kDim);
          labelPage(fit(playlists[i].title, 18, 650), 174, y + 10, 18, kText);
          labelPage(fit(playlists[i].subtitle, 13, 650), 174, y + 35, 13, kDim);
          labelPage("›", 930, y + 12, 22, kDim);
        }
      }
    } else {
      const int valueRight = 976;
      labelPage("显示", 76, 90, 16, kAccent);
      labelPage("亮度", 76, 132, 17, kText);
      const int sx = 260, sw = 640, sy = 140;
      roundRect(ren_, SDL_Rect{sx, sy, sw, 8}, 4, SDL_Color{40, 43, 52, 255});
      roundRect(ren_, SDL_Rect{sx, sy, std::max(1, sw * brightness / 100), 8}, 4, kAccent);
      circle(ren_, sx + sw * brightness / 100, sy + 4, 9, SDL_Color{235, 245, 238, 255});
      char val[16];
      const int vh = TTF_FontHeight(font(16));
      std::snprintf(val, sizeof val, "%d%%", brightness);
      labelPage(val, valueRight - textWidth(val, 16), sy + 4 - vh / 2, 16, kDim);

      labelPage("声音", 76, 200, 16, kAccent);
      labelPage("音量", 76, 242, 17, kText);
      const int vy = 250;
      roundRect(ren_, SDL_Rect{sx, vy, sw, 8}, 4, SDL_Color{40, 43, 52, 255});
      roundRect(ren_, SDL_Rect{sx, vy, std::max(1, sw * volume / 100), 8}, 4, kAccent);
      circle(ren_, sx + sw * volume / 100, vy + 4, 9, SDL_Color{235, 245, 238, 255});
      std::snprintf(val, sizeof val, "%d%%", volume);
      labelPage(val, valueRight - textWidth(val, 16), vy + 4 - vh / 2, 16, kDim);

      labelPage("账号", 76, 310, 16, kAccent);
      const int rowY = 352;
      if (loggedIn && avatarTex_) {
        SDL_Rect av{76, rowY, 52, 52};
        SDL_RenderCopy(ren_, avatarTex_, nullptr, &av);
      } else {
        circle(ren_, 102, rowY + 26, 26, SDL_Color{33, 37, 47, 255});
        if (userIconTex_) {
          SDL_SetTextureColorMod(userIconTex_, 130, 136, 146);
          SDL_Rect av{86, rowY + 10, 32, 32};
          SDL_RenderCopy(ren_, userIconTex_, nullptr, &av);
          SDL_SetTextureColorMod(userIconTex_, 255, 255, 255);
        }
      }
      if (loggedIn) {
        labelPage(fit(accountName, 18, 380), 142, rowY + 1, 18, kText);
        labelPage("已登录 QQ 音乐", 142, rowY + 29, 13, kDim);
      } else {
        labelPage("未登录", 142, rowY + 1, 18, kText);
        labelPage("QQ 音乐账号尚未登录", 142, rowY + 29, 13, kDim);
      }
      const int by = rowY + 4, bw2 = 180, bh2 = 44;
      roundRect(ren_, SDL_Rect{596, by, bw2, bh2}, 22,
                loggedIn ? SDL_Color{27, 30, 38, 255} : SDL_Color{26, 52, 40, 255});
      labelPage(loggedIn ? "切换账号" : "登录",
                596 + bw2 / 2 - textWidth(loggedIn ? "切换账号" : "登录", 17) / 2, by + 11,
                17, loggedIn ? kText : kAccent);
      roundRect(ren_, SDL_Rect{796, by, bw2, bh2}, 22, SDL_Color{27, 30, 38, 255});
      labelPage("退出登录", 796 + bw2 / 2 - textWidth("退出登录", 17) / 2, by + 11, 17,
                loggedIn ? kDim : SDL_Color{90, 94, 104, 255});

      labelPage("音频", 76, 450, 16, kAccent);
      labelPage("音频输出", 76, 484, 16, kText);
      labelPage("ALSA / aw88166", valueRight - textWidth("ALSA / aw88166", 16), 484, 16, kDim);
      labelPage("播放音质", 76, 520, 16, kText);
      labelPage("VIP 320K", valueRight - textWidth("VIP 320K", 16), 520, 16, kDim);

      labelPage("睡眠定时", 76, 580, 16, kAccent);
      const char* sleepLabels[6] = {"关闭", "15 分", "30 分", "60 分", "90 分", "120 分"};
      const int sleepVals[6] = {0, 15, 30, 60, 90, 120};
      for (int i = 0; i < 6; ++i) {
        int bx = 76 + i * 151, bw = (i == 5) ? 145 : 143, byy = 622, bh = 44;
        bool on = sleepMinutes == sleepVals[i];
        roundRect(ren_, SDL_Rect{bx, byy, bw, bh}, 22,
                  on ? SDL_Color{26, 52, 40, 255} : SDL_Color{27, 30, 38, 255});
        labelPage(sleepLabels[i], bx + bw / 2 - textWidth(sleepLabels[i], 15) / 2, byy + 12,
                  15, on ? kAccent : kDim);
      }

      if (logoutConfirm) {
        roundRect(ren_, SDL_Rect{292, 234, 440, 220}, 18, SDL_Color{20, 23, 31, 255});
        roundOutline(ren_, SDL_Rect{292, 234, 440, 220}, 18, SDL_Color{70, 76, 90, 255}, 255);
        labelPage("退出登录？", 348, 268, 24, kText);
        labelPage("退出后需要重新扫码登录", 348, 312, 15, kDim);
        roundRect(ren_, SDL_Rect{348, 366, 150, 44}, 22, SDL_Color{33, 37, 47, 255});
        labelPage("取消", 348 + 75 - textWidth("取消", 17) / 2, 377, 17, kText);
        roundRect(ren_, SDL_Rect{526, 366, 150, 44}, 22, SDL_Color{72, 38, 42, 255});
        labelPage("退出", 526 + 75 - textWidth("退出", 17) / 2, 377, 17, SDL_Color{240, 140, 140, 255});
      }
    }
    return;
  }

  fillRect(ren_, SDL_Rect{0, 63, kWidth, 1}, kLine);
  auto label = [&](const std::string& t, int x, int y, int size, SDL_Color c) {
    auto* tex = text(t, size);
    if (!tex) return;
    int w = 0, h = 0;
    SDL_QueryTexture(tex, nullptr, nullptr, &w, &h);
    SDL_SetTextureColorMod(tex, c.r, c.g, c.b);
    SDL_Rect dst{x, y, w, h};
    SDL_RenderCopy(ren_, tex, nullptr, &dst);
    SDL_SetTextureColorMod(tex, 255, 255, 255);
  };
  const char* tabName = tab == 1 ? "每日推荐"
                        : tab == 2 ? "我的红心"
                        : tab == 3 ? "收藏歌单"
                        : tab == 4 ? "设置"
                        : tab == 5 ? "热歌榜"
                                   : "正在播放";
  label(tabName, 76, 22, 18, kDim);
  label("RG DS Plus", kWidth - 48 - textWidth("RG DS Plus", 14), 25, 14, kDim);

  // Bitrate / format / online: one capsule per item, above the progress bar.
  {
    std::string quality = song.quality.empty() ? "HQ 320K" : song.quality;
    std::string fmt = (quality.find("AAC") != std::string::npos) ? "AAC" : "MP3";
    struct Item { std::string text; bool accent; };
    Item items[3] = {{quality, true}, {fmt, false}, {"在线", false}};
    int x = 76;
    const int y = 86, h = 30;
    for (const auto& item : items) {
      int tw = textWidth(item.text, 15);
      int w = tw + 24;
      roundRect(ren_, SDL_Rect{x, y, w, h}, h / 2,
                item.accent ? SDL_Color{28, 52, 40, 255} : kPanel);
      label(item.text, x + 12, y + 5, 15, item.accent ? kAccent : kDim);
      x += w + 8;
    }
  }

  // Transport icons (smaller than before).
  auto triangle = [&](int cx, int cy, int s, bool left, SDL_Color c) {
    SDL_SetRenderDrawColor(ren_, c.r, c.g, c.b, c.a);
    for (int dy = -s; dy <= s; ++dy) {
      int right = left ? cx + s : cx + s - 2 * std::abs(dy);
      int l = left ? cx - s + 2 * std::abs(dy) : cx - s;
      SDL_Rect row{l, cy + dy, right - l, 1};
      SDL_RenderFillRect(ren_, &row);
    }
  };
  auto prevIcon = [&](int cx, int cy, int s, SDL_Color c) {
    triangle(cx + 4, cy, s, true, c);
    fillRect(ren_, SDL_Rect{cx - s - 6, cy - s, 6, s * 2}, c);
  };
  auto nextIcon = [&](int cx, int cy, int s, SDL_Color c) {
    triangle(cx - 4, cy, s, false, c);
    fillRect(ren_, SDL_Rect{cx + s, cy - s, 6, s * 2}, c);
  };
  auto playIcon = [&](int cx, int cy, int s, SDL_Color c) {
    if (playing) {
      fillRect(ren_, SDL_Rect{cx - s / 2 - 5, cy - s, 9, s * 2}, c);
      fillRect(ren_, SDL_Rect{cx + s / 2 - 4, cy - s, 9, s * 2}, c);
    } else {
      triangle(cx, cy, s, false, c);
    }
  };

  circle(ren_, 332, 270, 46, kAccent);
  circle(ren_, 232, 270, 34, kPanel);
  circle(ren_, 432, 270, 34, kPanel);
  playIcon(332, 270, 22, SDL_Color{10, 22, 16, 255});
  prevIcon(232, 270, 14, kText);
  nextIcon(432, 270, 14, kText);

  // Progress: above the transport buttons.
  // Capsule progress, exactly as wide as the key-hint bar (76..560).
  const int px = 76, py = 136, pw = 484, ph = 8;
  roundRect(ren_, SDL_Rect{px, py, pw, ph}, ph / 2, SDL_Color{40, 43, 52, 255});
  double dur = song.duration > 0.1 ? song.duration : 1.0;
  int filled = (int)(std::max(0.0, std::min(1.0, pos / dur)) * pw);
  if (filled > 0) roundRect(ren_, SDL_Rect{px, py, filled, ph}, ph / 2, kAccent);
  int knobX = px + std::max(10, std::min(filled, pw - 10));
  circle(ren_, knobX, py + ph / 2, 10, SDL_Color{235, 245, 238, 255});
  auto fmt = [](double t, char* out, size_t n) {
    int s = (int)t;
    std::snprintf(out, n, "%d:%02d", s / 60, s % 60);
  };
  char t1[32], t2[32];
  fmt(pos, t1, sizeof t1);
  fmt(dur, t2, sizeof t2);
  label(t1, px, py + 20, 16, kDim);
  label(t2, px + pw - textWidth(t2, 16), py + 20, 16, kDim);

  // Play-order buttons: three icon buttons under the transport.
  auto loopIcon = [&](int cx, int cy, int w, int h, SDL_Color c, bool one) {
    SDL_SetRenderDrawColor(ren_, c.r, c.g, c.b, c.a);
    SDL_RenderDrawLine(ren_, cx - w / 2, cy - h / 2, cx + w / 2 - 3, cy - h / 2);
    SDL_RenderDrawLine(ren_, cx - w / 2 + 3, cy + h / 2, cx + w / 2, cy + h / 2);
    SDL_RenderDrawLine(ren_, cx + w / 2, cy - h / 2, cx + w / 2, cy + h / 2);
    SDL_RenderDrawLine(ren_, cx - w / 2, cy - h / 2, cx - w / 2, cy + h / 2);
    triangle(cx + w / 2, cy - h / 2, 4, false, c);
    triangle(cx - w / 2, cy + h / 2, 4, true, c);
    if (one) {
      char b[2] = {'1', 0};
      label(b, cx - 4, cy - 10, 14, c);
    }
  };
  auto orderButton = [&](int x, int w, bool active, int kind) {
    roundRect(ren_, SDL_Rect{x, 366, w, 48}, 24,
              active ? SDL_Color{26, 52, 40, 255} : kPanel);
    SDL_Color c = active ? kAccent : kDim;
    int cx = x + w / 2, cy = 390;
    if (kind == 0) {
      for (int i = 0; i < 3; ++i) {
        int lw = 20 - i * 4;
        fillRect(ren_, SDL_Rect{cx - lw / 2 - 8, cy - 8 + i * 8, lw, 2}, c);
      }
      triangle(cx + 20, cy, 5, false, c);
    } else if (kind == 1) {
      loopIcon(cx, cy, 26, 14, c, true);
    } else {
      loopIcon(cx, cy, 26, 14, c, false);
    }
  };
  // The three mode buttons fill the same 76..560 row as the progress/status bars.
  const int bw = (484 - 2 * 12) / 3;  // 153
  orderButton(76, bw, mode == "顺序播放", 0);
  orderButton(76 + bw + 12, bw, mode == "单曲循环", 1);
  orderButton(76 + 2 * (bw + 12), 484 - 2 * (bw + 12), mode == "列表循环", 2);

  // Lyric offset: three pill buttons, same footprint as before.
  {
    label("歌词偏移", 76, 458, 15, kDim);
    auto offsetCapsule = [&](int bx, const std::string& text, bool accent) {
      roundRect(ren_, SDL_Rect{bx, 450, 68, 34}, 17,
                accent ? SDL_Color{26, 52, 40, 255} : SDL_Color{27, 30, 38, 255});
      label(text, bx + (68 - textWidth(text, 14)) / 2, 458, 14,
            accent ? kAccent : kText);
    };
    offsetCapsule(200, "-0.5", false);
    char sbuf[16];
    std::snprintf(sbuf, sizeof sbuf, "%+.1fs", lyricOffset);
    offsetCapsule(278, sbuf, true);
    offsetCapsule(356, "+0.5", false);
  }

  // Right: queue / playlist, Bilinana-style.
  // Bottom edge matches the key-hint status bar (684 + 52 = 736).
  // Top edge aligns with the quality/format capsules (y=86); bottom stays at 736.
  const int qx = 600, qy = 86, qw = 376, qh = 650;
  roundRect(ren_, SDL_Rect{qx, qy, qw, qh}, 18, kPanel);
  label("播放列表", qx + 22, qy + 20, 22, kText);
  char cnt[32];
  std::snprintf(cnt, sizeof cnt, "%d / %zu", cur + 1, queue.size());
  int cw = textWidth(cnt, 14);
  label(cnt, qx + qw - 22 - cw, qy + 27, 14, kDim);

  const int rows = 11, rowH = 52;
  int maxStart = std::max(0, (int)queue.size() - rows);
  int start = std::max(0, std::min(queueScroll_, maxStart));
  int y = qy + 62;
  for (int i = start; i < (int)queue.size() && i < start + rows; ++i, y += rowH) {
    const Song& s = queue[i];
    SDL_Rect row{qx + 10, y + 3, qw - 20, rowH - 6};
    // Same selected-row treatment as the top Select queue overlay: a full capsule.
    if (i == cur) roundRect(ren_, row, row.h / 2, SDL_Color{255, 255, 255, 18});
    char idx[8];
    std::snprintf(idx, sizeof idx, "%02d", i + 1);
    int idxH = TTF_FontHeight(font(13));
    label(idx, qx + 22, y + (rowH - idxH) / 2, 13, kDim);
    int textX = qx + 52;
    int right = qx + qw - 18;
    int titleMax = std::max(60, right - textX - 44);
    std::string title = fit(s.title, 17, titleMax);
    std::string artist = fit(s.artist, 12, titleMax);
    int th = TTF_FontHeight(font(17));
    int ah = TTF_FontHeight(font(12));
    int blockH = th + 2 + ah;
    int ty = y + (rowH - blockH) / 2;
    label(title, textX, ty, 17, i == cur ? kAccent : kText);
    label(artist, textX, ty + th + 2, 12, kDim);
    char db[16];
    fmt(s.duration, db, sizeof db);
    int dh = TTF_FontHeight(font(12));
    label(db, right - textWidth(db, 12), y + (rowH - dh) / 2, 12, kDim);
  }
  if (loadingMore) {
    const int iw = 168, ih = 24;
    int ix = qx + (qw - iw) / 2, iy = qy + qh - 32;
    roundRect(ren_, SDL_Rect{ix, iy, iw, ih}, 12, SDL_Color{15, 17, 23, 255});
    std::string lt = "正在加载更多…";
    label(lt, ix + (iw - textWidth(lt, 12)) / 2, iy + 4, 12, kDim);
  }

  if (queueDragRow >= 0 && queueDragRow < (int)queue.size() && queueDragRow >= start &&
      queueDragRow < start + rows) {
    int ry = qy + 62 + (queueDragRow - start) * rowH;
    roundOutline(ren_, SDL_Rect{qx + 4, ry + 2, qw - 8, rowH - 4}, (rowH - 4) / 2,
                 kAccent, 255);
  }
  if (queueMenuRow >= 0 && queueMenuRow < (int)queue.size()) {
    const int mx = 648, my = 250, mw = 320, mh = 316;
    roundRect(ren_, SDL_Rect{mx, my, mw, mh}, 18, SDL_Color{18, 21, 28, 255});
    roundOutline(ren_, SDL_Rect{mx, my, mw, mh}, 18, SDL_Color{70, 76, 90, 255}, 255);
    label("队列操作", mx + 24, my + 16, 20, kText);
    label(fit(queue[queueMenuRow].title, 13, 250), mx + 24, my + 46, 13, kDim);
    const char* items[5] = {"下一首播放", "上移", "下移", "删除", "取消"};
    for (int i = 0; i < 5; ++i) {
      int bx = mx + 20, by = my + 78 + i * 45, bw = mw - 40, bh = 38;
      bool danger = i == 3;
      roundRect(ren_, SDL_Rect{bx, by, bw, bh}, 19,
                danger ? SDL_Color{72, 38, 42, 255} : SDL_Color{27, 30, 38, 255});
      label(items[i], bx + bw / 2 - textWidth(items[i], 15) / 2, by + 9, 15,
            danger ? SDL_Color{240, 140, 140, 255} : kText);
    }
  }

  // Status bar: key caps in rounded rectangles, descriptions outside.  Measure first so the
  // whole group is centred in the bar (equal padding left/right).
  {
    const int barX = 76, barY = 684, barW = 484, barH = 52;
    roundRect(ren_, SDL_Rect{barX, barY, barW, barH}, 16, SDL_Color{15, 17, 23, 255});
    const char* keys[5] = {"START", "L/R", "Y", "SELECT", "B"};
    const char* descs[5] = {"播放/暂停", "切歌", "顺序", "队列", "退出"};
    int kw[5], dw[5], total = 0;
    for (int i = 0; i < 5; ++i) {
      kw[i] = textWidth(keys[i], 12) + 16;
      dw[i] = textWidth(descs[i], 13);
      total += kw[i] + 8 + dw[i];
      if (i < 4) total += 16;
    }
    int x = barX + std::max(8, (barW - total) / 2);
    const int capY = barY + 12, capH = 28;
    for (int i = 0; i < 5; ++i) {
      int th = TTF_FontHeight(font(12));
      roundRect(ren_, SDL_Rect{x, capY, kw[i], capH}, capH / 2, SDL_Color{33, 37, 47, 255});
      label(keys[i], x + (kw[i] - textWidth(keys[i], 12)) / 2, capY + (capH - th) / 2, 12,
            kText);
      x += kw[i] + 8;
      label(descs[i], x, capY + 6, 13, kDim);
      x += dw[i];
      if (i < 4) x += 16;
    }
  }
}


}  // namespace qq
