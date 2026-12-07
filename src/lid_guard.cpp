#include "lid_guard.h"

#include <cctype>
#include <dirent.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

namespace qq {
namespace {

std::string envOr(const char* key, const char* fallback) {
  const char* v = std::getenv(key);
  return (v && *v) ? std::string(v) : std::string(fallback);
}

std::string runDir() { return envOr("QQ_RUN_DIR", "/run/banana"); }

std::string etcConf() {
  const char* t = std::getenv("QQ_BANANAD_CONF");
  return t ? std::string(t) + "/etc.conf" : std::string("/etc/banana/bananad.conf");
}

std::string dataConf() {
  const char* t = std::getenv("QQ_BANANAD_CONF");
  return t ? std::string(t) + "/data.conf" : std::string("/data/banana/bananad.conf");
}

bool slurp(const std::string& path, std::string& out) {
  out.clear();
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

unsigned modeOf(const std::string& path) {
  struct stat st;
  return stat(path.c_str(), &st) == 0 ? (st.st_mode & 07777) : 0644;
}

void pokeBananad() {
#ifdef __linux__
  DIR* d = opendir("/proc");
  if (!d) return;
  while (dirent* e = readdir(d)) {
    if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
    char path[300], comm[32] = "";
    std::snprintf(path, sizeof path, "/proc/%s/comm", e->d_name);
    if (FILE* f = std::fopen(path, "r")) {
      if (std::fgets(comm, sizeof comm, f)) comm[std::strcspn(comm, "\n")] = 0;
      std::fclose(f);
    }
    if (!std::strcmp(comm, "bananad")) kill(std::atoi(e->d_name), SIGHUP);
  }
  closedir(d);
#endif
}

struct Line {
  size_t at, len;
};

std::vector<Line> linesOf(const std::string& text) {
  std::vector<Line> out;
  size_t at = 0;
  while (at < text.size()) {
    size_t nl = text.find('\n', at);
    if (nl == std::string::npos) nl = text.size();
    out.push_back({at, nl - at});
    at = nl + 1;
  }
  return out;
}

std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace((unsigned char)s[a])) ++a;
  while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
  return s.substr(a, b - a);
}

bool isLidLine(const std::string& line, std::string* value = nullptr) {
  if (line.empty() || line[0] == '#') return false;
  size_t eq = line.find('=');
  if (eq == std::string::npos) return false;
  if (trim(line.substr(0, eq)) != "lid_sleep") return false;
  if (value) *value = trim(line.substr(eq + 1));
  return true;
}

int lastLidLine(const std::string& text, const std::vector<Line>& lines) {
  int last = -1;
  for (size_t i = 0; i < lines.size(); ++i)
    if (isLidLine(text.substr(lines[i].at, lines[i].len))) last = (int)i;
  return last;
}

bool check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  return ok;
}

}  // namespace

bool writeFileDurable(const std::string& path, const std::string& data, unsigned mode) {
  std::string tmp = path + ".tmp";
  int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, mode);
  if (fd < 0) return false;
  size_t off = 0;
  while (off < data.size()) {
    ssize_t n = write(fd, data.data() + off, data.size() - off);
    if (n <= 0) {
      close(fd);
      unlink(tmp.c_str());
      return false;
    }
    off += (size_t)n;
  }
  if (fsync(fd) != 0) {
    close(fd);
    unlink(tmp.c_str());
    return false;
  }
  close(fd);
  if (rename(tmp.c_str(), path.c_str()) != 0) {
    unlink(tmp.c_str());
    return false;
  }
  chmod(path.c_str(), mode);
  return true;
}

bool lidSleepIn(const std::string& conf, bool& found) {
  found = false;
  bool on = false;
  for (const Line& l : linesOf(conf)) {
    std::string v;
    if (!isLidLine(conf.substr(l.at, l.len), &v)) continue;
    found = true;
    on = (v == "yes" || v == "1");
  }
  return on;
}

bool lidSleepEffective(const std::string& etcConf, const std::string& dataConf) {
  bool on = true, found = false;  // bananad's default
  bool e = lidSleepIn(etcConf, found);
  if (found) on = e;
  bool d = lidSleepIn(dataConf, found);
  if (found) on = d;
  return on;
}

std::string lidNoteText(const LidNote& n) {
  return "mode=" + n.mode + "\nconf=" + n.conf + "\nwas=" + n.was + "\nwrote=" +
         n.wrote + "\nnl=" + (n.nl ? "1" : "0") + "\n";
}

