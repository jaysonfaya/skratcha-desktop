#!/bin/sh
# Checks that the MPC build is unchanged by the SKR_DESKTOP branches: the preprocessed token stream of
# SKRATCHA.cpp and SKRATCHAFEED.cpp (without SKR_DESKTOP) must equal the one of the reference commit.
#   desktop/tools_check_mpc_same.sh <sdk framework dir> <reference repo dir>
set -e
FW="$(cd "$1" && pwd)"; REF="$(cd "$2" && pwd)"; HERE="$(cd "$(dirname "$0")/.." && pwd)"
# compiled from inside each tree with the same relative path, so __FILE__ strings are equal too
norm() { (cd "$1" && g++ -std=c++17 -E -P -I "$FW" -I "$(dirname "$2")" "$2") | tr -s ' \t\n' '\n\n\n' | grep -v '^$'; }
for f in plugin/src/SKRATCHA.cpp feed/src/SKRATCHAFEED.cpp; do
  norm "$REF" "$f" > /tmp/ref.tok
  norm "$HERE" "$f" > /tmp/new.tok
  if cmp -s /tmp/ref.tok /tmp/new.tok; then echo "MPC unveraendert: $f"; else echo "MPC GEAENDERT: $f"; diff /tmp/ref.tok /tmp/new.tok | head -20; exit 1; fi
done
