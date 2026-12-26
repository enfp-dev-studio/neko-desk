#!/usr/bin/env bash
# Builds build/Neko Desk.app (Apple silicon + Intel, macOS 13 or later).
set -euo pipefail
cd "$(dirname "$0")"

APP="build/Neko Desk.app"
VERSION=1.0.0
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources" build/obj

python3 tools/gen_motion.py assets/motion.json build/motion_data.h
compile() {
    local arch=$1 target="$1-apple-macos13.0" unit
    for unit in neko keys neko_text; do
        clang++ -std=c++17 -O2 -Wall -Wextra -target "$target" -Ibuild -c "core/$unit.cpp" -o "build/obj/$unit-$arch.o"
    done
    swiftc -swift-version 5 -O -target "$target" -import-objc-header core/neko.h mac/*.swift build/obj/{neko,keys,neko_text}-"$arch".o \
        -lc++ -o "build/obj/NekoDesk-$arch"
}
compile arm64 & arm=$!
compile x86_64 & intel=$!
wait $arm
wait $intel
lipo -create build/obj/NekoDesk-arm64 build/obj/NekoDesk-x86_64 -output "$APP/Contents/MacOS/NekoDesk"
strip -x "$APP/Contents/MacOS/NekoDesk"

sed "s/@VERSION@/$VERSION/" mac/Info.plist > "$APP/Contents/Info.plist"
mkdir -p build/AppIcon.iconset
for size in 16 32 128 256 512; do
    sips -z $size $size assets/icon/app-1024.png --out build/AppIcon.iconset/icon_${size}x$size.png > /dev/null
    sips -z $((size * 2)) $((size * 2)) assets/icon/app-1024.png --out "build/AppIcon.iconset/icon_${size}x$size@2x.png" > /dev/null
done
cp assets/icon/app-16.png build/AppIcon.iconset/icon_16x16.png # drawn for these sizes: just the face
cp assets/icon/app-32.png build/AppIcon.iconset/icon_16x16@2x.png
cp assets/icon/app-32.png build/AppIcon.iconset/icon_32x32.png
iconutil -c icns build/AppIcon.iconset -o "$APP/Contents/Resources/AppIcon.icns"
cp -R assets LICENSE "$APP/Contents/Resources/"
swiftc -O tools/pack_cels.swift -o build/obj/pack_cels
build/obj/pack_cels "$APP/Contents/Resources/assets"
for lang in ko en ja; do mkdir -p "$APP/Contents/Resources/$lang.lproj"; done
codesign --force --sign "${NEKO_SIGN_IDENTITY:--}" ${NEKO_SIGN_IDENTITY:+--timestamp} --options runtime "$APP"
rm -rf build/obj build/AppIcon.iconset
echo "$PWD/$APP"
