// The self-updater without GitHub: versions, the release JSON, SHA-256,
// installing a tarball into the versions/current/previous layout, and a
// whole check-download-install run against file:// URLs standing in for
// the API and the release's assets.
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include "updater.h"

namespace fs = std::filesystem;
using namespace update;

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

static void write(const fs::path& p, const std::string& s) {
  fs::create_directories(p.parent_path());
  std::ofstream(p) << s;
}
static std::string read(const fs::path& p) {
  std::ifstream f(p);
  return std::string(std::istreambuf_iterator<char>(f), {});
}

// A pretend build of version `tag`, packed as the release workflow packs one.
static fs::path makeTarball(const fs::path& dir, const std::string& tag) {
  fs::path stage = dir / ("stage-" + tag);
  fs::remove_all(stage);
  write(stage / "trainer", "#!/bin/sh\necho " + tag + "\n");
  write(stage / "shaders" / "lit.fs", "// shader");
  write(stage / "run.sh", "#!/bin/sh\n# launcher from " + tag + "\n");
  fs::path out = dir / (tag + ".tar.gz");
  std::string cmd = "tar -czf '" + out.string() + "' -C '" + stage.string() + "' .";
  CHECK(std::system(cmd.c_str()) == 0);
  return out;
}

// An installed copy at `root` running version `tag`.
static Install makeInstall(const fs::path& root, const std::string& tag) {
  fs::remove_all(root);
  write(root / "versions" / tag / "trainer", "old");
  write(root / "versions" / tag / "shaders" / "lit.fs", "old");
  write(root / "run.sh", "old launcher");
  fs::create_directory_symlink("versions/" + tag, root / "current");
  return detectInstall((root / "versions" / tag / "trainer").string());
}

