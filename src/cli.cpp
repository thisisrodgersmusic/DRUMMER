#include "dna.hpp"
#include <iostream>
using namespace dna;
int main(int argc, char **argv) {
  try {
    if (argc < 3 || argc > 4) {
      cerr << "drumdna input.wav|kit.drumdna new-directory [16|24|32]\n";
      return 2;
    }
    filesystem::path source = argv[1], dest = argv[2];
    if (filesystem::exists(dest))
      throw runtime_error("Choose a new output directory");
    int bits = argc == 4 ? stoi(argv[3]) : 24;
    if (bits != 16 && bits != 24 && bits != 32)
      throw runtime_error("Expected 16, 24 or 32 bits");
    Kit kit;
    if (source.extension() == ".drumdna")
      kit = load(source);
    else {
      int rate;
      auto audio = readWav(source, rate);
      kit = analyze(audio, rate);
    }
    cout << kit.pattern.size() << " events, " << kit.bpm << " BPM\n";
    exportKit(kit, dest, bits);
  } catch (const exception &e) {
    cerr << e.what() << '\n';
    return 1;
  }
}
