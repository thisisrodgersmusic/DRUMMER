#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
folder=$(mktemp -d)
tool=build/Prisma.app/Contents/Helpers/ffmpeg
"$tool" -loglevel error -f lavfi -i testsrc2=size=128x128:rate=25 -f lavfi -i sine=frequency=440 -t 1 -c:v libx264 -c:a aac "$folder/sample.mp4"
"$tool" -loglevel error -i "$folder/sample.mp4" -frames:v 1 "$folder/sample.png"
mkdir -p build/Test/MacOS
swiftc -swift-version 5 Engine.swift Check.swift -o build/Test/MacOS/Check
mkdir -p build/Test/Helpers
cp "$tool" build/Test/Helpers/ffmpeg
build/Test/MacOS/Check "$folder"
for f in "$folder"/*; do
  if [[ $f == *.heic ]]; then sips -g pixelWidth "$f"
  else "$tool" -v error -xerror -i "$f" -f null -
  fi
done
