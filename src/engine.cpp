#include "dna.hpp"
#include <numbers>
namespace dna {
Kit::Kit() {
  int next = 35;
  for (int i = 0; i < 64; i++) {
    while (find(begin(gm), end(gm), next) != end(gm))
      ++next;
    pads[i].note = i < 9 ? gm[i] : next++;
    pads[i].name = "Pad " + to_string(i + 1);
    if (i == Hat || i == Open)
      pads[i].choke = 1;
  }
}
struct Filter {
  double b0, b1, b2, a1, a2, x = 0, y = 0;
  Filter(float freq, int rate, float q, bool high) {
    double w = 2 * numbers::pi * min(.49, double(freq) / rate), c = cos(w),
           a = sin(w) / (2 * clamp(q, .1f, 12.f));
    b0 = b2 = (1 + (high ? c : -c)) / (2 * (1 + a));
    b1 = (high ? -2 : 2) * b0;
    a1 = -2 * c / (1 + a);
    a2 = (1 - a) / (1 + a);
  }
  float run(double s) {
    double v = s * b0 + x;
    x = s * b1 - v * a1 + y;
    y = s * b2 - v * a2;
    return v;
  }
};
Audio cleanTail(const Audio &, int, float);
void Pad::prepare() {
  Audio cleaned;
  if (edit.clean > 0)
    cleaned = cleanTail(raw, rate, edit.clean);
  const auto &input = edit.clean > 0 ? cleaned : raw;
  auto e = edit;
  size_t stop = min(raw.size(), e.end ? e.end : raw.size()),
         first = min(stop, e.start);
  processed.resize(stop - first);
  float peak = 0;
  for (size_t i = first; i < stop; i++)
    for (float x : raw[i])
      peak = max(peak, abs(x));
  float gain = pow(10.f, clamp(e.gain, -60.f, 24.f) / 20) * (e.invert ? -1 : 1);
  if (e.normalize && peak > 1e-8)
    gain /= peak;
  double ratio = exp2((e.tune + e.cents * .01) / 12);
  float cutoff = e.lp > 0 ? e.lp : rate * .49;
  if (ratio > 1)
    cutoff = min<double>(cutoff, rate * .45 / ratio);
  for (int c = 0; c < 2; c++) {
    Filter hp(e.hp, rate, e.q, true), lp(cutoff, rate, e.q, false),
        aa(cutoff, rate, .707, false);
    float env = 0, release = exp(-1.f / (rate * .025f));
    for (size_t i = 0; i < processed.size(); i++) {
      float x = input[e.reverse ? stop - 1 - i : first + i][c];
      if (!isfinite(x))
        x = 0;
      if (e.hp > 0)
        x = hp.run(x);
      if (e.lp > 0 || ratio > 1)
        x = lp.run(x);
      if (ratio > 1)
        x = aa.run(x);
      env = max(abs(x), env * release);
      float a = e.attack > 0 ? min(1.f, i / (rate * e.attack)) : 1;
      float b = e.fade > 0
                    ? min(1.f, (processed.size() - 1 - i) / (rate * e.fade))
                    : 1;
      float gate = clamp(env / (peak * .12f + 1e-9f), 0.f, 1.f);
      x *= 1 - clamp((float(i) / rate - .015f) / .03f, 0.f, 1.f) * e.clean *
                   .01f * (1 - gate * gate * (3 - 2 * gate));
      x *= gain * pow(a, e.inCurve) * pow(b, e.outCurve) *
           (1 - max(0.f, (c ? -1 : 1) * e.pan * .01f));
      processed[i][c] = isfinite(x) ? x : 0;
    }
  }
}
void Sampler::hit(const Kit &k, int id, int velocity) {
  if (id < 0 || id >= 64 || velocity <= 0)
    return;
  auto &p = k.pads[id];
  if (p.mute || p.processed.empty() ||
      (!p.solo &&
       any_of(k.pads.begin(), k.pads.end(), [](auto &a) { return a.solo; })))
    return;
  Voice *slot = nullptr, *same = nullptr, *old = &voices.front();
  int count = 0;
  for (auto &v : voices) {
    if (v.pad >= 0 && p.choke && k.pads[v.pad].choke == p.choke)
      v.pad = -1;
    if (v.pad < 0)
      slot = &v;
    if (v.age < old->age)
      old = &v;
    if (v.pad == id) {
      ++count;
      if (!same || v.age < same->age)
        same = &v;
    }
  }
  if (count >= max(1, p.limit))
    slot = same;
  *(slot ? slot : old) = {id, 0, min(velocity, 127) / 127.f, ++clock};
}
void Sampler::render(const Kit &k, float *const *out, int n,
                     double rate) noexcept {
  for (auto &v : voices)
    if (v.pad >= 0) {
      auto &p = k.pads[v.pad];
      auto &a = p.processed;
      double step =
          p.rate / rate * exp2((p.edit.tune + .01 * p.edit.cents) / 12);
      for (int i = 0; i < n; i++) {
        if (!(v.pos < a.size())) {
          v.pad = -1;
          break;
        }
        size_t j = v.pos;
        float f = v.pos - j;
        for (int c = 0; c < 2; c++) {
          auto dest = out[2 * clamp(p.bus, 0, 8) + c];
          if (!dest)
            continue;
          auto s = [&](int d) {
            return a[clamp<int64_t>(int64_t(j) + d, 0, a.size() - 1)][c];
          };
          float x = s(-1), y = s(0), z = s(1), w = s(2);
          float h =
              y +
              .5f * f *
                  (z - x +
                   f * (2 * x - 5 * y + 4 * z - w + f * (3 * (y - z) + w - x)));
          float sum = dest[i] + h * v.level;
          dest[i] = isfinite(sum) ? sum : 0;
        }
        v.pos += step;
      }
    }
}
void Kit::extract(const Audio &a, const Event &e) {
  auto &p = pads.at(e.pad);
  p.rate = rate;
  p.raw.assign(a.begin() + e.at,
               a.begin() + min<int64_t>(a.size(), e.at + e.length));
  p.prepare();
}
void Kit::vary(unsigned seed, float amount, float swing, uint64_t locks) {
  mt19937 rng(seed);
  pattern = original;
  double unit = rate * 15. / bpm;
  for (size_t index = 0; index < original.size(); index++) {
    auto e = original[index];
    long tick = lround((e.at - origin) / unit);
    if ((locks >> e.pad & 1) || tick % 4 == 0 ||
        generate_canonical<float, 24>(rng) >= amount)
      continue;
    auto &cur = pattern[index];
    cur.velocity = clamp(e.velocity + int(rng() % 21) - 10, 1, 127);
    if (tick % 2)
      cur.at = max<int64_t>(0, e.at + unit * swing * .5);
    if (e.family == Hat || e.family == Snare) {
      e.at = cur.at + llround(unit * .5);
      e.velocity = max(1, e.velocity / 2);
      pattern.push_back(e);
    }
  }
  stable_sort(pattern.begin(), pattern.end(),
              [](auto a, auto b) { return a.at < b.at; });
}
} // namespace dna
