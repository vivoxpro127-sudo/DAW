#!/bin/bash
# Runs every test, several at once. Use: tools/test.sh [word in the test names]
cd "$(dirname "$0")/.." || exit 1
D=$(mktemp -d); trap 'rm -r "$D"' EXIT
./build/engine_tests --list | grep -i -- "${1:-}" | cut -d' ' -f1 > "$D/list"
xargs -a "$D/list" -P "$(nproc)" -I{} sh -c './build/engine_tests --only {} > "$0/{}.txt" 2>&1 || touch "$0/bad"' "$D"
if [ -n "$VERBOSE" ]; then cat "$D"/*.txt; else grep -hE '^[A-Z]|FAILED|NOT OK' "$D"/*.txt | grep -B1 -E 'FAILED|NOT OK'; fi
echo "$(wc -l < "$D/list") tests run."; if [ -e "$D/bad" ]; then echo "Some FAILED."; exit 1; else echo "All passed."; fi
