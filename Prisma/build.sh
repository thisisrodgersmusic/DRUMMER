#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
[[ "$(uname -sm)" == "Darwin arm64" ]] || { echo "Requiere macOS Apple Silicon"; exit 1; }
app=build/Prisma.app/Contents
mkdir -p "$app"/{MacOS,Helpers,Resources}
curl -fsSL --retry 3 https://files.pythonhosted.org/packages/40/5c/f3d8a657d362cc93b81aab8feda487317da5b5d31c0e1fdfd5e986e55d17/imageio_ffmpeg-0.6.0-py3-none-macosx_11_0_arm64.whl -o build/mac.zip
echo 'b1ae3173414b5fc5f538a726c4e48ea97edc0d2cdc11f103afee655c463fa742  build/mac.zip' | shasum -a 256 -c -
unzip -p build/mac.zip '*/binaries/ffmpeg-macos-aarch64-v7.1' > "$app/Helpers/ffmpeg"
unzip -p build/mac.zip '*/LICENSE' > "$app/Resources/imageio-LICENSE.txt"
chmod +x "$app/Helpers/ffmpeg"
codesign --force --sign - "$app/Helpers/ffmpeg"
"$app/Helpers/ffmpeg" -L > "$app/Resources/FFmpeg.txt"
cp Info.plist "$app/"
swiftc -O -Xfrontend -diagnostic-style=llvm -swift-version 5 -target arm64-apple-macos13.0 Engine.swift Studio.swift Prisma.swift -o "$app/MacOS/Prisma"
codesign --force --sign - build/Prisma.app
codesign --verify --deep --strict build/Prisma.app
