#include "updater.h"

#include "release_key.h"

#include <curl/curl.h>
#include <openssl/evp.h>
#include <openssl/x509.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <system_error>
#include <vector>

extern char** environ;

namespace fs = std::filesystem;

namespace update {

// ---- versions -------------------------------------------------------------

Version parseVersion(const std::string& s) {
  Version v;
  size_t i = 0;
  if (i < s.size() && (s[i] == 'v' || s[i] == 'V')) i++;
  int* parts[3] = {&v.major, &v.minor, &v.patch};
  int n = 0;
  while (n < 3) {
    if (i >= s.size() || !std::isdigit((unsigned char)s[i])) return Version{};
    long x = 0;
    while (i < s.size() && std::isdigit((unsigned char)s[i]) && x < 1000000) x = x * 10 + (s[i++] - '0');
    *parts[n++] = int(x);
    if (i < s.size() && s[i] == '.') i++;
    else break;
  }
  // "v1.2.3" or "v1.2"; anything after that ("-rc1") makes it not a release.
  if (n < 2 || i != s.size()) return Version{};
  v.valid = true;
  return v;
}

bool newer(const Version& a, const Version& b) {
  if (a.major != b.major) return a.major > b.major;
  if (a.minor != b.minor) return a.minor > b.minor;
  return a.patch > b.patch;
}

// ---- the release ----------------------------------------------------------

bool parseRelease(const std::string& json, const std::string& asset, Release& out) {
  auto j = nlohmann::json::parse(json, nullptr, false);
  if (!j.is_object() || !j.contains("tag_name") || !j["tag_name"].is_string()) return false;
  if (j.value("draft", false) || j.value("prerelease", false)) return false;
  Release r;
  r.tag = j["tag_name"].get<std::string>();
  if (j.contains("assets") && j["assets"].is_array())
    for (auto& a : j["assets"]) {
      std::string name = a.value("name", ""), url = a.value("browser_download_url", "");
      if (name == asset) r.assetUrl = url;
      if (name == asset + ".sig") r.sigUrl = url;
    }
  if (r.assetUrl.empty() || r.sigUrl.empty()) return false;
  out = r;
  return true;
}

// ---- SHA-256 (FIPS 180-4) -------------------------------------------------

namespace {

struct Sha256 {
  uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  unsigned char buf[64];
  size_t used = 0;
  uint64_t bits = 0;

  static uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

  void block(const unsigned char* p) {
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64];
    for (int i = 0; i < 16; i++)
      w[i] = uint32_t(p[i * 4]) << 24 | uint32_t(p[i * 4 + 1]) << 16 | uint32_t(p[i * 4 + 2]) << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) {
      uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; i++) {
      uint32_t t1 = hh + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
      uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
      hh = g, g = f, f = e, e = d + t1, d = c, c = b, b = a, a = t1 + t2;
    }
    h[0] += a, h[1] += b, h[2] += c, h[3] += d, h[4] += e, h[5] += f, h[6] += g, h[7] += hh;
  }

  void add(const unsigned char* p, size_t n) {
    bits += uint64_t(n) * 8;
    while (n > 0) {
      size_t take = std::min(n, sizeof buf - used);
      std::memcpy(buf + used, p, take);
      used += take, p += take, n -= take;
      if (used == 64) block(buf), used = 0;
    }
  }

  std::string hex() {
    uint64_t total = bits;
    unsigned char pad = 0x80;
    add(&pad, 1);
    unsigned char zero = 0;
    while (used != 56) add(&zero, 1);
    unsigned char len[8];
    for (int i = 0; i < 8; i++) len[i] = (unsigned char)(total >> (56 - 8 * i));
    add(len, 8);
    char out[65];
    for (int i = 0; i < 8; i++) std::snprintf(out + i * 8, 9, "%08x", h[i]);
    return std::string(out, 64);
  }
};

}  // namespace

std::string sha256Hex(const std::string& bytes) {
  Sha256 s;
  s.add(reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size());
  return s.hex();
}

std::string sha256File(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return "";
  Sha256 s;
  std::vector<char> chunk(1 << 16);
  while (f) {
    f.read(chunk.data(), std::streamsize(chunk.size()));
    s.add(reinterpret_cast<const unsigned char*>(chunk.data()), size_t(f.gcount()));
  }
  return s.hex();
}

