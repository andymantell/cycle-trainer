// What's new: each release's notes, shown once after the game updates and
// any time from the profiles screen (W).
//
// The notes are the GitHub releases' own text. The release workflow saves
// every published release's notes as changelog.json beside the game (see
// tools/changelog.sh), so each build carries the notes of its own version
// and all those before it, and they read without the internet.
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace news {

struct Line {
  enum Kind { Heading, Bullet, Text, Gap } kind = Text;
  std::string text;
};

struct Version {
  std::string tag;   // "v0.3.0"
  std::string date;  // "1 December 2026", "" if unknown
  std::vector<Line> lines;
};

// A release's notes (GitHub Markdown) as lines to show: headings, bullets
// and text, links reduced to their words. What only makes sense on GitHub
// is left out: HTML comments, bare links, "by @someone in <link>" after a
// pull request's title, the "New Contributors" list, "Full Changelog".
std::vector<Line> parseNotes(const std::string& markdown);

// "1 December 2026" from "2026-12-01T18:04:52Z"; "" if it isn't a date.
std::string dateText(const std::string& iso);

// changelog.json: an array of {"tag", "date", "body"}. Newest version
// first; tags that aren't versions, and any version newer than `running`
// (when it is one), are left out.
std::vector<Version> parseChangelog(const std::string& json, const std::string& running);
std::vector<Version> loadChangelog(const std::string& path, const std::string& running);

// Whether to open What's new at start: the running build is a release, it
// has notes, and they haven't been shown on this computer yet.
bool showAtStart(const std::string& running, const std::string& seen, const std::vector<Version>& log);
// The last version whose notes were shown (news.json in `dir`), "" if none.
std::string loadSeen(const std::string& dir);
void saveSeen(const std::string& dir, const std::string& version);

// Words into lines no wider than `width`, as `measure` sizes them. A word
// too long for a line gets one to itself.
std::vector<std::string> wrap(const std::string& text, float width, const std::function<float(const std::string&)>& measure);

}  // namespace news
