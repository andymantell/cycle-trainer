#include "synth.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace sfx {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kDt = 1.0f / kRate;
constexpr float kBlockDt = float(kBlock) / kRate;

float clamp01(float x) { return std::clamp(x, 0.0f, 1.0f); }
// Move `v` towards `target` with a time constant of `secs`, once a block.
void approach(float& v, float target, float secs) {
  v += (target - v) * (1 - std::exp(-kBlockDt / std::max(secs, 1e-4f)));
  if (std::fabs(v - target) < 1e-5f) v = target;
}

// A sine table: cheaper than std::sin for every sample of every voice.
struct SineTable {
  static constexpr int N = 2048;
  std::array<float, N + 1> t{};
  SineTable() {
    for (int i = 0; i <= N; i++) t[size_t(i)] = std::sin(2 * kPi * float(i) / N);
  }
  float operator()(float phase) const {  // phase in [0, 1)
    float x = phase * N;
    int i = int(x);
    float f = x - float(i);
    return t[size_t(i)] + (t[size_t(i + 1)] - t[size_t(i)]) * f;
  }
};
const SineTable kSin;
float wrap(float p) { return p - std::floor(p); }

struct Rng {
  uint32_t s;
  explicit Rng(uint32_t seed) : s(seed ? seed : 0x9e3779b9u) {}
  uint32_t next() {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
  }
  float uni() { return float(next() >> 8) * (1.0f / 16777216.0f); }  // [0, 1)
  float noise() { return uni() * 2 - 1; }                             // [-1, 1)
  float r(float a, float b) { return a + (b - a) * uni(); }
  int ri(int a, int b) { return a + int(uni() * float(b - a + 1)); }  // a..b
};

// Andrew Simper's state variable filter: stable however fast it's swept.
struct Svf {
  float k = 1, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
  void set(float hz, float q) {
    hz = std::clamp(hz, 20.0f, kRate * 0.45f);
    float g = std::tan(kPi * hz / kRate);
    k = 1 / q;
    a1 = 1 / (1 + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
  }
  void run(float x, float& lo, float& band) {
    float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = 2 * v1 - ic1;
    ic2 = 2 * v2 - ic2;
    lo = v2;
    band = v1;
  }
  float lp(float x) {
    float lo, b;
    run(x, lo, b);
    return lo;
  }
  float bp(float x) {  // unity gain at the centre
    float lo, b;
    run(x, lo, b);
    return b * k;
  }
};

struct OnePole {
  float a = 1, y = 0;
  void set(float hz) { a = 1 - std::exp(-2 * kPi * std::min(hz, kRate * 0.49f) / kRate); }
  float lp(float x) { return y += a * (x - y); }
  float hp(float x) { return x - lp(x); }
};

enum class Shape : uint8_t { Sine, Tri, Saw, Square, Bell, Noise };
enum Bus { Amb, BikeBus, Game, kBuses };

// Partials for the bell shape: ratio, amplitude pairs.
constexpr float kCowbell[] = {1, 1, 1.51f, 0.7f, 2.3f, 0.45f, 3.47f, 0.25f};
constexpr float kChurch[] = {0.5f, 0.5f, 1, 1, 1.19f, 0.6f, 1.5f, 0.4f, 2, 0.5f, 2.51f, 0.25f};
constexpr float kChime[] = {1, 1, 2.76f, 0.45f, 5.4f, 0.22f, 8.93f, 0.1f};

// One sound: a tone, a bell, a click of filtered noise. Callers and cues
// are built from these.
struct Note {
  float delay = 0;                  // s before it starts
  float attack = 0.005f, hold = 0.1f, release = 0.05f;
  float decay = 0;                  // per second, through attack and hold; 0 none
  float freq = 440;                 // Hz at the start
  float glide = 0, glideFor = 1e9f, glide2 = 0;  // octaves per second, then after glideFor
  float vibHz = 0, vib = 0;         // vibrato, a fraction of freq
  float amHz = 0, am = 0;           // tremolo depth 0..1
  float tone = 0;                   // lowpass, Hz; 0 open
  float toneEnv = 0;                // how much the lowpass follows the envelope (brass)
  float q = 1;                      // noise: bandpass Q
  float gain = 0.1f, pan = 0;
  Shape shape = Shape::Sine;
  const float* partials = nullptr;
  int nPartials = 0;
  bool echo = false;
  Bus bus = Amb;
};

struct Voice {
  Note n;
  bool on = false;
  float t = 0, phase = 0, env = 0, lastEnv = 0;
  float pph[6]{};
  Svf bp;
  OnePole lp;
  float gl = 1, gr = 1;

  void start(const Note& note) {
    n = note;
    on = true;
    t = 0;
    phase = 0;
    env = lastEnv = 0;
    std::fill(std::begin(pph), std::end(pph), 0.0f);
    bp = Svf{};
    if (n.shape == Shape::Noise) bp.set(n.freq, n.q);
    lp = OnePole{};
    lp.set(n.tone > 0 ? n.tone : 20000);
    float p = (std::clamp(n.pan, -1.0f, 1.0f) + 1) * kPi / 4;
    gl = std::cos(p) * 1.41421f;
    gr = std::sin(p) * 1.41421f;
  }
  float freqAt(float tt) const {
    float oct = n.glide * std::min(tt, n.glideFor) + n.glide2 * std::max(0.0f, tt - n.glideFor);
    float f = n.freq * std::exp2(oct);
    if (n.vib > 0) f *= 1 + n.vib * std::sin(2 * kPi * n.vibHz * tt);
    return f;
  }
  float envAt(float tt) const {
    float e;
    if (tt < n.attack) e = tt / n.attack;
    else {
      e = n.decay > 0 ? std::exp(-n.decay * (tt - n.attack)) : 1.0f;
      float rel = tt - n.attack - n.hold;
      if (rel > 0) e *= std::max(0.0f, 1 - rel / n.release);
    }
    if (n.am > 0) e *= 1 - n.am * (0.5f + 0.5f * std::sin(2 * kPi * n.amHz * tt));
    return e;
  }
  // Adds a block into the buses; false once it has finished.
  bool render(Rng& rng, float (*bus)[2][kBlock], float (*echo)[kBlock]) {
    if (n.delay > 0) {
      n.delay -= kBlockDt;
      return true;
    }
    float t1 = t + kBlockDt;
    float f0 = freqAt(t), f1 = freqAt(t1), e0 = envAt(t), e1 = envAt(t1);
    bool done = t1 > n.attack + n.hold + n.release ||
                (n.decay > 0 && t1 > n.attack && std::exp(-n.decay * (t1 - n.attack)) < 1e-3f);
    float tone0 = 1, tone1 = 1;
    if (n.tone > 0 && n.toneEnv > 0) {
      tone0 = 1 - n.toneEnv + n.toneEnv * e0;
      tone1 = 1 - n.toneEnv + n.toneEnv * e1;
    }
    float* L = bus[n.bus][0];
    float* R = bus[n.bus][1];
    // Bell partials fade at their own rates: higher ones faster.
    float pa0[6]{}, pa1[6]{};
    int np = std::min(n.nPartials, 6);
    for (int i = 0; i < np; i++) {
      float d = n.decay * (1 + 0.8f * float(i));
      float base = n.decay > 0 ? std::exp(-(d - n.decay) * t) : 1.0f;
      float base1 = n.decay > 0 ? std::exp(-(d - n.decay) * t1) : 1.0f;
      pa0[i] = n.partials[2 * i + 1] * base;
      pa1[i] = n.partials[2 * i + 1] * base1;
    }
    for (int i = 0; i < kBlock; i++) {
      float a = (float(i) + 0.5f) / kBlock;
      float f = f0 + (f1 - f0) * a, e = e0 + (e1 - e0) * a;
      float x = 0;
      switch (n.shape) {
        case Shape::Sine: x = kSin(phase); break;
        case Shape::Tri: x = 4 * std::fabs(phase - 0.5f) - 1; break;
        case Shape::Saw: x = 2 * phase - 1; break;
        case Shape::Square: x = phase < 0.5f ? 0.7f : -0.7f; break;
        case Shape::Bell: {
          x = 0;
          for (int p = 0; p < np; p++) {
            pph[p] = wrap(pph[p] + f * n.partials[2 * p] * kDt);
            x += kSin(pph[p]) * (pa0[p] + (pa1[p] - pa0[p]) * a);
          }
          x *= 0.5f;
          break;
        }
        case Shape::Noise: x = bp.bp(rng.noise()) * 2.5f; break;
      }
      phase = wrap(phase + f * kDt);
      if (n.tone > 0) {
        if (n.toneEnv > 0) lp.set(n.tone * (tone0 + (tone1 - tone0) * a));
        x = lp.lp(x);
      }
      x *= e * n.gain;
      L[i] += x * gl;
      R[i] += x * gr;
      if (n.echo) echo[0][i] += x * gl, echo[1][i] += x * gr;
    }
    t = t1;
    return !done;
  }
};

// Plays a recording into a bus, looped or once, at a rate, with a gain that
// glides to its target a block at a time (so fades never click).
struct Player {
  std::shared_ptr<const Recording> rec;
  double pos = 0;
  float rate = 1, gain = 0, target = 0, glide = 0.05f;
  float gl = 1, gr = 1;
  bool loop = false;
  Bus bus = Amb;

