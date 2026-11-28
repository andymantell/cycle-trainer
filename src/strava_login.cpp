#include "strava_login.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdlib>
#include <cstring>
#include <random>
#include <sstream>
#include <vector>

#include "raylib.h"

extern char** environ;

namespace {

const int kFirstPort = 8642, kPorts = 10;

std::string param(const std::string& query, const std::string& key) {
  std::stringstream ss(query);
  std::string kv;
  while (std::getline(ss, kv, '&')) {
    auto eq = kv.find('=');
    if (eq != std::string::npos && kv.substr(0, eq) == key) return kv.substr(eq + 1);
  }
  return "";
}

void reply(int fd, const char* title, const char* body) {
  std::string html = std::string("<!doctype html><meta charset=utf-8><title>") + title +
                     "</title><body style=\"font:22px sans-serif;text-align:center;margin-top:20vh;color:#262c38\"><h1>" +
                     title + "</h1><p>" + body + "</p>";
  std::string msg = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: " +
                    std::to_string(html.size()) + "\r\n\r\n" + html;
  ssize_t ignored = ::send(fd, msg.data(), msg.size(), 0);
  (void)ignored;
}

bool spawn(const std::vector<std::string>& argv) {
  std::vector<char*> args;
  for (auto& a : argv) args.push_back(const_cast<char*>(a.c_str()));
  args.push_back(nullptr);
  pid_t pid;
  if (posix_spawnp(&pid, args[0], nullptr, nullptr, args.data(), environ) != 0) return false;
  // xdg-open and some browsers hand over and exit at once; reap later ones lazily.
  int status = 0;
  usleep(300000);
  if (waitpid(pid, &status, WNOHANG) == pid) return WIFEXITED(status) && WEXITSTATUS(status) == 0;
  return true;  // still running: a browser window
}

}  // namespace

bool openBrowser(const std::string& url, const std::string& configured) {
  std::vector<std::vector<std::string>> tries;
  auto split = [&](const std::string& cmd) {
    std::vector<std::string> v;
    std::stringstream ss(cmd);
    for (std::string w; ss >> w;) v.push_back(w);
    v.push_back(url);
    return v;
  };
  if (!configured.empty()) tries.push_back(split(configured));
  if (const char* b = std::getenv("BROWSER"); b && *b) tries.push_back(split(b));
  for (const char* b : {"xdg-open", "firefox-esr", "firefox", "chromium", "chromium-browser", "epiphany-browser", "surf"})
    tries.push_back(split(b));
  for (auto& t : tries)
    if (spawn(t)) return true;
  return false;
}

bool LoopbackLogin::start(const AppConfig& app, const std::string& browser) {
  cancel();
  {
    std::lock_guard<std::mutex> lock(mutex_);
    code_.clear();
    error_.clear();
    std::random_device rd;
    char buf[17];
    std::snprintf(buf, sizeof buf, "%08x%08x", rd(), rd());
    nonce_ = buf;  // Strava hands `state` back; a reply without ours is ignored
  }
  int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  int one = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  int port = 0;
  for (int p = kFirstPort; p < kFirstPort + kPorts && !port; p++) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // this machine only
    addr.sin_port = htons(uint16_t(p));
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) == 0 && ::listen(fd, 4) == 0) port = p;
  }
  if (!port) {
    ::close(fd);
    error_ = "couldn't listen on a local port";
    state_ = State::Failed;
    return false;
  }
  listenFd_ = fd;
  state_ = State::Waiting;
  thread_ = std::thread([this] { serve(); });

  std::string url = "https://www.strava.com/oauth/authorize?client_id=" + app.stravaClientId +
                    "&redirect_uri=http://localhost:" + std::to_string(port) +
                    "/exchange_token&response_type=code&approval_prompt=force&scope=activity:write,read&state=" + nonce_;
  browserOpened_ = openBrowser(url, browser);
  if (!browserOpened_) {
    std::lock_guard<std::mutex> lock(mutex_);
    error_ = "no web browser found on this machine";
  }
  return browserOpened_;
}

void LoopbackLogin::serve() {
  while (state_ == State::Waiting) {
    int client = ::accept(listenFd_, nullptr, nullptr);
    if (client < 0) break;  // cancelled: the listening socket was shut down
    char buf[4096];
    ssize_t n = ::recv(client, buf, sizeof buf - 1, 0);
    std::string req(buf, size_t(n > 0 ? n : 0));
    // "GET /exchange_token?state=...&code=...&scope=... HTTP/1.1"
    std::string path = req.substr(0, req.find("\r\n"));
    auto q = path.find('?'), sp = path.rfind(' ');
    std::string query = q == std::string::npos ? "" : path.substr(q + 1, sp > q ? sp - q - 1 : std::string::npos);
    if (path.rfind("GET /exchange_token", 0) != 0 || param(query, "state") != nonce_) {
      reply(client, "Not this one", "This address is only for the Cycle Trainer's Strava sign-in.");
      ::close(client);
      continue;
    }
    std::string code = param(query, "code"), err = param(query, "error");
    std::lock_guard<std::mutex> lock(mutex_);
    if (!code.empty() && param(query, "scope").find("activity:write") != std::string::npos) {
      code_ = code;
      reply(client, "Connected", "You can close this window and go back to the bike.");
      state_ = State::GotCode;
    } else {
      error_ = err == "access_denied" ? "Strava access wasn't allowed" : "Strava didn't grant upload access";
      reply(client, "Not connected", "Go back to the bike and try again; tick \"upload your activities\".");
      state_ = State::Failed;
    }
    ::close(client);
  }
  int fd = listenFd_.exchange(-1);
  if (fd >= 0) ::close(fd);
}

void LoopbackLogin::cancel() {
  int fd = listenFd_.load();
  if (fd >= 0) ::shutdown(fd, SHUT_RDWR);  // wakes accept()
  if (thread_.joinable()) thread_.join();
  if (state_ == State::Waiting) state_ = State::Idle;
}

LoopbackLogin::State LoopbackLogin::state() { return state_; }
std::string LoopbackLogin::code() {
  std::lock_guard<std::mutex> lock(mutex_);
  return code_;
}
std::string LoopbackLogin::error() {
  std::lock_guard<std::mutex> lock(mutex_);
  return error_;
}
