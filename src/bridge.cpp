#include "api.h"
#include "factory.hpp"
using namespace dna;
struct Session {
  Kit kit;
  vector<vector<Event>> undo, redo;
  array<size_t, 64> take{};
  void remember() {
    if (undo.size() >= 32)
      undo.erase(undo.begin());
    undo.push_back(kit.pattern);
    redo.clear();
  }
  Audio source;
  atomic<float> progress{0};
};
static Session &session(DNA d) { return *static_cast<Session *>(d); }
DNA dna_new() {
  try {
    return new Session;
  } catch (...) {
    return nullptr;
  }
}
void dna_free(DNA d) { delete static_cast<Session *>(d); }
int dna_import(DNA d, const float *l, const float *r, int frames, int rate,
               int fast) {
  try {
    auto &s = session(d);
    if (!l || !r || frames <= 0)
      return 0;
    Audio a(frames);
    for (int i = 0; i < frames; i++)
      a[i] = {isfinite(l[i]) ? l[i] : 0, isfinite(r[i]) ? r[i] : 0};
    s.kit = analyze(a, rate, &s.progress, fast);
    s.source = move(a);
    return 1;
  } catch (...) {
    return 0;
  }
}
float dna_progress(DNA d) { return session(d).progress.load(); }
void dna_cancel(DNA d) { session(d).progress = -1; }
int dna_file(DNA d, const char *path, int mode, int pad) {
  try {
    auto &s = session(d);
    auto &k = s.kit;
    switch (mode) {
    case 0:
      k = load(path);
      s.source.clear();
      break;
    case 1:
      save(k, path);
      break;
    case 2:
      exportKit(k, path);
      break;
    case 3:
      wav(bounce(k), k.rate, path, 32);
      break;
    case 4: {
      Kit solo;
      auto &p = solo.pads.at(pad);
      p = k.pads.at(pad);
      p.mute = false;
      solo.rate = p.rate;
      solo.pattern = {{0, 0, pad, 127}};
      wav(bounce(solo), p.rate, path, 32);
      break;
    }
    case 5:
      midi(k, path, pad);
      break;
    case 6:
      wav(s.source, k.rate, path, 32);
      break;
    default:
      return 0;
    }
    return 1;
  } catch (...) {
    return 0;
  }
}
double dna_bpm(DNA d) { return session(d).kit.bpm; }
int dna_count(DNA d) { return session(d).kit.pattern.size(); }
int dna_note(DNA d, int p) { return session(d).kit.pads[p].note; }
const char *dna_name(DNA d, int p) {
  auto &pad = session(d).kit.pads[p];
  return pad.raw.empty() ? "" : pad.name.c_str();
}
static float &param(Edit &e, int key) {
  float *fields[] = {&e.gain, &e.pan,   &e.tune, &e.cents, &e.attack,
                     &e.fade, &e.clean, &e.hp,   &e.lp,    &e.q};
  return *fields[clamp(key, 0, 9)];
}
float dna_param(DNA d, int p, int key) {
  auto &pad = session(d).kit.pads[p];
  auto &e = pad.edit;
  switch (key) {
  case 10:
    return e.reverse;
  case 11:
    return e.normalize;
  case 12:
    return e.invert;
  case 13:
    return pad.mute;
  case 14:
    return pad.solo;
  case 15:
    return pad.bus;
  default:
    return param(e, key);
  }
}
void dna_set(DNA d, int p, int key, float value) {
  auto &pad = session(d).kit.pads[p];
  auto &e = pad.edit;
  switch (key) {
  case 10:
    e.reverse = value;
    break;
  case 11:
    e.normalize = value;
    break;
  case 12:
    e.invert = value;
    break;
  case 13:
    pad.mute = value;
    return;
  case 14:
    pad.solo = value;
    return;
  case 15:
    pad.bus = clamp(int(value), 0, 8);
    return;
  default:
    param(e, key) = value;
  }
  try {
    pad.prepare();
  } catch (...) {
  }
}
int dna_variation(DNA d, unsigned seed, float amount, float swing) {
  try {
    session(d).remember();
    session(d).kit.vary(seed, amount, swing, 0);
    return 1;
  } catch (...) {
    return 0;
  }
}
void dna_wave(DNA d, int pad, float *peaks, int bins) {
  auto &s = session(d);
  auto &a = pad < 0 ? s.source : s.kit.pads[pad].processed;
  fill_n(peaks, bins, 0.f);
  for (size_t i = 0; i < a.size(); i++) {
    auto &v = peaks[i * bins / a.size()];
    v = max({v, abs(a[i][0]), abs(a[i][1])});
  }
}
static int64_t duration(const Session &s) {
  if (!s.source.empty())
    return s.source.size();
  return s.kit.original.empty() ? s.kit.rate * 4
                                : s.kit.original.back().at + s.kit.rate;
}
int dna_event(DNA d, int index, double *pos) {
  auto &s = session(d);
  auto &e = s.kit.pattern[index];
  *pos = double(e.at) / duration(s);
  return e.pad;
}
int dna_edit(DNA d, int pad, double pos, int velocity) {
  try {
    auto &s = session(d);
    auto &notes = s.kit.pattern;
    s.remember();
    int64_t at = llround(clamp(pos, 0., 1.) * duration(s));
    auto it = find_if(notes.begin(), notes.end(), [&](auto &e) {
      return e.pad == pad && abs(e.at - at) < s.kit.rate * .03;
    });
    if (it != notes.end())
      notes.erase(it);
    else
      notes.insert(lower_bound(notes.begin(), notes.end(), at,
                               [](auto &e, auto t) { return e.at < t; }),
                   Event{at, s.kit.rate / 16, pad, velocity});
    return 1;
  } catch (...) {
    return 0;
  }
}
int dna_history(DNA d, int direction) {
  try {
    auto &s = session(d);
    auto &from = direction ? s.redo : s.undo;
    auto &to = direction ? s.undo : s.redo;
    if (from.empty())
      return 0;
    to.push_back(move(s.kit.pattern));
    s.kit.pattern = move(from.back());
    from.pop_back();
    return 1;
  } catch (...) {
    return 0;
  }
}
int dna_take(DNA d, int pad) {
  try {
    auto &s = session(d);
    if (s.source.empty())
      return 0;
    vector<Event> takes;
    for (auto &e : s.kit.original)
      if (e.pad == pad)
        takes.push_back(e);
    if (takes.empty())
      return 0;
    stable_sort(takes.begin(), takes.end(),
                [](auto &a, auto &b) { return a.quality > b.quality; });
    auto &i = s.take.at(pad);
    i = (i + 1) % takes.size();
    s.kit.extract(s.source, takes[i]);
    return i + 1;
  } catch (...) {
    return 0;
  }
}
void dna_rename(DNA d, int pad, const char *name) {
  try {
    if (name && *name)
      session(d).kit.pads.at(pad).name = string(name).substr(0, 4096);
  } catch (...) {
  }
}
