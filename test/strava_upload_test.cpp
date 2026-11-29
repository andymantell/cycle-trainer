// The FIT file's framing (header, CRCs, one record a second) and the
// Strava upload against a stand-in Strava on loopback: a ride that
// becomes an activity, a duplicate, a refusal, and the queue moving a
// pending ride beside the others once Strava has it.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include "fit.h"
#include "profile.h"
#include "strava.h"
#include "strava_queue.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

// A one-request-at-a-time HTTP server; `reply` maps a request to a status and body.
struct FakeApi {
  int fd = -1, port = 0;
  std::atomic<bool> stop{false};
  std::thread t;
  std::function<std::pair<int, std::string>(const std::string& method, const std::string& path, const std::string& req)> reply;
  std::string lastUpload;  // the last POST, whole

  void start() {
    fd = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a);
    socklen_t len = sizeof a;
    getsockname(fd, reinterpret_cast<sockaddr*>(&a), &len);
    port = ntohs(a.sin_port);
    listen(fd, 8);
    t = std::thread([this] {
      while (!stop) {
        int c = accept(fd, nullptr, nullptr);
        if (c < 0) break;
        std::string req;
        char buf[65536];
        size_t want = std::string::npos;
        while (true) {
          ssize_t n = recv(c, buf, sizeof buf, 0);
          if (n <= 0) break;
          req.append(buf, size_t(n));
          size_t he = req.find("\r\n\r\n");
          if (he != std::string::npos && want == std::string::npos) {
            size_t cl = req.find("Content-Length: ");
            if (cl == std::string::npos) cl = req.find("content-length: ");
            want = he + 4 + (cl != std::string::npos && cl < he ? std::stoul(req.substr(cl + 16)) : 0);
            if (req.find("Expect: 100-continue") != std::string::npos && req.size() < want)
              send(c, "HTTP/1.1 100 Continue\r\n\r\n", 25, 0);
          }
          if (want != std::string::npos && req.size() >= want) break;
        }
        std::string method = req.substr(0, req.find(' '));
        size_t p0 = req.find(' ') + 1;
        std::string path = req.substr(p0, req.find(' ', p0) - p0);
        if (method == "POST") lastUpload = req;
        auto [status, body] = reply(method, path, req);
        std::string out = "HTTP/1.1 " + std::to_string(status) + " X\r\nContent-Type: application/json\r\nContent-Length: " +
                          std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
        send(c, out.data(), out.size(), 0);
        close(c);
      }
    });
  }
  std::string base() const { return "http://127.0.0.1:" + std::to_string(port); }
  ~FakeApi() {
    stop = true;
    shutdown(fd, SHUT_RDWR);
    close(fd);
    if (t.joinable()) t.join();
  }
};

static std::vector<RideSample> someRide(int secs) {
  std::vector<RideSample> v;
  // A strap that's on from the 10th second.
  for (int i = 0; i < secs; i++) {
    RideSample r{float(i), i * 7.5f, 1200 + i * 0.05f, 210, 88, 7.5f};
    r.heartRate = i < 10 ? 0.0f : 130.0f + i % 20;
    v.push_back(r);
  }
  return v;
}

