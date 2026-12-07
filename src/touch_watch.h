// Bottom-panel touchscreen (Goodix) reader: tap and drag coordinates in 1024x768.
#pragma once

namespace qq {

class TouchWatch {
 public:
  ~TouchWatch();
  bool init();
  void poll();
  void clearEdges();

  bool down() const { return down_; }
  bool pressed() const { return pressed_; }
  bool released() const { return released_; }
  int x() const { return x_; }
  int y() const { return y_; }
  int startX() const { return startX_; }
  int startY() const { return startY_; }

 private:
  int fd_ = -1;
  int minX_ = 0, maxX_ = 1, minY_ = 0, maxY_ = 1;
  int rawX_ = 0, rawY_ = 0;
  int x_ = 0, y_ = 0, startX_ = 0, startY_ = 0;
  bool down_ = false, pressed_ = false, released_ = false, haveStart_ = false;
};

}  // namespace qq