// ---- signatures -----------------------------------------------------------

std::string signedText(const std::string& tag, const std::string& sha256) {
  return std::string(kAsset) + " " + tag + " " + sha256 + "\n";
}

std::vector<std::string> releaseKeys() {
  std::vector<std::string> out;
  for (const char* k : kReleaseKeys)
    if (k && *k) out.push_back(k);
  return out;
}

namespace {

// Strict base64 (with padding); whitespace at the ends is ignored. False
// for anything else.
bool base64Decode(const std::string& in, std::string& out) {
  size_t b = 0, e = in.size();
  while (b < e && std::isspace((unsigned char)in[b])) b++;
  while (e > b && std::isspace((unsigned char)in[e - 1])) e--;
  if ((e - b) % 4 != 0) return false;
  out.clear();
  auto val = [](char c) -> int {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
  };
  for (size_t i = b; i < e; i += 4) {
    int v[4];
    int pad = 0;
    for (int k = 0; k < 4; k++) {
      char c = in[i + k];
      if (c == '=' && i + 4 == e && k >= 2) {
        v[k] = 0, pad++;
      } else {
        if (pad) return false;  // '=' only at the very end
        v[k] = val(c);
        if (v[k] < 0) return false;
      }
    }
    uint32_t n = uint32_t(v[0]) << 18 | uint32_t(v[1]) << 12 | uint32_t(v[2]) << 6 | uint32_t(v[3]);
    out += char(n >> 16);
    if (pad < 2) out += char(n >> 8 & 0xff);
    if (pad < 1) out += char(n & 0xff);
  }
  return true;
}

bool verifyOne(const std::string& text, const std::string& sig, const std::string& key) {
  std::string der;
  if (!base64Decode(key, der)) return false;
  const unsigned char* p = reinterpret_cast<const unsigned char*>(der.data());
  EVP_PKEY* pk = d2i_PUBKEY(nullptr, &p, long(der.size()));
  if (!pk) return false;
  bool ok = false;
  if (EVP_PKEY_id(pk) == EVP_PKEY_ED25519) {
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    ok = ctx && EVP_DigestVerifyInit(ctx, nullptr, nullptr, nullptr, pk) == 1 &&
         EVP_DigestVerify(ctx, reinterpret_cast<const unsigned char*>(sig.data()), sig.size(),
                          reinterpret_cast<const unsigned char*>(text.data()), text.size()) == 1;
    EVP_MD_CTX_free(ctx);
  }
  EVP_PKEY_free(pk);
  return ok;
}

}  // namespace

bool verifySignature(const std::string& text, const std::string& sig, const std::vector<std::string>& keys) {
  std::string raw;
  if (!base64Decode(sig, raw) || raw.size() != 64) return false;
  for (auto& k : keys)
    if (verifyOne(text, raw, k)) return true;
  return false;
}

// ---- the install ----------------------------------------------------------

Install detectInstall(const std::string& exe) {
  Install in;
  if (exe.empty()) return in;
  fs::path versionDir = fs::path(exe).parent_path();
  fs::path versions = versionDir.parent_path();
  if (versions.filename() != "versions") return in;
  fs::path root = versions.parent_path();
  std::error_code ec;
  if (!fs::is_symlink(root / "current", ec)) return in;
  in.managed = true;
  in.root = root.string();
  return in;
}

