// Self-update from GitHub releases.
//
// An installed game lives in one folder (by default ~/cycle-trainer):
//
//   run.sh               the launcher: runs current/trainer, rolls back a
//                        fresh update that won't start
//   current -> versions/v1.3.0
//   previous -> versions/v1.2.0
//   versions/v1.3.0/     trainer, run.sh, assets/, shaders/, courses/
//
// At start-up, and again now and then while the menus are up (see
// checkAgain), the game asks GitHub for the latest release. If it is newer
// than the running build it downloads the release's tarball, checks the
// .sig beside it is a signature by one of the keys in release_key.h of the
// tarball's SHA-256 and the release's tag, unpacks it into versions/<tag>/
// and points `current` at it, so the next start runs the new version. An
// unsigned release, or one signed with any other key, is never installed. A build that
// isn't laid out like this (one in build/, say) only reports what's out.
#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace update {

constexpr const char* kRepo = "andymantell/cycle-trainer";
constexpr const char* kAsset = "cycle-trainer-linux-x86_64.tar.gz";

struct Version {
  int major = 0, minor = 0, patch = 0;
  bool valid = false;
};
// "v1.2.3", "1.2.3", "v1.2" ("dev" and anything else is not valid).
Version parseVersion(const std::string& s);
// a is a later version than b (both valid).
bool newer(const Version& a, const Version& b);

struct Release {
  std::string tag, assetUrl, sigUrl;
};
// From the JSON of GET /repos/{repo}/releases/latest. False if it isn't a
// release or lacks the asset or its .sig (still uploading, perhaps, or a
// release from before they were signed).
bool parseRelease(const std::string& json, const std::string& asset, Release& out);

// SHA-256 of bytes, and of a file ("" if it can't be read), in lower-case hex.
std::string sha256Hex(const std::string& bytes);
std::string sha256File(const std::string& path);

// What a release's .sig signs: "<asset> <tag> <sha256 hex>\n", the line
// packaging/sign.sh makes.
std::string signedText(const std::string& tag, const std::string& sha256);
// The public keys in release_key.h.
std::vector<std::string> releaseKeys();
// Whether `sig` (the .sig file: base64, perhaps with a newline) is an
// Ed25519 signature of `text` by one of `keys` (each the base64 line of
// `openssl pkey -pubout`). False for anything malformed.
bool verifySignature(const std::string& text, const std::string& sig, const std::vector<std::string>& keys);

struct Install {
  bool managed = false;
  std::string root;  // the folder holding run.sh, current, versions/
};
// From the executable's path: managed when it sits in <root>/versions/<tag>/.
Install detectInstall(const std::string& exe);

// Unpack a downloaded tarball as versions/<tag>, then repoint `current`
// (and `previous` at what current was) and refresh run.sh. Versions other
// than those two are removed. Each step is a rename, so a power cut leaves
// either the old version or the new one.
bool installTarball(const Install& in, const std::string& tag, const std::string& tarball, std::string& error);

class Updater {
 public:
  enum class State { Idle, Checking, UpToDate, Downloading, Installed, Available, Failed };
  ~Updater();
  // Check in the background. `apiBase` is for tests ("" = api.github.com).
  // Does nothing while a check or download is still going; after one has
  // ended it starts another.
  void start(const std::string& running, const std::string& exe, const std::string& apiBase = "");
  void wait();
  // The keys a release must be signed with (tests); releaseKeys() otherwise.
  void setKeys(std::vector<std::string> keys) { keys_ = std::move(keys); }
  State state() const { return state_; }
  std::string latest() const;
  std::string error() const;
  // One line for the menus, "" when there's nothing to say.
  std::string message() const;

 private:
  void run(std::string running, std::string exe, std::string apiBase);
  std::atomic<State> state_{State::Idle};
  std::atomic<bool> stop_{false};
  mutable std::mutex m_;
  std::string latest_, error_;
  std::vector<std::string> keys_ = releaseKeys();
  std::thread t_;
};

// Whether to look again, `seconds` after the last look began: ten minutes
// after one that failed (the wifi may have been slow to come up), six hours
// after one that found nothing (the game may be left running for days).
// Not once a version is installed and waiting, or while one is going.
inline bool checkAgain(Updater::State s, double seconds) {
  if (s == Updater::State::Failed) return seconds >= 600;
  if (s == Updater::State::UpToDate) return seconds >= 6 * 3600;
  return false;
}

}  // namespace update
