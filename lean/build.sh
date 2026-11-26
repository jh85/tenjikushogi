#!/bin/sh
# Builds on two cores at the lowest priority (the AlphaZero runs have the rest).
cd "$(dirname "$0")"
exec taskset -c 30,31 nice -n 19 env LEAN_NUM_THREADS=2 lake build "$@"