namespace {

bool safeTag(const std::string& tag) {
  if (tag.empty() || tag[0] == '.') return false;
  for (char c : tag)
    if (!std::isalnum((unsigned char)c) && c != '.' && c != '-' && c != '_') return false;
  return true;
}

int runCommand(const std::vector<std::string>& args) {
  std::vector<char*> argv;
  for (auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
  argv.push_back(nullptr);
  pid_t pid;
  if (posix_spawnp(&pid, argv[0], nullptr, nullptr, argv.data(), environ) != 0) return -1;
  int status = 0;
  if (waitpid(pid, &status, 0) < 0) return -1;
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// Point `link` at `target` by renaming a fresh symlink over it.
bool swapLink(const fs::path& link, const std::string& target, std::error_code& ec) {
  fs::path tmp = link;
  tmp += ".new";
  fs::remove(tmp, ec);
  fs::create_directory_symlink(target, tmp, ec);
  if (ec) return false;
  fs::rename(tmp, link, ec);
  return !ec;
}

}  // namespace

bool installTarball(const Install& in, const std::string& tag, const std::string& tarball, std::string& error) {
  if (!in.managed) return error = "not an installed copy", false;
  if (!safeTag(tag)) return error = "odd release name " + tag, false;
  fs::path root = in.root, versions = root / "versions";
  fs::path partial = versions / ("." + tag + ".partial"), dest = versions / tag;
  std::error_code ec;
  fs::remove_all(partial, ec);
  fs::create_directories(partial, ec);
  if (ec) return error = "can't make " + partial.string() + ": " + ec.message(), false;
  if (runCommand({"tar", "-xzf", tarball, "-C", partial.string()}) != 0) {
    fs::remove_all(partial, ec);
    return error = "couldn't unpack the download", false;
  }
  if (!fs::is_regular_file(partial / "trainer", ec) || !fs::is_directory(partial / "shaders", ec)) {
    fs::remove_all(partial, ec);
    return error = "the download isn't a game build", false;
  }

  std::string cur = fs::read_symlink(root / "current", ec).string();
  if (ec) cur.clear();
  if (cur == "versions/" + tag) {
    fs::remove_all(partial, ec);
    return true;  // already there
  }
  fs::remove_all(dest, ec);
  fs::rename(partial, dest, ec);
  if (ec) return error = "can't move the new version into place: " + ec.message(), false;

  if (!cur.empty() && !swapLink(root / "previous", cur, ec)) return error = "can't set previous: " + ec.message(), false;
  if (!swapLink(root / "current", "versions/" + tag, ec)) return error = "can't set current: " + ec.message(), false;

  // The launcher may have changed; rename the new one over it (a running
  // shell keeps reading the old file).
  if (fs::is_regular_file(dest / "run.sh", ec)) {
    fs::path tmp = root / "run.sh.new";
    fs::copy_file(dest / "run.sh", tmp, fs::copy_options::overwrite_existing, ec);
    if (!ec) fs::permissions(tmp, fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec |
                                      fs::perms::others_read | fs::perms::others_exec, ec);
    if (!ec) fs::rename(tmp, root / "run.sh", ec);
  }
  // Tell the launcher this version is new, so it can roll back if it won't start.
  {
    std::ofstream f(root / ".fresh");
    f << tag << "\n";
  }

  // Keep only current and previous.
  std::string keepPrev = cur.rfind("versions/", 0) == 0 ? cur.substr(9) : "";
  for (auto& e : fs::directory_iterator(versions, ec)) {
    std::string name = e.path().filename().string();
    if (name == tag || name == keepPrev || name[0] == '.') continue;
    fs::remove_all(e.path(), ec);
  }
  return true;
}

// ---- the background check -------------------------------------------------

namespace {

size_t toString(char* p, size_t s, size_t n, void* out) {
  static_cast<std::string*>(out)->append(p, s * n);
  return s * n;
}
size_t toFile(char* p, size_t s, size_t n, void* out) { return std::fwrite(p, s, n, static_cast<FILE*>(out)) * s; }

// GET into a string or a file; false with `error` set on any failure.
bool fetch(const std::string& url, std::string* body, FILE* file, long timeout, const std::atomic<bool>* stop,
           std::string& error) {
  CURL* c = curl_easy_init();
  if (!c) return error = "no curl", false;
  curl_slist* headers = nullptr;
  headers = curl_slist_append(headers, "Accept: application/vnd.github+json");
  curl_easy_setopt(c, CURLOPT_URL, url.c_str());
  curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers);
  curl_easy_setopt(c, CURLOPT_USERAGENT, "cycle-trainer-updater");
  curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
  curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
  curl_easy_setopt(c, CURLOPT_TIMEOUT, timeout);
  curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
  // Give up straight away when the game quits.
  curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
  curl_easy_setopt(c, CURLOPT_XFERINFODATA, stop);
  curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, +[](void* p, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    return static_cast<const std::atomic<bool>*>(p)->load() ? 1 : 0;
  });
  if (file) {
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, toFile);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, file);
  } else {
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, toString);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, body);
  }
  CURLcode rc = curl_easy_perform(c);
  curl_slist_free_all(headers);
  curl_easy_cleanup(c);
  if (rc != CURLE_OK) return error = curl_easy_strerror(rc), false;
  return true;
}

