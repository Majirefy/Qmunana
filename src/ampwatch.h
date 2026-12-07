// Watch /dev/kmsg for the RG DS Plus's aw88166 speaker amplifier giving up on a stream start.
#pragma once

#include <functional>
#include <string>
#include <thread>

namespace qq {

class AmpWatch {
 public:
  bool start(std::function<void(const std::string&)> onFail);
  void stop();
  ~AmpWatch() { stop(); }

 private:
  void run();
  std::function<void(const std::string&)> onFail_;
  std::thread thread_;
  int fd_ = -1;
  int stopPipe_[2] = {-1, -1};
};

}  // namespace qq
