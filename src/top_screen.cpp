#include "top_screen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <vector>

#include "stb_image.h"

namespace qq {
namespace {

constexpr SDL_Color kBg{0x0B, 0x0B, 0x0E, 255};
constexpr SDL_Color kText{0xF5, 0xF5, 0xF7, 255};
constexpr SDL_Color kTextSoft{0xDE, 0xE0, 0xE6, 255};
constexpr SDL_Color kDim{0xA0, 0xA0, 0xAD, 255};
constexpr SDL_Color kFaint{0x6E, 0x6E, 0x7A, 255};
constexpr SDL_Color kAccent{0x31, 0xC2, 0x7C, 255};

constexpr int kCoverX = 64, kCoverY = 190, kCover = 380, kCoverR = 26;
constexpr int kRightX = 500, kRightW = 460;

std::string readFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return {};
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

double parseStamp(const std::string& tag) {
  // mm:ss.xx / mm:ss
  int m = 0, s = 0;
  double frac = 0.0;
  int n = std::sscanf(tag.c_str(), "%d:%d", &m, &s);
  if (n != 2 || m < 0 || s < 0 || s > 59) return -1.0;
  size_t dot = tag.find('.');
  if (dot != std::string::npos) {
    double mul = 0.1;
    for (size_t i = dot + 1; i < tag.size() && isdigit((unsigned char)tag[i]); ++i) {
      frac += (tag[i] - '0') * mul;
      mul *= 0.1;
    }
  }
  return m * 60.0 + s + frac;
}

std::vector<LyricLine> parseLrc(const std::string& path) {
  std::vector<LyricLine> out;
  std::string text = readFile(path);
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::vector<double> stamps;
    size_t i = 0;
    while (i < line.size() && line[i] == '[') {
      size_t j = line.find(']', i);
      if (j == std::string::npos) break;
      std::string tag = line.substr(i + 1, j - i - 1);
      if (!tag.empty() && isalpha((unsigned char)tag[0]) && tag.find(':') != std::string::npos) {
        i = j + 1;  // [ti:] [ar:] metadata
        continue;
      }
      double t = parseStamp(tag);
      if (t >= 0) stamps.push_back(t);
      i = j + 1;
    }
    if (stamps.empty()) continue;
    std::string body = line.substr(i);
    size_t a = body.find_first_not_of(" \t");
    if (a == std::string::npos) continue;
    body = body.substr(a);
    for (double t : stamps) out.push_back({t, body});
  }
  std::stable_sort(out.begin(), out.end(),
                   [](const LyricLine& a, const LyricLine& b) { return a.t < b.t; });
  return out;
}

void setDraw(SDL_Renderer* r, SDL_Color c, int a = 255) {
  SDL_SetRenderDrawColor(r, c.r, c.g, c.b, (Uint8)a);
}

void fillCircle(SDL_Renderer* r, int cx, int cy, int rad) {
  for (int dy = -rad; dy <= rad; ++dy) {
    int dx = (int)std::sqrt((double)rad * rad - (double)dy * dy);
    SDL_RenderDrawLine(r, cx - dx, cy + dy, cx + dx, cy + dy);
  }
}

// Rounded rectangles used to be a pile of two rects and four circles.  When the colour is
// translucent the overlaps blended twice, which is exactly the "拼接/重合" seam.  Generate one
// antialiased alpha mask per (w,h,radius) instead: every pixel is covered once, and the colour
// and alpha are applied with texture modulation.
std::unordered_map<std::string, SDL_Texture*>& roundCache() {
  static std::unordered_map<std::string, SDL_Texture*> cache;
  return cache;
}

void fillPie(SDL_Renderer* r, int cx, int cy, int rad, double progress, SDL_Color c) {
  if (progress <= 0.0) return;
  progress = std::min(1.0, progress);
  SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
  const double twoPi = 6.283185307179586;
  int steps = std::max(8, (int)(90 * progress));
  for (int i = 0; i <= steps; ++i) {
    double a = -1.5707963267948966 + twoPi * progress * i / steps;
    SDL_RenderDrawLine(r, cx, cy, cx + (int)std::lround(rad * std::cos(a)),
                       cy + (int)std::lround(rad * std::sin(a)));
  }
}

void circleOutline(SDL_Renderer* r, int cx, int cy, int rad) {
  for (int i = 0; i <= 96; ++i) {
    double a = 6.283185307179586 * i / 96.0;
    SDL_RenderDrawPoint(r, cx + (int)std::lround(rad * std::cos(a)),
                        cy + (int)std::lround(rad * std::sin(a)));
  }
}

void clearRoundCache() {
  for (auto& kv : roundCache())
    if (kv.second) SDL_DestroyTexture(kv.second);
  roundCache().clear();
}

SDL_Texture* roundMask(SDL_Renderer* r, int w, int h, int rad) {
  std::string key = std::to_string(w) + "|" + std::to_string(h) + "|" + std::to_string(rad);
  auto it = roundCache().find(key);
  if (it != roundCache().end()) return it->second;
  SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
  if (!surf) return nullptr;
  SDL_LockSurface(surf);
  auto* p = static_cast<Uint8*>(surf->pixels);
  const float cx = w * 0.5f, cy = h * 0.5f;
  const float hw = w * 0.5f, hh = h * 0.5f;
  const float rr = (float)std::min(rad, std::min(w, h) / 2);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      float px = x + 0.5f, py = y + 0.5f;
      float qx = std::fabs(px - cx) - (hw - rr);
      float qy = std::fabs(py - cy) - (hh - rr);
      float ax = std::max(qx, 0.0f), ay = std::max(qy, 0.0f);
      float d = std::sqrt(ax * ax + ay * ay) + std::min(std::max(qx, qy), 0.0f) - rr;
      float cov = std::max(0.0f, std::min(1.0f, 0.5f - d));
      Uint8* o = p + (size_t)y * surf->pitch + (size_t)x * 4;
      o[0] = o[1] = o[2] = 255;
      o[3] = (Uint8)std::lround(cov * 255.0f);
    }
  }
  SDL_UnlockSurface(surf);
  SDL_Texture* t = SDL_CreateTextureFromSurface(r, surf);
  SDL_FreeSurface(surf);
  if (!t) return nullptr;
  SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
  if (roundCache().size() > 256) {
    clearRoundCache();
  }
  roundCache()[key] = t;
  return t;
}

void fillRound(SDL_Renderer* r, SDL_Rect box, int rad, SDL_Color c, int alpha = 255) {
  if (box.w <= 0 || box.h <= 0 || alpha <= 0) return;
  SDL_Texture* t = roundMask(r, box.w, box.h, rad);
  if (!t) return;
  SDL_SetTextureColorMod(t, c.r, c.g, c.b);
  SDL_SetTextureAlphaMod(t, (Uint8)std::max(0, std::min(255, alpha)));
  SDL_RenderCopy(r, t, nullptr, &box);
}

