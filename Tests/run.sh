#!/bin/sh
# Builds the shared core and runs the iPhone decoder checks. Needs a Swift toolchain on macOS or Linux.
set -e
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
for file in core/*.cpp; do
  clang++ -std=c++20 -O1 -c "$file" -o "$out/$(basename "$file").o"
done
if [ "$(uname)" = Darwin ]; then cxx=-lc++; else cxx=-lstdc++; fi
swiftc -I core App/Signals.swift App/FlightPath.swift App/Odometry.swift App/Health.swift \
  App/MAVTelemetry.swift App/FlightLog.swift Tests/*.swift "$out"/*.o "$cxx" -o "$out/check"
"$out/check"
