#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <random>
#include <vector>
namespace dna {
using namespace std;
using Audio = vector<array<float, 2>>;
constexpr int gm[] = {36, 38, 39, 42, 46, 45, 56, 49, 60};
enum Family { Kick, Snare, Clap, Hat, Open, Tom, Perc, Cymbal, Unknown };
struct Edit {
  float gain = 0, pan = 0, tune = 0, cents = 0, attack = 0, fade = 0.005,
        clean = 0, hp = 0, lp = 0, q = .707, inCurve = 1, outCurve = 1;
  bool reverse = false, invert = false, normalize = false;
  size_t start = 0, end = 0;
};
struct Pad {
  Audio raw, processed;
  Edit edit;
  int rate = 48000, note = 0, bus = 0, choke = 0, limit = 8;
  bool mute = false, solo = false;
  string name;
  void prepare();
};
struct Event {
  int64_t at = 0, length = 0;
  int pad = 0, velocity = 100, family = Unknown;
  float peak = 0, energy = 0, hz = 0, confidence = 0, quality = 0;
};
struct Kit {
  array<Pad, 64> pads;
  vector<Event> original, pattern;
  double bpm = 120;
  int rate = 48000;
  int64_t origin = 0;
  Kit();
  void extract(const Audio &, const Event &);
  void vary(unsigned seed, float amount, float swing, uint64_t locks);
};
struct Sampler {
  struct Voice {
    int pad = -1;
    double pos = 0;
    float level = 0;
    uint64_t age = 0;
  };
  array<Voice, 128> voices{};
  uint64_t clock = 0;
  void hit(const Kit &, int pad, int velocity);
  void render(const Kit &, float *const *channels, int frames,
              double rate) noexcept;
};
Kit analyze(const Audio &, int rate, atomic<float> *progress = nullptr,
            bool fast = false);
void midi(const Kit &, filesystem::path, int pad = -1, float quantize = 0);
void wav(const Audio &, int rate, filesystem::path, int bits = 24);
void save(const Kit &, filesystem::path);
Kit load(filesystem::path);
} // namespace dna
namespace dna {
void writeKit(const Kit &, std::ostream &);
Kit readKit(std::istream &);
Audio readWav(std::filesystem::path, int &);
Audio bounce(const Kit &, int pad = -1);
void exportKit(const Kit &, std::filesystem::path, int bits = 24);
} // namespace dna