  void start(std::shared_ptr<const Recording> r, bool looped, double at, Bus b, float pan = 0) {
    rec = std::move(r);
    loop = looped;
    pos = at;
    bus = b;
    float p = (std::clamp(pan, -1.0f, 1.0f) + 1) * kPi / 4;
    gl = std::cos(p) * 1.41421f;
    gr = std::sin(p) * 1.41421f;
  }
  bool busy() const { return rec && (gain > 1e-5f || target > 0); }
  // Adds a block; false once a one-shot has played to its end.
  bool render(float (*buses)[2][kBlock], int nf) {
    float g0 = gain;
    approach(gain, target, glide);
    if (!rec) return false;
    const auto& lr = rec->lr;
    int n = rec->frames();
    if (n < 2) return false;
    if (g0 < 1e-5f && gain < 1e-5f) {  // silent: keep its place, skip the work
      pos += rate * nf;
      if (pos >= n) {
        if (!loop) return false;
        pos = std::fmod(pos, double(n));
      }
      return true;
    }
    float* L = buses[bus][0];
    float* R = buses[bus][1];
    constexpr float kS = 1.0f / 32768;
    for (int i = 0; i < nf; i++) {
      if (pos >= n) {
        if (!loop) return false;
        pos -= n;
      }
      int a = int(pos);
      int b = a + 1 < n ? a + 1 : (loop ? 0 : a);
      float f = float(pos - a);
      float g = (g0 + (gain - g0) * (float(i) + 0.5f) / float(nf)) * kS;
      float l = float(lr[size_t(2 * a)]) + float(lr[size_t(2 * b)] - lr[size_t(2 * a)]) * f;
      float r = float(lr[size_t(2 * a + 1)]) + float(lr[size_t(2 * b + 1)] - lr[size_t(2 * a + 1)]) * f;
      L[i] += l * g * gl;
      R[i] += r * g * gr;
      pos += rate;
    }
    return true;
  }
};

// How loud each recording plays: the beds sit where the made-in-code beds
// did; the cues a little above them.
constexpr float kBedLevel = 0.5f;
constexpr float kCrowdLevel = 0.9f;
constexpr float kRoarLevel = 0.55f;
constexpr float kGullLevel = 0.5f;

// The continuous part of a biome.
struct Bed {
  float wind, windHz, gusty, howl, howlHz, stream, waves, cicadas, crickets, leaves, echo;
};
// Levels are relative; each layer is normalised in render().
const Bed kBeds[] = {
    // wind  Hz   gusty howl Hz   stream waves cicada cricket leaves echo
    {0.55f, 450, 0.5f, 0.0f, 600, 0.35f, 0, 0, 0, 0, 0.3f},       // Alpine: a breeze, a stream, cowbells
    {0.40f, 500, 0.6f, 0.0f, 600, 0, 0, 0, 0, 0.6f, 0.05f},       // Autumn woods: leaves
    {0.55f, 650, 0.7f, 0.25f, 950, 0, 0, 0, 0.35f, 0, 0.55f},     // Canyon: whistling rock, crickets, echoes
    {0.95f, 380, 0.8f, 0.35f, 620, 0, 0, 0, 0, 0, 0.1f},          // Winter: a cold howl
    {0.45f, 550, 0.5f, 0.0f, 600, 0, 0.9f, 0, 0, 0, 0},           // Coast: waves
    {0.30f, 500, 0.4f, 0.0f, 600, 0, 0, 0.45f, 0, 0, 0.12f},      // Tuscany: cicadas
    {0.80f, 520, 0.75f, 0.12f, 700, 0, 0, 0, 0, 0, 0},            // Moor: open wind
    {0.70f, 600, 0.85f, 0.18f, 820, 0, 0, 0, 0.12f, 0.22f, 0.08f},  // Dunes: a hot wind, sand hissing over the crests
    {0.40f, 520, 0.5f, 0.0f, 600, 0.14f, 0.75f, 0, 0, 0.2f, 0.1f},  // Volcanic island: surf, palms, steam hissing from the vents
    {0.22f, 480, 0.4f, 0.0f, 600, 0.5f, 0, 0.3f, 0.22f, 0.4f, 0.15f},  // Rainforest: falling water, dripping leaves, insects
    {0.42f, 430, 0.5f, 0.0f, 600, 0, 0, 0.5f, 0.4f, 0.12f, 0},      // Savanna: warm wind in dry grass, insects
    {0.5f, 500, 0.5f, 0.05f, 650, 0.25f, 0.3f, 0, 0, 0.1f, 0.3f},  // Fjords: wind off the water, lapping waves, falls
    {0.24f, 520, 0.45f, 0.0f, 600, 0, 0, 0.7f, 0.12f, 0.06f, 0.08f},  // Provence: cicadas loud in the heat, a light mistral
    {0.32f, 480, 0.4f, 0.0f, 600, 0.4f, 0, 0, 0, 0.28f, 0.2f},  // Cherry blossom valley: a river, a breeze in the blossom
    {0.36f, 210, 0.25f, 0.0f, 600, 0, 0, 0, 0.1f, 0, 0.3f},      // Neon city: the city's low hum, echoes off the buildings
};
constexpr int kBiomes = int(sizeof(kBeds) / sizeof(kBeds[0]));

enum class Call {
  Songbird, Robin, Skylark, Swallow, Crow, Raven, Woodpecker, Cowbells, Chough, Hawk, Gull, ChurchBell,
  Curlew, Grouse, Sheep, BoatHorn, Parrot, Monkey, Dove, Lion, Warbler, TempleBell, CarHorn, Siren
};
struct Caller {
  Call call;
  float every;  // mean seconds between
};
// Who calls in each biome, and how often.
const std::vector<std::vector<Caller>> kCallers = {
    {{Call::Cowbells, 5}, {Call::Songbird, 9}, {Call::Chough, 22}},                     // Alpine
    {{Call::Robin, 7}, {Call::Songbird, 11}, {Call::Crow, 16}, {Call::Woodpecker, 26}},  // Autumn woods
    {{Call::Hawk, 24}, {Call::Raven, 30}},                                              // Canyon
    {{Call::Raven, 18}, {Call::Crow, 35}},                                              // Winter
    {{Call::Gull, 6}, {Call::BoatHorn, 75}},                                            // Coast
    {{Call::Swallow, 6}, {Call::Songbird, 12}, {Call::ChurchBell, 55}},                 // Tuscany
    {{Call::Skylark, 14}, {Call::Curlew, 20}, {Call::Grouse, 26}, {Call::Sheep, 13}},  // Moor
    {{Call::Hawk, 34}, {Call::Raven, 48}},                                              // Dunes: next to nothing
    {{Call::Gull, 10}, {Call::Songbird, 9}, {Call::BoatHorn, 95}},                      // Volcanic island
    {{Call::Songbird, 5}, {Call::Parrot, 9}, {Call::Robin, 8}, {Call::Monkey, 26}, {Call::Woodpecker, 34}},  // Rainforest
    {{Call::Dove, 7}, {Call::Songbird, 11}, {Call::Hawk, 32}, {Call::Lion, 70}},  // Savanna
    {{Call::Gull, 9}, {Call::Raven, 22}, {Call::Songbird, 12}, {Call::Sheep, 18}, {Call::BoatHorn, 60}},  // Fjords
    {{Call::Swallow, 7}, {Call::Dove, 13}, {Call::Songbird, 14}, {Call::Sheep, 34}, {Call::ChurchBell, 50}},  // Provence
    {{Call::Warbler, 9}, {Call::Songbird, 8}, {Call::Crow, 30}, {Call::TempleBell, 48}},  // Cherry blossom valley
    {{Call::CarHorn, 15}, {Call::Siren, 50}, {Call::BoatHorn, 110}},  // Neon city
};

// With a recorded bed, only the callers that stand out from a field
// recording still sound: bells and horns. The birds are in the recording.
bool standsOut(Call c) {
  return c == Call::Cowbells || c == Call::ChurchBell || c == Call::TempleBell || c == Call::BoatHorn ||
         c == Call::CarHorn || c == Call::Siren;
}

// Cues that have a recording, and how loud.
struct CueRec {
  Rec rec;
  float gain;
};
CueRec cueRec(Cue c) {
  switch (c) {
    case Cue::UiMove: return {Rec::UiMove, 0.25f};
    case Cue::UiToggle: return {Rec::UiToggle, 0.25f};
    case Cue::UiSelect: return {Rec::UiSelect, 0.22f};
    case Cue::UiBack: return {Rec::UiBack, 0.22f};
    case Cue::EffortStart: return {Rec::EffortStart, 0.35f};
    case Cue::EffortEnd: return {Rec::EffortEnd, 0.3f};
    case Cue::StageDone: return {Rec::StageDone, 0.3f};
    case Cue::Obstacle: return {Rec::Obstacle, 0.45f};
    default: return {Rec::Count, 0};
  }
}

}  // namespace

