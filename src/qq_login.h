// QQ QR login (old ptlogin flow) with curl + a cookie jar, run on a worker thread.
#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <thread>

namespace qq {

class QqLogin {
 public:
  // 0 idle, 1 running, 2 success, 3 error, 4 expired
  enum State { kIdle = 0, kRunning = 1, kSuccess = 2, kError = 3, kExpired = 4 };

  ~QqLogin();
  void start(const std::string& dataDir);
  void stop();
  int state() const { return state_.load(); }
  std::string status() const;
  std::string qrPath() const;
  std::string error() const;

 private:
  void run();
  void setStatus(const std::string& s);
  void setError(const std::string& s);

  std::thread worker_;
  std::atomic<int> state_{kIdle};
  std::atomic<bool> stop_{false};
  mutable std::mutex mu_;
  std::string status_, qr_, dataDir_, jar_, error_;
};

}  // namespace qq
