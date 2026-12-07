// Lid / headphone switch polling.  Linux only (the handheld); elsewhere init() returns false.
#pragma once

#include <vector>

namespace qq {

class LidWatch {
 public:
  ~LidWatch();
  bool init();  // opens every input device that can report SW_LID or SW_HEADPHONE_INSERT
  void poll();  // reads the switches now (EVIOCGSW)
  bool lidClosed() const { return lid_; }
  bool headphonesIn() const { return hp_; }
  bool hasLid() const { return hasLid_; }
  bool hasHeadphones() const { return hasHp_; }

 private:
  std::vector<int> fds_;
  bool lid_ = false, hp_ = false;
  bool hasLid_ = false, hasHp_ = false;
};

}  // namespace qq