std::string readFile(const fs::path& p) {
  std::ifstream f(p);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

}  // namespace

Updater::~Updater() {
  stop_ = true;
  wait();
}

void Updater::wait() {
  if (t_.joinable()) t_.join();
}

void Updater::start(const std::string& running, const std::string& exe, const std::string& apiBase) {
  if (t_.joinable()) {
    State s = state_;
    if (s == State::Checking || s == State::Downloading) return;
    t_.join();  // the last one has ended (its state is set as it leaves)
  }
  {
    std::lock_guard<std::mutex> l(m_);
    error_.clear();
  }
  curl_global_init(CURL_GLOBAL_DEFAULT);
  state_ = State::Checking;
  t_ = std::thread(&Updater::run, this, running, exe, apiBase);
}

std::string Updater::latest() const {
  std::lock_guard<std::mutex> l(m_);
  return latest_;
}

std::string Updater::error() const {
  std::lock_guard<std::mutex> l(m_);
  return error_;
}

std::string Updater::message() const {
  switch (state_.load()) {
    case State::Downloading: return "Downloading " + latest() + "...";
    case State::Installed: return latest() + " is installed: it starts next time, or press F5 now";
    case State::Available: return latest() + " is out";
    default: return "";
  }
}

void Updater::run(std::string running, std::string exe, std::string apiBase) {
  auto fail = [&](const std::string& e) {
    {
      std::lock_guard<std::mutex> l(m_);
      error_ = e;
    }
    std::printf("update: %s\n", e.c_str());
    state_ = State::Failed;
  };
  Version mine = parseVersion(running);
  std::string base = apiBase.empty() ? "https://api.github.com" : apiBase;
  std::string body, err;
  // The network may not be up yet just after boot: try a few times.
  for (int attempt = 0;; attempt++) {
    body.clear();
    if (fetch(base + "/repos/" + kRepo + "/releases/latest", &body, nullptr, 20, &stop_, err)) break;
    if (attempt == 3 || stop_) return fail("couldn't ask GitHub for the latest release (" + err + ")");
    for (int i = 0; i < 300 && !stop_; i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  Release r;
  if (!parseRelease(body, kAsset, r)) return state_ = State::UpToDate, void();  // none yet, or still uploading
  Version theirs = parseVersion(r.tag);
  {
    std::lock_guard<std::mutex> l(m_);
    latest_ = r.tag;
  }
  if (!theirs.valid || (mine.valid && !newer(theirs, mine))) return state_ = State::UpToDate, void();

  Install in = detectInstall(exe);
  if (!in.managed || !mine.valid) {
    std::printf("update: %s is out (this copy isn't installed, so it won't update itself)\n", r.tag.c_str());
    return state_ = State::Available, void();
  }
  // A version the launcher had to roll back from: leave it be.
  std::string bad = readFile(fs::path(in.root) / "bad-version");
  while (!bad.empty() && std::isspace((unsigned char)bad.back())) bad.pop_back();
  if (bad == r.tag) {
    std::printf("update: skipping %s, which wouldn't start last time\n", r.tag.c_str());
    return state_ = State::UpToDate, void();
  }

  if (keys_.empty()) return fail("this build has no release key, so it can't check an update");

  state_ = State::Downloading;
  std::string sig;
  if (!fetch(r.sigUrl, &sig, nullptr, 30, &stop_, err)) return fail("couldn't download the signature (" + err + ")");

  fs::path dl = fs::path(in.root) / ("." + std::string(kAsset) + ".download");
  FILE* f = std::fopen(dl.c_str(), "wb");
  if (!f) return fail("can't write " + dl.string());
  bool ok = fetch(r.assetUrl, nullptr, f, 900, &stop_, err);
  std::fclose(f);
  std::error_code ec;
  if (!ok) return fs::remove(dl, ec), fail("download failed (" + err + ")");
  // Signed by our key, for this tarball and this tag; nothing else is unpacked.
  if (!verifySignature(signedText(r.tag, sha256File(dl.string())), sig, keys_))
    return fs::remove(dl, ec), fail("the download isn't signed with the release key");

  bool installed = installTarball(in, r.tag, dl.string(), err);
  fs::remove(dl, ec);
  if (!installed) return fail(err);
  std::printf("update: installed %s, it runs from the next start\n", r.tag.c_str());
  state_ = State::Installed;
}

}  // namespace update
