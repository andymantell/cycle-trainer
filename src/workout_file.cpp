#include "workout_file.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "profile.h"

namespace fs = std::filesystem;

float WorkoutFile::minutes() const {
  float s = 0;
  for (auto& st : steps) s += std::max(0.0f, st.seconds);
  return s / 60;
}

namespace {

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// &amp; and friends, and numeric ones for plain ASCII; whitespace runs
// become single spaces.
std::string unescape(const std::string& s) {
  static const std::pair<const char*, char> kNamed[] = {{"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}};
  std::string out;
  for (size_t i = 0; i < s.size(); i++) {
    char c = s[i];
    if (c == '&') {
      size_t semi = s.find(';', i);
      if (semi != std::string::npos && semi - i < 10) {
        std::string ent = s.substr(i + 1, semi - i - 1);
        bool done = false;
        for (auto& [n, ch] : kNamed)
          if (ent == n) out += ch, done = true;
        if (!done && !ent.empty() && ent[0] == '#') {
          long v = ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X') ? std::strtol(ent.c_str() + 2, nullptr, 16)
                                                                      : std::strtol(ent.c_str() + 1, nullptr, 10);
          if (v >= 32 && v < 127) out += char(v);
          else if (v == 10 || v == 13 || v == 9) out += ' ';
          done = true;
        }
        if (done) {
          i = semi;
          continue;
        }
      }
    }
    if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    if (c == ' ' && !out.empty() && out.back() == ' ') continue;
    out += c;
  }
  return trim(out);
}

// Just enough XML for workout files: tags, their attributes (names in
// lower case), and the text before each tag.
struct Tag {
  std::string name;  // lower case; "/name" for a closing tag
  std::map<std::string, std::string> attrs;
  bool selfClosing = false;
  std::string textBefore;
};

bool scanXml(const std::string& t, std::vector<Tag>* out) {
  size_t i = 0;
  std::string text;
  while (i < t.size()) {
    if (t[i] != '<') {
      text += t[i++];
      continue;
    }
    if (t.compare(i, 4, "<!--") == 0) {
      size_t e = t.find("-->", i);
      if (e == std::string::npos) return false;
      i = e + 3;
      continue;
    }
    if (t.compare(i, 9, "<![CDATA[") == 0) {
      size_t e = t.find("]]>", i);
      if (e == std::string::npos) return false;
      text += t.substr(i + 9, e - i - 9);
      i = e + 3;
      continue;
    }
    if (t.compare(i, 2, "<?") == 0 || t.compare(i, 2, "<!") == 0) {
      size_t e = t.find('>', i);
      if (e == std::string::npos) return false;
      i = e + 1;
      continue;
    }
    // A tag: find its end, minding quoted values that may hold '>'.
    size_t j = i + 1;
    char quote = 0;
    for (; j < t.size(); j++) {
      if (quote) {
        if (t[j] == quote) quote = 0;
      } else if (t[j] == '"' || t[j] == '\'') {
        quote = t[j];
      } else if (t[j] == '>') {
        break;
      }
    }
    if (j >= t.size()) return false;
    std::string body = t.substr(i + 1, j - i - 1);
    i = j + 1;
    Tag tag;
    tag.textBefore = text;
    text.clear();
    if (!body.empty() && body.back() == '/') tag.selfClosing = true, body.pop_back();
    size_t k = 0;
    while (k < body.size() && !std::isspace(static_cast<unsigned char>(body[k]))) k++;
    tag.name = lower(body.substr(0, k));
    while (k < body.size()) {
      while (k < body.size() && std::isspace(static_cast<unsigned char>(body[k]))) k++;
      size_t a = k;
      while (k < body.size() && body[k] != '=' && !std::isspace(static_cast<unsigned char>(body[k]))) k++;
      std::string key = lower(body.substr(a, k - a));
      while (k < body.size() && std::isspace(static_cast<unsigned char>(body[k]))) k++;
      if (k >= body.size() || body[k] != '=') {
        if (!key.empty()) tag.attrs[key] = "";
        continue;
      }
      k++;
      while (k < body.size() && std::isspace(static_cast<unsigned char>(body[k]))) k++;
      if (k >= body.size()) break;
      std::string val;
      if (body[k] == '"' || body[k] == '\'') {
        char q = body[k++];
        size_t e = body.find(q, k);
        if (e == std::string::npos) return false;
        val = body.substr(k, e - k);
        k = e + 1;
      } else {
        size_t a2 = k;
        while (k < body.size() && !std::isspace(static_cast<unsigned char>(body[k]))) k++;
        val = body.substr(a2, k - a2);
      }
      if (!key.empty()) tag.attrs[key] = unescape(val);
    }
    if (tag.name.empty()) return false;
    out->push_back(std::move(tag));
  }
  return true;
}

bool number(const std::string& s, float* v) {
  std::string t = trim(s);
  if (t.empty()) return false;
  char* end = nullptr;
  float f = std::strtof(t.c_str(), &end);
  if (end == t.c_str()) return false;
  *v = f;
  return true;
}

// An attribute as a number, from the first of `names` that's there.
bool attr(const Tag& t, std::initializer_list<const char*> names, float* v) {
  for (const char* n : names) {
    auto it = t.attrs.find(n);
    if (it != t.attrs.end() && number(it->second, v)) return true;
  }
  return false;
}

std::string stem(const std::string& path) { return fs::path(path).stem().string(); }

}  // namespace

bool parseZwo(const std::string& text, WorkoutFile* out, std::string* err) {
  std::vector<Tag> tags;
  if (!scanXml(text, &tags)) return *err = "not readable XML", false;
  WorkoutFile w;
  bool inWorkout = false, sawWorkout = false;
  std::string lastOpen;
  auto pct = [](float v) { return v * 100; };
  for (size_t i = 0; i < tags.size(); i++) {
    const Tag& t = tags[i];
    // Text inside <name> and <description>, taken at their closing tags.
    if (t.name == "/name" && lastOpen == "name") w.name = unescape(t.textBefore);
    if (t.name == "/description" && lastOpen == "description") w.description = unescape(t.textBefore);
    if (t.name[0] != '/') lastOpen = t.name;
    if (t.name == "workout") inWorkout = !t.selfClosing, sawWorkout = true;
    if (t.name == "/workout") inWorkout = false;
    if (!inWorkout || t.name[0] == '/') continue;

    float dur = 0;
    const bool timed = attr(t, {"duration"}, &dur) && dur > 0;
    if (t.name == "warmup" || t.name == "cooldown" || t.name == "ramp") {
      if (!timed) continue;
      float lo = 0, hi = 0, p = 0;
      bool haveLo = attr(t, {"powerlow"}, &lo), haveHi = attr(t, {"powerhigh"}, &hi);
      if (!haveLo && !haveHi && attr(t, {"power"}, &p)) lo = hi = p, haveLo = haveHi = true;
      if (!haveLo || !haveHi) continue;
      // Zwift ramps go from PowerLow to PowerHigh. A cool-down always
      // comes down, whichever way round a file writes them.
      if (t.name == "cooldown" && lo < hi) std::swap(lo, hi);
      const char* label = t.name == "warmup" ? "Warm-up" : t.name == "cooldown" ? "Cool-down" : "";
      w.steps.push_back({dur, pct(lo), pct(hi), false, label});
    } else if (t.name == "steadystate" || t.name == "solidstate") {
      float p = 0, lo = 0, hi = 0;
      if (!timed) continue;
      if (!attr(t, {"power"}, &p)) {
        if (!attr(t, {"powerlow"}, &lo) || !attr(t, {"powerhigh"}, &hi)) continue;
        p = (lo + hi) / 2;
      }
      w.steps.push_back({dur, pct(p), pct(p), false, ""});
    } else if (t.name == "intervalst") {
      float reps = 1, on = 0, off = 0, onP = 0, offP = 0, lo = 0, hi = 0;
      attr(t, {"repeat"}, &reps);
      attr(t, {"onduration"}, &on);
      attr(t, {"offduration"}, &off);
      if (!attr(t, {"onpower"}, &onP) && attr(t, {"poweronlow"}, &lo) && attr(t, {"poweronhigh"}, &hi)) onP = (lo + hi) / 2;
      if (!attr(t, {"offpower"}, &offP) && attr(t, {"powerofflow"}, &lo) && attr(t, {"poweroffhigh"}, &hi)) offP = (lo + hi) / 2;
      const int n = std::clamp(int(std::lround(reps)), 1, 100);
      for (int r = 1; r <= n; r++) {
        std::string of = " " + std::to_string(r) + " of " + std::to_string(n);
        if (on > 0 && onP > 0) w.steps.push_back({on, pct(onP), pct(onP), false, "Effort" + of});
        if (off > 0 && offP > 0) w.steps.push_back({off, pct(offP), pct(offP), false, "Recover"});
      }
    } else if (t.name == "freeride") {
      if (timed) w.steps.push_back({dur, 0, 0, false, "Free ride"});
    } else if (t.name == "maxeffort") {
      if (timed) w.steps.push_back({dur, -1, -1, false, "Flat out!"});
    }
  }
  if (!sawWorkout) return *err = "no <workout> in it", false;
  if (w.steps.empty()) return *err = "no parts with a time and power", false;
  *out = std::move(w);
  return true;
}

bool parseErg(const std::string& text, bool percent, WorkoutFile* out, std::string* err) {
  std::istringstream in(text);
  std::string line;
  enum { None, Header, Data, Other } section = None;
  WorkoutFile w;
  std::vector<std::pair<float, float>> pts;  // minutes, watts or %
  bool sawData = false;
  while (std::getline(in, line)) {
    std::string l = trim(line);
    if (l.empty() || l[0] == ';' || l.compare(0, 2, "//") == 0) continue;
    if (l[0] == '[') {
      std::string s = lower(l);
      if (s.find("end") != std::string::npos) section = None;
      else if (s.find("course header") != std::string::npos) section = Header;
      else if (s.find("course data") != std::string::npos) section = Data, sawData = true;
      else section = Other;
      continue;
    }
    if (section == Header) {
      size_t eq = l.find('=');
      if (eq == std::string::npos) {
        // The units line: "MINUTES WATTS" or "MINUTES PERCENT".
        std::string s = lower(l);
        if (s.find("percent") != std::string::npos) percent = true;
        else if (s.find("watts") != std::string::npos) percent = false;
        continue;
      }
      std::string key = lower(trim(l.substr(0, eq))), val = trim(l.substr(eq + 1));
      if (key == "description") w.description = val;
      if (key == "file name" || key == "filename") w.name = stem(val);
    } else if (section == Data) {
      std::istringstream ls(l);
      float t = 0, v = 0;
      if (!(ls >> t >> v)) return *err = "can't read the line \"" + l + "\"", false;
      if (!pts.empty() && t < pts.back().first - 1e-4f) return *err = "times go backwards at \"" + l + "\"", false;
      pts.push_back({t, v});
    }
  }
  if (!sawData) return *err = "no [COURSE DATA] section", false;
  // Each pair of points is a part: steady where they match, a ramp where
  // they don't. Two points at the same time are a step change.
  for (size_t i = 1; i < pts.size(); i++) {
    float dt = (pts[i].first - pts[i - 1].first) * 60;
    if (dt < 0.5f) continue;
    float a = pts[i - 1].second, b = pts[i].second;
    if (a <= 0 && b <= 0) {
      w.steps.push_back({dt, 0, 0, false, "Free ride"});
      continue;
    }
    w.steps.push_back({dt, std::max(a, 1.0f), std::max(b, 1.0f), !percent, ""});
  }
  if (w.steps.empty()) return *err = "no parts with a time", false;
  *out = std::move(w);
  return true;
}

bool loadWorkoutFile(const std::string& path, WorkoutFile* out, std::string* err) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return *err = "can't open it", false;
  std::stringstream ss;
  ss << f.rdbuf();
  std::string text = ss.str();
  if (text.size() > 2 * 1024 * 1024) return *err = "too big for a workout", false;
  std::string ext = lower(fs::path(path).extension().string());
  WorkoutFile w;
  bool ok = ext == ".zwo"   ? parseZwo(text, &w, err)
            : ext == ".mrc" ? parseErg(text, true, &w, err)
            : ext == ".erg" ? parseErg(text, false, &w, err)
                            : (*err = "not a .zwo, .erg or .mrc file", false);
  if (!ok) return false;
  w.path = path;
  if (w.name.empty()) w.name = stem(path);
  *out = std::move(w);
  return true;
}

WorkoutList findWorkouts(const std::vector<std::string>& dirs) {
  WorkoutList list;
  for (const std::string& d : dirs) {
    std::error_code ec;
    if (!fs::is_directory(d, ec)) continue;
    std::vector<fs::path> paths;
    for (auto& e : fs::directory_iterator(d, ec)) {
      std::string ext = lower(e.path().extension().string());
      if (e.is_regular_file(ec) && (ext == ".zwo" || ext == ".erg" || ext == ".mrc")) paths.push_back(e.path());
    }
    std::sort(paths.begin(), paths.end());
    for (auto& p : paths) {
      WorkoutFile w;
      std::string err;
      if (loadWorkoutFile(p.string(), &w, &err)) list.files.push_back(std::move(w));
      else list.broken.push_back(p.filename().string() + ": " + err);
    }
  }
  std::stable_sort(list.files.begin(), list.files.end(),
                   [](const WorkoutFile& a, const WorkoutFile& b) { return lower(a.name) < lower(b.name); });
  return list;
}

std::string userWorkoutsDir() { return Profiles{}.dir() + "/workouts"; }