float sdRoundRect(float px, float py, float cx, float cy, float hw, float hh, float rad) {
  float qx = std::fabs(px - cx) - (hw - rad);
  float qy = std::fabs(py - cy) - (hh - rad);
  float ax = std::max(qx, 0.0f), ay = std::max(qy, 0.0f);
  return std::sqrt(ax * ax + ay * ay) + std::min(std::max(qx, qy), 0.0f) - rad;
}

SDL_Surface* scaleBilinear(SDL_Surface* src, int side) {
  SDL_Surface* dst =
      SDL_CreateRGBSurfaceWithFormat(0, side, side, 32, SDL_PIXELFORMAT_RGBA32);
  if (!dst) return nullptr;
  SDL_LockSurface(src);
  SDL_LockSurface(dst);
  const auto* sp = static_cast<const Uint8*>(src->pixels);
  auto* dp = static_cast<Uint8*>(dst->pixels);
  const int sw = src->w, sh = src->h;
  for (int y = 0; y < side; ++y) {
    float fy = (y + 0.5f) * sh / side - 0.5f;
    int y0 = std::max(0, std::min(sh - 1, (int)std::floor(fy)));
    int y1 = std::min(sh - 1, y0 + 1);
    float ty = std::max(0.0f, std::min(1.0f, fy - y0));
    for (int x = 0; x < side; ++x) {
      float fx = (x + 0.5f) * sw / side - 0.5f;
      int x0 = std::max(0, std::min(sw - 1, (int)std::floor(fx)));
      int x1 = std::min(sw - 1, x0 + 1);
      float tx = std::max(0.0f, std::min(1.0f, fx - x0));
      const Uint8* p00 = sp + (size_t)y0 * src->pitch + (size_t)x0 * 4;
      const Uint8* p10 = sp + (size_t)y0 * src->pitch + (size_t)x1 * 4;
      const Uint8* p01 = sp + (size_t)y1 * src->pitch + (size_t)x0 * 4;
      const Uint8* p11 = sp + (size_t)y1 * src->pitch + (size_t)x1 * 4;
      Uint8* o = dp + (size_t)y * dst->pitch + (size_t)x * 4;
      for (int ch = 0; ch < 4; ++ch) {
        float top = p00[ch] + (p10[ch] - p00[ch]) * tx;
        float bot = p01[ch] + (p11[ch] - p01[ch]) * tx;
        o[ch] = (Uint8)std::lround(top + (bot - top) * ty);
      }
    }
  }
  SDL_UnlockSurface(dst);
  SDL_UnlockSurface(src);
  return dst;
}

void blurSurface(SDL_Surface* s, int radius, int passes) {
  if (!s || radius <= 0) return;
  SDL_LockSurface(s);
  const int w = s->w, h = s->h, pitch = s->pitch;
  std::vector<Uint8> buf((size_t)w * h * 4);
  for (int y = 0; y < h; ++y)
    std::memcpy(buf.data() + (size_t)y * w * 4, (Uint8*)s->pixels + (size_t)y * pitch,
                (size_t)w * 4);
  std::vector<Uint8> tmp(buf.size());
  auto blur1d = [&](std::vector<Uint8>& in, std::vector<Uint8>& out, bool horizontal) {
    int outer = horizontal ? h : w;
    int inner = horizontal ? w : h;
    for (int o = 0; o < outer; ++o) {
      int sum[4] = {0, 0, 0, 0};
      auto at = [&](int i) -> Uint8* {
        int x = horizontal ? i : o;
        int y = horizontal ? o : i;
        return in.data() + ((size_t)y * w + x) * 4;
      };
      int win = 2 * radius + 1;
      for (int i = -radius; i <= radius; ++i) {
        Uint8* p = at(std::max(0, std::min(inner - 1, i)));
        for (int c = 0; c < 4; ++c) sum[c] += p[c];
      }
      for (int i = 0; i < inner; ++i) {
        Uint8* dst = out.data() + ((size_t)(horizontal ? o : i) * w + (horizontal ? i : o)) * 4;
        for (int c = 0; c < 4; ++c) dst[c] = (Uint8)(sum[c] / win);
        Uint8* addP = at(std::max(0, std::min(inner - 1, i + radius + 1)));
        Uint8* subP = at(std::max(0, std::min(inner - 1, i - radius)));
        for (int c = 0; c < 4; ++c) sum[c] += addP[c] - subP[c];
      }
    }
  };
  for (int p = 0; p < passes; ++p) {
    blur1d(buf, tmp, true);
    blur1d(tmp, buf, false);
  }
  for (int y = 0; y < h; ++y)
    std::memcpy((Uint8*)s->pixels + (size_t)y * pitch, buf.data() + (size_t)y * w * 4,
                (size_t)w * 4);
  SDL_UnlockSurface(s);
}

SDL_Surface* makeRounded(SDL_Surface* src, int side, int rad) {
  SDL_Surface* scaled = scaleBilinear(src, side);
  if (!scaled) return nullptr;
  SDL_LockSurface(scaled);
  auto* p = static_cast<Uint8*>(scaled->pixels);
  const float c = side / 2.0f;
  for (int y = 0; y < side; ++y) {
    for (int x = 0; x < side; ++x) {
      float d = sdRoundRect(x + 0.5f, y + 0.5f, c, c, c, c, (float)rad);
      float a = std::max(0.0f, std::min(1.0f, 0.5f - d));
      p[(size_t)y * scaled->pitch + (size_t)x * 4 + 3] =
          (Uint8)std::lround(p[(size_t)y * scaled->pitch + (size_t)x * 4 + 3] * a);
    }
  }
  SDL_UnlockSurface(scaled);
  return scaled;
}

SDL_Texture* makeRing(SDL_Renderer* r, int side, int rad, int alpha) {
  SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, side, side, 32, SDL_PIXELFORMAT_RGBA32);
  if (!s) return nullptr;
  SDL_LockSurface(s);
  auto* p = static_cast<Uint8*>(s->pixels);
  const float c = side / 2.0f;
  for (int y = 0; y < side; ++y) {
    for (int x = 0; x < side; ++x) {
      float d = sdRoundRect(x + 0.5f, y + 0.5f, c, c, c, c, (float)rad);
      float cov = std::max(0.0f, std::min(1.0f, 1.5f - std::fabs(d + 0.75f)));
      Uint8* o = p + (size_t)y * s->pitch + (size_t)x * 4;
      o[0] = o[1] = o[2] = 255;
      o[3] = (Uint8)std::lround(alpha * cov);
    }
  }
  SDL_UnlockSurface(s);
  SDL_Texture* t = SDL_CreateTextureFromSurface(r, s);
  SDL_FreeSurface(s);
  return t;
}

