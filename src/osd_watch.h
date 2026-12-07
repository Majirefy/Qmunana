// Watches BananaOS's /run/banana/osd (written by bananad for the volume/brightness keys).
#pragma once

#include <string>

namespace qq {

class OsdWatch {
 public:
  bool init();
  // True when the file changed: kind 0 volume, 1 brightness.
  bool poll(int& kind, int& percent);

 private:
  std::string path_ = "/run/banana/osd";
  std::string last_;
  bool primed_ = false;
};

}  // namespace qq