const char* recName(Rec r) {
  static const char* const beds[kBedCount] = {"bed_alpine", "bed_autumn", "bed_canyon", "bed_winter", "bed_coast",
                                              "bed_tuscany", "bed_moor", "bed_dunes", "bed_volcano", "bed_rainforest",
                                              "bed_savanna", "bed_fjord", "bed_provence", "bed_sakura", "bed_neon"};
  int i = int(r);
  if (i >= 0 && i < kBedCount) return beds[i];
  switch (r) {
    case Rec::CrowdChatter: return "crowd_chatter";
    case Rec::CrowdCheer: return "crowd_cheer";
    case Rec::Cheer: return "cheer";
    case Rec::Gull1: return "gull_1";
    case Rec::Gull2: return "gull_2";
    case Rec::Gull3: return "gull_3";
    case Rec::UiMove: return "ui_move";
    case Rec::UiToggle: return "ui_toggle";
    case Rec::UiSelect: return "ui_select";
    case Rec::UiBack: return "ui_back";
    case Rec::EffortStart: return "effort_start";
    case Rec::EffortEnd: return "effort_end";
    case Rec::StageDone: return "stage_done";
    case Rec::Obstacle: return "obstacle";
    default: return "";
  }
}

struct Engine::State {
  Rng rng;
  std::vector<Voice> voices = std::vector<Voice>(256);
  Scene sc;   // as last set
  Mix mix;
  int biome = 0;
  Bed bed = kBeds[0];
  std::vector<float> nextCall = std::vector<float>(8, 1);
  float clock = 0;

  // Bus and master levels, smoothed so nothing clicks.
  float gAmb = 0, gBike = 0, gGame = 0, gMaster = 0;
  bool first = true;

  // Beds.
  Svf windL, windR, howl, streamA, streamB, cicA, cicB, waveL, waveR;
  OnePole leavesHp, rustle, streamAmA, streamAmB, waveHissL, waveHissR, cricketGate[2];
  float gust = 0.5f, gustTarget = 0.5f, gustNext = 2;
  float wavePh[2] = {0.2f, 0.7f}, wavePer[2] = {9, 11};
  float cicPh[2] = {0, 0}, cicSwell[2] = {0, 0}, cicOn[2] = {1, 0}, cicNext[2] = {4, 7}, cicHz[2] = {140, 165};
  float crickT[2] = {0, 0.21f};

  // Bike.
  Gears gears;
  Svf air[2], whoosh, hiss, rumble, crunch, thud, click1, click2, chain, knobLp;
  float speed = 0, cadence = 0, power = 0, bikeOn = 0, freewheel = 0, knobPh = 0, linkPh = 0, hubPh = 0;

  // Crowd.
  Svf babble[4], clapF;
  float babbleEnv[4]{}, babbleTarget[4]{}, babbleNext[4]{};
  float clapEnv = 0, crowd = 0, boost = 0;
  float whistleNext = 1, shoutNext = 1, rattleNext = 1;

  // Recordings, and what plays them.
  std::array<std::shared_ptr<const Recording>, size_t(Rec::Count)> recs;
  Player beds[2];          // [0] the biome's bed, [1] the last one fading out
  float synthBed = 1;      // 1 the bed made in code, 0 a recording instead
  Player chatter, cheering;
  std::array<Player, 12> shots;
  bool has(Rec r) const { return recs[size_t(r)] != nullptr; }
  void play(Rec r, Bus b, float gain, float pan = 0, float rate = 1) {
    if (!has(r)) return;
    for (auto& p : shots)
      if (!p.rec) {
        p.start(recs[size_t(r)], false, 0, b, pan);
        p.rate = rate;
        p.gain = p.target = gain;
        return;
      }
  }

  // Echo for canyon walls and the high mountains.
  std::vector<float> echoBuf[2] = {std::vector<float>(8192), std::vector<float>(8192)};
  int echoPos = 0;

  explicit State(uint32_t seed) : rng(seed) {
    for (int i = 0; i < 4; i++) babble[i].set(std::array<float, 4>{430, 800, 1250, 1900}[size_t(i)], 2.5f);
    clapF.set(1300, 0.9f);
    hiss.set(3000, 0.8f);
    whoosh.set(800, 0.5f);
    rumble.set(170, 0.7f);
    crunch.set(2400, 1.2f);
    thud.set(320, 0.8f);
    click1.set(3300, 9);
    click2.set(5600, 7);
    chain.set(2000, 2);
    knobLp.set(700, 0.7f);
    leavesHp.set(1600);
    rustle.set(18);
    streamA.set(1500, 1);
    streamB.set(3400, 2);
    streamAmA.set(9);
    streamAmB.set(14);
    cicA.set(5200, 5);
    cicB.set(5650, 5);
    waveHissL.set(2500);
    waveHissR.set(2500);
    for (auto& g : cricketGate) g.set(300);
    howl.set(600, 15);
  }

  void add(const Note& n) {
    for (auto& v : voices)
      if (!v.on) {
        v.start(n);
        return;
      }
  }

  // A distant caller: quieter and duller with distance 0..1.
  Note far(Note n, float d) {
    n.gain *= 1 - 0.65f * d;
    float cut = 9000 - 6500 * d;
    n.tone = n.tone > 0 ? std::min(n.tone, cut) : cut;
    return n;
  }

  void birdSong(float lo, float hi, int nmin, int nmax, float dmin, float dmax, float gmin, float gmax,
                float glideMax, float gain, bool trills = false) {
    float pan = rng.r(-0.8f, 0.8f), d = rng.r(0.1f, 0.7f), t = 0;
    int count = rng.ri(nmin, nmax);
    for (int i = 0; i < count; i++) {
      Note n;
      n.delay = t;
      n.freq = rng.r(lo, hi);
      n.hold = rng.r(dmin, dmax);
      n.attack = 0.006f;
      n.release = 0.015f;
      n.glide = rng.r(-glideMax, glideMax);
      if (trills && rng.uni() < 0.3f) n.vibHz = rng.r(25, 45), n.vib = 0.04f;
      n.gain = gain * rng.r(0.7f, 1.0f);
      n.pan = pan;
      add(far(n, d));
      t += n.hold + n.attack + rng.r(gmin, gmax);
    }
  }