SDL_Texture* makeShadow(SDL_Renderer* r, int side, int rad) {
  SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, side, side, 32, SDL_PIXELFORMAT_RGBA32);
  if (!s) return nullptr;
  SDL_FillRect(s, nullptr, SDL_MapRGBA(s->format, 0, 0, 0, 0));
  SDL_LockSurface(s);
  auto* p = static_cast<Uint8*>(s->pixels);
  const float c = side / 2.0f;
  for (int y = 0; y < side; ++y) {
    for (int x = 0; x < side; ++x) {
      float d = sdRoundRect(x + 0.5f, y + 0.5f, c, c, c - 26, c - 26, (float)rad);
      float cov = std::max(0.0f, std::min(1.0f, -d / 3.0f));
      Uint8* o = p + (size_t)y * s->pitch + (size_t)x * 4;
      o[3] = (Uint8)std::lround(120 * cov);
    }
  }
  SDL_UnlockSurface(s);
  blurSurface(s, 7, 2);
  SDL_Texture* t = SDL_CreateTextureFromSurface(r, s);
  SDL_FreeSurface(s);
  return t;
}

SDL_Texture* makeBlur(SDL_Renderer* r, SDL_Surface* cover) {
  const int bw = 256, bh = 192;
  SDL_Surface* small =
      SDL_CreateRGBSurfaceWithFormat(0, bw, bh, 32, SDL_PIXELFORMAT_RGBA32);
  if (!small) return nullptr;
  SDL_BlitScaled(cover, nullptr, small, nullptr);
  blurSurface(small, 9, 3);
  SDL_Surface* big =
      SDL_CreateRGBSurfaceWithFormat(0, kWidth, kHeight, 32, SDL_PIXELFORMAT_RGBA32);
  if (big) {
    SDL_BlitScaled(small, nullptr, big, nullptr);
    SDL_Texture* t = SDL_CreateTextureFromSurface(r, big);
    SDL_FreeSurface(big);
    SDL_FreeSurface(small);
    return t;
  }
  SDL_FreeSurface(small);
  return nullptr;
}

std::string fmtTime(double sec) {
  if (sec < 0) sec = 0;
  int s = (int)sec;
  char buf[32];
  std::snprintf(buf, sizeof buf, "%d:%02d", s / 60, s % 60);
  return buf;
}

size_t lastUtf8Start(const std::string& s) {
  if (s.empty()) return 0;
  size_t i = s.size() - 1;
  while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) --i;
  return i;
}

uint32_t nextUtf8(const std::string& s, size_t& i) {
  unsigned char c = static_cast<unsigned char>(s[i++]);
  if (c < 0x80) return c;
  int extra = (c >= 0xF0) ? 3 : (c >= 0xE0) ? 2 : 1;
  uint32_t cp = c & (uint32_t)(0x3F >> extra);
  for (int k = 0; k < extra && i < s.size(); ++k) cp = (cp << 6) | (s[i++] & 0x3F);
  return cp;
}

// Hangul and kana take the Korean font (Source Han Sans KR has both); CJK ideographs and
// Latin stay on the primary font.  This mirrors Banana Player's per-character fallback.
bool needKr(uint32_t cp) {
  return (cp >= 0x1100 && cp <= 0x11FF) || (cp >= 0x3130 && cp <= 0x318F) ||
         (cp >= 0xA960 && cp <= 0xA97F) || (cp >= 0xAC00 && cp <= 0xD7A3) ||
         (cp >= 0x3040 && cp <= 0x30FF) || (cp >= 0x31F0 && cp <= 0x31FF) ||
         (cp >= 0x3190 && cp <= 0x319F) || (cp >= 0xFF66 && cp <= 0xFF9F);
}

// A real capsule (stadium): radius = height/2, straight sides between the round ends.
// Per-pixel SDF coverage gives clean anti-aliased edges; the 1px border is a ring of the
// same shape, not a second rounded rectangle.
SDL_Texture* makeCapsule(SDL_Renderer* ren, int w, int h) {
  SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
  if (!s) return nullptr;
  SDL_LockSurface(s);
  auto* p = static_cast<Uint8*>(s->pixels);
  const float cx = w * 0.5f, cy = h * 0.5f;
  const float r = h * 0.5f, a = w * 0.5f - r;
  const float ir = std::max(0.0f, r - 1.0f), ia = std::max(0.0f, a - 1.0f);
  const float fa = 232 / 255.0f, ba = 46 / 255.0f;
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      float px = x + 0.5f, py = y + 0.5f;
      float qx = std::max(std::fabs(px - cx) - a, 0.0f), qy = py - cy;
      float d = std::sqrt(qx * qx + qy * qy) - r;
      float outer = std::max(0.0f, std::min(1.0f, 0.5f - d));
      float qxi = std::max(std::fabs(px - cx) - ia, 0.0f);
      float di = std::sqrt(qxi * qxi + qy * qy) - ir;
      float inner = std::max(0.0f, std::min(1.0f, 0.5f - di));
      float ring = std::max(0.0f, outer - inner);
      float ab = ring * ba, af = inner * fa;
      float outA = ab + af * (1 - ab);
      Uint8* o = p + (size_t)y * s->pitch + (size_t)x * 4;
      if (outA <= 0.0001f) {
        o[0] = o[1] = o[2] = o[3] = 0;
        continue;
      }
      float inv = 1.0f / outA;
      o[0] = (Uint8)std::lround((255 * ab + 8 * af * (1 - ab)) * inv);
      o[1] = (Uint8)std::lround((255 * ab + 9 * af * (1 - ab)) * inv);
      o[2] = (Uint8)std::lround((255 * ab + 13 * af * (1 - ab)) * inv);
      o[3] = (Uint8)std::lround(outA * 255);
    }
  }
  SDL_UnlockSurface(s);
  SDL_Texture* t = SDL_CreateTextureFromSurface(ren, s);
  SDL_FreeSurface(s);
  if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
  return t;
}

}  // namespace

TopScreen::~TopScreen() {
  for (auto& kv : texts_) SDL_DestroyTexture(kv.second.tex);
  texts_.clear();
  for (auto& kv : media_) freeMedia(kv.second);
  media_.clear();
  for (auto& kv : fonts_) TTF_CloseFont(kv.second);
  fonts_.clear();
  for (auto& kv : krFonts_)
    if (kv.second) TTF_CloseFont(kv.second);
  krFonts_.clear();
  font_ = nullptr;
  if (scrim_) SDL_DestroyTexture(scrim_);
  if (fallback_) SDL_DestroyTexture(fallback_);
  if (trans_) SDL_DestroyTexture(trans_);
  if (brand_) SDL_DestroyTexture(brand_);
  if (toastBg_) SDL_DestroyTexture(toastBg_);
  clearRoundCache();
  if (TTF_WasInit()) TTF_Quit();
}

