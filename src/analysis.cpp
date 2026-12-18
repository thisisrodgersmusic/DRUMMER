#include "dna.hpp"
#include <complex>
#include <numbers>
#include <numeric>
#ifdef __APPLE__
#include <Accelerate/Accelerate.h>
#endif

namespace dna {
namespace {
using C = complex<float>;
constexpr int N = 1024;
struct Spectrum {
  array<C, N> x, roots;
  array<float, N> window;
#ifdef __APPLE__
  FFTSetup setup = vDSP_create_fftsetup(10, kFFTRadix2);
  ~Spectrum() {
    if (setup)
      vDSP_destroy_fftsetup(setup);
  }
#endif
  Spectrum() {
    for (int i = 0; i < N; i++) {
      roots[i] = polar(1.f, -2 * numbers::pi_v<float> * i / N);
      window[i] = .5f - .5f * roots[i].real();
    }
  }
  void fft() {
#ifdef __APPLE__
    if (setup) {
      array<float, N> re, im;
      for (int i = 0; i < N; i++) {
        re[i] = x[i].real();
        im[i] = x[i].imag();
      }
      DSPSplitComplex pair{re.data(), im.data()};
      vDSP_fft_zip(setup, &pair, 1, 10, FFT_FORWARD);
      for (int i = 0; i < N; i++)
        x[i] = {re[i], im[i]};
      return;
    }
#endif
    for (int i = 1, j = 0; i < N; i++) {
      int bit = N / 2;
      for (; j & bit; bit >>= 1)
        j ^= bit;
      j ^= bit;
      if (j > i)
        swap(x[i], x[j]);
    }
    for (int h = 1; h < N; h *= 2)
      for (int i = 0; i < N; i += 2 * h)
        for (int j = 0; j < h; j++) {
          auto v = x[i + j + h] * roots[j * N / (2 * h)];
          x[i + j + h] = x[i + j] - v;
          x[i + j] += v;
        }
  }
  // Pack L and R into one complex transform. Pair bins to avoid phase
  // cancellation.
  array<float, N / 2> measure(const Audio &audio, int64_t start, int stride,
                              bool taper) {
    for (int i = 0; i < N; i++) {
      C v{};
      for (int j = 0; j < stride; j++) {
        auto pos = start + i * stride + j;
        if (pos >= 0 && pos < (int64_t)audio.size())
          v += C(audio[pos][0], audio[pos][1]);
      }
      x[i] = v * ((taper ? window[i] : 1.f) / stride);
    }
    fft();
    array<float, N / 2> mags{};
    for (int i = 1; i < N / 2; i++)
      mags[i] = sqrt((norm(x[i]) + norm(x[N - i])) * .5f);
    return mags;
  }
};
double tempo(const vector<Event> &events, int rate) {
  if (events.size() < 3)
    return 120;
  array<double, 201> votes{};
  for (size_t i = 0; i < events.size(); i++)
    for (size_t j = i + 1; j < min(events.size(), i + 9); j++) {
      double dt = double(events[j].at - events[i].at) / rate;
      if (dt < .08 || dt > 4)
        continue;
      for (double beats : {.25, .5, 1., 2., 4.}) {
        double bpm = 60 * beats / dt;
        if (bpm < 60 || bpm > 200)
          continue;
        votes[lround(bpm)] +=
            (beats == 1 ? 2. : 1.) / (1 + abs(log2(bpm / 120)));
      }
    }
  auto best = max_element(votes.begin(), votes.end());
  return *best ? best - votes.begin() : 120;
}
using Feature = array<float, 16>;
struct Group {
  int family, pad;
  Feature mean;
  int count;
  float best;
};
const char *names[] = {"Kick", "Snare",      "Clap",   "Closed Hat", "Open Hat",
                       "Tom",  "Percussion", "Cymbal", "Unknown"};
} // namespace
// Offline spectral subtraction using the quiet tail as a noise estimate.
// Shared gains for conjugate bin pairs preserve inter-channel phase.
Audio cleanTail(const Audio &raw, int rate, float amount) {
  if (amount <= 0 || raw.size() < 2 * N)
    return raw;
  Spectrum stft;
  array<float, N / 2> floor{};
  for (int j = 0; j < 4; j++) {
    auto tail = stft.measure(raw, raw.size() - N - j * N / 4, 1, true);
    for (int b = 1; b < N / 2; b++)
      floor[b] += tail[b] * tail[b] * .25f;
  }
  Audio out(raw.size());
  constexpr int hop = N / 4;
  for (int64_t t = -N + hop; t < (int64_t)raw.size(); t += hop) {
    auto mag = stft.measure(raw, t, 1, true);
    for (int b = 1; b < N / 2; b++) {
      float gain = sqrt(
          clamp(1 - 1.4f * floor[b] / (mag[b] * mag[b] + 1e-12f), .04f, 1.f));
      stft.x[b] *= gain;
      stft.x[N - b] *= gain;
    }
    for (auto &v : stft.x)
      v = conj(v);
    stft.fft();
    for (int i = 0; i < N; i++) {
      auto pos = t + i;
      if (pos < 0 || pos >= int64_t(raw.size()))
        continue;
      C v = conj(stft.x[i]) * (stft.window[i] / (1.5f * N));
      out[pos][0] += v.real();
      out[pos][1] += v.imag();
    }
  }
  for (size_t j = 0; j < raw.size(); j++) {
    float mix =
        amount * .01f * clamp((float(j) / rate - .015f) / .03f, 0.f, 1.f);
    for (int c = 0; c < 2; c++)
      out[j][c] = lerp(raw[j][c], out[j][c], mix);
  }
  return out;
}
Kit analyze(const Audio &audio, int rate, atomic<float> *progress, bool fast) {
  if (rate < 8000 || rate > 192000)
    throw invalid_argument("sample rate");
  auto report = [&](float x) {
    if (!progress)
      return;
    float prev = progress->load();
    do {
      if (prev < 0)
        throw runtime_error("cancelled");
    } while (!progress->compare_exchange_weak(prev, x));
  };
  report(0);
  Kit kit;
  kit.rate = rate;
  int stride = max(1, int(round(rate / 48000.))), hop = 128 * stride;
  Spectrum fft;
  vector<float> flux;
  array<float, N / 2> prev{};
  float lastRms = 0;
  for (int64_t t = 0; t < (int64_t)audio.size(); t += hop) {
    if (flux.size() % 64 == 0)
      report(.7 * t / audio.size());
    auto mags = fft.measure(audio, t - N * stride / 2, stride, true);
    float d = 0, sum = 0;
    for (int b = 1; b < N / 2; b++) {
      float val = log1p(mags[b] * .25f);
      d += max(0.f, val - prev[b]) * (1 + b / 512.f);
      prev[b] = val;
    }
    for (auto i = t; i < min<int64_t>(audio.size(), t + hop); i++)
      for (float v : audio[i])
        sum += v * v;
    float rms = sqrt(sum / (2 * hop));
    flux.push_back(d + 100 * max(0.f, rms - lastRms));
    lastRms = max(rms, lastRms * .975f);
  }
  vector<int64_t> times;
  for (int i = 0; i < int(flux.size()); i++) {
    int lo = max(i - 22, 0), hi = min<int>(i + 23, flux.size());
    if (flux[i] < .08 ||
        flux[i] < 2.1 * accumulate(flux.begin() + lo, flux.begin() + hi, 0.) /
                      (hi - lo))
      continue;
    if (max_element(flux.begin() + max(0, i - 3),
                    flux.begin() + min<int>(flux.size(), i + 4)) !=
        flux.begin() + i)
      continue;
    auto amp = [&](int64_t j) {
      return max(abs(audio[j][0]), abs(audio[j][1]));
    };
    int64_t begin = max<int64_t>(0, int64_t(i - 3) * hop),
            end = min<int64_t>(audio.size(), int64_t(i + 5) * hop);
    float peak = 0;
    for (auto j = begin; j < end; j++)
      peak = max(peak, amp(j));
    if (peak < .0001)
      continue;
    float before = 0;
    for (auto j = max<int64_t>(0, begin - rate / 80); j < begin; j++)
      before = max(before, amp(j));
    if (peak < before * 1.06f && flux[i] < 12)
      continue;
    while (begin < end && amp(begin) < min(peak * .85f, before + peak * .06f))
      ++begin;
    if (begin < end && (times.empty() || begin - times.back() >= rate * .022))
      times.push_back(begin);
  }
  vector<Group> groups;
  int next = 9;
  float maxPeak = .00001;
  for (size_t i = 0; i < times.size(); i++) {
    report(.7 + .29 * i / times.size());
    Event e;
    e.at = times[i];
    e.length = min<int64_t>(
        rate * .85,
        (i + 1 < times.size() ? times[i + 1] : int64_t(audio.size())) - e.at);
    auto spec = fft.measure(audio, e.at, stride, false);
    auto ambient = fft.measure(audio, e.at - N * stride, stride, false);
    float floorEnergy = 0;
    for (float v : ambient)
      floorEnergy += v * v;
    floorEnergy *= float(rate * .03) / (N * N);
    Feature f{};
    float low = 0, mid = 0, high = 0, strongest = 0;
    for (int b = 1; b < N / 2; b++) {
      float hz = float(b) * rate / (N * stride),
            power = max(0.f, spec[b] * spec[b] - ambient[b] * ambient[b]);
      e.energy += power;
      if (hz < 145)
        low += power;
      else if (hz < 4000)
        mid += power;
      else
        high += power;
      if (power > strongest) {
        strongest = power;
        e.hz = hz;
      }
      f[min(12, int(2 * log2(1 + hz / 220)))] += power;
    }
    float total = e.energy + 1e-10f, tail = 0, body = 0;
    for (int j = 0; j < e.length; j++) {
      auto a = audio[e.at + j];
      float v = max(abs(a[0]), abs(a[1]));
      e.peak = max(e.peak, v);
      if (j < rate * .03)
        body += v * v;
      if (j > rate * .09 && j < rate * .12)
        tail += v * v;
      if (j < rate * .09)
        f[13 + min(2, int(j / (rate * .03)))] += v * v;
    }
    float decay = max(0.f, tail - 2 * floorEnergy) / (body + 1e-10f);
    float tonal = strongest / total;
    e.family = low / total > .48                   ? Kick
               : high / total > .55                ? (decay > .55  ? Cymbal
                                                      : decay > .1 ? Open
                                                                   : Hat)
               : tonal > .18 && high / total < .13 ? (e.hz < 480 ? Tom : Perc)
               : mid / total > .42
                   ? (low / total < .01 && e.hz > 600 ? Clap : Snare)
                   : Unknown;
    e.confidence = max({low, mid, high}) / total;
    if (tonal < .1)
      e.hz = 0;
    for (int b = 0; b < 16; b++)
      f[b] = sqrt(f[b] / (b < 13 ? total : body * 4 + 1e-10f));
    float scale = sqrt(inner_product(f.begin(), f.end(), f.begin(), 1e-10f));
    for (auto &v : f)
      v /= scale;
    int match = -1;
    float best = -1;
    for (int g = 0; g < int(groups.size()); g++)
      if (groups[g].family == e.family) {
        float score =
            inner_product(f.begin(), f.end(), groups[g].mean.begin(), 0.f);
        if (score > best) {
          best = score;
          match = g;
        }
      }
    if (match < 0 || (best < .9 && next < 64)) {
      match = groups.size();
      int id = best < 0 ? e.family : next++;
      groups.push_back({e.family, id, f, 0, -1});
      kit.pads[id].name = names[e.family];
    }
    auto &group = groups[match];
    e.pad = group.pad;
    ++group.count;
    for (int j = 0; j < 16; j++)
      group.mean[j] += (f[j] - group.mean[j]) / group.count;
    e.quality = e.peak * min(1., e.length / (rate * .18)) / (1 + decay * .2);
    if (e.quality > group.best && (!fast || group.count <= 8)) {
      kit.extract(audio, e);
      group.best = e.quality;
    }
    maxPeak = max(maxPeak, e.peak);
    kit.original.push_back(e);
  }
  for (auto &e : kit.original)
    e.velocity = clamp<int>(lround(127 * sqrt(e.peak / maxPeak)), 1, 127);
  kit.bpm = tempo(kit.original, rate);
  if (!times.empty())
    kit.origin = times.front();
  kit.pattern = kit.original;
  report(1);
  return kit;
}
} // namespace dna
