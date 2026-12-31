#!/bin/sh
# Reproduces the numbers and the time series of docs/temperature-control.md.
# Needs a C++17 compiler and python3 (standard library only).
set -e
cd "$(dirname "$0")"
FW=../../..
mkdir -p build ../results

c++ -O2 -std=c++17 fir.cpp -o build/fir
c++ -O2 -std=c++17 dist.cpp -o build/dist
# response of the sensor to the heater, from the idle parts of the recordings
build/fir > ../results/response.log
# cooling of a brew (recording shot5.csv, 1338 s - 1420 s)
build/dist ../data/shot5.csv 1338 1420 > brewload.txt 2> ../results/brewload.log

build_sim() { name=$1; shift; c++ -O2 -std=c++17 "$@" sim.cpp -o build/sim_$name; }
build_sim pid       -DCTL_PID -Ipid_reference pid_reference/heatercontrol.cpp
build_sim pid_sharp -DCTL_PID -DCONTROL_KP=0.13f -DCONTROL_KD=0.8f -Ipid_reference pid_reference/heatercontrol.cpp
build_sim pid_soft  -DCTL_PID -DCONTROL_KP=0.05f -DCONTROL_KD=0.3f -Ipid_reference pid_reference/heatercontrol.cpp
build_sim predictor -DCTL_PREDICTOR -Ipid_reference
build_sim observer  -I$FW $FW/heatercontrol.cpp

for name in pid pid_sharp pid_soft predictor observer; do
  build/sim_$name table > ../results/table_$name.csv
  build/sim_$name trace ../results/trace_$name.csv
  echo "== $name"; cat ../results/table_$name.csv
done

python3 plot.py
