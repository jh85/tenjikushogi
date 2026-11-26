#!/bin/sh
# Depth-5 perft below selected first moves (depth 4 from the position after
# the move), Lean model against ./tenjiku, on cores 30-31 at nice 19.
cd "$(dirname "$0")"
for spec in "any 9m9a" "any 10m10d" "any 11m3e+" "any 7l7k" "lower_only 9m9a" "lower_only 8m16e"; do
  set -- $spec
  printf 'options %s on\nposition startpos moves %s\nperft 4\nquit\n' $1 $2 | taskset -c 31 nice -n 19 .lake/build/bin/tenjiku-lean | tail -1 > /tmp/perft5_lean.$$ &
  ref=$(taskset -c 30 nice -n 19 ../tenjiku --jump-capture $1 perft 4 startpos $2 | sed -n 's/^perft [0-9]* = \([0-9]*\).*/\1/p')
  wait
  echo "$1 $2: ref $ref, lean $(sed 's/perft //' /tmp/perft5_lean.$$)"
done
rm -f /tmp/perft5_lean.$$
