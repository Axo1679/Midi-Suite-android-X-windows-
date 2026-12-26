#!/bin/bash
# Runs the app in the iPad simulator, plays the demo song and takes pictures: into build/shots.
set -euo pipefail
cd "$(dirname "$0")"; bash build.sh simulator; mkdir -p build/shots
id=$(xcrun simctl list devices available -j | python3 -c "
import json,sys
d=[x for l in json.load(sys.stdin)['devices'].values() for x in l if 'iPad Pro' in x['name']]
print(d[-1]['udid'])"); xcrun simctl boot "$id" || true; xcrun simctl bootstatus "$id" -b; xcrun simctl install "$id" "$(cat build/simulator.txt)"
shot() { local name=$1; shift; xcrun simctl terminate "$id" com.midisuite.ios 2>/dev/null || true; xcrun simctl launch "$id" com.midisuite.ios --command=1 "$@"; sleep 14; xcrun simctl io "$id" screenshot "build/shots/$name.png"; if xcrun simctl spawn "$id" launchctl list | grep -q com.midisuite.ios; then echo "$name: running"; else echo "$name: THE APP HAS ENDED"; fi; }
shot player; shot player-again; shot view-3d --command=203; shot graphs --command=205; shot preferences --command=300; shot frame-rate --command=208; shot settings-3d --command=204; shot combine --command=510; shot bit-depth --command=511; shot sf2v2 --command=513; shot sf2v2-eq --command=517; shot omnimidi-lists --command=520; shot omnimidi-settings --command=521; shot about --command=400
cp ~/Library/Logs/DiagnosticReports/MidiSuite*.ips build/shots/ 2>/dev/null || true
# (small copies into the log, so they can be looked at from there)
for f in build/shots/*.png; do j=/tmp/$(basename "$f" .png).jpg; sips -Z 900 -s format jpeg -s formatOptions 45 "$f" --out "$j" >/dev/null 2>&1 || continue; echo "SHOT $(basename "$f" .png)"; base64 -i "$j" | fold -w 3000; echo "SHOTEND"; done
