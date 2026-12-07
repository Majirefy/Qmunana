#include "touch_watch.h"

#include <cstdio>
#include <cstring>

#ifdef __linux__
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace qq {
#ifdef __linux__
namespace {
bool hasBit(const unsigned long* bits, int bit) {
  return (bits[bit / (8 * sizeof(long))] >> (bit % (8 * sizeof(long)))) & 1UL;
}
}  // namespace

TouchWatch::~TouchWatch() {
  if (fd_ >= 0) close(fd_);
}

bool TouchWatch::init() {
  // The launcher disables the touch controller before starting a Port; restore it.
  if (FILE* f = std::fopen("/sys/class/anbernic_misc/tpctrl", "w")) {
    std::fputc('0', f);
    std::fclose(f);
    std::fprintf(stderr, "[touch] tpctrl restored to 0\n");
  }
  const size_t absWords = (ABS_MAX + 1 + 8 * sizeof(long) - 1) / (8 * sizeof(long));
  for (int i = 0; i < 32 && fd_ < 0; ++i) {
    char path[40];
    std::snprintf(path, sizeof path, "/dev/input/event%d", i);
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) continue;
    unsigned long absbits[absWords];
    std::memset(absbits, 0, sizeof absbits);
    if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof absbits), absbits) < 0 ||
        !hasBit(absbits, ABS_MT_POSITION_X) || !hasBit(absbits, ABS_MT_POSITION_Y)) {
      close(fd);
      continue;
    }
    struct input_absinfo xi {}, yi {};
    if (ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &xi) < 0 ||
        ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &yi) < 0) {
      close(fd);
      continue;
    }
    char name[128] = {};
    ioctl(fd, EVIOCGNAME(sizeof name - 1), name);
    fd_ = fd;
    minX_ = xi.minimum;
    maxX_ = xi.maximum > xi.minimum ? xi.maximum : xi.minimum + 1;
    minY_ = yi.minimum;
    maxY_ = yi.maximum > yi.minimum ? yi.maximum : yi.minimum + 1;
    std::fprintf(stderr, "[touch] %s (%s) x=%d..%d y=%d..%d\n", path, name, minX_, maxX_,
                 minY_, maxY_);
    break;
  }
  return fd_ >= 0;
}

void TouchWatch::poll() {
  pressed_ = released_ = false;
  if (fd_ < 0) return;
  input_event ev;
  for (;;) {
    ssize_t n = read(fd_, &ev, sizeof ev);
    if (n != (ssize_t)sizeof ev) break;
    if (ev.type == EV_KEY && (ev.code == BTN_TOUCH || ev.code == BTN_TOOL_FINGER)) {
      bool now = ev.value != 0;
      if (now && !down_) {
        down_ = true;
        pressed_ = true;
        haveStart_ = false;
      } else if (!now && down_) {
        down_ = false;
        released_ = true;
      }
    } else if (ev.type == EV_ABS) {
      if (ev.code == ABS_MT_POSITION_X || ev.code == ABS_X) {
        rawX_ = ev.value;
      } else if (ev.code == ABS_MT_POSITION_Y || ev.code == ABS_Y) {
        rawY_ = ev.value;
      } else if (ev.code == ABS_MT_TRACKING_ID) {
        bool now = ev.value >= 0;
        if (now && !down_) {
          down_ = true;
          pressed_ = true;
          haveStart_ = false;
        } else if (!now && down_) {
          down_ = false;
          released_ = true;
        }
      }
    } else if (ev.type == EV_SYN && ev.code == SYN_REPORT && down_) {
      x_ = (rawX_ - minX_) * 1024 / (maxX_ - minX_);
      y_ = (rawY_ - minY_) * 768 / (maxY_ - minY_);
      x_ = x_ < 0 ? 0 : (x_ > 1023 ? 1023 : x_);
      y_ = y_ < 0 ? 0 : (y_ > 767 ? 767 : y_);
      if (!haveStart_) {
        haveStart_ = true;
        startX_ = x_;
        startY_ = y_;
        std::fprintf(stderr, "[touch] down %d,%d\n", x_, y_);
      }
    }
  }
}

void TouchWatch::clearEdges() {
  pressed_ = released_ = false;
}
#else
TouchWatch::~TouchWatch() = default;
bool TouchWatch::init() { return false; }
void TouchWatch::poll() {}
void TouchWatch::clearEdges() {}
#endif
}  // namespace qq
