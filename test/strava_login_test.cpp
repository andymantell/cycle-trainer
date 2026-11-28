// The loopback sign-in without Strava: a fake browser records the sign-in
// URL, then this test plays Strava's redirect back to the game's local
// listener and checks the code arrives, a wrong `state` is turned away,
// and a refusal is reported.
#include <curl/curl.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <string>
#include <thread>

#include "strava_login.h"

static int failures = 0;
#define CHECK(c)                                          \
  do {                                                    \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

static long get(const std::string& url) {
  CURL* c = curl_easy_init();
  curl_easy_setopt(c, CURLOPT_URL, url.c_str());
  curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, +[](char*, size_t s, size_t n, void*) { return s * n; });
  curl_easy_perform(c);
  long status = 0;
  curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
  curl_easy_cleanup(c);
  return status;
}

static bool waitFor(LoopbackLogin& l, LoopbackLogin::State s) {
  for (int i = 0; i < 100 && l.state() != s; i++) std::this_thread::sleep_for(std::chrono::milliseconds(20));
  return l.state() == s;
}

int main() {
  std::string out = std::string(TEST_TMP) + "/fake_browser_url";
  setenv("FAKE_BROWSER_OUT", out.c_str(), 1);
  AppConfig app;
  app.stravaClientId = "12345";
  app.stravaClientSecret = "x";
  std::string browser = std::string(TRAINER_ROOT) + "/test/fake_browser.sh";

  auto open = [&](LoopbackLogin& l, std::string& redirect, std::string& state) {
    std::remove(out.c_str());
    CHECK(l.start(app, browser));
    std::string url;
    for (int i = 0; i < 50 && url.empty(); i++) {
      std::ifstream f(out);
      std::getline(f, url);
      if (url.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    std::smatch m;
    CHECK(std::regex_search(url, m, std::regex("redirect_uri=(http://localhost:[0-9]+/exchange_token)")));
    redirect = m[1];
    CHECK(std::regex_search(url, m, std::regex("state=([0-9a-f]+)")));
    state = m[1];
    CHECK(url.find("scope=activity:write,read") != std::string::npos);
    CHECK(url.rfind("https://www.strava.com/oauth/authorize?client_id=12345", 0) == 0);
  };

  {  // Approved: the code arrives; a stranger's request first is turned away.
    LoopbackLogin l;
    std::string redirect, state;
    open(l, redirect, state);
    CHECK(get(redirect + "?state=wrong&code=evil&scope=read,activity:write") == 200);
    CHECK(l.state() == LoopbackLogin::State::Waiting);
    CHECK(get(redirect + "?state=" + state + "&code=abc123&scope=read,activity:write") == 200);
    CHECK(waitFor(l, LoopbackLogin::State::GotCode));
    CHECK(l.code() == "abc123");
  }
  {  // Refused.
    LoopbackLogin l;
    std::string redirect, state;
    open(l, redirect, state);
    get(redirect + "?state=" + state + "&error=access_denied");
    CHECK(waitFor(l, LoopbackLogin::State::Failed));
    CHECK(l.error().find("wasn't allowed") != std::string::npos);
  }
  {  // Signed in but upload access unticked.
    LoopbackLogin l;
    std::string redirect, state;
    open(l, redirect, state);
    get(redirect + "?state=" + state + "&code=abc&scope=read");
    CHECK(waitFor(l, LoopbackLogin::State::Failed));
  }
  {  // Cancelled while waiting: the listener closes.
    LoopbackLogin l;
    std::string redirect, state;
    open(l, redirect, state);
    l.cancel();
    CHECK(get(redirect + "?state=" + state + "&code=late") == 0);
  }
  std::printf("RESULT strava_login_test %s\n", failures ? "FAIL" : "PASS");
  return failures ? 1 : 0;
}
