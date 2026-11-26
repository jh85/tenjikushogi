#!/bin/sh
# v1.6 rerun: AZ encoder test, mutation check, cross-checks, perft 4.
# Everything on cores 30-31 at nice 19.
cd "$(dirname "$0")/.."
P="taskset -c 30,31 nice -n 19"
echo "== az_encode_test"; $P make -s tests/az_encode_test && $P ./tests/az_encode_test | tail -2
echo "== mutation_check"; $P python3 tests/mutation_check.py -j 2 2>&1 | tail -8
cd lean
echo "== crosscheck sample"; ./crosscheck_all.sh; for f in results/cross_*.txt; do tail -1 $f; done
echo "== crosscheck dense"; ./crosscheck_dense.sh; for f in results/crossdense_*.txt; do tail -1 $f; done
echo "== perft 4"; ./perft.sh 4; cat results/perft4.txt