  void call(Call c) {
    Rng& r = rng;
    if (c == Call::Gull && has(Rec::Gull1)) {
      Rec g = Rec(int(Rec::Gull1) + r.ri(0, 2));
      play(has(g) ? g : Rec::Gull1, Amb, kGullLevel * r.r(0.4f, 1.0f), r.r(-0.8f, 0.8f), r.r(0.92f, 1.08f));
      return;
    }
    if (synthBed < 0.5f && !standsOut(c)) return;
    switch (c) {
      case Call::Songbird: birdSong(2600, 4300, 4, 9, 0.04f, 0.11f, 0.03f, 0.12f, 5, 0.06f); break;
      case Call::Robin: birdSong(2000, 6000, 6, 12, 0.03f, 0.09f, 0.01f, 0.06f, 9, 0.05f, true); break;
      case Call::Skylark: birdSong(2800, 5500, 40, 70, 0.03f, 0.07f, 0.01f, 0.04f, 10, 0.03f, true); break;
      case Call::Swallow: birdSong(3500, 6500, 6, 12, 0.02f, 0.05f, 0.02f, 0.06f, 14, 0.045f); break;
      case Call::Crow:
      case Call::Raven: {
        bool raven = c == Call::Raven;
        float pan = r.r(-0.8f, 0.8f), d = r.r(0.2f, 0.7f), f = raven ? r.r(260, 340) : r.r(480, 620), t = 0;
        for (int i = r.ri(raven ? 1 : 2, raven ? 3 : 4); i > 0; i--) {
          Note n;
          n.shape = Shape::Saw;
          n.delay = t;
          n.freq = f * r.r(0.95f, 1.05f);
          n.attack = 0.02f, n.hold = raven ? 0.17f : 0.22f, n.release = 0.08f;
          n.glide = raven ? 0.4f : -0.6f, n.glideFor = 0.06f, n.glide2 = raven ? -1 : -0.6f;
          n.amHz = raven ? 45 : 35, n.am = 0.5f;
          n.tone = raven ? 1000 : 1500;
          n.gain = raven ? 0.11f : 0.08f;
          n.pan = pan;
          n.echo = true;
          add(far(n, d));
          t += raven ? r.r(0.5f, 0.8f) : r.r(0.3f, 0.45f);
        }
        break;
      }
      case Call::Woodpecker: {
        float pan = r.r(-0.9f, 0.9f), d = r.r(0.3f, 0.8f), f = r.r(900, 1400), rate = r.r(15, 20);
        int hits = r.ri(12, 22);
        for (int i = 0; i < hits; i++) {
          Note n;
          n.shape = Shape::Noise;
          n.freq = f, n.q = 6;
          n.delay = float(i) / rate;
          n.attack = 0.0005f, n.hold = 0.03f, n.release = 0.005f, n.decay = 250;
          n.gain = 0.35f * (1 - 0.5f * float(i) / float(hits));
          n.pan = pan;
          add(far(n, d));
        }
        break;
      }
      case Call::Cowbells: {
        // A cow or two grazing: a clank as each moves its head.
        for (int cow = r.ri(1, 2); cow > 0; cow--) {
          float pan = r.r(-0.9f, 0.9f), d = r.r(0.35f, 0.9f), f = 380 + 70 * float(r.ri(0, 5)), t = r.r(0, 0.6f);
          for (int i = r.ri(1, 4); i > 0; i--) {
            Note n;
            n.shape = Shape::Bell;
            n.partials = kCowbell, n.nPartials = 4;
            n.freq = f;
            n.delay = t;
            n.attack = 0.002f, n.hold = 1.2f, n.release = 0.1f, n.decay = r.r(5, 8);
            n.gain = 0.09f * r.r(0.5f, 1.0f);
            n.pan = pan;
            n.echo = true;
            add(far(n, d));
            t += r.r(0.25f, 0.7f);
          }
        }
        break;
      }
      case Call::Chough: {
        float pan = r.r(-0.8f, 0.8f), d = r.r(0.2f, 0.6f), t = 0;
        for (int i = r.ri(1, 2); i > 0; i--) {
          Note n;
          n.shape = Shape::Tri;
          n.delay = t;
          n.freq = r.r(1800, 2200);
          n.attack = 0.01f, n.hold = 0.18f, n.release = 0.05f;
          n.glide = 2, n.glideFor = 0.06f, n.glide2 = -3;
          n.gain = 0.05f, n.pan = pan, n.echo = true;
          add(far(n, d));
          t += r.r(0.35f, 0.6f);
        }
        break;
      }
      case Call::Hawk: {
        Note n;
        n.shape = Shape::Saw;
        n.freq = r.r(2600, 3000);
        n.attack = 0.05f, n.hold = 1.0f, n.release = 0.35f;
        n.glide = -0.55f;
        n.vibHz = 9, n.vib = 0.02f;
        n.tone = 3500;
        n.gain = 0.06f, n.pan = r.r(-0.7f, 0.7f), n.echo = true;
        add(far(n, r.r(0.2f, 0.6f)));
        break;
      }
      case Call::Gull: {
        float pan = r.r(-0.9f, 0.9f), d = r.r(0.1f, 0.6f), t = 0;
        int count = r.ri(3, 6);
        for (int i = 0; i < count; i++) {
          Note n;
          n.shape = Shape::Saw;
          n.delay = t;
          n.freq = r.r(900, 1100);
          n.attack = 0.01f, n.hold = i == 0 ? 0.38f : 0.2f, n.release = 0.06f;
          n.glide = 4, n.glideFor = 0.05f, n.glide2 = i == 0 ? -1.6f : -2.5f;
          n.amHz = 60, n.am = 0.3f;
          n.tone = 2600;
          n.gain = 0.07f, n.pan = pan;
          add(far(n, d));
          t += n.hold + r.r(0.1f, 0.22f);
        }
        break;
      }
      case Call::Parrot: {
        // A pair of macaws going over: harsh squawks, falling.
        float pan = r.r(-0.9f, 0.9f), d = r.r(0.15f, 0.6f), t = 0;
        for (int i = r.ri(2, 5); i > 0; i--) {
          Note n;
          n.shape = Shape::Saw;
          n.delay = t;
          n.freq = r.r(1500, 1900);
          n.attack = 0.01f, n.hold = r.r(0.12f, 0.26f), n.release = 0.05f;
          n.glide = 2.5f, n.glideFor = 0.03f, n.glide2 = -1.8f;
          n.amHz = r.r(70, 95), n.am = 0.7f;
          n.tone = 3400;
          n.gain = 0.055f, n.pan = pan;
          add(far(n, d));
          t += n.hold + r.r(0.08f, 0.3f);
          pan = std::clamp(pan + r.r(-0.15f, 0.15f), -1.0f, 1.0f);
        }
        break;
      }
      case Call::Monkey: {
        // Howlers a long way off: low whoops rising, one answering another.
        float pan = r.r(-0.8f, 0.8f), d = r.r(0.5f, 0.9f), t = 0;
        for (int i = r.ri(3, 7); i > 0; i--) {
          Note n;
          n.shape = Shape::Tri;
          n.delay = t;
          n.freq = r.r(300, 380);
          n.attack = 0.06f, n.hold = r.r(0.22f, 0.4f), n.release = 0.12f;
          n.glide = 2.2f, n.glideFor = 0.14f, n.glide2 = -0.5f;
          n.amHz = 28, n.am = 0.35f;
          n.tone = 1100;
          n.gain = 0.07f, n.pan = pan;
          n.echo = true;
          add(far(n, d));
          t += n.hold + r.r(0.12f, 0.3f);
        }
        break;
      }
      case Call::Dove: {
        // A dove in an acacia: a soft three-note coo, over and over.
        float pan = r.r(-0.8f, 0.8f), d = r.r(0.1f, 0.5f), f = r.r(430, 520), t = 0;
        for (int rep = r.ri(2, 4); rep > 0; rep--) {
          const float len[3] = {0.16f, 0.34f, 0.2f}, pitch[3] = {1.0f, 1.12f, 0.94f};
          for (int k = 0; k < 3; k++) {
            Note n;
            n.delay = t;
            n.freq = f * pitch[k];
            n.attack = 0.04f, n.hold = len[k], n.release = 0.08f;
            n.vibHz = 22, n.vib = 0.012f;
            n.tone = 1400;
            n.gain = 0.05f, n.pan = pan;
            add(far(n, d));
            t += len[k] + 0.14f;
          }
          t += r.r(0.25f, 0.5f);
        }
        break;
      }
      case Call::Warbler: {
        // A bush warbler: one long whistle swelling, then three quick notes tumbling off the end.
        float pan = r.r(-0.8f, 0.8f), d = r.r(0.15f, 0.55f), f = r.r(1700, 2100);
        Note w;
        w.freq = f;
        w.attack = 0.5f, w.hold = r.r(0.35f, 0.6f), w.release = 0.03f;
        w.tone = 5000;
        w.gain = 0.05f, w.pan = pan;
        add(far(w, d));
        float t = w.attack + w.hold + 0.04f;
        const float pitch[3] = {1.9f, 1.5f, 1.75f}, len[3] = {0.06f, 0.07f, 0.12f};
        for (int k = 0; k < 3; k++) {
          Note n;
          n.delay = t;
          n.freq = f * pitch[k];
          n.attack = 0.01f, n.hold = len[k], n.release = 0.04f;
          n.glide = k == 2 ? -0.25f : 0.2f, n.glideFor = len[k];
          n.tone = 6000;
          n.gain = 0.055f, n.pan = pan;
          add(far(n, d));
          t += len[k] + 0.035f;
        }
        break;
      }
      case Call::TempleBell: {
        // The great bronze bell of a temple, struck once with a log: deep, and a long time dying.
        Note n;
        n.shape = Shape::Bell;
        n.partials = kChurch, n.nPartials = 6;
        n.freq = r.r(104, 124);
        n.attack = 0.01f, n.hold = 9, n.release = 1.5f, n.decay = 3.2f;
        n.gain = 0.12f, n.pan = r.r(-0.5f, 0.5f), n.echo = true;
        add(far(n, 0.75f));
        break;
      }
      case Call::CarHorn: {
        // A car horn a few streets away: one or two short notes.
        float pan = r.r(-0.9f, 0.9f), d = r.r(0.5f, 0.9f), f = r.r(380, 460), t = 0;
        for (int i = r.ri(1, 2); i > 0; i--) {
          for (float ratio : {1.0f, 1.26f}) {
            Note n;
            n.shape = Shape::Saw;
            n.delay = t;
            n.freq = f * ratio;
            n.attack = 0.01f, n.hold = r.r(0.12f, 0.4f), n.release = 0.05f;
            n.tone = 1800;
            n.gain = 0.035f, n.pan = pan, n.echo = true;
            add(far(n, d));
          }
          t += r.r(0.35f, 0.6f);
        }
        break;
      }
      case Call::Siren: {
        // A siren crossing the city, far off: two notes turn about, fading.
        float pan = r.r(-0.9f, 0.9f), t = 0, g = 0.04f;
        float dp = pan > 0 ? -0.15f : 0.15f;
        for (int i = r.ri(6, 10); i > 0; i--) {
          Note n;
          n.delay = t;
          n.freq = i % 2 ? 660.0f : 880.0f;
          n.attack = 0.03f, n.hold = 0.5f, n.release = 0.04f;
          n.tone = 2400;
          n.gain = g, n.pan = pan, n.echo = true;
          add(far(n, 0.9f));
          t += 0.56f, pan += dp, g *= 0.9f;
        }
        break;
      }
      case Call::Lion: {
        // A lion, a very long way off: a few low grunts dying away.
        float pan = r.r(-0.9f, 0.9f), t = 0, g = 0.06f;
        for (int i = r.ri(3, 6); i > 0; i--) {
          Note n;
          n.shape = Shape::Saw;
          n.delay = t;
          n.freq = r.r(70, 86);
          n.attack = 0.12f, n.hold = r.r(0.35f, 0.6f), n.release = 0.3f;
          n.glide = -0.35f;
          n.amHz = 24, n.am = 0.5f;
          n.tone = 260;
          n.gain = g, n.pan = pan;
          n.echo = true;
          add(far(n, 0.95f));
          t += n.hold + r.r(0.5f, 0.9f);
          g *= 0.8f;
        }
        break;
      }
      case Call::ChurchBell: {
        float f = r.r(280, 360), t = 0;
        for (int i = r.ri(3, 6); i > 0; i--) {
          Note n;
          n.shape = Shape::Bell;
          n.partials = kChurch, n.nPartials = 6;
          n.freq = f, n.delay = t;
          n.attack = 0.003f, n.hold = 4, n.release = 0.5f, n.decay = 1.1f;
          n.gain = 0.09f, n.pan = 0.5f, n.echo = true;
          add(far(n, 0.7f));
          t += 1.6f;
        }
        break;
      }
      case Call::Curlew: {
        float pan = r.r(-0.8f, 0.8f), d = r.r(0.3f, 0.7f), t = 0;
        for (int i = 0; i < 2; i++) {  // "cur-lee"
          Note n;
          n.freq = r.r(1700, 1900);
          n.delay = t;
          n.attack = 0.03f, n.hold = 0.32f, n.release = 0.06f, n.glide = 1.4f;
          n.gain = 0.06f, n.pan = pan;
          add(far(n, d));
          t += 0.55f;
        }
        int trill = r.ri(8, 14);  // then the bubbling, rising and quickening
        for (int i = 0; i < trill; i++) {
          float a = float(i) / float(trill);
          Note n;
          n.freq = 2000 + 1000 * a;
          n.delay = t;
          n.attack = 0.01f, n.hold = 0.12f - 0.06f * a, n.release = 0.02f, n.glide = 1.5f;
          n.vibHz = 25, n.vib = 0.04f;
          n.gain = 0.055f, n.pan = pan;
          add(far(n, d));
          t += n.hold + 0.04f;
        }
        break;
      }
      case Call::Grouse: {
        // Kok kok kok-kok-kok... go-back, go-back.
        float pan = r.r(-0.8f, 0.8f), d = r.r(0.2f, 0.6f), f = r.r(500, 650), t = 0, gap = 0.25f;
        auto kok = [&](float hold, float glide) {
          Note n;
          n.shape = Shape::Saw;
          n.freq = f, n.delay = t;
          n.attack = 0.008f, n.hold = hold, n.release = 0.04f, n.glide = glide;
          n.amHz = 30, n.am = 0.6f, n.tone = 1500;
          n.gain = 0.07f, n.pan = pan;
          add(far(n, d));
        };
        for (int i = r.ri(6, 10); i > 0; i--) kok(0.05f, 0), t += gap, gap = std::max(0.07f, gap * 0.82f);
        t += 0.2f;
        for (int i = r.ri(1, 3); i > 0; i--) {
          kok(0.1f, 0);
          t += 0.16f;
          kok(0.24f, -0.8f);
          t += 0.45f;
        }
        break;
      }
      case Call::Sheep: {
        Note n;
        n.shape = Shape::Saw;
        n.freq = r.r(260, 380);
        n.attack = 0.05f, n.hold = r.r(0.45f, 0.8f), n.release = 0.15f, n.glide = -0.2f;
        n.vibHz = 7, n.vib = 0.05f, n.amHz = 7, n.am = 0.4f;
        n.tone = 1600;
        n.gain = 0.08f, n.pan = r.r(-0.9f, 0.9f);
        add(far(n, r.r(0.3f, 0.8f)));
        break;
      }
      case Call::BoatHorn: {
        for (float f : {112.0f, 168.0f}) {
          Note n;
          n.shape = Shape::Saw;
          n.freq = f;
          n.attack = 0.15f, n.hold = 2.2f, n.release = 0.6f;
          n.tone = 500;
          n.gain = 0.06f, n.pan = -0.6f, n.echo = true;
          add(far(n, 0.6f));
        }
        break;
      }
    }
  }