void TopScreen::freeMedia(Media& m) {
  if (m.cover) SDL_DestroyTexture(m.cover);
  if (m.blur) SDL_DestroyTexture(m.blur);
  if (m.border) SDL_DestroyTexture(m.border);
  if (m.shadow) SDL_DestroyTexture(m.shadow);
  m.cover = m.blur = m.border = m.shadow = nullptr;
  m.lyrics.clear();
  m.trans.clear();
}

bool TopScreen::init(SDL_Renderer* ren, const std::string& fontPath,
                     const std::string& krFontPath) {
  ren_ = ren;
  fontPath_ = fontPath;
  krFontPath_ = krFontPath;
  if (playMode_.empty()) playMode_ = "顺序播放";
  if (TTF_Init() != 0) {
    std::fprintf(stderr, "[top] TTF_Init: %s\n", TTF_GetError());
    return false;
  }
  font_ = font(32);
  if (!font_) {
    std::fprintf(stderr, "[top] font: %s\n", TTF_GetError());
    return false;
  }
  // The scrim darkens the blurred cover so white text keeps its contrast.
  SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, 1, kHeight, 32, SDL_PIXELFORMAT_RGBA32);
  if (s) {
    SDL_LockSurface(s);
    auto* p = static_cast<Uint8*>(s->pixels);
    for (int y = 0; y < kHeight; ++y) {
      int a = 70 + 110 * y / (kHeight - 1);
      Uint8* o = p + (size_t)y * s->pitch;
      o[0] = 6; o[1] = 7; o[2] = 10; o[3] = (Uint8)a;
    }
    SDL_UnlockSurface(s);
    scrim_ = SDL_CreateTextureFromSurface(ren_, s);
    SDL_FreeSurface(s);
  }
  // Fallback ground when there is no cover yet.
  s = SDL_CreateRGBSurfaceWithFormat(0, 1, kHeight, 32, SDL_PIXELFORMAT_RGBA32);
  if (s) {
    SDL_LockSurface(s);
    auto* p = static_cast<Uint8*>(s->pixels);
    for (int y = 0; y < kHeight; ++y) {
      float t = (float)y / (kHeight - 1);
      Uint8* o = p + (size_t)y * s->pitch;
      o[0] = (Uint8)(0x10 + t * 0x02);
      o[1] = (Uint8)(0x12 + t * 0x02);
      o[2] = (Uint8)(0x18 + t * 0x02);
      o[3] = 255;
    }
    SDL_UnlockSurface(s);
    fallback_ = SDL_CreateTextureFromSurface(ren_, s);
    SDL_FreeSurface(s);
  }
  return true;
}

TTF_Font* TopScreen::font(int size) {
  auto it = fonts_.find(size);
  if (it != fonts_.end()) return it->second;
  TTF_Font* f = TTF_OpenFont(fontPath_.c_str(), size);
  if (!f) return nullptr;
  fonts_[size] = f;
  return f;
}

TTF_Font* TopScreen::krFont(int size) {
  if (krFontPath_.empty()) return font(size);
  auto it = krFonts_.find(size);
  if (it != krFonts_.end()) return it->second ? it->second : font(size);
  TTF_Font* f = TTF_OpenFont(krFontPath_.c_str(), size);
  if (!f) {
    std::fprintf(stderr, "[top] KR font missing (%s): using the primary font\n",
                 krFontPath_.c_str());
    krFontPath_.clear();
    return font(size);
  }
  krFonts_[size] = f;
  return f;
}

void TopScreen::textRuns(const std::string& s, int size, std::vector<Run>& out) {
  out.clear();
  size_t i = 0;
  while (i < s.size()) {
    size_t start = i;
    uint32_t cp = nextUtf8(s, i);
    TTF_Font* f = needKr(cp) ? krFont(size) : font(size);
    if (!f) f = font(size);
    if (!f) return;
    if (!out.empty() && out.back().font == f) {
      out.back().text.append(s, start, i - start);
    } else {
      out.push_back({s.substr(start, i - start), f});
    }
  }
}

