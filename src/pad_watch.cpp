#include "pad_watch.h"

#include <cstdio>
#include <cstring>
#include <string>

#ifdef __linux__
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace qq {
namespace {
#ifdef __linux__
bool hasBit(const unsigned long* bits, int bit) {
  return (bits[bit / (8 * sizeof(long))] >> (bit % (8 * sizeof(long)))) & 1;
}

PadAction mapCode(int code) {
  switch (code) {
    case BTN_DPAD_UP: return PadAction::Up;
    case BTN_DPAD_DOWN: return PadAction::Down;
    case BTN_DPAD_LEFT: return PadAction::Left;
    case BTN_DPAD_RIGHT: return PadAction::Right;
    // BananaOS retrogame_joypad: the firmware's codes are not the standard BTN_* names.
    case 304: return PadAction::B;
    case 305: return PadAction::A;
    case 307: return PadAction::X;
    case 308: return PadAction::Y;
    case 310: return PadAction::L1;
    case 311: return PadAction::R1;
    case 312: return PadAction::L2;
    case 313: return PadAction::R2;
    case 314: return PadAction::Select;
    case 315: return PadAction::Start;
    case 316: return PadAction::Quit;
    default: return PadAction::Quit;  // unused
  }
}
#endif
}  // namespace

PadWatch::~PadWatch() {
#ifdef __linux__
  for (int fd : fds_) close(fd);
#endif
  fds_.clear();
}

bool PadWatch::init() {
#ifdef __linux__
  DIR* d = opendir("/dev/input");
  if (!d) return false;
  const size_t words = (KEY_MAX + 1 + 8 * sizeof(long) - 1) / (8 * sizeof(long));
  while (dirent* e = readdir(d)) {
    if (std::strncmp(e->d_name, "event", 5) != 0) continue;
    std::string path = std::string("/dev/input/") + e->d_name;
    int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) continue;
    char name[256] = {};
    ioctl(fd, EVIOCGNAME(sizeof name), name);
    std::vector<unsigned long> keys(words, 0);
    if (ioctl(fd, EVIOCGBIT(EV_KEY, keys.size() * sizeof(unsigned long)), keys.data()) < 0) {
      close(fd);
      continue;
    }
    bool pad = hasBit(keys.data(), BTN_SOUTH) || hasBit(keys.data(), BTN_EAST) ||
               hasBit(keys.data(), BTN_DPAD_UP);
    bool named = std::strstr(name, "retrogame") || std::strstr(name, "ANBERNIC");
    if (!pad && !named) {
      close(fd);
      continue;
    }
    fds_.push_back(fd);
    std::fprintf(stderr, "[pad] %s (%s)\n", path.c_str(), name);
  }
  closedir(d);
  return !fds_.empty();
#else
  return false;
#endif
}

void PadWatch::poll(std::vector<PadAction>& out) {
#ifdef __linux__
  for (int fd : fds_) {
    input_event ev;
    while (read(fd, &ev, sizeof ev) == (ssize_t)sizeof ev) {
      if (ev.type != EV_KEY) continue;
      if (ev.value != 1) continue;  // press only
      if (ev.code == 316) {
        out.push_back(PadAction::Quit);
        continue;
      }
      PadAction a = mapCode(ev.code);
      if (ev.code >= 304 && ev.code <= 316) out.push_back(a);
      else if (ev.code == BTN_DPAD_UP || ev.code == BTN_DPAD_DOWN ||
               ev.code == BTN_DPAD_LEFT || ev.code == BTN_DPAD_RIGHT)
        out.push_back(a);
    }
  }
#endif
}

}  // namespace qq