bool parseLidNote(const std::string& text, LidNote& n) {
  n = LidNote();
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    if (k == "mode") n.mode = v;
    else if (k == "conf") n.conf = v;
    else if (k == "was") n.was = v;
    else if (k == "wrote") n.wrote = v;
    else if (k == "nl") n.nl = (v == "1");
  }
  return (n.mode == "changed" || n.mode == "added" || n.mode == "created") &&
         !n.wrote.empty() && !n.conf.empty();
}

std::string lidSleepOff(const std::string& data, bool exists, LidNote& note) {
  const std::string wrote = "lid_sleep = no";
  note.wrote = wrote;
  note.nl = false;
  note.was.clear();
  std::vector<Line> lines = linesOf(data);
  int i = lastLidLine(data, lines);
  if (i >= 0) {
    note.mode = "changed";
    note.was = data.substr(lines[i].at, lines[i].len);
    return data.substr(0, lines[i].at) + wrote + data.substr(lines[i].at + lines[i].len);
  }
  note.mode = exists ? "added" : "created";
  note.nl = !data.empty() && data.back() != '\n';
  return data + (note.nl ? "\n" : "") + wrote + "\n";
}

LidRestore lidRestore(const std::string& data, bool exists, const LidNote& note,
                      std::string& out) {
  out.clear();
  if (!exists) return LidRestore::Skip;
  std::vector<Line> lines = linesOf(data);
  int i = lastLidLine(data, lines);
  if (i < 0 || data.compare(lines[i].at, lines[i].len, note.wrote) != 0 ||
      lines[i].len != note.wrote.size())
    return LidRestore::Skip;
  const Line& l = lines[i];
  if (note.mode == "changed") {
    out = data.substr(0, l.at) + note.was + data.substr(l.at + l.len);
    return LidRestore::Write;
  }
  size_t end = l.at + l.len;
  bool hadNl = end < data.size();
  out = data.substr(0, l.at) + data.substr(hadNl ? end + 1 : end);
  bool wasLast = (size_t)i == lines.size() - 1;
  if (note.nl && wasLast && !out.empty() && out.back() == '\n') out.pop_back();
  if (note.mode == "created" && out.empty()) return LidRestore::Remove;
  return LidRestore::Write;
}

bool askBananadSleep() {
  struct stat st;
  if (stat(runDir().c_str(), &st) != 0) return false;
  std::string path = runDir() + "/sleep-now";
  FILE* f = std::fopen(path.c_str(), "w");
  if (!f) return false;
  std::fclose(f);
  pokeBananad();
  return true;
}

void LidGuard::hold() {
  struct stat st;
  if (stat(runDir().c_str(), &st) != 0) return;  // not BananaOS
  std::string etc, data;
  slurp(etcConf(), etc);
  bool exists = slurp(dataConf(), data);
  if (!lidSleepEffective(etc, data)) {
    std::fprintf(stderr, "[lid] BananaOS's lid sleep is off already\n");
    return;
  }
  LidNote note;
  note.conf = dataConf();
  std::string out = lidSleepOff(data, exists, note);
  if (!writeFileDurable(notePath(), lidNoteText(note))) {
    std::fprintf(stderr, "[lid] can't write %s: lid sleep left on\n", notePath().c_str());
    return;
  }
  if (!writeFileDurable(note.conf, out, modeOf(note.conf))) {
    std::fprintf(stderr, "[lid] can't write %s: lid sleep left on\n", note.conf.c_str());
    unlink(notePath().c_str());
    return;
  }
  held_ = true;
  pokeBananad();
  std::fprintf(stderr, "[lid] sleep off while playing (%s)\n", note.mode.c_str());
}

void LidGuard::restore(bool lidClosed) {
  held_ = false;
  std::string text;
  if (!slurp(notePath(), text)) return;
  LidNote note;
  if (!parseLidNote(text, note)) {
    std::fprintf(stderr, "[lid] %s unreadable: removed\n", notePath().c_str());
    unlink(notePath().c_str());
    return;
  }
  std::string data, out;
  bool exists = slurp(note.conf, data);
  LidRestore r = lidRestore(data, exists, note, out);
  bool ok = true;
  if (r == LidRestore::Write) ok = writeFileDurable(note.conf, out, modeOf(note.conf));
  else if (r == LidRestore::Remove) ok = (unlink(note.conf.c_str()) == 0);
  if (!ok) {
    std::fprintf(stderr, "[lid] can't put %s back (note kept)\n", note.conf.c_str());
    return;
  }
  unlink(notePath().c_str());
  if (r == LidRestore::Skip)
    std::fprintf(stderr, "[lid] restore skipped: changed in BananaOS Settings\n");
  else
    std::fprintf(stderr, "[lid] sleep restored\n");
  if (lidClosed) {
    std::string etc, now;
    slurp(etcConf(), etc);
    slurp(note.conf, now);
    if (lidSleepEffective(etc, now)) {
      std::fprintf(stderr, "[lid] closed: asking bananad to sleep\n");
      askBananadSleep();
    }
  }
  pokeBananad();
}

