#!/bin/sh
# compila Mossfot con fm1-base: ./build.sh [--host | --web | --release X.Y]
cd "$(dirname "$0")" && exec python3 base/tools/build.py app "$@"