  Note blip(float f, float delay, float hold, float gain, Shape s = Shape::Sine) {
    Note n;
    n.bus = Game;
    n.shape = s;
    n.freq = f, n.delay = delay;
    n.attack = 0.003f, n.hold = hold, n.release = 0.04f;
    n.gain = gain;
    return n;
  }

  void cue(Cue c) {
    CueRec cr = cueRec(c);
    if (cr.rec != Rec::Count && has(cr.rec)) {
      play(cr.rec, c == Cue::Obstacle ? BikeBus : Game, cr.gain);
      return;
    }
    if (c == Cue::Summit) play(Rec::Cheer, Game, kRoarLevel);
    switch (c) {
      case Cue::UiMove: {
        Note n = blip(1320, 0, 0.01f, 0.10f);
        n.decay = 60;
        add(n);
        break;
      }
      case Cue::UiToggle: {
        Note n = blip(1760, 0, 0.01f, 0.09f);
        n.decay = 80;
        add(n);
        break;
      }
      case Cue::UiSelect:
        add(blip(880, 0, 0.05f, 0.12f, Shape::Tri));
        add(blip(1320, 0.06f, 0.09f, 0.12f, Shape::Tri));
        break;
      case Cue::UiBack:
        add(blip(990, 0, 0.05f, 0.11f, Shape::Tri));
        add(blip(660, 0.06f, 0.08f, 0.11f, Shape::Tri));
        break;
      // Race-timer beeps: three low, then a high one.
      case Cue::Countdown:
        add(blip(880, 0, 0.12f, 0.2f));
        add(blip(1760, 0, 0.12f, 0.04f));
        break;
      case Cue::EffortStart:
        add(blip(1760, 0, 0.45f, 0.22f));
        add(blip(880, 0, 0.45f, 0.08f, Shape::Tri));
        break;
      case Cue::EndCountdown: add(blip(660, 0, 0.1f, 0.17f)); break;
      case Cue::EffortEnd:
        for (int i = 0; i < 3; i++) {
          Note n = blip(std::array<float, 3>{1320, 990, 660}[size_t(i)], 0.12f * float(i), 0.25f, 0.15f, Shape::Tri);
          n.decay = 4;
          add(n);
        }
        break;
      case Cue::EffortChange:
        add(blip(1320, 0, 0.05f, 0.15f));
        add(blip(1320, 0.11f, 0.05f, 0.15f));
        break;
      case Cue::Harder: {
        Note n = blip(880, 0, 0.12f, 0.12f, Shape::Tri);
        n.glide = 4;
        add(n);
        break;
      }
      case Cue::Obstacle: {
        // Front wheel, then the back: two dull knocks and a rattle.
        for (int i = 0; i < 2; i++) {
          Note n = blip(i == 0 ? 105.0f : 88.0f, 0.16f * float(i), 0.03f, 0.3f, Shape::Sine);
          n.bus = BikeBus;
          n.glide = -7, n.release = 0.09f;
          add(n);
          Note r = blip(i == 0 ? 900.0f : 700.0f, 0.16f * float(i), 0.02f, 0.11f, Shape::Noise);
          r.bus = BikeBus;
          r.q = 1.2f, r.release = 0.07f;
          add(r);
        }
        break;
      }
      case Cue::Easier: {
        Note n = blip(1320, 0, 0.12f, 0.12f, Shape::Tri);
        n.glide = -4;
        add(n);
        break;
      }
      case Cue::Summit: {
        // A little brass fanfare, and the fans go up.
        const float run[] = {392, 523, 659, 784};
        for (int i = 0; i < 4; i++) {
          Note n = blip(run[i], 0.15f * float(i), 0.1f, 0.075f, Shape::Saw);
          n.attack = 0.02f, n.tone = 2400, n.toneEnv = 0.75f;
          add(n);
        }
        for (float f : {523.0f, 659.0f, 784.0f, 1046.0f}) {
          Note n = blip(f, 0.62f, 0.9f, 0.06f, Shape::Saw);
          n.attack = 0.03f, n.release = 0.6f, n.tone = 2600, n.toneEnv = 0.7f, n.vibHz = 5, n.vib = 0.006f;
          add(n);
        }
        boost = 1;
        break;
      }
      case Cue::StageDone:
        for (int i = 0; i < 2; i++) {
          Note n = blip(i == 0 ? 1319 : 988, 0.18f * float(i), 1.5f, 0.09f, Shape::Bell);
          n.partials = kChime, n.nPartials = 4, n.decay = 3;
          add(n);
        }
        break;
      case Cue::RideEnd: {
        const float run[] = {523, 659, 784, 1046};
        for (int i = 0; i < 4; i++) {
          Note n = blip(run[i], 0.13f * float(i), i == 3 ? 0.8f : 0.12f, 0.12f, Shape::Tri);
          n.decay = i == 3 ? 2 : 0;
          n.release = i == 3 ? 0.4f : 0.05f;
          add(n);
        }
        break;
      }
    }
  }

