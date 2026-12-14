#!/bin/bash
#
# Builds and flies the falcon: Control's two-stage rocket, each of its 22 nodes its own program on a StaticBlackboard.
#
# Usage: ./falcon.sh [the vehicle's folder], src_falcon when left out. CXX and CXXFLAGS choose the compiler and add
# flags. NAMESPACE is the name Control builds the vehicle under, which names its shared memory; falcon when left out.
#
# The nodes are generated from src_falcon's YAML, a copy of the files Control builds its own falcon from, with each
# block's code beside its file and the boards in src_falcon/boards. Every board reaches the rocket through the sim
# node, which flies it. This script starts the pad's countdown, the one command the flight takes, then checks what the
# nodes did: the booster must land on its legs and the upper stage must reach orbit.

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$root"

model="$(cd "${1:-$root/src_falcon}" && pwd)"
manifest="$(ls "$model"/*_manifest.yaml | head -1)"
gen=build/falcon/gen
exe=build/falcon/exe
log=build/falcon/log
vehicle=$gen/vehicle.json

# Generate a program for each node, then build them side by side.
python3 tools/gen/vehicle2cpp.py "$manifest" $gen --namespace "${NAMESPACE:-falcon}"
nodes="$(python3 -c "import json; print(' '.join(json.load(open('$vehicle'))['nodes']))")"
mkdir -p $exe $log
rm -f $log/*
builds=()
for node in $nodes; do
	"${CXX:-g++}" -std=c++20 -fno-exceptions -fno-rtti -O1 -g -Wall ${CXXFLAGS:-} -I"$(dirname "$model")" -Isrc -I$gen $gen/$node.cpp src/core/*.cpp -o $exe/$node &
	builds+=($!)
done
for build in "${builds[@]}"; do
	wait "$build"
done
echo "built: $nodes"

pids=()
cleanup() {
	for pid in "${pids[@]}"; do
		kill "$pid" 2>/dev/null || true
	done
	wait 2>/dev/null || true
}
trap cleanup EXIT

command() {
	python3 tools/command.py $vehicle "$@"
}

# Waits until a node has printed a line, for at most so many seconds.
await() {
	local file="$log/$1" what="$2" seconds="$3"
	for second in $(seq 1 "$seconds"); do
		if grep -q "$what" "$file" 2>/dev/null; then
			return 0
		fi
		sleep 1
	done
	echo "gave up waiting for '$what' in $1"
	return 0
}

echo
echo "== start every node, the sim first, which the others' boards talk to"
for node in sim1 $nodes; do
	if [ "$node" = sim1 ] && [ ${#pids[@]} -ne 0 ]; then
		continue
	fi
	$exe/$node > $log/$node.log 2>&1 &
	pids+=($!)
done
await pad1.log "countdown: Idle" 10
await s1_fc.log "flight: Ready" 10
await s2_fc.log "flight: Ready" 10

echo
echo "== start the countdown: five seconds, then the flight runs itself"
python3 tools/listen.py $vehicle sim1 sim_telemetry \
	--devices met,s1.x,s1.z,s1.vx,s1.vz,s1.pitch,s1.prop,s2.x,s2.z,s2.vx,s2.vz,s2.prop,touchdown.speed,touchdown.drift,touchdown.tilt,s1.maxq,s1.destroyed,s2.destroyed,flag.landed,flag.crashed,flag.orbit > $log/telemetry.log &
pids+=($!)
command pad1 cmd.start=true
await s2_fc.log "flight: Orbit" 150
await s1_fc.log "flight: Landed" 60
sleep 1

cleanup
trap - EXIT

echo
echo "== the sim's telemetry, every five seconds"
awk 'NR % 50 == 1' $log/telemetry.log
echo
echo "== what the nodes printed"
for node in $nodes; do
	sed "s/^/[$node] /" $log/$node.log
done

# What the flight must have shown, each line of a list after the one before it.
failed=0
expect() {
	local file="$log/$1" what="$2" last=0 line
	shift 2
	for pattern in "$@"; do
		line="$(awk -v after="$last" -v pattern="$pattern" 'NR > after && index($0, pattern) { print NR; exit }' "$file")"
		if [ -z "$line" ]; then
			echo "MISSING $what: '$pattern'"
			failed=1
			return
		fi
		last=$line
	done
	echo "ok      $what"
}
echo
echo "== checks"
expect pad1.log "pad1 counted down and let the rocket go" "countdown: Idle" "countdown: Counting" "countdown: Ignition" "countdown: Launch" "countdown: Liftoff"
expect s1_fc.log "s1_fc flew the booster up, back and down" "flight: Ready" "flight: Startup" "flight: Ascent" "flight: Meco" "flight: Flip" "flight: EntryBurn" "flight: Descent" "flight: LandingBurn" "flight: Landed"
expect s2_fc.log "s2_fc flew the upper stage to orbit" "flight: Ready" "flight: Ascent" "flight: Coast" "flight: Burn" "flight: Orbit"
expect m1.log "m1, the center engine, burned three times: ascent, entry and landing" \
	"engine: Running" "engine: Shutdown" "engine: Running" "engine: Shutdown" "engine: Running" "engine: Shutdown"
for engine in m2 m3; do
	expect $engine.log "$engine, an inner engine, burned twice: ascent and entry" "engine: Running" "engine: Shutdown" "engine: Running" "engine: Shutdown"
done
for engine in m4 m5 m6 m7 m8 m9; do
	expect $engine.log "$engine, an outer engine, burned for the ascent" "engine: Startup" "engine: Running" "engine: Shutdown" "engine: Off"
done
expect mvac.log "mvac burned the upper stage to orbit" "engine: Startup" "engine: Running" "engine: Shutdown" "engine: Off"
expect s1_mech.log "s1_mech parted the stages and put the legs down" "mech: Mated" "mech: Separating" "mech: Stowed" "mech: Deploying" "mech: Down"
expect s2_mech.log "s2_mech let the fairing go" "fairing: Closed" "fairing: Jettison" "fairing: Open"
for fin in fin1 fin2; do
	expect $fin.log "$fin deployed its fins" "fins: Stowed" "fins: Deploying" "fins: Active"
done
for afts in s1_afts s2_afts; do
	expect $afts.log "$afts armed for the flight and was safed after it, with nothing destroyed" "afts: Safe" "afts: Armed" "afts: Flight" "afts: Safed"
done

# The rocket itself, as the sim last told it.
last="$(tail -1 $log/telemetry.log)"
value() {
	echo "$last" | grep -o "$1=[^ ]*" | cut -d= -f2
}
if [ "$(value flag.landed)" = True ] && [ "$(value flag.crashed)" = False ] && [ "$(value s1.destroyed)" = False ]; then
	echo "ok      the booster landed: $(value touchdown.speed) m/s down, $(value touchdown.drift) m/s across, $(value touchdown.tilt) degrees of tilt, $(value s1.x) m downrange, $(value s1.prop) kg left"
else
	echo "MISSING a landed booster: landed $(value flag.landed), crashed $(value flag.crashed), destroyed $(value s1.destroyed)"
	failed=1
fi
if [ "$(value flag.orbit)" = True ] && [ "$(value s2.destroyed)" = False ]; then
	echo "ok      the upper stage is in orbit: $(value s2.vx) m/s at $(value s2.z) m, $(value s2.prop) kg left"
else
	echo "MISSING an upper stage in orbit: orbit $(value flag.orbit), destroyed $(value s2.destroyed), $(value s2.vx) m/s"
	failed=1
fi

if [ $failed -ne 0 ]; then
	echo "falcon failed"
	exit 1
fi
echo "falcon passed"
