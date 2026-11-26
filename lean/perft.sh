#!/bin/sh
# Perft from the initial position under the four option combinations, on
# cores 30 and 31 at nice 19. Usage: perft.sh DEPTH
cd "$(dirname "$0")"
d=$1
run() { printf 'options %s %s\nperft %s\nquit\n' $1 $2 $d | taskset -c $3 nice -n 19 .lake/build/bin/tenjiku-lean | tail -1 | sed "s/^/$1 $2 depth $d: /"; }
( run any on 30; run any off 30 ) > results/perft$d.a.txt &
( run lower_only on 31; run lower_only off 31 ) > results/perft$d.b.txt &
wait
cat results/perft$d.a.txt results/perft$d.b.txt > results/perft$d.txt; rm results/perft$d.a.txt results/perft$d.b.txt
