// Thin libmpv audio-only wrapper.  The app compiles without HAVE_MPV on the host (stub).
#pragma once

#include <string>

struct mpv_handle;

namespace qq {

class MpvAudioPlayer {
 public:
  ~MpvAudioPlayer();

  bool init();
  bool load(const std::string& url, bool startPaused = false);
  void poll();
  void togglePause();
  void setPaused(bool paused);
  void setVolume(int volume);
  void seek(double seconds);
  void reloadAudio();
  void shutdown();

  bool valid() const { return mpv_ != nullptr; }
  bool loaded() const { return loaded_; }
  bool paused() const { return paused_; }
  bool eof() const { return eof_; }
  double position() const { return pos_; }
  double duration() const { return dur_; }
  int buffering() const { return buffering_; }

 private:
  mpv_handle* mpv_ = nullptr;
  bool loaded_ = false, paused_ = false, eof_ = false;
  double pos_ = 0.0, dur_ = 0.0;
  int buffering_ = 100;
#ifdef HAVE_MPV
  bool firstAudio_ = false;
  double loadAtMs_ = 0.0;
#endif
};

}  // namespace qq
