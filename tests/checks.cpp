#include "api.h"
#include "dna.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
using namespace dna;
#define CHECK(test)                                                            \
  do {                                                                         \
    if (!(test))                                                               \
      throw runtime_error(#test);                                              \
  } while (0)
int main() {
  Kit k;
  for (int hz : {44100, 48000, 88200, 96000, 192000})
    for (int n = 32; n <= 2048; n *= 2) {
      auto &p = k.pads[0];
      p.rate = hz;
      p.raw.assign(n, {.5f, -.5f});
      p.bus = 8;
      p.edit.fade = 0;
      p.prepare();
      Sampler s;
      float left[2048]{}, right[2048]{}, master[2048]{}, *out[18]{};
      out[0] = master;
      out[16] = left;
      out[17] = right;
      s.hit(k, 0, 127);
      s.render(k, out, n, hz);
      CHECK(left[n - 1] == .5f && right[0] == -.5f && master[0] == 0);
    }
  for (int bits : {16, 24, 32}) {
    Audio a = {{-.67, .25}, {.1, .99}};
    wav(a, 44100, "test.wav", bits);
    int rate;
    auto b = readWav("test.wav", rate);
    CHECK(rate == 44100 && b.size() == 2 && abs(a[0][0] - b[0][0]) < .00002 &&
          abs(a[1][1] - b[1][1]) < .00002);
  }
  int rate = 48000;
  Audio a(rate * 5);
  for (int i = 0; i < 10; i++)
    for (int j = 0; j < 9000; j++) {
      float x =
          sin(6.2831853 * 70 * j / rate) * exp(-j / 1800.) * (i % 2 ? .3 : .8);
      a[24000 * i + 1200 + j] = {x, -x};
    }
  wav(a, rate, "loop.wav", 24);
  auto result = analyze(a, rate);
  cout << "hits " << result.pattern.size() << " BPM " << result.bpm << endl;
  CHECK(result.pattern.size() == 10 && result.bpm == 120);
  int64_t error = 0;
  for (int i = 0; i < 10; i++) {
    auto &e = result.pattern[i];
    CHECK(e.pad == Kick);
    error = max(error, abs(e.at - (24000 * i + 1200)));
  }
  cout << "max error " << error << " samples" << endl;
  CHECK(error < 100);
  result.pads[0].edit.gain = -6;
  result.pads[0].prepare();
  result.vary(15, 1, .2, 1);
  CHECK(result.pattern.size() == 10);
  save(result, "test.drumdna");
  auto copy = load("test.drumdna");
  CHECK(copy.pads[0].raw == result.pads[0].raw && copy.pattern.size() == 10 &&
        bounce(copy) == bounce(result));
  midi(copy, "test.mid");
  ifstream f("test.mid", ios::binary);
  string data((istreambuf_iterator<char>(f)), {});
  CHECK(data.starts_with("MThd") && data.substr(14, 4) == "MTrk" &&
        data.find(string("\x99\x24", 2)) != string::npos);
  atomic<float> progress = -1;
  bool cancelled = false;
  try {
    analyze(a, rate, &progress);
  } catch (runtime_error &) {
    cancelled = true;
  }
  CHECK(cancelled);
  CHECK(analyze(Audio(48000), rate).pattern.empty());
  Audio raw(16000);
  for (int j = 0; j < 16000; j++) {
    float x = .05 * sin(.045 * j);
    raw[j] = {x, -x};
  }
  raw[3] = {.8, -.8};
  Pad pad;
  pad.raw = raw;
  pad.edit.fade = 0;
  pad.prepare();
  CHECK(pad.processed == raw);
  pad.edit.clean = 100;
  pad.prepare();
  CHECK(pad.raw == raw && pad.processed[3] == raw[3]);
  double power = 0, original = 0;
  for (int i = 4800; i < 16000; i++) {
    power += pow(pad.processed[i][0], 2);
    original += pow(raw[i][0], 2);
    CHECK(abs(pad.processed[i][0] + pad.processed[i][1]) < .0001);
  }
  CHECK(power < original * .5);
  cout << "tail attenuation " << 10 * log10(power / original) << " dB" << endl;
  DNA d = dna_new();
  CHECK(d);
  vector<float> mono;
  for (auto frame : a)
    mono.push_back(frame[0]);
  CHECK(dna_import(d, mono.data(), mono.data(), mono.size(), rate, 0));
  CHECK(dna_count(d) == 10 && dna_note(d, 0) == 36);
  dna_set(d, 0, 0, -6);
  CHECK(dna_param(d, 0, 0) == -6);
  CHECK(dna_edit(d, 1, .04, 80) && dna_count(d) == 11);
  CHECK(dna_history(d, 0) && dna_count(d) == 10);
  CHECK(dna_history(d, 1) && dna_count(d) == 11);
  CHECK(dna_take(d, 0) == 2);
  CHECK(dna_variation(d, 1, 0, 0) && dna_count(d) == 10);
  CHECK(dna_file(d, "preview.wav", 4, 0));
  CHECK(!readWav("preview.wav", rate).empty());
  dna_free(d);
}
