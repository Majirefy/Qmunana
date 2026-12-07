#include "osd_watch.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace qq {

static bool slurp(const std::string& path, std::string& out) {
  out.clear();
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

bool OsdWatch::init() {
  const char* env = std::getenv("QQ_OSD_PATH");
  if (env && *env) path_ = env;
  std::string text;
  if (slurp(path_, text)) {
    last_ = text;
    primed_ = true;
  }
  std::fprintf(stderr, "[osd] watching %s (%s)\n", path_.c_str(),
               primed_ ? "existing value ignored" : "waiting");
  return true;
}

bool OsdWatch::poll(int& kind, int& percent) {
  std::string text;
  if (!slurp(path_, text)) return false;
  if (text == last_) return false;
  last_ = text;
  char what[32] = {};
  int pct = -1;
  if (std::sscanf(text.c_str(), "%31s %d", what, &pct) != 2) return false;
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  kind = (std::strcmp(what, "brightness") == 0) ? 1 : 0;
  percent = pct;
  primed_ = true;
  return true;
}

}  // namespace qq
