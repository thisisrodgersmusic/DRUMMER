#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
[[ $(uname -s) == Darwin ]] || { echo "macOS and Xcode required"; exit 1; }
root="$PWD/build-mac"
mkdir -p "$root/deps"
checkout() {
  local url=$1 revision=$2 dest="$root/deps/$3"
  if [[ ! -e $dest ]]; then
    git clone --no-checkout "$url" "$dest"
    git -C "$dest" checkout --detach "$revision"
  fi
  [[ $(git -C "$dest" rev-parse HEAD) == "$revision" ]] || { echo "Unexpected SDK revision in $dest"; exit 1; }
}
checkout https://github.com/apple/AudioUnitSDK.git bd98b31feff57a15989fcfab4cd86dc63382b1ac apple
checkout https://github.com/steinbergmedia/vst3sdk.git 3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96 steinberg
git -C "$root/deps/steinberg" submodule update --init base cmake public.sdk pluginterfaces
cmake -S . -B "$root" -G Xcode -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0 \
  -DVST3_SDK="$root/deps/steinberg" -DAU_SDK="$root/deps/apple"
cmake --build "$root" --config Release --target checks dna_cli DrumDNA DrumDNAVST DrumDNAUnit validator
ctest --test-dir "$root" -C Release --output-on-failure
"$root/bin/Release/validator" "$root/VST3/Release/DrumDNAVST.vst3"
plutil -lint "$root/Release/DrumDNAUnit.component/Contents/Info.plist"
