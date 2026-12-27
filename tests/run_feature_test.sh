#!/bin/sh
# Runs feature_test against a local HTTP server serving tests/www.
# Usage: run_feature_test.sh <feature_test_binary> <source_dir>
set -e

BIN="$1"
SRC="$2"

cd "$SRC/tests/www"
python3 -m http.server 18723 --bind 127.0.0.1 >/dev/null 2>&1 &
SERVER_PID=$!
trap 'kill $SERVER_PID 2>/dev/null' EXIT
sleep 1

"$BIN" "$SRC/tests/page.html" "http://127.0.0.1:18723/img.png"
