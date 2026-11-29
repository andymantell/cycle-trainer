// Workout files (.zwo, .erg, .mrc): reading them, the mistakes they're
// rejected for, the road they become, and the ones that come with the game.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include "profile.h"
#include "workout.h"
#include "workout_file.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)
static bool near(float a, float b, float tol = 0.01f) { return std::fabs(a - b) <= tol; }

static std::vector<Segment> plan(const WorkoutSpec& spec) {
  WorkoutStream ws(spec);
  std::vector<Segment> out;
  for (int i = 0; i < 200 && !ws.planDone(); i++)
    for (auto& s : ws.nextStage()) out.push_back(s);
  return out;
}

int main() {
  // A .zwo with every kind of part, written the ways real files are:
  // mixed-case attributes, single quotes, comments, entities.
  {
    const char* zwo = R"(<?xml version="1.0" encoding="UTF-8"?>
<!-- made by hand -->
<workout_file>
  <author>Someone</author>
  <name>Hills &amp; thrills</name>
  <description>Line one
     and two</description>
  <sportType>bike</sportType>
  <tags><tag name="FTP"/></tags>
  <workout>
    <Warmup Duration="300" PowerLow="0.40" PowerHigh="0.70"/>
    <SteadyState duration='600' power='0.9' Cadence="90"><textevent timeoffset="10" message="Settle in > now"/></SteadyState>
    <IntervalsT Repeat="3" OnDuration="60" OffDuration="30" OnPower="1.2" OffPower="0.5"/>
    <FreeRide Duration="120" FlatRoad="1"/>
    <MaxEffort Duration="15"/>
    <Ramp Duration="240" PowerLow="0.6" PowerHigh="0.9"/>
    <Cooldown Duration="300" PowerLow="0.40" PowerHigh="0.65"/>
    <Mystery Duration="100" Power="2"/>
  </workout>
</workout_file>)";
    WorkoutFile w;
    std::string err;
    CHECK(parseZwo(zwo, &w, &err));
    CHECK(w.name == "Hills & thrills");
    CHECK(w.description == "Line one and two");
    CHECK(w.steps.size() == 1 + 1 + 6 + 1 + 1 + 1 + 1);
    if (w.steps.size() == 12) {
      CHECK(w.steps[0].label == "Warm-up" && near(w.steps[0].startPct, 40) && near(w.steps[0].endPct, 70));
      CHECK(near(w.steps[1].seconds, 600) && near(w.steps[1].startPct, 90) && w.steps[1].label.empty());
      CHECK(w.steps[2].label == "Effort 1 of 3" && near(w.steps[2].startPct, 120) && near(w.steps[2].seconds, 60));
      CHECK(w.steps[3].label == "Recover" && near(w.steps[3].startPct, 50) && near(w.steps[3].seconds, 30));
      CHECK(w.steps[6].label == "Effort 3 of 3");
      CHECK(w.steps[8].label == "Free ride" && w.steps[8].startPct == 0);
      CHECK(w.steps[9].startPct < 0);
      CHECK(near(w.steps[10].startPct, 60) && near(w.steps[10].endPct, 90));
      // Written low to high, but a cool-down comes down.
      CHECK(w.steps[11].label == "Cool-down" && near(w.steps[11].startPct, 65) && near(w.steps[11].endPct, 40));
    }
    CHECK(near(w.minutes(), (300 + 600 + 270 + 120 + 15 + 240 + 300) / 60.0f));

    // As a ride: targets in order, ramps in steps, sprints flat out.
    WorkoutSpec s = defaultSpec(Mode::Custom);
    s.ftp = 250, s.mass = 80, s.steps = w.steps, s.title = w.name;
    CHECK(rideName(s) == "Hills & thrills");
    CHECK(hasTargets(s.mode));
    auto p = plan(s);
    CHECK(!p.empty());
    CHECK(p.front().label == "Warm-up");
    // The 5 minute warm-up ramp goes up in 5 steps of a minute.
    int warm = 0;
    for (auto& g : p) warm += g.label == "Warm-up";
    CHECK(warm == 5);
    CHECK(p.front().target > 40 && p.front().target < 45);
    bool sawSprint = false, sawFree = false, sawEffort = false;
    for (auto& g : p) {
      if (g.label == "Flat out!") sawSprint = g.target == -1 && g.effort;
      if (g.label == "Free ride") sawFree = g.target == 0;
      if (g.label == "Effort 2 of 3") sawEffort = near(g.target, 120) && g.effort && g.grade > 5;
      if (g.label == "Recover") CHECK(g.grade < 1 && !g.effort);
    }
    CHECK(sawSprint && sawFree && sawEffort);
    // The plan's own timing comes to the file's length.
    WorkoutStream ws(s);
    CHECK(std::fabs(ws.plannedMinutes() - w.minutes()) < 0.5f);
  }

  // The ways a .zwo is turned away.
  {
    WorkoutFile w;
    std::string err;
    CHECK(!parseZwo("<workout_file><name>x</name></workout_file>", &w, &err) && !err.empty());
    CHECK(!parseZwo("<workout_file><workout><SteadyState Duration=\"60\" Power=\"0.5\"", &w, &err));
    CHECK(!parseZwo("<workout_file><workout><SteadyState Power=\"0.5\"/></workout></workout_file>", &w, &err));
    CHECK(!parseZwo("", &w, &err));
  }

  // .mrc: minutes against % of FTP; matching points steady, others ramps.
  {
    const char* mrc =
        "[COURSE HEADER]\nVERSION = 2\nDESCRIPTION = Test one\nFILE NAME = test.mrc\nMINUTES PERCENT\n[END COURSE HEADER]\n"
        "[COURSE DATA]\n0.00\t50\n5.00\t80\n5.00\t100\n10.00\t100\r\n10.00\t0\n12.00\t0\n[END COURSE DATA]\n"
        "[COURSE TEXT]\n0\tHello\t5\n[END COURSE TEXT]\n";
    WorkoutFile w;
    std::string err;
    CHECK(parseErg(mrc, true, &w, &err));
    CHECK(w.name == "test" && w.description == "Test one");
    CHECK(w.steps.size() == 3);
    if (w.steps.size() == 3) {
      CHECK(near(w.steps[0].seconds, 300) && near(w.steps[0].startPct, 50) && near(w.steps[0].endPct, 80));
      CHECK(near(w.steps[1].startPct, 100) && near(w.steps[1].endPct, 100) && !w.steps[1].watts);
      CHECK(w.steps[2].label == "Free ride" && near(w.steps[2].seconds, 120));
    }
    CHECK(!parseErg("[COURSE DATA]\n0 100\n5 100\n3 100\n[END COURSE DATA]\n", true, &w, &err));
    CHECK(err.find("backwards") != std::string::npos);
    CHECK(!parseErg("[COURSE DATA]\n0 100\nfive 100\n[END COURSE DATA]\n", true, &w, &err));
    CHECK(!parseErg("0 100\n5 100\n", true, &w, &err));
  }

  // .erg: watts, ridden as written whatever the FTP; the header's units
  // line wins over the extension's guess.
  {
    const char* erg = "[COURSE HEADER]\nMINUTES WATTS\n[END COURSE HEADER]\n[COURSE DATA]\n0 150\n10 150\n[END COURSE DATA]\n";
    WorkoutFile w;
    std::string err;
    CHECK(parseErg(erg, true, &w, &err));
    CHECK(w.steps.size() == 1 && w.steps[0].watts);
    WorkoutSpec s = defaultSpec(Mode::Custom);
    s.ftp = 250, s.steps = w.steps;
    auto p = plan(s);
    CHECK(!p.empty() && near(p[0].target, 60, 0.1f));  // 150 W of 250
    CHECK(p[0].label == "Endurance");
  }

  // Files on disk: by extension, broken ones listed with why, sorted by name.
  const std::string tmp = std::string(TEST_TMP) + "/workout_file_test.tmp";
  std::filesystem::remove_all(tmp);
  std::filesystem::create_directories(tmp);
  {
    std::ofstream(tmp + "/b.zwo") << "<workout_file><name>Zebra</name><workout><SteadyState Duration='60' Power='0.6'/></workout></workout_file>";
    std::ofstream(tmp + "/a.MRC") << "[COURSE DATA]\n0 60\n1 60\n[END COURSE DATA]\n";
    std::ofstream(tmp + "/bad.erg") << "nothing here";
    std::ofstream(tmp + "/notes.txt") << "not a workout";
    WorkoutList l = findWorkouts({tmp, tmp + "/missing"});
    CHECK(l.files.size() == 2);
    if (l.files.size() == 2) CHECK(l.files[0].name == "a" && l.files[1].name == "Zebra");
    CHECK(l.broken.size() == 1 && l.broken[0].rfind("bad.erg: ", 0) == 0);
  }

  // The ones that come with the game all read, and ride about as long as they say.
  {
    WorkoutList l = findWorkouts({std::string(SOURCE_DIR) + "/workouts"});
    CHECK(l.files.size() >= 3);
    CHECK(l.broken.empty());
    for (auto& b : l.broken) std::printf("  broken: %s\n", b.c_str());
    for (auto& f : l.files) {
      WorkoutSpec s = defaultSpec(Mode::Custom);
      s.ftp = 230, s.mass = 82, s.steps = f.steps;
      WorkoutStream ws(s);
      CHECK(f.minutes() >= 30);
      CHECK(std::fabs(ws.plannedMinutes() - f.minutes()) < 1.0f);
    }
  }

  // The chosen file is kept with the profile; what it holds isn't.
  {
    setenv("XDG_CONFIG_HOME", tmp.c_str(), 1);
    Profiles ps;
    ps.load();
    ps.list[0].rides[size_t(kCustomCard)].file = "threshold-2x20.zwo";
    ps.list[0].rides[size_t(kCustomCard)].steps = {{60, 50, 50, false, ""}};
    ps.save();
    Profiles back;
    back.load();
    CHECK(cardMode(kCustomCard) == Mode::Custom);
    CHECK(back.list[0].rides[size_t(kCustomCard)].file == "threshold-2x20.zwo");
    CHECK(back.list[0].rides[size_t(kCustomCard)].steps.empty());
    CHECK(userWorkoutsDir() == tmp + "/cycle-trainer/workouts");
  }
  std::filesystem::remove_all(tmp);

  if (failures) std::printf("%d check(s) failed\n", failures);
  else std::printf("workout_file_test: all passed\n");
  return failures ? 1 : 0;
}
