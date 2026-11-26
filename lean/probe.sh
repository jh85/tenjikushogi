#!/bin/sh
# SFEN probe (v1.7, v1.8): the move-number cases of 11.1 and the 9.3 / no-royal
# cases, in both programs (cores 30-31, nice 19). Writes results/v18_probe.txt.
cd "$(dirname "$0")"
K=8ki7/16/16/16/16/16/16/16/16/16/16/16/16/16/16/7KI8
N=16/16/16/16/16/16/16/16/16/16/16/16/16/16/16/7KI8
run() { taskset -c 30,31 nice -n 19 "$@"; }
{
echo "# SFEN probe after the v1.7 and v1.8 updates. name | ./tenjiku batch | tenjiku-lean"
for c in "1" "10" "27" "1000" "123456789" "999999999" "1000000000" "1234567890" "0" "00" "01" "010" "+1" "-1" "1 7" "1 7 8"; do
  s="$K b - $c"
  r=$(printf 'position sfen %s\nquit\n' "$s" | run ../tenjiku batch | head -1 | cut -c1-40)
  l=$(printf 'position sfen %s\nquit\n' "$s" | run .lake/build/bin/tenjiku-lean | head -1 | cut -c1-40)
  printf '%-14s | %-40s | %s\n' "mvnum '$c'" "$r" "$l"
done
for s in "$N b - 1" "$N w - 1" "16/16/16/16/16/16/16/16/16/16/16/16/16/16/16/16 b - 1"; do
  r=$(printf 'position sfen %s\nstatus\nquit\n' "$s" | run ../tenjiku batch | tail -1 | cut -c1-40)
  l=$(printf 'position sfen %s\nstatus\nquit\n' "$s" | run .lake/build/bin/tenjiku-lean | tail -1 | cut -c1-40)
  printf '%-14s | %-40s | %s\n' "status $(echo $s | cut -c43-)" "$r" "$l"
done
} > results/v18_probe.txt
cat results/v18_probe.txt
