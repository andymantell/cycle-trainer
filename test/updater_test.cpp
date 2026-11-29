// The self-updater without GitHub: versions, the release JSON, SHA-256,
// release signatures (made with packaging/sign.sh, as the Release workflow
// makes them), installing a tarball into the versions/current/previous layout, and a
// whole check-download-install run against file:// URLs standing in for
// the API and the release's assets.
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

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

  // Signatures. RFC 8032's first Ed25519 example (the empty message), its
  // public key wrapped as `openssl pkey -pubout` writes one.
  {
    std::string rfcKey = "MCowBQYDK2VwAyEA11qYAYKxCrfVS/7TyWQHOg7hcvPapiMlrwIaaPcHURo=";
    std::string rfcSig =
        "5VZDAMNgrHKQhuLMgG6CioSHfx645dl02HPgZSJJAVVfuIIVkKM7rMYeOXAc+bRr0lv18FlbviRlUUFDjnoQCw==";
    CHECK(verifySignature("", rfcSig, {rfcKey}));
    CHECK(verifySignature("", rfcSig + "\n", {"junk", rfcKey}));  // any listed key will do
    CHECK(!verifySignature("x", rfcSig, {rfcKey}));
    CHECK(!verifySignature("", rfcSig, {}));
    CHECK(!verifySignature("", rfcSig.substr(4), {rfcKey}));
    CHECK(!verifySignature("", "not base64!", {rfcKey}));
    CHECK(!verifySignature("", rfcSig, {"MCowBQYDK2VwAyEA"}));
  }
  CHECK(signedText("v1.2.0", sha256Hex("abc")) == std::string(kAsset) + " v1.2.0 " + sha256Hex("abc") + "\n");
  // The game's own build carries a key (a build without one can't update).
  std::vector<std::string> shipped = releaseKeys();
  if (shipped.empty()) std::printf("note: src/release_key.h has no key yet\n");

  // packaging/sign.sh with a throwaway key, checked as the updater checks.
  fs::path keyPem = tmp / "release.pem";
  CHECK(std::system(("openssl genpkey -algorithm ed25519 -out '" + keyPem.string() + "'").c_str()) == 0);
  std::string pub;
  {
    std::string cmd = "openssl pkey -in '" + keyPem.string() + "' -pubout > '" + (tmp / "release.pub").string() + "'";
    CHECK(std::system(cmd.c_str()) == 0);
    std::ifstream f(tmp / "release.pub");
    std::string line;
    while (std::getline(f, line))
      if (line.find("-----") != 0) pub += line;
  }
  fs::path otherPem = tmp / "other.pem";
  CHECK(std::system(("openssl genpkey -algorithm ed25519 -out '" + otherPem.string() + "'").c_str()) == 0);
  auto sign = [&](const fs::path& tarball, const std::string& tag, const fs::path& key) {
    std::string cmd = std::string("sh '") + SIGN_SH + "' '" + tarball.string() + "' '" + tag + "' '" + key.string() + "' >/dev/null";
    CHECK(std::system(cmd.c_str()) == 0);
    return read(tarball.string() + ".sig");
  };
  {
    write(tmp / "signme.tar.gz", "pretend tarball");
    std::string sum = sha256File((tmp / "signme.tar.gz").string());
    std::string sig = sign(tmp / "signme.tar.gz", "v1.2.0", keyPem);
    CHECK(verifySignature(signedText("v1.2.0", sum), sig, {pub}));
    CHECK(!verifySignature(signedText("v1.3.0", sum), sig, {pub}));  // an old release passed off as new
    CHECK(!verifySignature(signedText("v1.2.0", sha256Hex("other")), sig, {pub}));
    CHECK(!verifySignature(signedText("v1.2.0", sum), sign(tmp / "signme.tar.gz", "v1.2.0", otherPem), {pub}));
  }

  // The release JSON.
  std::string json = R"({"tag_name":"v1.3.0","draft":false,"prerelease":false,"assets":[
    {"name":"cycle-trainer-linux-x86_64.tar.gz","browser_download_url":"https://x/a.tar.gz"},
    {"name":"cycle-trainer-linux-x86_64.tar.gz.sha256","browser_download_url":"https://x/a.tar.gz.sha256"},
    {"name":"cycle-trainer-linux-x86_64.tar.gz.sig","browser_download_url":"https://x/a.tar.gz.sig"}]})";
  Release r;
  CHECK(parseRelease(json, kAsset, r));
  CHECK(r.tag == "v1.3.0" && r.assetUrl == "https://x/a.tar.gz" && r.sigUrl == "https://x/a.tar.gz.sig");
  // A release from before signing (v0.1.0): not one to take.
  CHECK(!parseRelease(R"({"tag_name":"v0.1.0","assets":[
    {"name":"cycle-trainer-linux-x86_64.tar.gz","browser_download_url":"https://x/a.tar.gz"},
    {"name":"cycle-trainer-linux-x86_64.tar.gz.sha256","browser_download_url":"https://x/a.tar.gz.sha256"}]})",
                      kAsset, r));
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
    // `signWith` empty publishes no .sig; `sigTag` is the tag the .sig was made for.
    auto publish = [&](const fs::path& signWith, const std::string& sigTag = "v2.0.0") {
      fs::create_directories(tmp / "dl");
      fs::copy_file(tarball, tmp / "dl" / "game.tar.gz", fs::copy_options::overwrite_existing);
      fs::remove(tmp / "dl" / "game.tar.gz.sig");
      std::string url = "file://" + (tmp / "dl" / "game.tar.gz").string();
      std::string assets = std::string(R"([{"name":")") + kAsset + R"(","browser_download_url":")" + url + R"("})";
      if (!signWith.empty()) {
        sign(tmp / "dl" / "game.tar.gz", sigTag, signWith);
        assets += std::string(R"(,{"name":")") + kAsset + R"(.sig","browser_download_url":")" + url + R"(.sig"})";
      }
      write(api / "repos" / kRepo / "releases" / "latest", R"({"tag_name":"v2.0.0","assets":)" + assets + "]}");
    };
    auto updater = [&](Updater& u) { u.setKeys({pub}); };
    std::string exe = (fs::path(home.root) / "versions" / "v1.2.0" / "trainer").string();
    std::string base = "file://" + api.string();

    auto failsAndKeeps = [&](const char* what) {
      Updater u;
      updater(u);
      u.start("v1.2.0", exe, base);
      u.wait();
      if (u.state() != Updater::State::Failed) std::printf("FAIL: %s was taken\n", what), failures++;
      CHECK(fs::read_symlink(fs::path(home.root) / "current") == "versions/v1.2.0");
      CHECK(!fs::exists(fs::path(home.root) / "versions" / "v2.0.0"));
    };
    publish(otherPem);
    failsAndKeeps("a release signed with another key");
    publish(keyPem, "v1.0.0");
    failsAndKeeps("a release signed for another tag");
    {
      Updater u;  // the right signature, but this copy holds no key
      u.setKeys({});
      publish(keyPem);
      u.start("v1.2.0", exe, base);
      u.wait();
      CHECK(u.state() == Updater::State::Failed);
      CHECK(fs::read_symlink(fs::path(home.root) / "current") == "versions/v1.2.0");
    }
    {
      Updater u;  // no .sig at all: as if there were no release
      updater(u);
      publish(fs::path());
      u.start("v1.2.0", exe, base);
      u.wait();
      CHECK(u.state() == Updater::State::UpToDate);
      CHECK(fs::read_symlink(fs::path(home.root) / "current") == "versions/v1.2.0");
    }
    publish(otherPem);
    {
      // The same updater asked again after a failure looks again (a second
      // start() used to do nothing), and one that's up to date can too.
      Updater u;
      updater(u);
      u.start("v1.2.0", exe, base);  // the badly signed download again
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
    CHECK(!checkAgain(Updater::State::Failed, 599) && checkAgain(Updater::State::Failed, 600));
    CHECK(!checkAgain(Updater::State::UpToDate, 3600) && checkAgain(Updater::State::UpToDate, 6 * 3600));
    CHECK(!checkAgain(Updater::State::Checking, 1e9) && !checkAgain(Updater::State::Downloading, 1e9));
    CHECK(!checkAgain(Updater::State::Installed, 1e9) && !checkAgain(Updater::State::Available, 1e9));
    publish(keyPem);
    {
      Updater u;  // already up to date
      updater(u);
      u.start("v2.0.0", exe, base);
      u.wait();
      CHECK(u.state() == Updater::State::UpToDate);
    }
    {
      Updater u;  // a build in build/: says so, touches nothing
      updater(u);
      u.start("v1.2.0", (tmp / "build" / "trainer").string(), base);
      u.wait();
      CHECK(u.state() == Updater::State::Available);
      CHECK(u.message() == "v2.0.0 is out");
    }
    write(fs::path(home.root) / "bad-version", "v2.0.0\n");
    {
      Updater u;  // the launcher rolled back from it before
      updater(u);
      u.start("v1.2.0", exe, base);
      u.wait();
      CHECK(u.state() == Updater::State::UpToDate);
    }
    fs::remove(fs::path(home.root) / "bad-version");
    {
      Updater u;  // signed with the key it holds: installed
      updater(u);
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
