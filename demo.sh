#!/bin/bash
#
# Builds and flies the demo: Control's small rocket, each of its six nodes its own program on a StaticBlackboard.
#
# Usage: ./demo.sh [the vehicle's folder], src_demo when left out. CXX and CXXFLAGS choose the compiler and add flags.
# NAMESPACE is the name Control builds the vehicle under, which names its shared memory; demo when left out.
#
# The nodes are generated from src_demo's YAML, a copy of the files Control builds its own demo from, with each block's
# code beside its file. This script commands them as an operator would, the three commands Control's own demo sends,
# then checks what the nodes did.

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$root"

model="$(cd "${1:-$root/src_demo}" && pwd)"
manifest="$(ls "$model"/*_manifest.yaml | head -1)"
gen=build/demo/gen
exe=build/demo/exe
log=build/demo/log
vehicle=$gen/vehicle.json

# Generate a program for each node, then build them side by side.
python3 tools/gen/vehicle2cpp.py "$manifest" $gen --namespace "${NAMESPACE:-demo}"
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

echo
echo "== start every node"
declare -A node_pid
for node in $nodes; do
	$exe/$node > $log/$node.log 2>&1 &
	node_pid[$node]=$!
	pids+=($!)
done
sleep 2

echo
echo "== override a value as an operator, then release it: fc1's barometer pressure"
watch_pressure() {
	python3 tools/listen.py $vehicle fc1 fc_telemetry --frames 1 --timeout 5 \
		--devices baro.pressure,baro.pressure_ctrl,baro.pressure_operator,baro.pressure_override | tee -a $log/override.log
}
command fc1 baro.pressure_operator=5 baro.pressure_override=true
sleep 0.5
watch_pressure
command fc1 baro.pressure_override=false
sleep 0.5
watch_pressure

echo
echo "== arm the pyro board and the pad"
command pyro1 cmd.arm=true
command pad1 cmd.arm=true
sleep 1

echo
echo "== launch: the pad counts down five seconds, then the flight runs itself"
python3 tools/listen.py $vehicle fc1 fc_telemetry \
	--devices flight.current_state,fc_gnc1.nav.altitude,fc_gnc1.stats.apogee,fc_gnc1.nav.angle.pitch,gnc.gimbal.pitch,motor1.axis.position > $log/telemetry.log &
pids+=($!)
command pad1 cmd.launch=true
for second in $(seq 1 90); do
	if grep -q "flight: Landed" $log/fc1.log; then
		break
	fi
	sleep 1
done
sleep 1

echo
echo "== stop the pad: fc1's pad_link_lost alarm"
kill "${node_pid[pad1]}"
sleep 2

cleanup
trap - EXIT

echo
echo "== fc1's telemetry, every two seconds"
awk 'NR % 20 == 1' $log/telemetry.log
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
expect override.log "an override replaced fc1's barometer pressure, and its release restored what was computed" \
	"baro.pressure=5.00 baro.pressure_ctrl=101325.00 baro.pressure_operator=5.00 baro.pressure_override=True" \
	"baro.pressure=101325.00 baro.pressure_ctrl=101325.00 baro.pressure_operator=5.00 baro.pressure_override=False"
expect fc1.log "fc1's flight ran from the pad to landed" "flight: Pad" "flight: Ready" "flight: Armed" "flight: Ignition" "flight: Boost" "flight: Coast" "flight: Descent" "flight: Landed"
expect pad1.log "pad1 armed, counted down and ignited" "launch: Armed" "launch: Countdown" "launch: Ignition" "launch: Cooldown"
expect pyro1.log "pyro1 armed, fired the igniter and was spent" "seq: Armed" "seq: Firing" "igniter fired" "seq: Spent"
expect motor1.log "motor1 homed, tracked during the burn, then held" "drive: Homing" "drive: Ready" "drive: Active" "drive: Safe"
expect motor2.log "motor2 homed, tracked during the burn, then held" "drive: Homing" "drive: Ready" "drive: Active" "drive: Safe"
expect fc1.log "fc1 alarmed past apogee, on navigation from fc_gnc1" "flight: Coast" "alarm.falling = true"
expect fc1.log "fc1 alarmed when the pad stopped" "flight: Landed" "alarm.pad_link_lost = true"
# The control task steered: its gimbal command moved a motor, and the pitch stayed near guidance's three degrees.
largest() {
	grep -o "$1=[-0-9.]*" $log/telemetry.log | cut -d= -f2 | tr -d - | sort -n | tail -1
}
gimbal="$(largest gnc.gimbal.pitch)"
motor="$(largest motor1.axis.position)"
pitch="$(largest fc_gnc1.nav.angle.pitch)"
if python3 -c "import sys; sys.exit(0 if float('${gimbal:-0}') > 1 and float('${motor:-0}') > 1 and float('${pitch:-99}') < 5 else 1)"; then
	echo "ok      fc1's control task steered: gimbal command to ${gimbal}, motor1 to ${motor}, pitch within ${pitch}"
else
	echo "MISSING steering by fc1's control task: gimbal command ${gimbal:-none}, motor1 ${motor:-none}, pitch ${pitch:-none}"
	failed=1
fi
apogee="$(grep -o 'fc_gnc1.stats.apogee=[0-9.]*' $log/telemetry.log | cut -d= -f2 | sort -n | tail -1)"
if python3 -c "import sys; sys.exit(0 if 300 < float('${apogee:-0}') < 450 else 1)"; then
	echo "ok      the rocket flew to ${apogee} m"
else
	echo "MISSING an apogee between 300 and 450 m, got ${apogee:-none}"
	failed=1
fi

if [ $failed -ne 0 ]; then
	echo "demo failed"
	exit 1
fi
echo "demo passed"
