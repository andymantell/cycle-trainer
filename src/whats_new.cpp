#include "whats_new.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <regex>
#include <sstream>

#include "updater.h"

using nlohmann::json;

namespace news {

namespace {

std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  return s;
}

// The words of a line of Markdown, as they'd read on the page.
std::string drawable(const std::string& s);
std::string plain(std::string s) {
  s = drawable(s);
  static const std::regex image(R"(!\[[^\]]*\]\([^)]*\))");
  static const std::regex link(R"(\[([^\]]*)\]\([^)]*\))");
  static const std::regex byIn(R"(\s+by\s+@\S+\s+in\s+https?://\S+\s*$)");
  static const std::regex url(R"(<?https?://\S+>?)");
  static const std::regex spaces(R"(\s+)");
  s = std::regex_replace(s, image, "");
  s = std::regex_replace(s, link, "$1");
  s = std::regex_replace(s, byIn, "");
  s = std::regex_replace(s, url, "");
  std::string out;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '`') continue;
    if ((s[i] == '*' || s[i] == '_') && i + 1 < s.size() && s[i + 1] == s[i]) {
      i++;  // ** or __: bold
      continue;
    }
    out.push_back(s[i]);
  }
  out = std::regex_replace(out, spaces, " ");
  return trim(out);
}

// The game's font has printable ASCII, the middle dot and the degree sign:
// curly quotes and dashes become straight ones, and anything else it
// can't draw (an emoji, say) is left out.
std::string drawable(const std::string& s) {
  static const std::pair<const char*, const char*> swaps[] = {
      {"\xE2\x80\x98", "'"}, {"\xE2\x80\x99", "'"}, {"\xE2\x80\x9C", "\""}, {"\xE2\x80\x9D", "\""},
      {"\xE2\x80\x93", "-"}, {"\xE2\x80\x94", "-"}, {"\xE2\x80\xA6", "..."},  {"\xE2\x80\xA2", "-"},
      {"\xC2\xA0", " "},      {"\xC2\xB7", "\xC2\xB7"}, {"\xC2\xB0", "\xC2\xB0"}};
  std::string out;
  for (size_t i = 0; i < s.size();) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) {
      out.push_back(s[i++]);
      continue;
    }
    bool swapped = false;
    for (const auto& [from, to] : swaps) {
      size_t n = std::char_traits<char>::length(from);
      if (s.compare(i, n, from) == 0) {
        out += to, i += n, swapped = true;
        break;
      }
    }
    if (swapped) continue;
    // Skip the whole character: its lead byte, then its continuation bytes.
    i++;
    while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) i++;
  }
  return out;
}

}  // namespace

std::vector<Line> parseNotes(const std::string& markdown) {
  // HTML comments go first: they can span lines.
  std::string text;
  for (size_t i = 0; i < markdown.size();) {
    if (markdown.compare(i, 4, "<!--") == 0) {
      size_t end = markdown.find("-->", i + 4);
      i = end == std::string::npos ? markdown.size() : end + 3;
      continue;
    }
    text.push_back(markdown[i++]);
  }

  std::vector<Line> out;
  auto gap = [&]() {
    if (!out.empty() && out.back().kind != Line::Gap) out.push_back({Line::Gap, ""});
  };
  bool skipping = false;  // inside a section that only makes sense on GitHub
  std::istringstream in(text);
  for (std::string raw; std::getline(in, raw);) {
    std::string t = trim(raw);
    if (t.empty()) {
      if (!skipping) gap();
      continue;
    }
    if (t[0] == '#') {
      std::string h = plain(t.substr(t.find_first_not_of('#')));
      std::string l = lower(h);
      skipping = l == "new contributors";
      if (skipping || l == "what's changed" || h.empty()) continue;
      gap();
      out.push_back({Line::Heading, h});
      continue;
    }
    if (skipping) continue;
    if (lower(t).rfind("**full changelog**", 0) == 0 || lower(t).rfind("full changelog:", 0) == 0) continue;
    Line line;
    if (t.size() > 1 && (t[0] == '*' || t[0] == '-' || t[0] == '+') && t[1] == ' ') {
      line.kind = Line::Bullet;
      t = t.substr(2);
    } else {
      size_t d = 0;
      while (d < t.size() && std::isdigit(static_cast<unsigned char>(t[d]))) d++;
      if (d > 0 && d + 1 < t.size() && (t[d] == '.' || t[d] == ')') && t[d + 1] == ' ') {
        line.kind = Line::Bullet;
        t = t.substr(d + 2);
      }
    }
    line.text = plain(t);
    if (line.text.empty()) continue;
    // A paragraph's lines run on, as Markdown would show them.
    if (line.kind == Line::Text && !out.empty() && out.back().kind == Line::Text) {
      out.back().text += " " + line.text;
      continue;
    }
    out.push_back(line);
  }
  while (!out.empty() && out.back().kind == Line::Gap) out.pop_back();
  return out;
}

