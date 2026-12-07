// Lid sleep handling for the Qmunana player.
//
// BananaOS's bananad suspends the handheld when the lid shuts (`lid_sleep = yes`).  While music
// plays we flip that line of /data/banana/bananad.conf to `no`, keep a note to undo it, and put it
// back a few seconds after playback stops.  The pure rules and the note format are ported from
// Banana Player (MIT, https://github.com/tonywei92/banana-player, src/lidsleep.*).
//
// Everything is testable without BananaOS: QQ_RUN_DIR, QQ_BANANAD_CONF (a folder with etc.conf and
// data.conf) and QQ_STATE_DIR point it elsewhere; a missing run folder means "not BananaOS".
#pragma once

#include <string>

namespace qq {

struct LidNote {
  std::string mode;  // changed | added | created
  std::string conf;
  std::string was;
  std::string wrote;
  bool nl = false;
};

// The exact text /data/banana/bananad.conf needs, keeping every other byte.
std::string lidNoteText(const LidNote& n);
bool parseLidNote(const std::string& text, LidNote& n);
bool lidSleepIn(const std::string& conf, bool& found);
bool lidSleepEffective(const std::string& etcConf, const std::string& dataConf);
std::string lidSleepOff(const std::string& data, bool exists, LidNote& note);
enum class LidRestore { Write, Remove, Skip };
LidRestore lidRestore(const std::string& data, bool exists, const LidNote& note,
                      std::string& out);

bool writeFileDurable(const std::string& path, const std::string& data,
                      unsigned mode = 0644);

// Ask bananad for a sleep now: /run/banana/sleep-now + SIGHUP (it unlinks the file and sleeps).
bool askBananadSleep();

class LidGuard {
 public:
  void configure(const std::string& stateDir) { noteDir_ = stateDir; }
  void recover();  // undo a note left by a crash / power loss
  void tick(unsigned nowMs, bool wants, bool lidClosed);
  void release(bool lidClosed);
  bool holding() const { return held_; }

 private:
  void hold();
  void restore(bool lidClosed);
  std::string notePath() const { return noteDir_ + "/lid-restore"; }
  std::string noteDir_;
  bool held_ = false, tried_ = false;
  unsigned offSince_ = 0;
};

// Host self-test: temp dirs, created/changed/user-skip/crash-recover. Prints PASS/FAIL.
bool lidSelftest();

}  // namespace qq
