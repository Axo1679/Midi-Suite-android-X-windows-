#!/bin/bash
# Builds the iPad and iPhone app on a Mac with Xcode: ./build.sh device | simulator. No Xcode project and no signing: Sideloadly or AltStore signs it.
set -euo pipefail
cd "$(dirname "$0")"; kind=${1:-device}; out=$PWD/build/$kind-$(date +%s); mkdir -p "$out/obj"        # (a new folder each time: nothing is ever deleted)
if [ "$kind" = device ]; then app=$out/Payload/MidiSuite.app; sdk=iphoneos; version=-miphoneos-version-min; arch=arm64; else app=$out/MidiSuite.app; sdk=iphonesimulator; version=-mios-simulator-version-min; arch=$(uname -m); fi
mkdir -p "$app"
flags=(-arch "$arch" -isysroot "$(xcrun --sdk $sdk --show-sdk-path)" -std=c++17 -O3 -ffp-contract=off -fobjc-arc -fvisibility=hidden -DNDEBUG -DGLES_SILENCE_DEPRECATION -Wall -Wno-deprecated-declarations -Wno-missing-braces)
frameworks=(); for f in UIKit Foundation QuartzCore OpenGLES AVFoundation AudioToolbox CoreGraphics CoreText CoreMedia CoreVideo Metal; do frameworks+=(-framework $f); done
build() {       # (the oldest iOS it is for)
    local pids=() objects=() f o p; for f in core/*.cpp app/*.mm; do o=$out/obj/$(basename "$f").o; objects+=("$o"); xcrun --sdk $sdk clang++ "${flags[@]}" "$version=$1" -c "$f" -o "$o" & pids+=($!); done
    for p in "${pids[@]}"; do wait "$p" || return 1; done
    xcrun --sdk $sdk clang++ "${flags[@]}" "$version=$1" "${objects[@]}" "${frameworks[@]}" -lz -Wl,-dead_strip -o "$app/MidiSuite"
}
if [ "$kind" = simulator ]; then oldest=14.0; build $oldest; else oldest=10.0; if ! build $oldest; then echo "This Xcode can't build for iOS 10: trying iOS 12"; oldest=12.0; build $oldest; fi; fi
xcrun strip -x "$app/MidiSuite"
# (iPadOS gives its Liquid Glass to apps made with its version 26 or later: this Mac's tools may be older, and the app looks for the newer parts itself)
if [ "$kind" = device ]; then xcrun vtool -set-version-min ios "$oldest" 26.0 -replace -output "$out/newer" "$app/MidiSuite" && mv "$out/newer" "$app/MidiSuite" && chmod +x "$app/MidiSuite" || echo "The version mark could not be set"; fi
sed "s/MINIMUM/$oldest/" res/Info.plist > "$app/Info.plist"; plutil -convert binary1 "$app/Info.plist"; printf 'APPL????' > "$app/PkgInfo"
xcrun ibtool --compile "$app/LaunchScreen.storyboardc" res/LaunchScreen.storyboard --minimum-deployment-target 12.0
cp res/icons/*.png res/about.txt ../assets/aura.raw res/synthesia-*.bin ../assets/TimGM6mb.sf2 "$app/"; cp ../assets/demo.mid "$app/Godowsky - Study of Chopin Etude Op. 10, No. 1.mid"
if [ "$kind" = device ]; then
    (cd "$out" && zip -qry -X MidiSuite.ipa Payload); cp "$out/MidiSuite.ipa" build/MidiSuite.ipa; ls -l build/MidiSuite.ipa; xcrun vtool -show-build "$app/MidiSuite" || true
else codesign -s - -f "$app"; echo "$app" > build/simulator.txt; fi
