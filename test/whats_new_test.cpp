// What's new: release notes from GitHub's Markdown to lines on a card,
// changelog.json, the date, wrapping, and showing a new version's notes
// once.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "whats_new.h"

namespace fs = std::filesystem;
using namespace news;

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

static void notes() {
  // GitHub's own generated notes: the PR list reads as plain titles.
  auto l = parseNotes(
      "## What's Changed\r\n"
      "* Seven biomes and a mountain bike by @andymantell in https://github.com/andymantell/cycle-trainer/pull/4\r\n"
      "* Ride the [Zwift Hub](https://zwift.com) over **Bluetooth** by @andymantell in https://github.com/x/y/pull/11\r\n"
      "\r\n"
      "## New Contributors\r\n"
      "* @andymantell made their first contribution in https://github.com/x/y/pull/1\r\n"
      "\r\n"
      "**Full Changelog**: https://github.com/x/y/compare/v0.1.0...v0.2.0");
  CHECK(l.size() == 2);
  CHECK(l.size() > 0 && l[0].kind == Line::Bullet && l[0].text == "Seven biomes and a mountain bike");
  CHECK(l.size() > 1 && l[1].text == "Ride the Zwift Hub over Bluetooth");

  // Notes written for people: headings, a paragraph over two lines,
  // bullets of each kind, hidden comments, curly quotes and an emoji.
  l = parseNotes(
      "<!-- Notes for the game's What's new screen.\nEdit freely. -->\n"
      "A big one!\n"
      "Lots \xE2\x80\x94 really.\n"
      "\n\n"
      "### New places to ride \xF0\x9F\x9A\xB4\n"
      "- Desert dunes <!-- #54 -->\n"
      "+ It\xE2\x80\x99s `hot`\n"
      "2. Volcano\n");
  CHECK(l.size() == 6);
  if (l.size() == 6) {
    CHECK(l[0].kind == Line::Text && l[0].text == "A big one! Lots - really.");
    CHECK(l[1].kind == Line::Gap);
    CHECK(l[2].kind == Line::Heading && l[2].text == "New places to ride");
    CHECK(l[3].kind == Line::Bullet && l[3].text == "Desert dunes");
    CHECK(l[4].text == "It's hot");
    CHECK(l[5].kind == Line::Bullet && l[5].text == "Volcano");
  }
  CHECK(parseNotes("").empty());
  CHECK(parseNotes("\n\n<!-- nothing -->\n\n").empty());
}

// The real v0.1.0 and v0.2.0 releases, as GitHub generated their notes
// ("What's Changed", "by @x in <link>", New Contributors, Full Changelog).
static void githubNotes() {
  auto log = loadChangelog(std::string(SOURCE_DIR) + "/test/data/github-releases.json", "v0.2.0");
  CHECK(log.size() == 2);
  if (log.size() != 2) return;
  CHECK(log[0].tag == "v0.2.0" && log[0].date == "1 December 2026");
  CHECK(log[0].lines.size() == 59);
  CHECK(!log[0].lines.empty() && log[0].lines[0].text == "Seven biomes and a mountain bike on dirt trails");
  CHECK(log[1].tag == "v0.1.0" && log[1].lines.size() == 3);
  for (const Version& v : log)
    for (const Line& l : v.lines) {
      CHECK(l.kind == Line::Bullet);
      CHECK(l.text.find('@') == std::string::npos);
      CHECK(l.text.find("http") == std::string::npos);
      CHECK(l.text.find("Changelog") == std::string::npos);
      CHECK(l.text.find("first contribution") == std::string::npos);
    }
}

static void dates() {
  CHECK(dateText("2026-12-01T18:04:52Z") == "1 December 2026");
  CHECK(dateText("2026-03-15") == "15 March 2026");
  CHECK(dateText("") == "");
  CHECK(dateText("soon") == "");
  CHECK(dateText("2026-13-01") == "");
}

static void changelog() {
  const char* json = R"([
    {"tag": "v0.1.0", "date": "2026-11-28T20:27:09Z", "body": "* First"},
    {"tag": "v0.10.0", "date": "2027-02-01T00:00:00Z", "body": "* Later"},
    {"tag": "v0.2.0", "date": "2026-12-01T18:04:52Z", "body": "* Second"},
    {"tag": "nightly", "body": "* Not a version"},
    {"tag": "v0.2.0", "body": "* A repeat"},
    {"body": "* No tag"},
    "junk"
  ])";
  auto all = parseChangelog(json, "dev-abc1234");
  CHECK(all.size() == 3);
  if (all.size() == 3) {
    CHECK(all[0].tag == "v0.10.0");  // by version, not by text
    CHECK(all[1].tag == "v0.2.0" && all[1].date == "1 December 2026");
    CHECK(all[1].lines.size() == 1 && all[1].lines[0].text == "Second");
    CHECK(all[2].tag == "v0.1.0");
  }
  // A release build leaves out versions newer than itself.
  auto upTo = parseChangelog(json, "v0.2.0");
  CHECK(upTo.size() == 2 && upTo[0].tag == "v0.2.0");
  CHECK(parseChangelog("not json", "v1.0.0").empty());
  CHECK(parseChangelog("{}", "v1.0.0").empty());
  CHECK(loadChangelog("/no/such/changelog.json", "v1.0.0").empty());

  // Once, for a release with notes.
  CHECK(showAtStart("v0.2.0", "", upTo));
  CHECK(showAtStart("v0.2.0", "v0.1.0", upTo));
  CHECK(!showAtStart("v0.2.0", "v0.2.0", upTo));
  CHECK(!showAtStart("dev-abc1234", "", all));
  CHECK(!showAtStart("v0.3.0", "", upTo));  // no notes for it
  auto empty = parseChangelog(R"([{"tag": "v0.3.0", "body": "<!-- nothing yet -->"}])", "v0.3.0");
  CHECK(!showAtStart("v0.3.0", "", empty));
}

static void seen() {
  fs::path dir = fs::path(TEST_TMP) / "whats_new_tmp";
  fs::remove_all(dir);
  CHECK(loadSeen(dir.string()) == "");
  saveSeen(dir.string(), "v0.3.0");
  CHECK(loadSeen(dir.string()) == "v0.3.0");
  saveSeen(dir.string(), "v0.4.0");
  CHECK(loadSeen(dir.string()) == "v0.4.0");
  std::ofstream(dir / "news.json") << "{broken";
  CHECK(loadSeen(dir.string()) == "");
}

static void wrapping() {
  auto chars = [](const std::string& s) { return float(s.size()); };
  auto w = wrap("the quick brown fox jumps", 10, chars);
  CHECK(w.size() == 3);
  if (w.size() == 3) CHECK(w[0] == "the quick" && w[1] == "brown fox" && w[2] == "jumps");
  w = wrap("a supercalifragilistic word", 10, chars);
  CHECK(w.size() == 3 && w[1] == "supercalifragilistic");
  CHECK(wrap("   ", 10, chars).empty());
}

int main() {
  notes();
  githubNotes();
  dates();
  changelog();
  seen();
  wrapping();
  if (failures) std::printf("%d failed\n", failures);
  else std::printf("whats_new: all passed\n");
  return failures ? 1 : 0;
}
