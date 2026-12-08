#include "qq_login.h"

#include <sys/stat.h>

#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>
#include <sstream>
#include <vector>

namespace qq {
namespace {

const char* kUa =
    "Mozilla/5.0 (X11; Linux aarch64) AppleWebKit/537.36 (KHTML, like Gecko) "
    "Chrome/131.0.0.0 Safari/537.36";
const char* kAppId = "716027609";
const char* kDaId = "383";
const char* kThirdAid = "100497308";

std::string quote(const std::string& s) {
  std::string out = "'";
  for (char c : s) {
    if (c == '\'') out += "'\\''";
    else out += c;
  }
  out += "'";
  return out;
}

std::string slurp(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

std::string urlEncode(const std::string& s) {
  static const char* hex = "0123456789ABCDEF";
  std::string o;
  for (unsigned char c : s) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
    else {
      o += '%';
      o += hex[c >> 4];
      o += hex[c & 15];
    }
  }
  return o;
}

uint32_t hash33(const std::string& s, uint32_t seed = 0) {
  uint32_t e = seed;
  for (unsigned char c : s) e += (e << 5) + c;
  return e & 0x7fffffff;
}

std::string cookie(const std::string& jar, const std::string& name) {
  std::ifstream f(jar);
  std::string line;
  while (std::getline(f, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::vector<std::string> cols;
    std::stringstream ss(line);
    std::string c;
    while (std::getline(ss, c, '\t')) cols.push_back(c);
    if (cols.size() >= 7 && cols[5] == name) return cols[6];
  }
  return std::string();
}

// curl wrapper: cookies are always read/written from the jar.
bool runCurl(const std::string& jar, const std::string& extra, const std::string& url,
             const std::string& out, bool follow) {
  std::string cmd = "curl -sS --max-time 20 -A " + quote(kUa) + " -e " +
                    quote("https://y.qq.com/") + " -b " + quote(jar) + " -c " + quote(jar) +
                    " ";
  if (follow) cmd += "-L ";
  cmd += extra + " -o " + quote(out) + " " + quote(url) + " 2>/dev/null";
  return std::system(cmd.c_str()) == 0;
}

bool getJson(const std::string& jar, const std::string& url, const std::string& out,
             bool follow = false) {
  return runCurl(jar, std::string(), url, out, follow) && !slurp(out).empty();
}

std::string between(const std::string& s, const std::string& a, const std::string& b) {
  size_t p = s.find(a);
  if (p == std::string::npos) return {};
  p += a.size();
  size_t e = s.find(b, p);
  return e == std::string::npos ? s.substr(p) : s.substr(p, e - p);
}

std::string lower(std::string s) {
  for (char& c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

// Parse ptuiCB('code','0','url','0','msg','')
bool parsePtui(const std::string& text, int& code, std::string& url, std::string& msg) {
  size_t p = text.find("ptuiCB(");
  if (p == std::string::npos) return false;
  p += 7;
  std::vector<std::string> args;
  std::string cur;
  bool in = false;
  for (size_t i = p; i < text.size(); ++i) {
    char c = text[i];
    if (!in) {
      if (c == '\'') { in = true; cur.clear(); }
      else if (c == ')') break;
    } else {
      if (c == '\\' && i + 1 < text.size()) cur += text[++i];
      else if (c == '\'') { args.push_back(cur); in = false; }
      else cur += c;
    }
  }
  if (args.size() < 5) return false;
  code = std::atoi(args[0].c_str());
  url = args[2];
  msg = args[4];
  return true;
}

}  // namespace

QqLogin::~QqLogin() { stop(); }

void QqLogin::start(const std::string& dataDir) {
  stop();
  dataDir_ = dataDir;
  ::mkdir(dataDir_.c_str(), 0755);
  jar_ = dataDir_ + "/qq-cookies.txt";
  // A fresh path per attempt: TopScreen caches by path and would otherwise keep showing
  // the previous QR while the worker overwrites the same file.
  qr_ = dataDir_ + "/qq-qr-" +
        std::to_string((long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::steady_clock::now().time_since_epoch())
                           .count()) +
        ".png";
  stop_ = false;
  state_ = kRunning;
  setStatus("正在获取二维码…");
  worker_ = std::thread([this] { run(); });
}

void QqLogin::stop() {
  stop_ = true;
  if (worker_.joinable()) worker_.join();
}

std::string QqLogin::status() const {
  std::lock_guard<std::mutex> lk(mu_);
  return status_;
}
std::string QqLogin::qrPath() const {
  std::lock_guard<std::mutex> lk(mu_);
  return qr_;
}
std::string QqLogin::error() const {
  std::lock_guard<std::mutex> lk(mu_);
  return error_;
}

void QqLogin::setStatus(const std::string& s) {
  std::lock_guard<std::mutex> lk(mu_);
  status_ = s;
}
void QqLogin::setError(const std::string& s) {
  std::lock_guard<std::mutex> lk(mu_);
  status_ = s;
  error_ = s;
  state_ = kError;
  std::fprintf(stderr, "[login] %s\n", s.c_str());
}

void QqLogin::run() {
  std::srand((unsigned)std::chrono::steady_clock::now().time_since_epoch().count());
  const std::string qrUrl =
      std::string("https://ssl.ptlogin2.qq.com/ptqrshow?") +
      "appid=" + kAppId + "&e=2&l=M&s=3&d=300&v=4&t=" + std::to_string(std::rand()) +
      "&daid=" + kDaId + "&pt_3rd_aid=" + kThirdAid;
  setStatus("正在获取二维码…");
  if (!runCurl(jar_, std::string(), qrUrl, qr_, true)) return setError("二维码请求失败");
  std::string qrsig = cookie(jar_, "qrsig");
  if (qrsig.empty()) return setError("没有拿到 qrsig");
  std::fprintf(stderr, "[login] qr ready qrsig=%.12s...\n", qrsig.c_str());
  setStatus("等待手机 QQ 扫码…");

  const std::string pollBase = std::string("https://ssl.ptlogin2.qq.com/ptqrlogin?") +
                               "u1=" + urlEncode("https://graph.qq.com/oauth2.0/login_jump") +
                               "&ptqrtoken=" + std::to_string(hash33(qrsig)) +
                               "&ptredirect=0&h=1&t=1&g=1&from_ui=1&ptlang=2052&action=0-0-" +
                               std::to_string((long long)std::chrono::duration_cast<
                                                  std::chrono::milliseconds>(
                                                  std::chrono::steady_clock::now().time_since_epoch())
                                                  .count()) +
                               "&js_ver=20102616&js_type=1&pt_uistyle=40&aid=" + kAppId +
                               "&daid=" + kDaId + "&pt_3rd_aid=" + kThirdAid + "&has_onekey=1";
  const std::string pollOut = dataDir_ + "/qq-poll.txt";
  for (int i = 0; i < 120 && !stop_; ++i) {
    if (!getJson(jar_, pollBase, pollOut, false)) continue;
    int code = -1;
    std::string url, msg;
    if (!parsePtui(slurp(pollOut), code, url, msg)) continue;
    if (code == 66) {
      setStatus("等待手机 QQ 扫码…");
    } else if (code == 67) {
      setStatus("已扫码，请在手机上确认…");
    } else if (code == 65) {
      setStatus("二维码已过期");
      state_ = kExpired;
      return;
    } else if (code != 0) {
      setStatus("登录被取消/失败（" + std::to_string(code) + "）");
      state_ = kError;
      return;
    } else {
      // code 0: finish the OAuth dance.
      std::string uin = between(url, "uin=", "&");
      std::string sigx = between(url, "ptsigx=", "&");
      if (uin.empty() || sigx.empty()) return setError("ptuiCB 里没有 uin/ptsigx");
      const std::string check = std::string("https://ssl.ptlogin2.graph.qq.com/check_sig?") +
                                "uin=" + urlEncode(uin) + "&pttype=1&service=ptqrlogin" +
                                "&nodirect=0&ptsigx=" + urlEncode(sigx) +
                                "&s_url=" + urlEncode("https://graph.qq.com/oauth2.0/login_jump") +
                                "&ptlang=2052&ptredirect=100&aid=" + kAppId + "&daid=" + kDaId +
                                "&j_later=0&low_login_hour=0&regmaster=0&pt_login_type=3" +
                                "&pt_aid=0&pt_aaid=16&pt_light=0&pt_3rd_aid=" + kThirdAid;
      const std::string checkOut = dataDir_ + "/qq-checksig.txt";
      if (!runCurl(jar_, std::string(), check, checkOut, false))
        return setError("check_sig 失败");
      std::string pskey = cookie(jar_, "p_skey");
      if (pskey.empty()) return setError("没有拿到 p_skey");
      setStatus("授权中…");
      const std::string redirect =
          "https://y.qq.com/portal/wx_redirect.html?login_type=1&surl=https://y.qq.com/";
      std::string form = "response_type=code&client_id=" + std::string(kThirdAid) +
                         "&redirect_uri=" + urlEncode(redirect) +
                         "&scope=" + urlEncode("get_user_info,get_app_friends") +
                         "&state=state&switch=&from_ptlogin=1&src=1&update_auth=1" +
                         "&openapi=1010_1030&g_tk=" + std::to_string(hash33(pskey, 5381)) +
                         "&auth_time=" +
                         std::to_string((long long)std::chrono::duration_cast<
                                            std::chrono::milliseconds>(
                                            std::chrono::steady_clock::now().time_since_epoch())
                                            .count()) +
                         "&ui=" + std::to_string(std::rand());
      std::string bodyPath = dataDir_ + "/qq-auth-body.txt";
      {
        std::ofstream f(bodyPath, std::ios::binary);
        f << form;
      }
      std::string headers = dataDir_ + "/qq-auth-headers.txt";
      const std::string authOut = dataDir_ + "/qq-auth.txt";
      std::string extra = "-H 'Content-Type: application/x-www-form-urlencoded' --data-binary @" +
                          quote(bodyPath) + " -D " + quote(headers);
      if (!runCurl(jar_, extra, "https://graph.qq.com/oauth2.0/authorize", authOut, false))
        return setError("authorize 失败");
      std::ifstream hf(headers);
      std::string line, location;
      while (std::getline(hf, line)) {
        if (lower(line).rfind("location:", 0) == 0) location = line.substr(9);
      }
      std::string oauthCode = between(location, "code=", "&");
      if (oauthCode.empty()) return setError("authorize 没有 code");
      setStatus("获取音乐凭证…");
      std::string body = "{\"req_1\":{\"module\":\"QQConnectLogin.LoginServer\",\"method\":"
                         "\"QQLogin\",\"param\":{\"code\":\"" + oauthCode +
                         "\"}},\"comm\":{\"tmeLoginType\":2,\"uin\":\"0\",\"format\":\"json\","
                         "\"ct\":24,\"cv\":0}}";
      std::string bodyJson = dataDir_ + "/qq-login-body.json";
      {
        std::ofstream f(bodyJson, std::ios::binary);
        f << body;
      }
      std::string loginOut = dataDir_ + "/qq-login.json";
      std::string loginHeaders = dataDir_ + "/qq-login-headers.txt";
      std::string loginExtra = "-H 'Content-Type: application/json' --data-binary @" +
                               quote(bodyJson) + " -D " + quote(loginHeaders);
      if (!runCurl(jar_, loginExtra, "https://u.y.qq.com/cgi-bin/musicu.fcg", loginOut, true))
        return setError("QQLogin 请求失败");
      std::string loginText = slurp(loginOut);
      std::fprintf(stderr, "[login] QQLogin response: %.200s\n", loginText.c_str());
      if (loginText.find("\"code\":0") == std::string::npos &&
          loginText.find("\"code\": 0") == std::string::npos)
        return setError("QQLogin 返回失败");
      setStatus("登录成功");
      state_ = kSuccess;
      std::fprintf(stderr, "[login] success, cookies saved to %s\n", jar_.c_str());
      return;
    }
    for (int k = 0; k < 15 && !stop_; ++k)
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  if (!stop_) setError("登录超时");
}

}  // namespace qq
