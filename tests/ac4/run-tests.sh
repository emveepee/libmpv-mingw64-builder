#!/usr/bin/env bash
# run-tests.sh <ac4test built with ASan/UBSan> <folder with sample.ac4 and sample_ac4_level4.mp4>
# Extra files in the folder are also decoded; they must not crash the decoder.
set -uo pipefail
t="$1"; dir="$2"; fail=0
export ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1

out="$("$t" "$dir/sample.ac4" 2>&1)"; rc=$?; echo "$out"
if [[ $rc -ne 0 ]] || ! grep -q 'frames 19, decode errors 0, bad frames 0' <<<"$out" \
   || grep -q 'peak 0.000' <<<"$out"; then
  echo "FAIL: clean decode"; fail=1
fi

for f in "$dir"/*; do
  timeout 600 "$t" "$f" >/tmp/ac4.log 2>&1 || { echo "FAIL: $f"; tail -n 30 /tmp/ac4.log; fail=1; }
done

runs=0
for f in "$dir/sample.ac4" "$dir/sample_ac4_level4.mp4"; do
  for mode in zero flip trunc noise; do
    for seed in $(seq 1 "${SEEDS:-150}"); do
      runs=$((runs + 1))
      if ! DAMAGE=$mode RATE=300 SEED=$seed timeout 60 "$t" "$f" >/tmp/ac4.log 2>&1; then
        echo "FAIL: $(basename "$f") DAMAGE=$mode SEED=$seed"; tail -n 20 /tmp/ac4.log; fail=1
      fi
    done
  done
done
echo "$runs damaged runs done"
[[ $fail -eq 0 ]] && echo PASS
exit $fail
