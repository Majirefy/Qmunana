// Gamepad buttons for the global media keys (Linux evdev; the handheld only).
#pragma once

#include <vector>

namespace qq {

enum class PadAction {
  Up, Down, Left, Right,
  A, B, X, Y,
  L1, L2, R1, R2,
  Start, Select, Quit
};

class PadWatch {
 public:
  ~PadWatch();
  bool init();  // finds the retrogame_joypad (or any device with a gamepad face button)
  void poll(std::vector<PadAction>& out);  // presses since the last call
  int deviceCount() const { return (int)fds_.size(); }

 private:
  std::vector<int> fds_;
};

}  // namespace qq
