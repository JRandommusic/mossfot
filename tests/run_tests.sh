#!/bin/sh
set -e
cd "$(dirname "$0")/.."
./build.sh --host
for t in basic fx drums; do app/build/host/mossfot_host app/tests/$t.txt app/build/host; done
