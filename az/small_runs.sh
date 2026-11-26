#!/bin/sh
# The small pre-run under both jump_capture settings (tetrarch_freeze on),
# one after the other: 10 iterations x 128 games each.
set -e
cd "$(dirname "$0")/.."
for jc in any lower_only; do
  .venv/bin/python az/run_loop.py --run-dir az/data/small_$jc --jump-capture $jc --tetrarch-freeze on \
    --iterations 10 --games 128 "$@"
done
