#!/bin/bash
# Runs the app in the iPad simulator, plays the demo song and takes pictures: into build/shots.
set -euo pipefail
cd "$(dirname "$0")"; bash build.sh simulator; mkdir -p build/shots
id=$(xcrun simctl list devices available -j | python3 -c "
import json,sys
d=[x for l in json.load(sys.stdin)['devices'].values() for x in l if 'iPad Pro' in x['name']]
print(d[-1]['udid'])"); xcrun simctl boot "$id" || true; xcrun simctl bootstatus "$id" -b; xcrun simctl install "$id" "$(cat build/simulator.txt)"
shot() { local name=$1; shift; xcrun simctl terminate "$id" com.midisuite.ios 2>/dev/null || true; xcrun simctl launch "$id" com.midisuite.ios --command=1 "$@"; sleep ${WAIT:-13}; xcrun simctl io "$id" screenshot "build/shots/$name.png"; if xcrun simctl spawn "$id" launchctl list | grep com.midisuite.ios >/dev/null; then echo "$name: running"; else echo "$name: THE APP HAS ENDED"; fi; }
shot player; shot view-3d --command=203; shot graphs --command=205; shot memory --command=530; shot video --command=3; WAIT=40 shot video-made --command=900; shot settings-3d --command=204; shot combine --command=510; shot omnimidi-lists --command=520; shot omnimidi-settings --command=521; WAIT=35 shot gpu-cpu --command=909; shot cpu-drawn --command=910; shot effects --command=911; shot graphics --command=912; shot pitch --command=114; shot quality --command=913
# (a song of four million notes: all of it in the page file, then in memory)
WAIT=28 shot page-file --command=914; WAIT=28 shot large --command=915; xcrun simctl spawn "$id" log show --last 3m --style compact --predicate 'eventMessage contains "LARGE"' | tail -3 || true
v="$(xcrun simctl get_app_container "$id" com.midisuite.ios data)/Documents/Videos"; ls -l "$v" || true; for f in "$v"/*.mp4; do echo "VIDEO $f"; file "$f"; mdls -name kMDItemDurationSeconds -name kMDItemPixelHeight -name kMDItemCodecs "$f" || true; qlmanage -t -s 900 -o build/shots "$f" >/dev/null 2>&1 || true; done
cp ~/Library/Logs/DiagnosticReports/MidiSuite*.ips build/shots/ 2>/dev/null || true
# (small copies into the log, so they can be looked at from there)
for f in build/shots/*.png; do j=/tmp/$(basename "$f" .png).jpg; sips -Z 900 -s format jpeg -s formatOptions 45 "$f" --out "$j" >/dev/null 2>&1 || continue; echo "SHOT $(basename "$f" .png)"; base64 -i "$j" | fold -w 3000; echo "SHOTEND"; done
