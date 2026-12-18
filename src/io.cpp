#include "dna.hpp"
#include <bit>
#include <fstream>
#include <sstream>
namespace dna {
static_assert(endian::native == endian::little);
namespace {
void require(bool ok) {
  if (!ok)
    throw runtime_error("Invalid or unsupported DRUM DNA data");
}
void le(ostream &f, uint32_t x, int n = 4) {
  for (int i = 0; i < n; i++)
    f.put(x >> (8 * i));
}
uint32_t get(istream &f, int n = 4) {
  uint32_t x = 0;
  for (int i = 0; i < n; i++) {
    int b = f.get();
    require(b >= 0);
    x |= uint32_t(b) << (8 * i);
  }
  return x;
}
void be(ostream &f, uint32_t x, int n = 4) {
  while (n--)
    f.put(x >> (8 * n));
}
void delta(ostream &f, uint32_t x) {
  require(x < 0x10000000);
  for (int s = 21; s > 0; s -= 7)
    if (x >> s)
      f.put(128 | ((x >> s) & 127));
  f.put(x & 127);
}
struct Archive {
  istream *in;
  ostream *out;
  void bytes(char *p, size_t n) {
    if (in)
      require(bool(in->read(p, n)));
    else
      require(bool(out->write(p, n)));
  }
  template <class T> void field(T &x) {
    if constexpr (is_same_v<T, bool>) {
      uint8_t b = x;
      field(b);
      require(b <= 1);
      if (in)
        x = b;
    } else {
      bytes(reinterpret_cast<char *>(&x), sizeof(x));
      if constexpr (is_floating_point_v<T>)
        require(isfinite(x));
    }
  }
  template <class... T> void fields(T &...args) { (field(args), ...); }
  void run(Kit &k) {
    uint32_t magic = 0x414e4444, version = 1;
    fields(magic, version);
    require(magic == 0x414e4444 && version == 1);
    fields(k.rate, k.bpm, k.origin);
    require(k.rate >= 8000 && k.rate <= 192000 && k.bpm >= 20 && k.bpm <= 400 &&
            k.origin >= 0 && k.origin < 1LL << 40);
    uint64_t total = 0;
    for (auto &p : k.pads) {
      auto &e = p.edit;
      fields(p.rate, p.note, p.bus, p.choke, p.limit, p.mute, p.solo, e.gain,
             e.pan, e.tune, e.cents, e.attack, e.fade, e.clean, e.hp, e.lp, e.q,
             e.inCurve, e.outCurve, e.reverse, e.invert, e.normalize, e.start,
             e.end);
      require(p.rate >= 8000 && p.rate <= 192000 && p.note >= 0 &&
              p.note <= 127 && p.bus >= 0 && p.bus <= 8 && abs(e.tune) <= 24 &&
              abs(e.cents) <= 100);
      uint32_t len = p.name.size(), n = p.raw.size();
      fields(len, n);
      total += n;
      require(len <= 4096 && total <= 32000000);
      if (in)
        p.name.resize(len);
      bytes(p.name.data(), len);
      if (in)
        p.raw.resize(n);
      bytes((char *)p.raw.data(), 8ull * n);
      if (in)
        p.prepare();
    }
    for (auto list : {&k.original, &k.pattern}) {
      uint32_t n = list->size();
      field(n);
      require(n <= 1000000);
      if (in)
        list->resize(n);
      int64_t last = 0;
      for (auto &e : *list) {
        fields(e.at, e.length, e.pad, e.velocity, e.family, e.peak, e.energy,
               e.hz, e.confidence, e.quality);
        require(e.pad >= 0 && e.pad < 64 && e.at >= last &&
                e.at < (1LL << 40) && e.length >= 0 && e.length < (1LL << 36) &&
                e.velocity > 0 && e.velocity <= 127);
        last = e.at;
      }
    }
  }
};
} // namespace
void writeKit(const Kit &k, ostream &f) {
  // Serialization updates sizes only when reading.
  Archive{nullptr, &f}.run(const_cast<Kit &>(k));
}
Kit readKit(istream &f) {
  Kit k;
  Archive{&f, nullptr}.run(k);
  return k;
}
void save(const Kit &k, filesystem::path path) {
  ofstream f(path, ios::binary);
  writeKit(k, f);
  f.close();
  require(bool(f));
}
Kit load(filesystem::path path) {
  ifstream f(path, ios::binary);
  return readKit(f);
}
void wav(const Audio &a, int rate, filesystem::path path, int bits) {
  require((bits == 16 || bits == 24 || bits == 32) &&
          a.size() < (UINT32_MAX - 36) / (bits / 4));
  ofstream f(path, ios::binary);
  uint32_t n = a.size() * bits / 4;
  f << "RIFF";
  le(f, 36 + n);
  f << "WAVEfmt ";
  le(f, 16);
  le(f, bits == 32 ? 3 : 1, 2);
  le(f, 2, 2);
  le(f, rate);
  le(f, rate * bits / 4);
  le(f, bits / 4, 2);
  le(f, bits, 2);
  f << "data";
  le(f, n);
  for (auto &frame : a)
    for (float x : frame) {
      if (!isfinite(x))
        x = 0;
      if (bits == 32)
        le(f, bit_cast<uint32_t>(x));
      else {
        int scale = 1 << (bits - 1);
        le(f,
           clamp<long>(lround(clamp(x, -1.f, 1.f) * scale), -scale, scale - 1),
           bits / 8);
      }
    }
  f.close();
  require(bool(f));
}
Audio readWav(filesystem::path path, int &rate) {
  ifstream f(path, ios::binary);
  require(get(f) == 0x46464952);
  get(f);
  require(get(f) == 0x45564157);
  int channels = 0, bits = 0, type = 0;
  for (;;) {
    auto id = get(f), len = get(f);
    if (id == 0x20746d66) {
      require(len >= 16);
      type = get(f, 2);
      channels = get(f, 2);
      rate = get(f);
      get(f);
      get(f, 2);
      bits = get(f, 2);
      require((channels == 1 || channels == 2) && rate >= 8000 &&
              rate <= 192000 &&
              ((type == 1 && (bits == 16 || bits == 24 || bits == 32)) ||
               (type == 3 && bits == 32)));
      len -= 16;
    } else if (id == 0x61746164) {
      require(channels && len <= filesystem::file_size(path) &&
              len % (channels * bits / 8) == 0);
      Audio result(len / (channels * bits / 8));
      for (auto &frame : result) {
        for (int c = 0; c < channels; c++) {
          uint32_t v = get(f, bits / 8);
          frame[c] = type == 3 ? bit_cast<float>(v)
                               : int32_t(v << (32 - bits)) / 2147483648.f;
          if (!isfinite(frame[c]))
            frame[c] = 0;
        }
        if (channels == 1)
          frame[1] = frame[0];
      }
      return result;
    }
    f.seekg(int64_t(len) + (len & 1), ios::cur);
  }
}
void midi(const Kit &k, filesystem::path path, int pad, float quantize) {
  constexpr int ppq = 960;
  int us = lround(60000000 / k.bpm);
  double factor = ppq * 1e6 / (k.rate * double(us));
  vector<array<int64_t, 3>> events;
  for (auto &e : k.pattern)
    if (pad < 0 || pad == e.pad) {
      double tick = e.at * factor, base = k.origin * factor;
      int64_t t = max(
          0LL,
          llround(tick + clamp(quantize, 0.f, 1.f) *
                             (base + round((tick - base) / 240) * 240 - tick)));
      int note = k.pads[e.pad].note;
      events.push_back({t, note, e.velocity});
      events.push_back(
          {t + clamp<int64_t>(llround(e.length * factor), 1, 120), note, 0});
    }
  sort(events.begin(), events.end());
  ostringstream track;
  be(track, 0xff5103);
  be(track, us, 3);
  int64_t last = 0;
  for (auto [t, n, v] : events) {
    require(t - last < 0x10000000);
    delta(track, t - last);
    last = t;
    track.put(v ? 0x99 : 0x89);
    track.put(n);
    track.put(v);
  }
  be(track, 0xff2f00);
  ofstream f(path, ios::binary);
  f << "MThd";
  be(f, 6);
  be(f, 0, 2);
  be(f, 1, 2);
  be(f, ppq, 2);
  f << "MTrk";
  be(f, track.str().size());
  f << track.str();
  f.close();
  require(bool(f));
}
Audio bounce(const Kit &k, int pad) {
  Sampler sampler;
  Audio result;
  size_t next = 0;
  int64_t pos = 0;
  for (;;) {
    while (next < k.pattern.size() && k.pattern[next].at <= pos) {
      auto &e = k.pattern[next++];
      if (pad < 0 || pad == e.pad)
        sampler.hit(k, e.pad, e.velocity);
    }
    if (next == k.pattern.size() &&
        none_of(sampler.voices.begin(), sampler.voices.end(),
                [](auto &v) { return v.pad >= 0; }))
      break;
    int n = next == k.pattern.size()
                ? 512
                : min<int64_t>(512, k.pattern[next].at - pos);
    require(pos + n < 200000000);
    float l[512]{}, r[512]{}, *out[18];
    for (int i = 0; i < 18; i++)
      out[i] = i % 2 ? r : l;
    sampler.render(k, out, n, k.rate);
    for (int i = 0; i < n; i++)
      result.push_back({l[i], r[i]});
    pos += n;
  }
  return result;
}
void exportKit(const Kit &k, filesystem::path path, int bits) {
  filesystem::create_directories(path);
  save(k, path / "Kit.drumdna");
  midi(k, path / "Drums.mid");
  wav(bounce(k), k.rate, path / "Drums.wav", bits);
  for (int i = 0; i < 64; i++) {
    auto &p = k.pads[i];
    if (p.raw.empty())
      continue;
    auto key = to_string(i + 1);
    wav(p.raw, p.rate, path / (key + "-raw.wav"), bits);
    Kit solo;
    solo.rate = p.rate;
    solo.pads[i] = p;
    solo.pads[i].mute = false;
    solo.pattern = {{0, 0, i, 127}};
    auto a = bounce(solo);
    a.resize(ceil(p.processed.size() /
                  exp2((p.edit.tune + .01 * p.edit.cents) / 12)));
    wav(a, p.rate, path / (key + ".wav"), bits);
    midi(k, path / (key + ".mid"), i);
    wav(bounce(k, i), k.rate, path / (key + "-stem.wav"), bits);
  }
}
} // namespace dna
