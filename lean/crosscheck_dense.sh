#!/bin/sh
cd "$(dirname "$0")"
for jc in any lower_only; do for fr in on off; do
  python3 crosscheck.py $jc $fr results/dense_${jc}_$fr.txt > results/crossdense_${jc}_$fr.txt 2>&1
done; done