std::string dateText(const std::string& iso) {
  int y = 0, m = 0, d = 0;
  if (std::sscanf(iso.c_str(), "%4d-%2d-%2d", &y, &m, &d) != 3 || m < 1 || m > 12 || d < 1 || d > 31) return "";
  static const char* months[] = {"January", "February", "March",     "April",   "May",      "June",
                                 "July",    "August",   "September", "October", "November", "December"};
  return std::to_string(d) + " " + months[m - 1] + " " + std::to_string(y);
}

std::vector<Version> parseChangelog(const std::string& text, const std::string& running) {
  std::vector<Version> out;
  json j = json::parse(text, nullptr, false);
  if (!j.is_array()) return out;
  update::Version run = update::parseVersion(running);
  std::vector<std::pair<update::Version, Version>> found;
  for (const json& r : j) {
    if (!r.is_object() || !r.contains("tag") || !r["tag"].is_string()) continue;
    Version v;
    v.tag = r["tag"].get<std::string>();
    update::Version pv = update::parseVersion(v.tag);
    if (!pv.valid || (run.valid && update::newer(pv, run))) continue;
    if (std::any_of(found.begin(), found.end(), [&](const auto& f) { return f.second.tag == v.tag; })) continue;
    if (r.contains("date") && r["date"].is_string()) v.date = dateText(r["date"].get<std::string>());
    if (r.contains("body") && r["body"].is_string()) v.lines = parseNotes(r["body"].get<std::string>());
    found.push_back({pv, std::move(v)});
  }
  std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return update::newer(a.first, b.first); });
  for (auto& f : found) out.push_back(std::move(f.second));
  return out;
}

std::vector<Version> loadChangelog(const std::string& path, const std::string& running) {
  std::ifstream in(path);
  if (!in) return {};
  std::stringstream ss;
  ss << in.rdbuf();
  return parseChangelog(ss.str(), running);
}

bool showAtStart(const std::string& running, const std::string& seen, const std::vector<Version>& log) {
  if (!update::parseVersion(running).valid || running == seen) return false;
  for (const Version& v : log)
    if (v.tag == running) return !v.lines.empty();
  return false;
}

std::string loadSeen(const std::string& dir) {
  std::ifstream in(dir + "/news.json");
  if (!in) return "";
  json j = json::parse(in, nullptr, false);
  if (!j.is_object() || !j.contains("seen") || !j["seen"].is_string()) return "";
  return j["seen"].get<std::string>();
}

void saveSeen(const std::string& dir, const std::string& version) {
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  std::string tmp = dir + "/news.json.tmp";
  {
    std::ofstream out(tmp);
    if (!out) return;
    out << json{{"seen", version}}.dump(2) << "\n";
    if (!out) return;
  }
  std::filesystem::rename(tmp, dir + "/news.json", ec);
}

std::vector<std::string> wrap(const std::string& text, float width, const std::function<float(const std::string&)>& measure) {
  std::vector<std::string> lines;
  std::istringstream in(text);
  std::string line;
  for (std::string word; in >> word;) {
    std::string tryLine = line.empty() ? word : line + " " + word;
    if (line.empty() || measure(tryLine) <= width) {
      line = tryLine;
    } else {
      lines.push_back(line);
      line = word;
    }
  }
  if (!line.empty()) lines.push_back(line);
  return lines;
}

}  // namespace news
