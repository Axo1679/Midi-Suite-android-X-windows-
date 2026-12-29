#!/bin/bash
# Runs the app in the iPad simulator, plays the demo song and takes pictures: into build/shots.
set -euo pipefail
cd "$(dirname "$0")"; bash build.sh simulator; mkdir -p build/shots
id=$(xcrun simctl list devices available -j | python3 -c "
import json,sys
d=[x for l in json.load(sys.stdin)['devices'].values() for x in l if 'iPad Pro' in x['name']]
print(d[-1]['udid'])"); xcrun simctl boot "$id" || true; xcrun simctl bootstatus "$id" -b; xcrun simctl install "$id" "$(cat build/simulator.txt)"
# (GitHub ends this step after 15 minutes, and its Macs can be slow: what matters most comes first, and what there is no time for is left out)
shot() {
    local name=$1; shift; if [ $SECONDS -gt ${MOST:-690} ]; then echo "$name: left out, there was no time"; return; fi
    xcrun simctl terminate "$id" com.midisuite.ios 2>/dev/null || true; xcrun simctl launch "$id" com.midisuite.ios --command=1 "$@"; sleep ${WAIT:-13}; xcrun simctl io "$id" screenshot "build/shots/$name.png" >/dev/null 2>&1 || true
    if xcrun simctl spawn "$id" launchctl list | grep com.midisuite.ios >/dev/null; then echo "$name: running"; else echo "$name: THE APP HAS ENDED"; fi
    # (a small copy into the log, so it can be looked at from there)
    local j="/tmp/$name.jpg"; if sips -Z 900 -s format jpeg -s formatOptions 45 "build/shots/$name.png" --out "$j" >/dev/null 2>&1; then echo "SHOT $name"; base64 -i "$j" | fold -w 3000; echo "SHOTEND"; fi
}
shot player
# (a song of four million notes: all of it in the page file, then in memory)
WAIT=40 shot page-file --command=914; WAIT=40 shot large --command=915; xcrun simctl spawn "$id" log show --last 4m --style compact --predicate 'eventMessage contains "LARGE"' | tail -3 || true
shot quality --command=913; shot effects --command=911; shot view-3d --command=203; WAIT=40 shot video-made --command=900; xcrun simctl spawn "$id" log show --last 2m --style compact --predicate 'eventMessage contains "VIDEO"' | tail -4 || true; WAIT=35 shot gpu-cpu --command=909; shot graphics --command=912; shot cpu-drawn --command=910
shot ticks --command=210; shot both --command=211; shot front --command=213; shot falls --command=214; shot neon --command=215; shot synthesia-3d --command=218; shot synthesia-settings --command=219; shot graphs --command=205; shot pitch --command=114; shot memory --command=530; shot combine --command=510; shot omnimidi-settings --command=521; shot omnimidi-lists --command=520; shot settings-3d --command=204; shot video --command=3
# (a crash on purpose, for the crash log)
xcrun simctl terminate "$id" com.midisuite.ios 2>/dev/null || true; xcrun simctl launch "$id" com.midisuite.ios --command=920 || true; sleep 12; xcrun simctl launch "$id" com.midisuite.ios || true; sleep 6; xcrun simctl io "$id" screenshot build/shots/crash-log.png >/dev/null 2>&1 || true; echo "CRASH LOG"; cat "$(xcrun simctl get_app_container "$id" com.midisuite.ios data)/Documents/Crash log.txt" || true
v="$(xcrun simctl get_app_container "$id" com.midisuite.ios data)/Documents/Videos"; ls -l "$v" || true; for f in "$v"/*.mp4; do echo "VIDEO $f"; file "$f"; mdls -name kMDItemDurationSeconds -name kMDItemPixelHeight -name kMDItemCodecs "$f" || true; done
cp ~/Library/Logs/DiagnosticReports/MidiSuite*.ips build/shots/ 2>/dev/null || true