  void shift(int dir) {
    Note tick;
    tick.bus = BikeBus;
    tick.shape = Shape::Noise;
    tick.freq = dir == 2 ? 3000 : 4200, tick.q = 3;
    tick.attack = 0.0005f, tick.hold = 0.03f, tick.release = 0.01f, tick.decay = 150;
    tick.gain = 0.25f;
    add(tick);
    Note clunk = tick;
    clunk.delay = dir == 2 ? 0.08f : 0.035f;
    clunk.freq = dir == 2 ? 700 : 1100, clunk.q = 4, clunk.decay = 60;
    clunk.gain = dir == 2 ? 0.3f : 0.2f;
    add(clunk);
    Note ping;
    ping.bus = BikeBus;
    ping.delay = clunk.delay;
    ping.freq = dir > 0 ? 1500 : 1300;
    ping.attack = 0.001f, ping.hold = 0.2f, ping.release = 0.02f, ping.decay = 40;
    ping.gain = 0.04f;
    add(ping);
  }

  void crowdCall(int kind) {
    Rng& r = rng;
    Note n;
    n.bus = Game;
    n.pan = r.r(-0.9f, 0.9f);
    if (kind == 0) {  // a whistle, sometimes a wolf whistle
      n.freq = r.r(1900, 2800);
      n.attack = 0.02f, n.hold = r.r(0.2f, 0.45f), n.release = 0.05f;
      n.glide = r.uni() < 0.4f ? 2.5f : r.r(-0.5f, 0.5f), n.glideFor = 0.15f, n.glide2 = -1.5f;
      n.gain = 0.045f;
      add(n);
    } else if (kind == 1) {  // a shout: "allez!", "go on!"
      n.shape = Shape::Saw;
      n.freq = r.r(170, 330);
      n.attack = 0.04f, n.hold = r.r(0.25f, 0.55f), n.release = 0.12f;
      n.glide = r.r(-0.6f, 0.8f), n.vibHz = 6, n.vib = 0.03f;
      n.tone = r.r(900, 1500), n.toneEnv = 0.5f;
      n.gain = 0.07f;
      add(n);
    } else {  // a cowbell, shaken
      float f = r.r(650, 950), t = 0;
      for (int i = r.ri(6, 10); i > 0; i--) {
        Note b = n;
        b.shape = Shape::Bell;
        b.partials = kCowbell, b.nPartials = 4;
        b.freq = f * r.r(0.98f, 1.02f), b.delay = t;
        b.attack = 0.001f, b.hold = 0.3f, b.release = 0.05f, b.decay = 12;
        b.gain = 0.05f * r.r(0.6f, 1.0f);
        add(b);
        t += r.r(0.09f, 0.14f);
      }
    }
  }
};

// ---------------------------------------------------------------------------

const std::vector<int>& Gears::cogs() const {
  static const std::vector<int> road = {11, 12, 13, 14, 15, 17, 19, 21, 23, 25, 28};
  static const std::vector<int> mtbCogs = {10, 12, 14, 16, 18, 21, 24, 28, 33, 39, 45, 51};
  return mtb ? mtbCogs : road;
}

int Gears::update(float speed, float cadence, float dt) {
  since += dt;
  if (cadence < 30 || speed < 1 || since < 0.5f) return 0;
  const auto& c = cogs();
  int n = int(c.size());
  cog = std::clamp(cog, 0, n - 1);
  float ratio = (speed / (2 * 3.14159265f * 0.34f)) / (cadence / 60);  // wheel turns per crank turn
  if (!mtb) {
    // A compact chainset: the little ring for the climbs.
    if (bigRing && ratio < 1.9f) return bigRing = false, since = 0, 2;
    if (!bigRing && ratio > 2.7f) return bigRing = true, since = 0, 2;
  }
  float ideal = float(ring()) / ratio;  // cog teeth
  auto mid = [&](int a, int b) { return 0.5f * float(c[size_t(a)] + c[size_t(b)]); };
  auto margin = [&](int a, int b) { return 0.25f * float(std::abs(c[size_t(a)] - c[size_t(b)])); };
  if (cog > 0 && ideal < mid(cog, cog - 1) - margin(cog, cog - 1)) return cog--, since = 0, 1;
  if (cog < n - 1 && ideal > mid(cog, cog + 1) + margin(cog, cog + 1)) return cog++, since = 0, -1;
  return 0;
}

void CueTracker::update(const std::vector<bool>& efforts, const std::vector<float>& targets,
                        const std::vector<float>& ends, float s, float speed, std::vector<Cue>& out) {
  int n = int(efforts.size());
  if (n == 0) return;
  int i = 0;
  while (i < n - 1 && s >= ends[size_t(i)]) i++;
  bool eff = efforts[size_t(i)];
  if (i != seg) {
    if (eff && !inEffort) out.push_back(Cue::EffortStart);
    else if (!eff && inEffort) out.push_back(Cue::EffortEnd);
    else if (eff && seg >= 0 && targets[size_t(i)] != lastTarget && targets[size_t(i)] != 0 && lastTarget != 0)
      out.push_back(Cue::EffortChange);
    seg = i;
    inEffort = eff;
    lastTarget = targets[size_t(i)];
    lastCount = 0;
  }
  // Three, two, one before the next change between effort and rest.
  int j = i + 1;
  while (j < n && efforts[size_t(j)] == eff) j++;
  if (j >= n) return;
  float t = (ends[size_t(j - 1)] - s) / std::max(speed, 0.5f);
  int count = int(std::ceil(t));
  if (count >= 1 && count <= 3 && count < (lastCount == 0 ? 4 : lastCount)) {
    out.push_back(eff ? Cue::EndCountdown : Cue::Countdown);
    lastCount = count;
  }
}

// ---------------------------------------------------------------------------

Engine::Engine(uint32_t seed) : st_(new State(seed)) {}
Engine::~Engine() { delete st_; }

void Engine::setScene(const Scene& s) {
  std::lock_guard<std::mutex> l(m_);
  scene_ = s;
}
void Engine::setMix(const Mix& m) {
  std::lock_guard<std::mutex> l(m_);
  mix_ = m;
}
void Engine::cue(Cue c) {
  std::lock_guard<std::mutex> l(m_);
  if (pending_.size() < 64) pending_.push_back(c);
}
void Engine::setRecording(Rec r, std::shared_ptr<const Recording> rec) {
  if (int(r) < 0 || r >= Rec::Count) return;
  std::lock_guard<std::mutex> l(m_);
  recs_.emplace_back(r, std::move(rec));
}
int Engine::voicesActive() const {
  int n = 0;
  for (auto& v : st_->voices) n += v.on;
  return n;
}

