#!/bin/bash
#
# Grows the falcon and flies it: src_falcon's booster made again for each of several cores, each with a monitor, a
# power controller and a recorder more, and every node its own program on a StaticBlackboard.
#
# Usage: ./stress.sh [cores] [options of tools/stress/grow.py], twelve cores when left out, which is 234 nodes. CXX
# and CXXFLAGS choose the compiler and add flags. NAMESPACE names the vehicle's shared memory; falcon when left out.
# JOBS is how many nodes build at once, one for each processor when left out.
#
# tools/stress/grow.py writes the grown rocket's YAML into build/stress/src_falcon, and the nodes are generated from
# that. Every board reaches the rocket through the sim node, which flies it. This script starts the pad's countdown,
# the one command the flight takes, then checks what the nodes did: every core must land on its legs and the upper
# stage must reach orbit. It uses the addresses and the sim's port ./falcon.sh does, so the two cannot fly at once.

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$root"

count=12
if [ $# -gt 0 ] && [ "${1#-}" = "$1" ]; then
	count="$1"
	shift
fi
model=build/stress/src_falcon
gen=build/stress/gen
exe=build/stress/exe
obj=build/stress/obj
log=build/stress/log
vehicle=$gen/vehicle.json

# Write the grown rocket's model, generate a program for each node, then build them, a few side by side.
python3 tools/stress/grow.py src_falcon $model --cores "$count" "$@"
manifest="$(ls $model/*_manifest.yaml | head -1)"
rm -rf $gen
python3 tools/gen/vehicle2cpp.py "$manifest" $gen --namespace "${NAMESPACE:-falcon}"
nodes="$(python3 -c "import json; print(' '.join(json.load(open('$vehicle'))['nodes']))")"
mkdir -p $exe $log $obj
rm -f $log/* $exe/*
flags="-std=c++20 -fno-exceptions -fno-rtti -O1 -g -Wall ${CXXFLAGS:-}"
for source in src/core/*.cpp; do
	"${CXX:-g++}" $flags -Isrc -c $source -o $obj/"$(basename $source .cpp)".o
done
for node in $nodes; do
	while [ "$(jobs -rp | wc -l)" -ge "${JOBS:-$(nproc)}" ]; do
		wait -n || true
	done
	"${CXX:-g++}" $flags -I"$(dirname $model)" -Isrc -I$gen $gen/$node.cpp $obj/*.o -o $exe/$node &
done
wait
for node in $nodes; do
	if [ ! -x $exe/$node ]; then
		echo "$node did not build"
		exit 1
	fi
done
echo "built $(echo $nodes | wc -w) nodes: $nodes"

# The rocket's parts, by the names its nodes go by: a letter for each core, and the upper stage's engines.
cores="$(for node in $nodes; do case $node in s2_fc) ;; *_fc) echo "${node%_fc}" ;; esac; done)"
vacuums="$(for node in $nodes; do case $node in mvac*) echo "$node" ;; esac; done)"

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
for core in $cores; do
	await ${core}_fc.log "flight: Ready" 10
done
await s2_fc.log "flight: Ready" 10

echo
echo "== start the countdown: five seconds, then the flight runs itself"
devices=met,s2.x,s2.z,s2.vx,s2.vz,s2.prop,s2.destroyed,flag.landed,flag.crashed,flag.orbit
index=0
for core in $cores; do
	for device in x z vx vz pitch prop maxq destroyed landed; do
		devices+=",core.$device[$index]"
	done
	devices+=",touchdown.speed[$index],touchdown.drift[$index],touchdown.tilt[$index]"
	index=$((index + 1))
done
python3 tools/listen.py $vehicle sim1 sim_telemetry --devices "$devices" > $log/telemetry.log &
pids+=($!)
command pad1 cmd.start=true
await s2_fc.log "flight: Orbit" 150
for core in $cores; do
	await ${core}_fc.log "flight: Landed" 60
done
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

echo
echo "== alarms raised, and how many nodes raised each"
grep -h "alarm\..* = true" $log/*.log | awk '{ print $4 }' | sort | uniq -c || true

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
for core in $cores; do
	expect ${core}_fc.log "${core}_fc flew its core up, back and down" "flight: Ready" "flight: Startup" "flight: Ascent" "flight: Meco" "flight: Flip" "flight: EntryBurn" "flight: Descent" "flight: LandingBurn" "flight: Landed"
	expect ${core}m1.log "${core}m1, the center engine, burned three times: ascent, entry and landing" \
		"engine: Running" "engine: Shutdown" "engine: Running" "engine: Shutdown" "engine: Running" "engine: Shutdown"
	for engine in ${core}m2 ${core}m3; do
		expect $engine.log "$engine, an inner engine, burned twice: ascent and entry" "engine: Running" "engine: Shutdown" "engine: Running" "engine: Shutdown"
	done
	for engine in ${core}m4 ${core}m5 ${core}m6 ${core}m7 ${core}m8 ${core}m9; do
		expect $engine.log "$engine, an outer engine, burned for the ascent" "engine: Startup" "engine: Running" "engine: Shutdown" "engine: Off"
	done
	expect ${core}_mech.log "${core}_mech let the stack go and put the legs down" "mech: Mated" "mech: Separating" "mech: Stowed" "mech: Deploying" "mech: Down"
	for fin in ${core}fin1 ${core}fin2; do
		expect $fin.log "$fin deployed its fins" "fins: Stowed" "fins: Deploying" "fins: Active"
	done
	expect ${core}_afts.log "${core}_afts armed for the flight and was safed after it, with nothing destroyed" "afts: Safe" "afts: Armed" "afts: Flight" "afts: Safed"
	if [ -e $log/${core}_mon.log ]; then
		expect ${core}_mon.log "${core}_mon watched its core's engines while it flew" "watch: Idle" "watch: Watching" "watch: Done"
		expect ${core}_pwr.log "${core}_pwr put its core on its battery for the flight" "bus: Ground" "bus: Internal" "bus: Safing" "bus: Safed"
		expect ${core}_rec.log "${core}_rec recorded the flight" "record: Idle" "record: Recording" "record: Done"
	fi
done
expect s2_fc.log "s2_fc flew the upper stage to orbit" "flight: Ready" "flight: Ascent" "flight: Coast" "flight: Burn" "flight: Orbit"
for engine in $vacuums; do
	expect $engine.log "$engine burned the upper stage to orbit" "engine: Startup" "engine: Running" "engine: Shutdown" "engine: Off"
done
expect s2_mech.log "s2_mech let the fairing go" "fairing: Closed" "fairing: Jettison" "fairing: Open"
expect s2_afts.log "s2_afts armed for the flight and was safed after it, with nothing destroyed" "afts: Safe" "afts: Armed" "afts: Flight" "afts: Safed"

# The rocket itself, as the sim last told it.
last="$(tail -1 $log/telemetry.log)"
value() {
	echo "$last" | tr ' ' '\n' | grep -F "$1=" | head -1 | cut -d= -f2
}
index=0
for core in $cores; do
	if [ "$(value "core.landed[$index]")" = True ] && [ "$(value "core.destroyed[$index]")" = False ]; then
		echo "ok      core $core landed: $(value "touchdown.speed[$index]") m/s down, $(value "touchdown.drift[$index]") m/s across, $(value "touchdown.tilt[$index]") degrees of tilt, $(value "core.x[$index]") m downrange, $(value "core.prop[$index]") kg left"
	else
		echo "MISSING core $core landed: landed $(value "core.landed[$index]"), destroyed $(value "core.destroyed[$index]")"
		failed=1
	fi
	index=$((index + 1))
done
if [ "$(value flag.landed)" != True ] || [ "$(value flag.crashed)" != False ]; then
	echo "MISSING every core landed: landed $(value flag.landed), crashed $(value flag.crashed)"
	failed=1
fi
if [ "$(value flag.orbit)" = True ] && [ "$(value s2.destroyed)" = False ]; then
	echo "ok      the upper stage is in orbit: $(value s2.vx) m/s at $(value s2.z) m, $(value s2.prop) kg left"
else
	echo "MISSING an upper stage in orbit: orbit $(value flag.orbit), destroyed $(value s2.destroyed), $(value s2.vx) m/s"
	failed=1
fi

if [ $failed -ne 0 ]; then
	echo "stress failed"
	exit 1
fi
echo "stress passed"
