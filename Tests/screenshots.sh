#!/bin/bash
# Opens every screen of a simulator build and saves a picture of each. Needs macOS and pymavlink.
# usage: Tests/screenshots.sh path/to/FlightDeck.app output-folder
set -euo pipefail
app=$1 out=$2 here=$(cd "$(dirname "$0")" && pwd) id=research.flightdeck.mobile
mkdir -p "$out"
work=$(mktemp -d)
sender=
cleanup() {
  if [[ -n $sender ]]; then
    kill "$sender" 2>/dev/null || true
    wait "$sender" 2>/dev/null || true
  fi
  rm -rf "$work"
}
trap cleanup EXIT
python3 "$here/make_flight.py" "$work/mppi.tlog" 1
python3 "$here/make_flight.py" "$work/nmpc.tlog" 1.8
phone=$(xcrun simctl list devices available | grep -E 'iPhone 1[5-7] ?(Pro)? \(' | head -1 | grep -oE '[0-9A-F-]{36}')
xcrun simctl boot "$phone"
xcrun simctl bootstatus "$phone" -b >/dev/null
xcrun simctl status_bar "$phone" override --time 9:41 --batteryState charged --batteryLevel 100
xcrun simctl install "$phone" "$app"
data=$(xcrun simctl get_app_container "$phone" $id data)

shot() { # name, then FLIGHTDECK_ settings
  local name=$1 setting settings=()
  shift
  for setting in "$@"; do settings+=("SIMCTL_CHILD_FLIGHTDECK_$setting"); done
  local opened=$data/tmp/screen-opened
  rm -f "$opened"
  env "${settings[@]}" xcrun simctl launch --terminate-running-process "$phone" $id
  sleep "${wait:-8}"
  xcrun simctl io "$phone" screenshot "$out/$name.png"
  [[ -e $opened ]] || { echo "$name: the app did not open this screen"; exit 1; }
  # The app must still be running.
  [[ $(xcrun simctl spawn "$phone" launchctl list) == *$id* ]] || {
    echo "$name: the app stopped"
    sleep 5  # crash reports take a moment to appear
    cp ~/Library/Logs/DiagnosticReports/FlightDeck* "$out" 2>/dev/null || echo "no crash report"
    exit 1
  }
}
wait=20 shot simulation TAB=0
shot simulation-signals TAB=1
shot sources SOURCES=1
shot log TAB=0 OPEN="$work/mppi.tlog"
shot log-signals TAB=1 OPEN="$work/mppi.tlog"
shot log-no-reference TAB=0 OPEN="$here/../linux/tests/flight.ulg"
shot compare TAB=2 OPEN="$work/nmpc.tlog:$work/mppi.tlog"
shot compare-empty TAB=2

wait_for_marker() {
  local marker=$1
  for ((attempt=0; attempt<60; attempt++)); do
    [[ -e "$data/tmp/$marker" ]] && return 0
    sleep 0.25
  done
  echo "MAVLink check timed out waiting for $marker" >&2
  return 1
}

rm -f "$data/tmp/mavlink-live" "$data/tmp/mavlink-expired"
wait=2 shot waiting TAB=0 MAVLINK=14778 CHECK_MAVLINK=1
python3 "$here/make_flight.py" udp:127.0.0.1:14778 1 &
sender=$!
wait_for_marker mavlink-live
xcrun simctl io "$phone" screenshot "$out/live.png"
kill "$sender"
wait "$sender" || true
sender=
wait_for_marker mavlink-expired
xcrun simctl io "$phone" screenshot "$out/live-expired.png"
