#!/usr/bin/env bash
# Quick check after each change: one target, one round, 30 ms per key. Usage: smoke.sh [target]   (default ex11)
set -euo pipefail
cd "$(dirname "$0")"
python3 -I run.py "${1:-ex11}" 30 cases.txt 1
