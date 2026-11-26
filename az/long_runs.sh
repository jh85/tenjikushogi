#!/bin/sh
# The long runs (64 x 6, tetrarch_freeze on, 125 games per iteration,
# evaluation every 5,000 games; az/run_loop.py defaults otherwise).
#   az/long_runs.sh any 20000          first part of the any run
#   az/long_runs.sh any 50000 --resume the rest
#   az/long_runs.sh lower_only 50000   the comparison run
# Progress tables: az/progress_<jump_capture>.md.
set -e
cd "$(dirname "$0")/.."
jc=$1; until=$2; shift 2
exec .venv/bin/python az/run_loop.py --run-dir az/data/long_$jc --jump-capture $jc --tetrarch-freeze on \
  --channels 64 --blocks 6 --games 125 --until-games $until --stop-file az/data/STOP "$@"
