#include "ampwatch.h"

#include <cerrno>
#include <cstring>

#ifdef __linux__
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#endif

namespace qq {

#ifdef __linux__
bool AmpWatch::start(std::function<void(const std::string&)> cb) {
  onFail_ = std::move(cb);
  fd_ = open("/dev/kmsg", O_RDONLY | O_NONBLOCK | O_CLOEXEC);
  if (fd_ < 0) return false;
  lseek(fd_, 0, SEEK_END);
  if (pipe(stopPipe_) < 0) {
    close(fd_);
    fd_ = -1;
    return false;
  }
  thread_ = std::thread([this] { run(); });
  return true;
}

void AmpWatch::stop() {
  if (!thread_.joinable()) return;
  char c = 'q';
  if (write(stopPipe_[1], &c, 1) < 0) {}
  thread_.join();
  close(stopPipe_[0]);
  close(stopPipe_[1]);
  if (fd_ >= 0) close(fd_);
  fd_ = -1;
}

void AmpWatch::run() {
  char buf[2048];
  for (;;) {
    pollfd p[2] = {{fd_, POLLIN, 0}, {stopPipe_[0], POLLIN, 0}};
    if (poll(p, 2, -1) < 0 && errno != EINTR) return;
    if (p[1].revents) return;
    for (;;) {
      ssize_t n = read(fd_, buf, sizeof buf - 1);
      if (n < 0) {
        if (errno == EPIPE) continue;
        break;
      }
      buf[n] = 0;
      const char* text = std::strchr(buf, ';');
      text = text ? text + 1 : buf;
      if (!std::strstr(text, "aw88166") || !std::strstr(text, "device start failed") ||
          !std::strstr(text, "retry = 4"))
        continue;
      std::string chip = text;
      size_t colon = chip.find(':');
      chip = colon == std::string::npos ? "aw88166" : chip.substr(0, colon);
      if (onFail_) onFail_(chip);
    }
  }
}
#else
bool AmpWatch::start(std::function<void(const std::string&)>) { return false; }
void AmpWatch::stop() {}
void AmpWatch::run() {}
#endif

}  // namespace qq