void Engine::render(float* lr, int frames) {
  State& S = *st_;
  std::vector<Cue> cues;
  {
    std::lock_guard<std::mutex> l(m_);
    S.sc = scene_;
    S.mix = mix_;
    cues.swap(pending_);
    for (auto& [r, rec] : recs_) S.recs[size_t(r)] = std::move(rec);
    recs_.clear();
  }
  for (Cue c : cues) S.cue(c);
  Rng& rng = S.rng;
  const Scene& sc = S.sc;

  for (int done = 0; done < frames; done += kBlock) {
    int nf = std::min(kBlock, frames - done);
    S.clock += kBlockDt;

    // --- Control, once a block --------------------------------------------
    int b = std::clamp(sc.biome, 0, kBiomes - 1);
    if (b != S.biome) {
      S.biome = b;
      for (auto& t : S.nextCall) t = rng.r(0.5f, 4.0f);
    }
    const Bed& want = kBeds[b];
    float* bf = &S.bed.wind;
    const float* wf = &want.wind;
    for (int i = 0; i < int(sizeof(Bed) / sizeof(float)); i++) approach(bf[i], wf[i], 3.0f);  // a stage change crossfades

    // A recorded bed, if there is one, crossfades in over the last and the
    // one made in code fades out.
    const auto& rec = S.recs[size_t(bedRec(b))];
    if (rec && S.beds[0].rec != rec) {
      S.beds[1] = S.beds[0];
      S.beds[1].target = 0;
      S.beds[0] = Player{};
      S.beds[0].start(rec, true, double(rng.uni()) * rec->frames(), Amb);
    }
    if (S.beds[0].rec) S.beds[0].target = S.beds[0].rec == rec ? kBedLevel : 0.0f;
    for (auto& p : S.beds) p.glide = 1.5f;
    approach(S.synthBed, rec ? 0.0f : 1.0f, 1.5f);
    Bed bed = S.bed;
    for (float* level : {&bed.wind, &bed.howl, &bed.stream, &bed.waves, &bed.cicadas, &bed.crickets, &bed.leaves})
      *level *= S.synthBed;

    const auto& callers = kCallers[size_t(b)];
    bool hearAmbient = !S.mix.muted && S.mix.ambient > 0 && S.mix.master > 0;  // no point making what can't be heard
    for (size_t i = 0; hearAmbient && i < callers.size(); i++)
      if ((S.nextCall[i] -= kBlockDt) <= 0) {
        S.call(callers[i].call);
        S.nextCall[i] = callers[i].every * rng.r(0.4f, 1.6f);
      }

    // Gusts.
    if ((S.gustNext -= kBlockDt) <= 0) S.gustTarget = rng.uni(), S.gustNext = rng.r(1.5f, 5);
    approach(S.gust, S.gustTarget, 1.2f);
    float gust = 1 - bed.gusty + bed.gusty * S.gust;
    S.windL.set(bed.windHz * (0.6f + 0.8f * gust), 0.7f);
    S.windR.set(bed.windHz * (0.6f + 0.8f * gust) * 1.07f, 0.7f);
    S.howl.set(bed.howlHz * (0.85f + 0.3f * S.gust), 15);
    float windG = bed.wind * (0.35f + 0.65f * gust) * 0.25f;
    float howlG = bed.howl * S.gust * S.gust * 0.5f;
    float leavesG = bed.leaves * gust * gust * 0.6f;

    // Waves: each builds, breaks, and washes back.
    float waveEnv[2];
    for (int w = 0; w < 2; w++) {
      S.wavePh[w] += kBlockDt / S.wavePer[w];
      if (S.wavePh[w] >= 1) S.wavePh[w] -= 1, S.wavePer[w] = rng.r(7, 12);
      float p = S.wavePh[w];
      waveEnv[w] = p < 0.35f ? (p / 0.35f) * (p / 0.35f) : std::exp(-(p - 0.35f) * 5);
    }
    S.waveL.set(250 + 2200 * waveEnv[0], 0.7f);
    S.waveR.set(250 + 2200 * waveEnv[1], 0.7f);

    // Cicadas sing in bursts.
    for (int c = 0; c < 2; c++) {
      if ((S.cicNext[c] -= kBlockDt) <= 0) S.cicOn[c] = 1 - S.cicOn[c], S.cicNext[c] = S.cicOn[c] > 0 ? rng.r(4, 10) : rng.r(2, 6);
      approach(S.cicSwell[c], S.cicOn[c], 0.8f);
    }

    // The bike.
    bool riding = sc.riding && !sc.paused;
    approach(S.bikeOn, riding ? 1.0f : 0.0f, 0.3f);
    approach(S.speed, riding ? sc.speed : 0.0f, 0.15f);
    approach(S.cadence, riding ? sc.cadence : 0.0f, 0.15f);
    approach(S.power, riding ? sc.power : 0.0f, 0.15f);
    bool coasting = sc.power < 5 || sc.cadence < 10;
    approach(S.freewheel, coasting && S.speed > 0.7f ? 1.0f : 0.0f, 0.12f);
    S.gears.mtb = sc.mtb;
    if (S.bikeOn > 0.5f && !coasting)
      if (int d = S.gears.update(S.speed, S.cadence, kBlockDt)) S.shift(d), shifts_++;
    float v = S.speed;
    for (auto& a : S.air) a.set(120 + 45 * v, 0.6f);
    float airG = 0.55f * std::min(1.0f, (v / 16) * (v / 16)) * S.bikeOn;
    float tyreG = std::min(1.5f, v / 10) * S.bikeOn;
    float hubRate = v / (2 * kPi * 0.34f) * (sc.mtb ? 54 : 24);  // clicks a second
    float clickG = S.freewheel * (0.4f + 0.6f * std::min(1.0f, v / 8)) * S.bikeOn * (sc.mtb ? 0.6f : 0.9f);
    float chainG = coasting ? 0.0f : 0.12f * std::min(1.2f, S.cadence / 90) * (0.5f + std::min(S.power, 600.0f) / 600) * S.bikeOn;
    float linkRate = S.cadence / 60 * float(S.gears.ring());
    float knobRate = v / 0.04f;
    float grainP = sc.mtb ? 70 * v * kDt : 0;

    // The crowd.
    approach(S.crowd, sc.riding ? sc.crowd : 0.0f, 1.0f);
    S.boost *= std::exp(-kBlockDt / 4);
    float cheer = std::clamp(S.crowd * 1.2f + S.boost - 0.3f, 0.0f, 1.5f);
    float babbleG = std::min(1.0f, S.crowd + S.boost * 0.6f) * 0.45f;
    if (babbleG > 1e-3f)
      for (int i = 0; i < 4; i++) {
        if ((S.babbleNext[i] -= kBlockDt) <= 0) S.babbleTarget[i] = rng.uni() * rng.uni(), S.babbleNext[i] = rng.r(0.08f, 0.2f);
        approach(S.babbleEnv[i], S.babbleTarget[i], 0.025f);
      }
    bool recCrowd = S.has(Rec::CrowdChatter) && S.has(Rec::CrowdCheer);
    if (recCrowd) {
      for (auto [p, r] : {std::pair{&S.chatter, Rec::CrowdChatter}, std::pair{&S.cheering, Rec::CrowdCheer}})
        if (p->rec != S.recs[size_t(r)]) p->start(S.recs[size_t(r)], true, double(rng.uni()) * S.recs[size_t(r)]->frames(), Game);
      S.chatter.target = kCrowdLevel * babbleG / 0.45f;
      S.cheering.target = kCrowdLevel * std::min(1.0f, cheer);
      S.chatter.glide = S.cheering.glide = 0.4f;
      babbleG = 0;
    }
    if (cheer > 0.01f) {
      if (!recCrowd && (S.whistleNext -= kBlockDt) <= 0) S.crowdCall(0), S.whistleNext = rng.r(0.3f, 2.2f) / cheer;
      if (!recCrowd && (S.shoutNext -= kBlockDt) <= 0) S.crowdCall(1), S.shoutNext = rng.r(0.2f, 1.2f) / cheer;
      if (b == 0 && (S.rattleNext -= kBlockDt) <= 0) S.crowdCall(2), S.rattleNext = rng.r(0.8f, 3.0f) / cheer;
    }
    float clapP = recCrowd ? 0.0f : cheer * 14 * kDt;

    // Levels.
    const Mix& mx = S.mix;
    auto curve = [](float x) { x = clamp01(x); return x * x; };
    // Each group's make-up gain sets the balance between them at equal sliders.
    float tMaster = mx.muted ? 0.0f : curve(mx.master);
    float tAmb = 4.0f * curve(mx.ambient) * (sc.riding ? 1.0f : 0.7f) * (sc.paused ? 0.6f : 1.0f);
    float tBike = 2.2f * curve(mx.bike), tGame = 3.0f * curve(mx.game);
    if (S.first) S.gMaster = tMaster, S.gAmb = tAmb, S.gBike = tBike, S.gGame = tGame, S.first = false;
    approach(S.gMaster, tMaster, 0.08f);
    approach(S.gAmb, tAmb, 0.3f);
    approach(S.gBike, tBike, 0.1f);
    approach(S.gGame, tGame, 0.1f);

    // --- Audio, a sample at a time ----------------------------------------
    float bus[kBuses][2][kBlock] = {};
    float echoIn[2][kBlock] = {};
    for (auto& vc : S.voices)
      if (vc.on && !vc.render(rng, bus, echoIn)) vc.on = false;
    for (Player* p : {&S.beds[0], &S.beds[1], &S.chatter, &S.cheering})
      if (p->busy() && !p->render(bus, nf)) *p = Player{};
    if (!S.beds[1].busy()) S.beds[1] = Player{};
    for (auto& p : S.shots)
      if (p.rec && !p.render(bus, nf)) p = Player{};

    float* aL = bus[Amb][0];
    float* aR = bus[Amb][1];
    float* kL = bus[BikeBus][0];
    float* kR = bus[BikeBus][1];
    float* gL = bus[Game][0];
    float* gR = bus[Game][1];
    for (int i = 0; i < nf; i++) {
      // Ambient bed.
      float nl = rng.noise(), nr = rng.noise();
      float wl = S.windL.lp(nl) * windG, wr = S.windR.lp(nr) * windG;
      aL[i] += wl + 0.3f * wr;
      aR[i] += wr + 0.3f * wl;
      if (howlG > 1e-4f) {
        float h = S.howl.bp(rng.noise()) * howlG;
        aL[i] += h;
        aR[i] += h * 0.8f;
      }
      if (bed.stream > 1e-4f) {
        float amA = S.streamAmA.lp(std::fabs(rng.noise())) * 3, amB = S.streamAmB.lp(std::fabs(rng.noise())) * 3;
        float s1 = S.streamA.bp(rng.noise()) * amA, s2 = S.streamB.bp(rng.noise()) * amB;
        aL[i] += bed.stream * (0.12f * s1 + 0.05f * s2);
        aR[i] += bed.stream * (0.05f * s1 + 0.12f * s2);
      }
      if (bed.leaves > 1e-4f) {
        float rust = S.rustle.lp(std::fabs(rng.noise())) * 2;
        float l = S.leavesHp.hp(rng.noise()) * rust * leavesG * 0.12f;
        aL[i] += l;
        aR[i] += l * 0.7f + 0.3f * S.leavesHp.y * leavesG * 0.02f;
      }
      if (bed.waves > 1e-4f) {
        float w0 = S.waveL.lp(rng.noise()) * (0.25f + 0.75f * waveEnv[0]);
        float w1 = S.waveR.lp(rng.noise()) * (0.25f + 0.75f * waveEnv[1]);
        float h0 = S.waveHissL.hp(rng.noise()) * waveEnv[0] * waveEnv[0] * 0.15f;
        float h1 = S.waveHissR.hp(rng.noise()) * waveEnv[1] * waveEnv[1] * 0.15f;
        aL[i] += bed.waves * 0.35f * (w0 + h0 + 0.3f * w1);
        aR[i] += bed.waves * 0.35f * (w1 + h1 + 0.3f * w0);
      }
      if (bed.cicadas > 1e-4f) {
        float c[2];
        for (int k = 0; k < 2; k++) {
          S.cicPh[k] = wrap(S.cicPh[k] + S.cicHz[k] * kDt);
          float pulse = 0.5f + 0.5f * kSin(S.cicPh[k]);
          c[k] = pulse * pulse * pulse * S.cicSwell[k];
        }
        float x0 = S.cicA.bp(rng.noise()) * c[0], x1 = S.cicB.bp(rng.noise()) * c[1];
        aL[i] += bed.cicadas * 0.25f * (x0 + 0.4f * x1);
        aR[i] += bed.cicadas * 0.25f * (x1 + 0.4f * x0);
      }
      if (bed.crickets > 1e-4f) {
        for (int k = 0; k < 2; k++) {
          S.crickT[k] += kDt;
          if (S.crickT[k] > 0.5f + 0.07f * float(k)) S.crickT[k] = 0;
          float tc = S.crickT[k];
          float gate = S.cricketGate[k].lp(tc < 0.075f && std::fmod(tc, 0.025f) < 0.015f ? 1.0f : 0.0f);
          float x = kSin(wrap(tc * (4300 + 250 * float(k)))) * gate * bed.crickets * 0.06f;
          (k == 0 ? aL : aR)[i] += x;
          (k == 0 ? aR : aL)[i] += x * 0.3f;
        }
      }

      // The bike.
      if (S.bikeOn > 1e-3f) {
        float a0 = S.air[0].lp(rng.noise()) * airG, a1 = S.air[1].lp(rng.noise()) * airG;
        kL[i] += a0;
        kR[i] += a1;
        float tyre;
        if (!sc.mtb) {
          // Tarmac: a soft broad whoosh with a little hiss on top; the rumble
          // sits high enough for laptop speakers to play it.
          tyre = (S.whoosh.bp(rng.noise()) * 0.06f + S.hiss.bp(rng.noise()) * 0.03f + S.rumble.lp(rng.noise()) * 0.3f) * tyreG;
        } else {
          float g = rng.uni() < grainP ? rng.noise() * rng.uni() * 3 : 0.0f;
          float cr = S.crunch.bp(g) * 0.7f + S.thud.lp(g) * 0.5f;
          S.knobPh = wrap(S.knobPh + knobRate * kDt);
          float knob = S.knobLp.lp(2 * S.knobPh - 1) * 0.05f;
          tyre = (cr + knob + S.rumble.lp(rng.noise()) * 0.5f) * tyreG;
        }
        kL[i] += tyre;
        kR[i] += tyre;
        // Freewheel: the hub's pawls ticking over.
        S.hubPh += hubRate * kDt;
        float imp = 0;
        if (S.hubPh >= 1) {
          S.hubPh -= std::floor(S.hubPh);
          if (clickG > 0.01f) imp = clickG * (0.6f + 0.4f * rng.uni()), clicks_++;
        }
        float ck = S.click1.bp(imp) * 0.9f + S.click2.bp(imp) * 0.6f;
        // Chain: a whirr pulsing with each link over the teeth.
        float chainX = 0;
        if (chainG > 1e-4f) {
          S.linkPh = wrap(S.linkPh + linkRate * kDt);
          float p = 0.5f + 0.5f * kSin(S.linkPh);
          p *= p;
          p *= p;
          chainX = S.chain.bp(rng.noise()) * p * chainG;
        }
        kL[i] += ck + chainX;
        kR[i] += ck + chainX;
      }

      // The crowd.
      if (babbleG > 1e-3f) {
        float x[4];
        for (int k = 0; k < 4; k++) x[k] = S.babble[k].bp(rng.noise()) * S.babbleEnv[k];
        gL[i] += babbleG * (0.6f * x[0] + 0.45f * x[1] + 0.3f * x[2] + 0.15f * x[3]);
        gR[i] += babbleG * (0.15f * x[0] + 0.3f * x[1] + 0.45f * x[2] + 0.6f * x[3]);
      }
      if (clapP > 0) {
        if (rng.uni() < clapP) S.clapEnv = rng.r(0.4f, 1);
        S.clapEnv *= 0.9965f;  // about 13 ms
        float c = S.clapF.bp(rng.noise()) * S.clapEnv * 0.12f;
        float p = rng.uni();
        gL[i] += c * p;
        gR[i] += c * (1 - p);
      }
    }

    // Echo off the walls: ping-pong between the sides.
    float wet = bed.echo;
    const int len = int(0.37f * kRate);
    for (int i = 0; i < nf; i++) {
      int rp = (S.echoPos - len + 8192) & 8191;
      float el = S.echoBuf[1][size_t(rp)], er = S.echoBuf[0][size_t(rp)];
      S.echoBuf[0][size_t(S.echoPos)] = echoIn[0][i] + el * 0.35f;
      S.echoBuf[1][size_t(S.echoPos)] = echoIn[1][i] + er * 0.35f;
      S.echoPos = (S.echoPos + 1) & 8191;
      aL[i] += el * wet;
      aR[i] += er * wet;
    }

    // Mix, and keep it in range.
    auto soft = [](float x) {
      x = std::clamp(x, -1.5f, 1.5f);
      return x - x * x * x / 6.75f;
    };
    float* out = lr + 2 * done;
    for (int i = 0; i < nf; i++) {
      float l = (aL[i] * S.gAmb + kL[i] * S.gBike + gL[i] * S.gGame) * S.gMaster;
      float r = (aR[i] * S.gAmb + kR[i] * S.gBike + gR[i] * S.gGame) * S.gMaster;
      out[2 * i] = soft(l);
      out[2 * i + 1] = soft(r);
    }
  }
}

}  // namespace sfx