int main() {
  fs::path tmp = fs::path(TEST_TMP) / "updater_test.tmp";
  fs::remove_all(tmp);
  fs::create_directories(tmp);

  // Versions.
  CHECK(parseVersion("v1.2.3").valid && parseVersion("v1.2.3").patch == 3);
  CHECK(parseVersion("1.10.0").minor == 10);
  CHECK(parseVersion("v2.0").valid && parseVersion("v2.0").major == 2);
  CHECK(!parseVersion("dev").valid);
  CHECK(!parseVersion("v1").valid);
  CHECK(!parseVersion("v1.2.3-rc1").valid);
  CHECK(!parseVersion("").valid);
  CHECK(newer(parseVersion("v1.10.0"), parseVersion("v1.9.9")));
  CHECK(newer(parseVersion("v1.2.4"), parseVersion("v1.2.3")));
  CHECK(!newer(parseVersion("v1.2.3"), parseVersion("v1.2.3")));
  CHECK(!newer(parseVersion("v0.9.0"), parseVersion("v1.0.0")));

  // SHA-256 against the FIPS 180-2 examples, and across a block boundary.
  CHECK(sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  CHECK(sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  CHECK(sha256Hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
  CHECK(sha256Hex(std::string(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
  write(tmp / "abc.txt", "abc");
  CHECK(sha256File((tmp / "abc.txt").string()) == sha256Hex("abc"));
  CHECK(sha256File((tmp / "missing").string()).empty());
  CHECK(parseSumFile("BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD  x.tar.gz\n") ==
        sha256Hex("abc"));
  CHECK(parseSumFile("nope").empty());

  // The release JSON.
  std::string json = R"({"tag_name":"v1.3.0","draft":false,"prerelease":false,"assets":[
    {"name":"cycle-trainer-linux-x86_64.tar.gz","browser_download_url":"https://x/a.tar.gz"},
    {"name":"cycle-trainer-linux-x86_64.tar.gz.sha256","browser_download_url":"https://x/a.tar.gz.sha256"}]})";
  Release r;
  CHECK(parseRelease(json, kAsset, r));
  CHECK(r.tag == "v1.3.0" && r.assetUrl == "https://x/a.tar.gz" && r.sumUrl == "https://x/a.tar.gz.sha256");
  CHECK(!parseRelease(R"({"tag_name":"v1.3.0","assets":[]})", kAsset, r));  // still uploading
  CHECK(!parseRelease(R"({"message":"Not Found"})", kAsset, r));
  CHECK(!parseRelease("not json", kAsset, r));

  // Telling an installed copy from a build.
  CHECK(!detectInstall("/home/x/cycle-trainer/build/trainer").managed);
  Install in = makeInstall(tmp / "home", "v1.2.0");
  CHECK(in.managed && fs::path(in.root) == tmp / "home");

  // Installing: current moves, previous is the old one, the launcher is refreshed.
  std::string err;
  fs::path tb = makeTarball(tmp, "v1.3.0");
  CHECK(installTarball(in, "v1.3.0", tb.string(), err));
  CHECK(err.empty());
  fs::path root = in.root;
  CHECK(fs::read_symlink(root / "current") == "versions/v1.3.0");
  CHECK(fs::read_symlink(root / "previous") == "versions/v1.2.0");
  CHECK(read(root / "current" / "trainer").find("v1.3.0") != std::string::npos);
  CHECK(read(root / "run.sh").find("launcher from v1.3.0") != std::string::npos);
  CHECK(access((root / "run.sh").c_str(), X_OK) == 0);
  CHECK(read(root / ".fresh") == "v1.3.0\n");
  CHECK(!fs::exists(root / "versions" / ".v1.3.0.partial"));

  // A third version: the oldest goes.
  CHECK(installTarball(in, "v1.4.0", makeTarball(tmp, "v1.4.0").string(), err));
  CHECK(fs::read_symlink(root / "current") == "versions/v1.4.0");
  CHECK(fs::read_symlink(root / "previous") == "versions/v1.3.0");
  CHECK(!fs::exists(root / "versions" / "v1.2.0"));

  // Refusals leave things as they were.
  write(tmp / "junk.tar.gz", "not a tarball");
  CHECK(!installTarball(in, "v1.5.0", (tmp / "junk.tar.gz").string(), err));
  CHECK(fs::read_symlink(root / "current") == "versions/v1.4.0");
  CHECK(!installTarball(in, "../evil", tb.string(), err));
  CHECK(!installTarball(Install{}, "v1.5.0", tb.string(), err));

  // The whole run, with file:// URLs for GitHub.
  {
    Install home = makeInstall(tmp / "home2", "v1.2.0");
    fs::path tarball = makeTarball(tmp, "v2.0.0");
    fs::path api = tmp / "api";
    auto publish = [&](const std::string& sum) {
      write(tmp / "dl" / "game.tar.gz.sha256", sum + "  game.tar.gz\n");
      fs::create_directories(tmp / "dl");
      fs::copy_file(tarball, tmp / "dl" / "game.tar.gz", fs::copy_options::overwrite_existing);
      std::string url = "file://" + (tmp / "dl" / "game.tar.gz").string();
      write(api / "repos" / kRepo / "releases" / "latest",
            std::string(R"({"tag_name":"v2.0.0","assets":[{"name":")") + kAsset + R"(","browser_download_url":")" +
                url + R"("},{"name":")" + kAsset + R"(.sha256","browser_download_url":")" + url + R"(.sha256"}]})");
    };
    std::string exe = (fs::path(home.root) / "versions" / "v1.2.0" / "trainer").string();
    std::string base = "file://" + api.string();

    publish(std::string(64, '0'));  // a corrupt download
    {
      Updater u;
      u.start("v1.2.0", exe, base);
      u.wait();
      CHECK(u.state() == Updater::State::Failed);
      CHECK(fs::read_symlink(fs::path(home.root) / "current") == "versions/v1.2.0");
    }
    {
      // The same updater asked again after a failure looks again (a second
      // start() used to do nothing), and one that's up to date can too.
      Updater u;
      u.start("v1.2.0", exe, base);  // the corrupt download again
      u.wait();
      CHECK(u.state() == Updater::State::Failed && !u.error().empty());
      u.start("v2.0.0", exe, base);
      u.wait();
      CHECK(u.state() == Updater::State::UpToDate && u.error().empty());
      u.start("v2.0.0", exe, base);
      u.wait();
      CHECK(u.state() == Updater::State::UpToDate);
    }
    // When to look again.
    CHECK(versionLine("v0.2.0", "") == "Version v0.2.0");
    CHECK(versionLine("dev-abc1234", "") == "Development build dev-abc1234");
    CHECK(versionLine("dev", "") == "Development build dev");
    CHECK(versionLine("v0.2.0", "v0.3.0 is out") == "Version v0.2.0  \xC2\xB7  v0.3.0 is out");
    CHECK(!checkAgain(Updater::State::Failed, 599) && checkAgain(Updater::State::Failed, 600));
    CHECK(!checkAgain(Updater::State::UpToDate, 3600) && checkAgain(Updater::State::UpToDate, 6 * 3600));
    CHECK(!checkAgain(Updater::State::Checking, 1e9) && !checkAgain(Updater::State::Downloading, 1e9));
    CHECK(!checkAgain(Updater::State::Installed, 1e9) && !checkAgain(Updater::State::Available, 1e9));
    publish(sha256File(tarball.string()));
    {
      Updater u;  // already up to date
      u.start("v2.0.0", exe, base);
      u.wait();
      CHECK(u.state() == Updater::State::UpToDate);
    }
    {
      Updater u;  // a build in build/: says so, touches nothing
      u.start("v1.2.0", (tmp / "build" / "trainer").string(), base);
      u.wait();
      CHECK(u.state() == Updater::State::Available);
      CHECK(u.message() == "v2.0.0 is out");
    }
    write(fs::path(home.root) / "bad-version", "v2.0.0\n");
    {
      Updater u;  // the launcher rolled back from it before
      u.start("v1.2.0", exe, base);
      u.wait();
      CHECK(u.state() == Updater::State::UpToDate);
    }
    fs::remove(fs::path(home.root) / "bad-version");
    {
      Updater u;
      u.start("v1.2.0", exe, base);
      u.wait();
      CHECK(u.state() == Updater::State::Installed);
      CHECK(u.latest() == "v2.0.0");
      CHECK(fs::read_symlink(fs::path(home.root) / "current") == "versions/v2.0.0");
      CHECK(u.message().find("v2.0.0 is installed") == 0);
    }
  }

  if (failures == 0) std::printf("updater: all passed\n");
  return failures == 0 ? 0 : 1;
}