int main() {
  RideSummary s;
  s.start = 1795900000, s.workout = "Random", s.seconds = 599, s.distance = 4492, s.climbed = 30;
  s.avgPower = 210, s.normPower = 212, s.maxPower = 230;
  s.avgHeartRate = 139.4f, s.maxHeartRate = 149;

  // FIT framing: header, header CRC, data size, file CRC, a record a second.
  {
    auto f = encodeFit(someRide(600), s);
    CHECK(f.size() > 14 + 2);
    CHECK(f[0] == 14 && std::memcmp(&f[8], ".FIT", 4) == 0);
    uint32_t dataSize = uint32_t(f[4]) | uint32_t(f[5]) << 8 | uint32_t(f[6]) << 16 | uint32_t(f[7]) << 24;
    CHECK(dataSize == f.size() - 16);
    CHECK((uint16_t(f[12]) | uint16_t(f[13]) << 8) == fitCrc(f.data(), 12));
    CHECK(fitCrc(f.data(), f.size()) == 0);  // a whole file with its CRC checks to zero
    // Walk the messages by their definitions and count the records.
    struct Def {
      int global = 0, size = 0;
      std::map<int, std::pair<int, int>> at;  // field number -> offset, size
    };
    std::map<int, Def> defs;  // by local type
    std::map<int, int> count;
    std::vector<int> hr;                 // each record's heart_rate (field 3)
    int sessionHr[2] = {-1, -1}, lapHr[2] = {-1, -1};
    size_t i = 14, end = 14 + dataSize;
    bool ok = true;
    while (i < end && ok) {
      uint8_t h = f[i++];
      int local = h & 0x0F;
      if (h & 0x40) {
        Def d;
        d.global = f[i + 2] | f[i + 3] << 8;
        int nf = f[i + 4];
        for (int k = 0; k < nf; k++) {
          int num = f[i + 5 + k * 3], sz = f[i + 5 + k * 3 + 1];
          d.at[num] = {d.size, sz};
          d.size += sz;
        }
        defs[local] = d;
        i += 5 + size_t(nf) * 3;
      } else if (defs.count(local)) {
        const Def& d = defs[local];
        count[d.global]++;
        auto byte = [&](int field) { return d.at.count(field) ? int(f[i + size_t(d.at.at(field).first)]) : -1; };
        if (d.global == 20) hr.push_back(byte(3));
        if (d.global == 18) sessionHr[0] = byte(16), sessionHr[1] = byte(17);
        if (d.global == 19) lapHr[0] = byte(15), lapHr[1] = byte(16);
        i += size_t(d.size);
      } else {
        ok = false;
      }
    }
    CHECK(ok && i == end);
    CHECK(count[20] == 600);  // records
    CHECK(count[0] == 1 && count[19] == 1 && count[18] == 1 && count[34] == 1);  // file_id, lap, session, activity
    CHECK(count[21] == 2);  // timer start and stop
    // Heart rate: FIT's invalid (0xFF) before the strap, then the rate.
    CHECK(hr.size() == 600 && hr[0] == 0xFF && hr[9] == 0xFF && hr[10] == 140 && hr[25] == 135);
    CHECK(sessionHr[0] == 139 && sessionHr[1] == 149 && lapHr[0] == 139 && lapHr[1] == 149);
    // No strap at all: invalid throughout.
    RideSummary noHr = s;
    noHr.avgHeartRate = noHr.maxHeartRate = 0;
    std::vector<RideSample> plain = someRide(5);
    for (auto& r : plain) r.heartRate = 0;
    auto g = encodeFit(plain, noHr);
    CHECK(fitCrc(g.data(), g.size()) == 0);

    // For test/fit_decode.py: the same ride as a file, to be read back by
    // Garmin's own FIT SDK (the walk above only knows what this code knows).
    if (const char* out = std::getenv("FIT_SAMPLE_OUT")) CHECK(writeFit(out, someRide(600), s));

    // A ride paused for two minutes after its 300th second: the records
    // after the pause are stamped two minutes later, with the timer stopped
    // and started around the gap.
    auto paused = someRide(600);
    for (int k = 0; k < 600; k++) paused[size_t(k)].clock = float(k < 300 ? k : k + 120);
    auto pf = encodeFit(paused, s);
    CHECK(pf.size() == f.size() + 2 * 7);  // two more events, seven bytes each
    CHECK(fitCrc(pf.data(), pf.size()) == 0);
    if (const char* out = std::getenv("FIT_PAUSED_OUT")) CHECK(writeFit(out, paused, s));
  }

  std::string tmp = std::string(TEST_TMP) + "/strava_upload_test.tmp";  // not the test's own name: that is the executable
  std::filesystem::remove_all(tmp);
  std::filesystem::create_directories(tmp);
  std::string fit = tmp + "/ride.fit";
  CHECK(writeFit(fit, someRide(120), s));

  // An upload that becomes an activity after a poll.
  {
    FakeApi api;
    api.reply = [](const std::string& m, const std::string& path, const std::string& req) -> std::pair<int, std::string> {
      if (req.find("Authorization: Bearer tok") == std::string::npos) return {401, "{}"};
      if (m == "POST" && path == "/uploads")
        return {201, R"({"id":42,"status":"Your activity is still being processed.","error":null,"activity_id":null})"};
      if (m == "GET" && path == "/uploads/42") return {200, R"({"id":42,"status":"Your activity is ready.","error":null,"activity_id":777})"};
      return {404, "{}"};
    };
    api.start();
    UploadResult r = stravaUpload("tok", fit, "Random (cycle trainer)", "ext-1", api.base());
    CHECK(r.done && r.activityId == 777);
    CHECK(api.lastUpload.find("VirtualRide") != std::string::npos);
    CHECK(api.lastUpload.find("name=\"data_type\"") != std::string::npos);
    CHECK(api.lastUpload.find(".FIT") != std::string::npos);
    CHECK(api.lastUpload.find("ext-1") != std::string::npos);
  }
  // A duplicate counts as done; a refusal doesn't.
  {
    FakeApi api;
    api.reply = [](const std::string&, const std::string&, const std::string&) -> std::pair<int, std::string> {
      return {201, R"({"id":5,"status":"There was an error processing your activity.","error":"ride.fit duplicate of activity 9","activity_id":null})"};
    };
    api.start();
    UploadResult r = stravaUpload("tok", fit, "x", "ext-2", api.base());
    CHECK(r.done && r.error.empty());
  }
  {
    FakeApi api;
    api.reply = [](const std::string&, const std::string&, const std::string&) -> std::pair<int, std::string> {
      return {500, "oops"};
    };
    api.start();
    UploadResult r = stravaUpload("tok", fit, "x", "ext-3", api.base());
    CHECK(!r.done && !r.error.empty());
  }

  // The queue: a pending ride goes up and moves beside the other rides.
  {
    FakeApi api;
    api.reply = [](const std::string& m, const std::string&, const std::string&) -> std::pair<int, std::string> {
      if (m == "POST") return {201, R"({"id":1,"status":"Your activity is ready.","error":null,"activity_id":3})"};
      return {404, "{}"};
    };
    api.start();
    setenv("XDG_CONFIG_HOME", tmp.c_str(), 1);
    Profiles ps;
    ps.load();
    ps.app.stravaClientId = "1", ps.app.stravaClientSecret = "s";
    Profile& p = ps.list[0];
    p.strava.enabled = true;
    p.strava.refreshToken = "r";
    p.strava.accessToken = "tok";
    p.strava.expiresAt = long(std::time(nullptr)) + 6 * 3600;  // no refresh needed
    ps.save();
    std::string pend = pendingDir(ps, p);
    std::filesystem::create_directories(pend);
    CHECK(writeFit(pend + "/1795900000.fit", someRide(120), s));
    StravaQueue q;
    q.api = api.base();
    for (int i = 0; i < 200 && !(i > 0 && !q.busy() && !q.status(p).empty()); i++) {
      q.poll(ps);
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    CHECK(q.status(p) == "On Strava");
    CHECK(!std::filesystem::exists(pend + "/1795900000.fit"));
    CHECK(std::filesystem::exists(ps.ridesDir(p) + "/1795900000.fit"));
  }
  // Refreshed tokens are saved straight away, while the upload is still
  // going: Strava's old refresh token is dead as soon as a new one is issued.
  {
    std::atomic<bool> release{false};
    FakeApi api;
    api.reply = [&](const std::string& m, const std::string& path, const std::string& req) -> std::pair<int, std::string> {
      if (m == "POST" && path == "/oauth/token") {
        if (req.find("refresh_token=old") == std::string::npos) return {400, "{}"};
        return {200, R"({"access_token":"tok2","refresh_token":"new","expires_at":4102444800})"};
      }
      if (m == "POST" && path == "/uploads") {
        for (int i = 0; i < 400 && !release; i++) std::this_thread::sleep_for(std::chrono::milliseconds(25));
        if (req.find("Authorization: Bearer tok2") == std::string::npos) return {401, "{}"};
        return {201, R"({"id":1,"status":"Your activity is ready.","error":null,"activity_id":4})"};
      }
      return {404, "{}"};
    };
    api.start();
    setenv("CYCLE_TRAINER_STRAVA_OAUTH", (api.base() + "/oauth/token").c_str(), 1);
    Profiles ps;
    ps.load();
    ps.app.stravaClientId = "1", ps.app.stravaClientSecret = "s";
    Profile& p = ps.list[0];
    p.strava.enabled = true;
    p.strava.refreshToken = "old";
    p.strava.accessToken = "tok";
    p.strava.expiresAt = 0;  // expired: it must refresh first
    ps.save();
    std::string pend = pendingDir(ps, p);
    std::filesystem::create_directories(pend);
    CHECK(writeFit(pend + "/1795900100.fit", someRide(120), s));
    StravaQueue q;
    q.api = api.base();
    bool savedEarly = false;
    for (int i = 0; i < 200 && !savedEarly; i++) {
      q.poll(ps);
      std::this_thread::sleep_for(std::chrono::milliseconds(25));
      Profiles disk;
      disk.load();
      savedEarly = disk.list[0].strava.refreshToken == "new" && disk.list[0].strava.accessToken == "tok2";
    }
    CHECK(savedEarly);
    CHECK(q.busy());  // the upload itself hasn't finished
    release = true;
    for (int i = 0; i < 200 && q.status(p) != "On Strava"; i++) {
      q.poll(ps);
      std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    CHECK(q.status(p) == "On Strava");
    unsetenv("CYCLE_TRAINER_STRAVA_OAUTH");
  }
  // A ride Strava reads and turns down is moved out of the way, so the one
  // behind it still goes; and a second profile isn't held up by the first
  // one's trouble.
  {
    std::atomic<int> uploads{0};
    FakeApi api;
    api.reply = [&](const std::string& m, const std::string&, const std::string& req) -> std::pair<int, std::string> {
      if (m != "POST") return {404, "{}"};
      uploads++;
      if (req.find("Bearer down") != std::string::npos) return {503, "busy"};
      if (req.find("-1795900200\r\n") != std::string::npos)
        return {201, R"({"id":7,"status":"There was an error processing your activity.","error":"The file is malformed","activity_id":null})"};
      return {201, R"({"id":8,"status":"Your activity is ready.","error":null,"activity_id":5})"};
    };
    api.start();
    Profiles ps;
    ps.load();
    ps.app.stravaClientId = "1", ps.app.stravaClientSecret = "s";
    ps.list.resize(2);
    ps.list[0].id = "one", ps.list[1].id = "two";
    for (auto& p : ps.list) {
      p.strava.enabled = true;
      p.strava.refreshToken = "r";
      p.strava.expiresAt = long(std::time(nullptr)) + 6 * 3600;
      std::filesystem::remove_all(ps.ridesDir(p));
      std::filesystem::create_directories(pendingDir(ps, p));
    }
    ps.list[0].strava.accessToken = "down";  // Strava is "busy" for the first profile
    ps.list[1].strava.accessToken = "tok";
    std::string one = pendingDir(ps, ps.list[0]), two = pendingDir(ps, ps.list[1]);
    CHECK(writeFit(one + "/1795900150.fit", someRide(120), s));
    CHECK(writeFit(two + "/1795900200.fit", someRide(120), s));  // the one Strava refuses
    CHECK(writeFit(two + "/1795900300.fit", someRide(120), s));
    StravaQueue q;
    q.api = api.base();
    for (int i = 0; i < 400 && q.status(ps.list[1]) != "On Strava"; i++) {
      q.poll(ps);
      std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    CHECK(q.status(ps.list[1]) == "On Strava");
    CHECK(q.status(ps.list[0]).find("try again") != std::string::npos);
    CHECK(std::filesystem::exists(one + "/1795900150.fit"));  // still waiting
    CHECK(std::filesystem::exists(two + "/refused/1795900200.fit"));
    CHECK(!std::filesystem::exists(two + "/1795900200.fit"));
    CHECK(std::filesystem::exists(ps.ridesDir(ps.list[1]) + "/1795900300.fit"));
    CHECK(uploads == 3);
  }
  // A profile whose sign-in Strava no longer accepts is left alone (not
  // asked every few minutes) until it's connected again.
  {
    std::atomic<int> refreshes{0};
    FakeApi api;
    api.reply = [&](const std::string& m, const std::string& path, const std::string& req) -> std::pair<int, std::string> {
      if (m == "POST" && path == "/oauth/token") {
        refreshes++;
        if (req.find("refresh_token=fresh") == std::string::npos) return {400, R"({"message":"Bad Request"})"};
        return {200, R"({"access_token":"tok3","refresh_token":"fresh2","expires_at":4102444800})"};
      }
      if (m == "POST") return {201, R"({"id":9,"status":"Your activity is ready.","error":null,"activity_id":6})"};
      return {404, "{}"};
    };
    api.start();
    setenv("CYCLE_TRAINER_STRAVA_OAUTH", (api.base() + "/oauth/token").c_str(), 1);
    Profiles ps;
    ps.load();
    ps.app.stravaClientId = "1", ps.app.stravaClientSecret = "s";
    Profile& p = ps.list[0];
    p.strava.enabled = true;
    p.strava.refreshToken = "revoked";
    p.strava.accessToken = "";
    p.strava.expiresAt = 0;
    std::filesystem::remove_all(ps.ridesDir(p));
    std::string pend = pendingDir(ps, p);
    std::filesystem::create_directories(pend);
    CHECK(writeFit(pend + "/1795900400.fit", someRide(120), s));
    StravaQueue q;
    q.api = api.base();
    for (int i = 0; i < 80; i++) {
      q.poll(ps);
      q.nudge();  // even when asked to try again
      std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    CHECK(refreshes == 1);
    CHECK(q.status(p) == "Strava needs connecting again");
    CHECK(std::filesystem::exists(pend + "/1795900400.fit"));
    p.strava.refreshToken = "fresh";  // connected again
    for (int i = 0; i < 200 && q.status(p) != "On Strava"; i++) {
      q.poll(ps);
      std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    CHECK(q.status(p) == "On Strava");
    unsetenv("CYCLE_TRAINER_STRAVA_OAUTH");
  }
  std::filesystem::remove_all(tmp);

  if (failures) std::printf("%d check(s) failed\n", failures);
  else std::printf("strava_upload_test: all passed\n");
  return failures ? 1 : 0;
}
