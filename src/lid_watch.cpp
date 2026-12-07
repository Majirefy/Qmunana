#include "lid_watch.h"

#include <cstdio>
#include <cstring>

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

void readSwitches(int fd, unsigned long* sw) {
  std::memset(sw, 0, sizeof(unsigned long) * (SW_MAX / (8 * sizeof(long)) + 1));
  ioctl(fd, EVIOCGSW(sizeof(unsigned long) * (SW_MAX / (8 * sizeof(long)) + 1)), sw);
}
#endif
}  // namespace

LidWatch::~LidWatch() {
#ifdef __linux__
  for (int fd : fds_) close(fd);
#endif
  fds_.clear();
}

bool LidWatch::init() {
#ifdef __linux__
  DIR* d = opendir("/dev/input");
  if (!d) return false;
  const size_t words = SW_MAX / (8 * sizeof(long)) + 1;
  while (dirent* e = readdir(d)) {
    if (std::strncmp(e->d_name, "event", 5) != 0) continue;
    std::string path = std::string("/dev/input/") + e->d_name;
    int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) continue;
    unsigned long sw[words];
    std::memset(sw, 0, sizeof sw);
    if (ioctl(fd, EVIOCGBIT(EV_SW, sizeof sw), sw) < 0) {
      close(fd);
      continue;
    }
    bool lid = hasBit(sw, SW_LID), hp = hasBit(sw, SW_HEADPHONE_INSERT);
    if (!lid && !hp) {
      close(fd);
      continue;
    }
    fds_.push_back(fd);
    hasLid_ = hasLid_ || lid;
    hasHp_ = hasHp_ || hp;
  }
  closedir(d);
  poll();
  std::fprintf(stderr, "[lid] switches: lid=%d headphones=%d (%zu devices)\n", hasLid_,
               hasHp_, fds_.size());
  return !fds_.empty();
#else
  return false;
#endif
}

void LidWatch::poll() {
#ifdef __linux__
  const size_t words = SW_MAX / (8 * sizeof(long)) + 1;
  bool lid = false, hp = false;
  for (int fd : fds_) {
    unsigned long sw[words];
    readSwitches(fd, sw);
    lid = lid || (hasLid_ && hasBit(sw, SW_LID));
    hp = hp || (hasHp_ && hasBit(sw, SW_HEADPHONE_INSERT));
  }
  if (hasLid_) lid_ = lid;
  if (hasHp_) hp_ = hp;
#endif
}

}  // namespace qq
