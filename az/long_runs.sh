#!/bin/sh
# The long runs (64 x 6, tetrarch_freeze on, 125 games per iteration,
# evaluation every 5,000 games; az/run_loop.py defaults otherwise: at least
# 40 training steps per iteration, 16 value rows per game, every position
# recorded, a buffer of the newest 15,000 games).
#   az/long_runs.sh any 100000                    any, to the 100,000-game report
#   az/long_runs.sh lower_only 50000              the comparison run
#   az/long_runs.sh any 10000000 --resume --until-hours H
#                                                 any to lower_only's compute hours
# Evaluations sample moves throughout (run_loop.py default since 2026-11-27);
# the two runs above used --eval-temp-plies 8: add it when resuming them.
# Progress tables: az/progress_<jump_capture>.md. Hours are compute hours
# (self-play and training, without the evaluations).
set -e
cd "$(dirname "$0")/.."
jc=$1; until=$2; shift 2
exec .venv/bin/python az/run_loop.py --run-dir az/data/long_$jc --jump-capture $jc --tetrarch-freeze on \
  --channels 64 --blocks 6 --games 125 --until-games $until --stop-file az/data/STOP "$@"
