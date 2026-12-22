#!/usr/bin/env bash
# Full check, run once at the end of a change: every target at 30 and 15 ms, 2 rounds.
# The autocomplete targets (ewlac, ex11ac) need fcitx5 started with VIKEY_FIX_BROWSER naming the test app (electron,imtest);
# without it they are skipped. Exits 1 if any run fails or stops.
set -uo pipefail
cd "$(dirname "$0")"
fail=0
targets=(ghostty gtk4 ewl ex11)
if tr '\0' '\n' < "/proc/$(pgrep -x fcitx5 | head -1)/environ" | grep -q '^VIKEY_FIX_BROWSER=.*imtest'; then targets+=(ewlac ex11ac)
else echo "skip ewlac ex11ac: fcitx5 runs without VIKEY_FIX_BROWSER=electron,imtest"; fi
for t in "${targets[@]}"; do
  f=cases.txt; [[ $t == *ac ]] && f=ac.txt
  for d in 30 15; do
    out=$(python3 -I run.py "$t" "$d" "$f" 2 2>&1); echo "$out" | grep -E "d=$d|STOP|want|got" | head -5
    echo "$out" | awk -v d="d=$d:" '$2 == d { split($3, r, "/"); if (r[1] == r[2] && r[2] > 0) ok = 1 } END { exit !ok }' || fail=1
  done
done
exit $fail
