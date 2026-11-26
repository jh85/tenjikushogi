#!/bin/sh
# v1.7 rerun: C++ tests, AZ encoder test, mutation check, Lean build with
# regression tests, cross-checks, perft 4, symmetry test, SFEN probe.
# The whole script runs on cores 30-31 at nice 19 (children inherit both).
# Does not build or run tenjiku-az or tests/az_test.py.
if [ -z "$PINNED" ]; then PINNED=1 exec taskset -c 30,31 nice -n 19 env PINNED=1 "$0" "$@"; fi
cd "$(dirname "$0")/.."
echo "== make test"; make -s test > lean/results/cpp_tests_v17.txt 2>&1; echo "exit $?"; grep -i "fail" lean/results/cpp_tests_v17.txt | tail -6
echo "== az_encode_test"; make -s tests/az_encode_test && ./tests/az_encode_test | tail -2
echo "== mutation_check"; python3 tests/mutation_check.py -j 2 2>&1 | tail -3
cd lean
echo "== lean build (model, regression tests, proofs)"; ./build.sh 2>&1 | grep -E "error|Build completed"
echo "== crosscheck sample"; ./crosscheck_all.sh; for f in results/cross_*.txt; do tail -1 $f; done
echo "== crosscheck dense"; ./crosscheck_dense.sh; for f in results/crossdense_*.txt; do tail -1 $f; done
echo "== perft 4"; ./perft.sh 4; cat results/perft4.txt
echo "== symcheck"; python3 symcheck.py | tail -1
echo "== probe"; ./probe.sh > /dev/null; tail -3 results/v18_probe.txt