void LidGuard::recover() {
  if (noteDir_.empty()) return;
  struct stat st;
  if (stat(notePath().c_str(), &st) != 0) return;
  std::fprintf(stderr, "[lid] a note from a run that didn't end: putting lid sleep back\n");
  restore(false);
}

void LidGuard::tick(unsigned nowMs, bool wants, bool lidClosed) {
  if (noteDir_.empty()) return;
  if (wants) {
    offSince_ = 0;
    if (!held_ && !tried_) hold();
    tried_ = true;
    return;
  }
  tried_ = false;
  if (!held_) return;
  if (!offSince_) offSince_ = nowMs ? nowMs : 1;
  else if (nowMs - offSince_ >= 3000) {
    offSince_ = 0;
    restore(lidClosed);
  }
}

void LidGuard::release(bool lidClosed) {
  offSince_ = 0;
  tried_ = false;
  if (held_) restore(lidClosed);
}

bool lidSelftest() {
  char tmpl[] = "/tmp/qq-lid-XXXXXX";
  char* dir = mkdtemp(tmpl);
  if (!dir) return check(false, "mkdtemp");
  std::string root = dir;
  std::string state = root + "/state", run = root + "/run", conf = root + "/conf";
  mkdir(state.c_str(), 0755);
  mkdir(run.c_str(), 0755);
  mkdir(conf.c_str(), 0755);
  writeFileDurable(conf + "/etc.conf", "lid_sleep = yes\nautosleep_minutes = 10\n");
  setenv("QQ_STATE_DIR", state.c_str(), 1);
  setenv("QQ_RUN_DIR", run.c_str(), 1);
  setenv("QQ_BANANAD_CONF", conf.c_str(), 1);

  bool ok = true;
  std::string etc, data;
  slurp(conf + "/etc.conf", etc);
  ok &= check(lidSleepEffective(etc, ""), "effective defaults on");

  LidGuard g;
  g.configure(state);
  g.recover();
  g.tick(1000, true, false);
  ok &= check(g.holding(), "hold while playing");
  slurp(conf + "/data.conf", data);
  ok &= check(data.find("lid_sleep = no") != std::string::npos, "writes lid_sleep = no");
  ok &= check(access((state + "/lid-restore").c_str(), F_OK) == 0, "note written");
  ok &= check(!lidSleepEffective(etc, data), "effective off after hold");

  g.release(false);
  ok &= check(access((conf + "/data.conf").c_str(), F_OK) != 0, "created file removed");
  ok &= check(access((state + "/lid-restore").c_str(), F_OK) != 0, "note removed");

  // A user change during playback wins over the undo.
  g.tick(2000, true, false);
  writeFileDurable(conf + "/data.conf", "lid_sleep = yes\n# user\n");
  g.release(false);
  slurp(conf + "/data.conf", data);
  ok &= check(data.find("# user") != std::string::npos, "user change kept");
  ok &= check(access((state + "/lid-restore").c_str(), F_OK) != 0, "note gone after skip");

  // A crash leaves the note; the next start puts the file back.
  g.tick(3000, true, false);
  LidGuard after;
  after.configure(state);
  after.recover();
  slurp(conf + "/data.conf", data);
  ok &= check(data.find("# user") != std::string::npos &&
                  data.find("lid_sleep = yes") != std::string::npos,
              "crash note recovered to the user's line");
  ok &= check(access((state + "/lid-restore").c_str(), F_OK) != 0, "recover clears note");

  // 3 s of not playing restores.
  g.tick(4000, true, false);
  g.tick(5000, false, false);
  g.tick(6000, false, false);
  ok &= check(g.holding(), "still held 1 s after pause");
  g.tick(8000, false, false);
  ok &= check(!g.holding(), "restored 3 s after pause");
  slurp(conf + "/data.conf", data);
  ok &= check(data.find("lid_sleep = no") == std::string::npos,
              "no lid_sleep = no left behind");
  ok &= check(access((state + "/lid-restore").c_str(), F_OK) != 0, "note gone at the end");

  std::string cmd = "rm -rf '" + root + "'";
  if (std::system(cmd.c_str()) != 0) {}
  std::printf("%s\n", ok ? "lid selftest: all passed" : "lid selftest: FAILED");
  return ok;
}

}  // namespace qq
