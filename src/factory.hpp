#pragma once
#include "dna.hpp"
namespace dna {
inline Kit initialKit() {
  if (auto home = getenv("HOME")) {
    auto file = filesystem::path(home) / "Music" / "DRUM DNA" / "Kit.drumdna";
    if (filesystem::exists(file))
      return load(file);
  }
  Kit k;
  mt19937 gen(7);
  for (int i = 0; i < 8; i++) {
    auto &p = k.pads[i];
    p.raw.resize(i == Hat ? 4000 : i == Cymbal ? 45000 : 18000);
    float prev = 0;
    for (int j = 0; j < int(p.raw.size()); j++) {
      float t = j / 48000.f, noise = float(gen()) / mt19937::max() * 2 - 1;
      float tone = sin(6.2831853f *
                       ((i == Kick ? 54 : 180) * t + 2 * (1 - exp(-50 * t))));
      float v = i == Kick || i == Tom ? tone
                : i == Snare          ? .5 * tone + noise
                : i == Clap           ? noise
                                      : noise - prev;
      v *= .55 * exp(-6.f * j / p.raw.size());
      p.raw[j] = {v, v};
      prev = noise;
    }
    p.prepare();
  }
  return k;
}
} // namespace dna