SDL_Texture* TopScreen::text(const std::string& s, int size) {
  std::string key = std::to_string(size) + "|" + s;
  auto it = texts_.find(key);
  if (it != texts_.end()) return it->second.tex;
  std::vector<Run> rs;
  textRuns(s, size, rs);
  if (rs.empty()) return nullptr;
  SDL_Surface* composed = nullptr;
  if (rs.size() == 1) {
    composed = TTF_RenderUTF8_Blended(rs[0].font, rs[0].text.c_str(),
                                      SDL_Color{255, 255, 255, 255});
  } else {
    struct Part {
      SDL_Surface* surf;
      TTF_Font* font;
    };
    std::vector<Part> parts;
    int totalW = 0, maxH = 0, maxAscent = 0;
    for (const Run& r : rs) {
      SDL_Surface* p = TTF_RenderUTF8_Blended(r.font, r.text.c_str(),
                                              SDL_Color{255, 255, 255, 255});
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
  TextTex tt;
  tt.w = composed->w;
  tt.h = composed->h;
  tt.tex = SDL_CreateTextureFromSurface(ren_, composed);
  SDL_FreeSurface(composed);
  if (!tt.tex) return nullptr;
  if (texts_.size() > 600) {
    for (auto& kv : texts_) SDL_DestroyTexture(kv.second.tex);
    texts_.clear();
  }
  auto ins = texts_.emplace(key, tt);
  return ins.first->second.tex;
}

int TopScreen::textWidth(const std::string& s, int size) {
  std::vector<Run> rs;
  textRuns(s, size, rs);
  int w = 0;
  for (const Run& r : rs) {
    int rw = 0, rh = 0;
    if (TTF_SizeUTF8(r.font, r.text.c_str(), &rw, &rh) == 0) w += rw;
  }
  return w;
}

int TopScreen::textHeight(const std::string& s, int size) {
  std::string key = std::to_string(size) + "|" + s;
  auto it = texts_.find(key);
  if (it != texts_.end()) return it->second.h;
  std::vector<Run> rs;
  textRuns(s, size, rs);
  int h = 0;
  for (const Run& r : rs) h = std::max(h, TTF_FontHeight(r.font));
  return h;
}

void TopScreen::drawText(const std::string& s, int x, int y, int size, SDL_Color c, bool shadow,
                         int alpha) {
  std::string key = std::to_string(size) + "|" + s;
  SDL_Texture* t = text(s, size);
  auto it = texts_.find(key);
  if (!t || it == texts_.end()) return;
  int w = it->second.w, h = it->second.h;
  if (shadow) {
    SDL_SetTextureColorMod(t, 0, 0, 0);
    SDL_SetTextureAlphaMod(t, (Uint8)(alpha * 0.55));
    SDL_Rect d{x + 2, y + 3, w, h};
    SDL_RenderCopy(ren_, t, nullptr, &d);
  }
  SDL_SetTextureColorMod(t, c.r, c.g, c.b);
  SDL_SetTextureAlphaMod(t, (Uint8)alpha);
  SDL_Rect d{x, y, w, h};
  SDL_RenderCopy(ren_, t, nullptr, &d);
}

void TopScreen::drawTextRight(const std::string& s, int right, int y, int size, SDL_Color c) {
  drawText(s, right - textWidth(s, size), y, size, c, false, 255);
}

int TopScreen::fitSize(const std::string& s, int maxW, const std::vector<int>& sizes) {
  for (int sz : sizes)
    if (textWidth(s, sz) <= maxW) return sz;
  return sizes.empty() ? 24 : sizes.back();
}

std::string TopScreen::ellipsize(const std::string& s, int size, int maxW) {
  if (textWidth(s, size) <= maxW) return s;
  std::string out = s;
  while (!out.empty() && textWidth(out + "…", size) > maxW) {
    out.erase(lastUtf8Start(out));
  }
  return out.empty() ? std::string("…") : out + "…";
}

bool TopScreen::setBrandIcon(const std::string& path) {
  if (brand_) {
    SDL_DestroyTexture(brand_);
    brand_ = nullptr;
  }
  int w = 0, h = 0, n = 0;
  unsigned char* data = stbi_load(path.c_str(), &w, &h, &n, 4);
  if (!data) {
    std::fprintf(stderr, "[top] brand icon failed: %s\n", path.c_str());
    return false;
  }
  SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
  if (s) {
    std::memcpy(s->pixels, data, (size_t)w * h * 4);
    brand_ = SDL_CreateTextureFromSurface(ren_, s);
    SDL_FreeSurface(s);
  }
  stbi_image_free(data);
  if (brand_) SDL_SetTextureBlendMode(brand_, SDL_BLENDMODE_BLEND);
  return brand_ != nullptr;
}

void TopScreen::clearMedia() {
  for (auto& kv : media_) freeMedia(kv.second);
  media_.clear();
  mediaOrder_.clear();
  currentKey_.clear();
}

void TopScreen::load(const std::string& key, const Song& song, bool force) {
  if (media_.count(key) && !force) return;
  if (force) {
    auto old = media_.find(key);
    if (old != media_.end()) {
      freeMedia(old->second);
      media_.erase(old);
    }
    mediaOrder_.remove(key);
  }
  Media m;
  SDL_Surface* src = nullptr;
  if (!song.coverPath.empty()) {
    int w = 0, h = 0, n = 0;
    unsigned char* data = stbi_load(song.coverPath.c_str(), &w, &h, &n, 4);
    if (data) {
      SDL_Surface* raw =
          SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
      if (raw) {
        std::memcpy(raw->pixels, data, (size_t)w * h * 4);
        src = raw;
      }
      stbi_image_free(data);
    }
  }
  if (src) {
    SDL_Surface* rounded = makeRounded(src, kCover, kCoverR);
    if (rounded) {
      m.cover = SDL_CreateTextureFromSurface(ren_, rounded);
      SDL_FreeSurface(rounded);
    }
    m.border = makeRing(ren_, kCover, kCoverR, 30);
    m.shadow = makeShadow(ren_, kCover + 36, kCoverR);
    m.blur = makeBlur(ren_, src);
    SDL_FreeSurface(src);
  }
  m.lyrics = parseLrc(song.lrcPath);
  m.trans = parseLrc(song.transPath);
  media_.emplace(key, std::move(m));
  mediaOrder_.remove(key);
  mediaOrder_.push_back(key);
  if (currentKey_.empty()) currentKey_ = key;
  // Bound the cover/lyric textures.  The current track is never evicted; the rest are LRU.
  constexpr size_t kMediaCacheLimit = 6;
  while (media_.size() > kMediaCacheLimit && !mediaOrder_.empty()) {
    auto victim = mediaOrder_.begin();
    while (victim != mediaOrder_.end() && *victim == currentKey_) ++victim;
    if (victim == mediaOrder_.end()) break;
    auto it = media_.find(*victim);
    if (it != media_.end()) {
      freeMedia(it->second);
      media_.erase(it);
    }
    mediaOrder_.erase(victim);
  }
}

void TopScreen::drawBackground(const Media* m) {
  if (m && m->blur) {
    SDL_RenderCopy(ren_, m->blur, nullptr, nullptr);
  } else if (fallback_) {
    SDL_RenderCopy(ren_, fallback_, nullptr, nullptr);
  } else {
    setDraw(ren_, kBg);
    SDL_RenderClear(ren_);
  }
  if (scrim_) {
    SDL_SetRenderDrawBlendMode(ren_, SDL_BLENDMODE_BLEND);
    SDL_RenderCopy(ren_, scrim_, nullptr, nullptr);
  }
}

void TopScreen::drawCover(const Media* m) {
  const int cx = kCoverX, cy = kCoverY;
  if (m && m->shadow) {
    SDL_Rect d{cx - 18, cy + 8, kCover + 36, kCover + 36};
    SDL_RenderCopy(ren_, m->shadow, nullptr, &d);
  }
  if (m && m->cover) {
    SDL_Rect d{cx, cy, kCover, kCover};
    SDL_SetRenderDrawBlendMode(ren_, SDL_BLENDMODE_BLEND);
    SDL_RenderCopy(ren_, m->cover, nullptr, &d);
    if (m->border) SDL_RenderCopy(ren_, m->border, nullptr, &d);
    return;
  }
  // Placeholder while the cover is on its way.
  fillRound(ren_, SDL_Rect{cx, cy, kCover, kCover}, kCoverR, SDL_Color{26, 26, 33, 255});
  setDraw(ren_, kFaint, 120);
  fillCircle(ren_, cx + kCover / 2, cy + kCover / 2 - 14, 74);
  SDL_SetRenderDrawColor(ren_, 26, 26, 33, 255);
  fillCircle(ren_, cx + kCover / 2, cy + kCover / 2 - 14, 60);
  const std::string note = "♪";
  int w = textWidth(note, 84);
  drawText(note, cx + (kCover - w) / 2, cy + kCover / 2 - 60, 84, kFaint, false, 180);
  const std::string tip = "封面加载中…";
  int tw = textWidth(tip, 20);
  drawText(tip, cx + (kCover - tw) / 2, cy + kCover - 44, 20, kFaint, false, 150);
}

void TopScreen::drawHeader(double /*pos*/, bool playing) {
  int textX = 64;
  if (brand_) {
    const int iconSize = 34;
    SDL_Rect dst{64, 41, iconSize, iconSize};
    SDL_RenderCopy(ren_, brand_, nullptr, &dst);
    textX = 64 + iconSize + 10;
  }
  drawText("Qmunana", textX, 42, 26, SDL_Color{0xD8, 0xDC, 0xE4, 255}, false, 255);
  int w = textWidth("Qmunana", 26);
  drawText("·  RG DS Plus", textX + w + 16, 48, 20, kFaint, false, 200);
  char clock[16];
  std::time_t t = std::time(nullptr);
  std::tm tm{};
  localtime_r(&t, &tm);
  std::strftime(clock, sizeof clock, "%H:%M", &tm);
  if (!playing) {
    int clockH = textHeight(clock, 24);
    int pauseH = textHeight("已暂停", 20);
    drawText("已暂停", kWidth - 200, 42 + (clockH - pauseH) / 2, 20, kDim, false, 220);
  }
  drawTextRight(clock, kWidth - 64, 42, 24, kDim);
  SDL_SetRenderDrawBlendMode(ren_, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(ren_, 255, 255, 255, 26);
  SDL_RenderDrawLine(ren_, 64, 96, kWidth - 64, 96);
}

void TopScreen::drawInfo(const Song& s) {
  std::string src = ellipsize("正在播放  ·  " + sourceName_, 24, kRightW);
  drawText(src, kRightX, 148, 24, kDim, false, 230);
  const std::string title = s.title.empty() ? "未在播放" : s.title;
  int ts = fitSize(title, kRightW, {58, 52, 46, 40});
  std::string t = ellipsize(title, ts, kRightW);
  drawText(t, kRightX, 184, ts, kText, true, 255);
  int y = 266;
  if (!s.artist.empty()) {
    drawText(ellipsize(s.artist, 28, kRightW), kRightX, y, 28, kTextSoft, true, 255);
    y += 38;
  }
  if (!s.album.empty()) {
    drawText(ellipsize(s.album, 20, kRightW), kRightX, y, 20, kTextSoft, true, 230);
  }
}

void TopScreen::drawLyrics(const Media* m, double pos) {
  const int lyricX = kRightX + 26;
  const int maxW = kRightW - 26;
  if (!m || m->lyrics.empty()) {
    const bool loading = m == nullptr;
    drawText(loading ? "歌词加载中…" : "暂无歌词", lyricX, 350, 26, kFaint, false, 190);
    lastLyric_ = -1;
    return;
  }
  const auto& lines = m->lyrics;
  const double lpos = pos + lyricOffset_;
  int idx = (int)(std::upper_bound(lines.begin(), lines.end(), lpos + 0.15,
                                   [](double v, const LyricLine& l) { return v < l.t; }) -
                  lines.begin()) - 1;
  idx = std::max(0, std::min((int)lines.size() - 1, idx));
  lastLyric_ = idx;

  // Current line + upcoming lines, as one block whose bottom edge is the cover's bottom.
  std::string cur = lines[idx].text;
  int cs = fitSize(cur, maxW, {34, 30, 27, 24, 21});
  cur = ellipsize(cur, cs, maxW);
  int curH = textHeight(cur, cs);
  std::string tr;
  if (translationVisible_)
    for (const auto& tl : m->trans) {
      if (std::fabs(tl.t - lines[idx].t) <= 0.35) {
        tr = tl.text;
        break;
      }
    }
  if (tr == "//") tr.clear();
  tr = ellipsize(tr, 18, maxW);
  const int trH = tr.empty() ? 0 : textHeight(tr, 18) + 2;
  const int upSize = 22;
  const int gap = 12;
  const int maxUp = progressVisible_ ? 2 : 4;
  int upCount = std::min(maxUp, (int)lines.size() - idx - 1);
  std::vector<int> upH;
  int total = curH + trH;
  for (int k = 1; k <= upCount; ++k) {
    int h = textHeight(lines[idx + k].text, k == 1 ? 24 : upSize);
    upH.push_back(h);
    total += gap + h;
  }
  const int blockBottom = progressVisible_ ? 540 : (kCoverY + kCover);
  // Keep the current line at a stable vertical position as the song ends.  The old
  // bottom-aligned block slid the last few lines down once fewer upcoming lines existed.
  const int lyricTop = 360;
  int y = lyricTop;
  if (y + total > blockBottom) y = blockBottom - total;
  if (y < 340) y = 340;

  drawText(cur, lyricX, y, cs, kText, true, 255);
  double t0 = lines[idx].t;
  double t1 = (idx + 1 < (int)lines.size()) ? lines[idx + 1].t : t0 + 4.0;
  double prog = (t1 > t0) ? std::max(0.0, std::min(1.0, (lpos - t0) / (t1 - t0))) : 0.0;
  if (prog > 0.0) {
    SDL_Texture* tex = text(cur, cs);
    int tw = textWidth(cur, cs);
    int th = textHeight(cur, cs);
    if (tex && tw > 0) {
      SDL_Rect src{0, 0, (int)std::lround(tw * prog), th};
      SDL_Rect dst{lyricX, y, (int)std::lround(tw * prog), th};
      SDL_SetTextureColorMod(tex, kAccent.r, kAccent.g, kAccent.b);
      SDL_SetTextureAlphaMod(tex, 255);
      SDL_RenderCopy(ren_, tex, &src, &dst);
    }
  }
  fillRound(ren_, SDL_Rect{kRightX, y - 2, 4, (int)(cs * 1.55)}, 2, kAccent, 255);

  if (trH > 0) drawText(tr, lyricX, y + curH + 2, 18, kDim, false, 235);
  int uy = y + curH + trH + gap;
  for (int k = 1; k <= upCount; ++k) {
    int size = k == 1 ? 24 : upSize;
    std::string next = ellipsize(lines[idx + k].text, size, maxW);
    int alpha = k == 1 ? 225 : (k == 2 ? 175 : 145);
    drawText(next, lyricX, uy, size, kDim, false, alpha);
    uy += upH[k - 1] + gap;
  }
}

void TopScreen::drawProgress(const Song& s, double pos, bool playing) {
  const int x = kRightX, y = 560, w = kRightW;
  double dur = s.duration > 0 ? s.duration : 1.0;
  double p = std::max(0.0, std::min(1.0, pos / dur));
  fillRound(ren_, SDL_Rect{x, y, w, 6}, 3, SDL_Color{255, 255, 255, 255}, 34);
  int fillW = (int)std::lround(w * p);
  if (fillW > 0) fillRound(ren_, SDL_Rect{x, y, fillW, 6}, 3, kAccent, 255);
  if (fillW > 4) {
    setDraw(ren_, SDL_Color{235, 245, 238, 255});
    fillCircle(ren_, x + std::max(8, std::min(fillW, w - 8)), y + 3, 8);
  }
  drawText(fmtTime(pos), x, y + 22, 22, kDim, false, 230);
  drawTextRight(fmtTime(dur), x + w, y + 22, 22, kDim);
  if (!playing) drawText("已暂停", x + w / 2 - 24, y + 22, 20, kFaint, false, 200);
}

void TopScreen::notify(const std::string& text, int percent) {
  if (text.empty()) return;
  toastPercent_ = percent < 0 ? -1 : std::max(0, std::min(100, percent));
  toastText_ = ellipsize(text, 21, 300);
  int tw = textWidth(toastText_, 21);
  toastTextH_ = textHeight(toastText_, 21);
  toastW_ = std::max(120, tw + 46);
  toastH_ = toastPercent_ >= 0 ? 48 : 38;
  toastX_ = (kWidth - toastW_) / 2;
  int titleH = textHeight("Qmunana", 26);
  if (titleH <= 0) {
    TTF_Font* f = font(26);
    titleH = f ? TTF_FontHeight(f) : 34;
  }
  toastY_ = 42 + titleH / 2 - toastH_ / 2;
  // A volume key repeat updates the same toast.  Do not restart the fade-in, or every step
  // looks like a blink; only extend the lifetime.
  const Uint64 now = SDL_GetTicks64();
  const bool already = !toastText_.empty() && now < notifyUntil_;
  if (toastBg_) SDL_DestroyTexture(toastBg_);
  clearRoundCache();
  toastBg_ = makeCapsule(ren_, toastW_, toastH_);
  if (!already) notifyStart_ = now;
  notifyUntil_ = now + 1800;
}

void TopScreen::drawToast() {
  if (toastText_.empty()) return;
  Uint64 now = SDL_GetTicks64();
  if (now >= notifyUntil_) {
    toastText_.clear();
    return;
  }
  int alpha = 255;
  Uint64 age = now - notifyStart_;
  Uint64 left = notifyUntil_ - now;
  if (age < 120) alpha = (int)(255 * age / 120);
  if (left < 280) alpha = std::min(alpha, (int)(255 * left / 280));
  if (alpha <= 0) return;

  if (toastBg_) {
    SDL_SetTextureAlphaMod(toastBg_, (Uint8)alpha);
    SDL_Rect dst{toastX_, toastY_, toastW_, toastH_};
    SDL_RenderCopy(ren_, toastBg_, nullptr, &dst);
  }
  setDraw(ren_, kAccent, alpha);
  fillCircle(ren_, toastX_ + 17, toastY_ + toastH_ / 2, 3);
  drawText(toastText_, toastX_ + 27, toastY_ + (toastH_ - toastTextH_) / 2, 21, kText,
           false, alpha);
  if (toastPercent_ >= 0) {
    int bx = toastX_ + 16, by = toastY_ + toastH_ - 8, bw = toastW_ - 32;
    fillRound(ren_, SDL_Rect{bx, by, bw, 2}, 1, SDL_Color{255, 255, 255, 255},
              alpha * 40 / 255);
    int fw = bw * toastPercent_ / 100;
    if (fw > 0) fillRound(ren_, SDL_Rect{bx, by, fw, 2}, 1, kAccent, alpha);
  }
}

void TopScreen::showLogin(const std::string& qrPath, const std::string& status) {
  loginActive_ = true;
  loginStatus_ = status;
  if (qrPath.empty() || qrPath == loginQrPath_) return;
  int w = 0, h = 0, n = 0;
  unsigned char* data = stbi_load(qrPath.c_str(), &w, &h, &n, 4);
  if (!data) {
    std::fprintf(stderr, "[login] qr load failed: %s\n", qrPath.c_str());
    return;
  }
  SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_RGBA32);
  if (s) {
    SDL_LockSurface(s);
    for (int y = 0; y < h; ++y)
      std::memcpy((Uint8*)s->pixels + (size_t)y * s->pitch, data + (size_t)y * w * 4, (size_t)w * 4);
    SDL_UnlockSurface(s);
    if (loginQr_) SDL_DestroyTexture(loginQr_);
  clearRoundCache();
    loginQr_ = SDL_CreateTextureFromSurface(ren_, s);
    SDL_FreeSurface(s);
  }
  stbi_image_free(data);
  loginQrPath_ = qrPath;
  std::fprintf(stderr, "[login] qr loaded %dx%d\n", w, h);
}

void TopScreen::setLoginStatus(const std::string& status) { loginStatus_ = status; }

void TopScreen::hideLogin() {
  loginActive_ = false;
  if (loginQr_) {
    SDL_DestroyTexture(loginQr_);
    loginQr_ = nullptr;
  }
  loginQrPath_.clear();
}

void TopScreen::showQueue(const std::vector<Song>& songs, int current, int cursor) {
  queueSongs_ = songs;
  queueCurrent_ = current;
  queueCursor_ = cursor;
  queueActive_ = true;
}

void TopScreen::hideQueue() {
  queueActive_ = false;
  queueSongs_.clear();
}

void TopScreen::drawQueue() {
  if (!queueActive_ || queueSongs_.empty()) return;
  setDraw(ren_, SDL_Color{0, 0, 0, 255}, 190);
  SDL_Rect full{0, 0, kWidth, kHeight};
  SDL_RenderFillRect(ren_, &full);
  const int px = 140, py = 70, pw = 744, ph = 640;
  fillRound(ren_, SDL_Rect{px, py, pw, ph}, 24, SDL_Color{12, 13, 19, 255}, 248);
  fillRound(ren_, SDL_Rect{px, py, pw, 1}, 1, SDL_Color{255, 255, 255, 255}, 34);
  drawText("播放队列", px + 30, py + 22, 28, kText, false, 255);
  char sub[64];
  std::snprintf(sub, sizeof sub, "%zu 首 · %s", queueSongs_.size(), sourceName_.c_str());
  drawText(sub, px + 30, py + 60, 16, kDim, false, 210);

  const int rows = 7;
  const int rowH = 70;
  const int rowGap = 0;
  const int pad = 12;
  int start = std::max(0, queueCursor_ - rows + 2);
  if (start + rows > (int)queueSongs_.size()) start = std::max(0, (int)queueSongs_.size() - rows);
  int y = py + 100;
  for (int i = start; i < (int)queueSongs_.size() && i < start + rows; ++i, y += rowH + rowGap) {
    const Song& s = queueSongs_[i];
    SDL_Rect row{px + 22, y, pw - 44, rowH};
    if (i == queueCursor_) fillRound(ren_, row, rowH / 2, SDL_Color{255, 255, 255, 255}, 18);
    const int left = row.x + pad;
    const int right = row.x + row.w - pad;
    const int textX = left + 34;
    const int titleMax = std::max(80, right - textX - 16);
    const int titleSize = 21, artistSize = 14;
    std::string title = ellipsize(s.title, titleSize, titleMax);
    std::string artist = ellipsize(s.artist, artistSize, titleMax);
    int th = textHeight(title, titleSize);
    int ah = textHeight(artist, artistSize);
    int blockH = th + 2 + ah;
    int ty = row.y + (rowH - blockH) / 2;

    char idx[8];
    std::snprintf(idx, sizeof idx, "%02d", i + 1);
    int ih = textHeight(idx, 16);
    drawText(idx, left, row.y + (rowH - ih) / 2, 16, kDim, false, 200);
    drawText(title, textX, ty, titleSize, i == queueCurrent_ ? kAccent : kText, false, 255);
    drawText(artist, textX, ty + th + 2, artistSize, kDim, false, 210);

    int total = (int)s.duration;
    char dur[16];
    std::snprintf(dur, sizeof dur, "%d:%02d", total / 60, total % 60);
    int dh = textHeight(dur, 16);
    drawTextRight(dur, right, row.y + (rowH - dh) / 2, 16, kDim);
  }
  drawText("L1/R1 选择 · A 播放 · B 关闭", px + 30, py + ph - 38, 16, kDim, false, 200);
}

void TopScreen::drawLogin() {
  if (!loginActive_) return;
  setDraw(ren_, SDL_Color{0, 0, 0, 255}, 215);
  SDL_Rect full{0, 0, kWidth, kHeight};
  SDL_RenderFillRect(ren_, &full);
  const int px = 312, py = 140, pw = 400, ph = 470;
  fillRound(ren_, SDL_Rect{px, py, pw, ph}, 24, SDL_Color{14, 15, 21, 255}, 245);
  fillRound(ren_, SDL_Rect{px, py, pw, 1}, 1, SDL_Color{255, 255, 255, 255}, 30);
  const char* title = "手机 QQ 扫码登录";
  int tw = textWidth(title, 30);
  drawText(title, (kWidth - tw) / 2, py + 26, 30, kText, false, 255);
  if (loginQr_) {
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_Rect dst{(kWidth - 300) / 2, py + 82, 300, 300};
    SDL_RenderCopy(ren_, loginQr_, nullptr, &dst);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
  }
  int sw = textWidth(loginStatus_, 20);
  drawText(loginStatus_, (kWidth - sw) / 2, py + 400, 20, kDim, false, 255);
  const char* hint = "按 B 跳过，匿名模式";
  int hw = textWidth(hint, 16);
  drawText(hint, (kWidth - hw) / 2, py + 434, 16, kDim, false, 190);
}

void TopScreen::drawBadges(const Song& s) {
  struct Badge { std::string text; SDL_Color color; };
  std::vector<Badge> badges;
  badges.push_back({s.quality, kAccent});
  badges.push_back({"MP3", kDim});
  badges.push_back({"在线", kDim});
  if (!playMode_.empty()) badges.push_back({playMode_, kDim});
  int x = kRightX;
  const int y = 640, h = 36;
  for (const auto& b : badges) {
    int tw = textWidth(b.text, 20);
    int w = tw + 28;
    fillRound(ren_, SDL_Rect{x, y, w, h}, 18, SDL_Color{255, 255, 255, 255}, 12);
    drawText(b.text, x + 14, y + 7, 20, b.color, false, 235);
    x += w + 12;
  }
}

void TopScreen::beginTransition() {
  if (!ren_ || !hasFrame_) return;
  if (trans_) {
    SDL_DestroyTexture(trans_);
    trans_ = nullptr;
  }
  transActive_ = false;
  trans_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, kWidth,
                             kHeight);
  if (!trans_) return;
  if (SDL_SetRenderTarget(ren_, trans_) != 0) {
    SDL_DestroyTexture(trans_);
    trans_ = nullptr;
    return;
  }
  SDL_SetRenderDrawColor(ren_, 10, 11, 16, 255);
  SDL_RenderClear(ren_);
  draw(lastKey_, lastSong_, lastPos_, lastPlaying_);
  SDL_SetRenderTarget(ren_, nullptr);
  SDL_SetTextureBlendMode(trans_, SDL_BLENDMODE_BLEND);
  // Start the fade when the *new* frame is first drawn, not when the old frame is captured:
  // loading the new cover/lyrics can take a few hundred ms.
  transStart_ = 0;
  transActive_ = true;
}

void TopScreen::drawTransition() {
  if (!transActive_ || !trans_) return;
  Uint64 elapsed = SDL_GetTicks64() - transStart_;
  const Uint64 duration = 360;
  if (elapsed >= duration) {
    SDL_DestroyTexture(trans_);
    trans_ = nullptr;
    transActive_ = false;
    return;
  }
  int alpha = 255 - (int)(elapsed * 255 / duration);
  SDL_SetTextureAlphaMod(trans_, (Uint8)std::max(0, std::min(255, alpha)));
  SDL_RenderCopy(ren_, trans_, nullptr, nullptr);
  SDL_SetTextureAlphaMod(trans_, 255);
}

void TopScreen::draw(const std::string& key, const Song& song, double pos, bool playing) {
  currentKey_ = key;
  if (!mediaOrder_.empty() && mediaOrder_.back() != key) {
    auto it = std::find(mediaOrder_.begin(), mediaOrder_.end(), key);
    if (it != mediaOrder_.end()) mediaOrder_.splice(mediaOrder_.end(), mediaOrder_, it);
  }
  lastKey_ = key;
  lastSong_ = song;
  lastPos_ = pos;
  lastPlaying_ = playing;
  hasFrame_ = true;
  if (transActive_ && transStart_ == 0) transStart_ = SDL_GetTicks64();
  auto it = media_.find(key);
  const Media* m = it == media_.end() ? nullptr : &it->second;
  drawBackground(m);
  drawHeader(pos, playing);
  drawCover(m);
  drawInfo(song);
  drawLyrics(m, pos);
  if (progressVisible_) drawProgress(song, pos, playing);
  drawQueue();
  drawToast();
  drawLogin();
  drawTransition();
}

}  // namespace qq
