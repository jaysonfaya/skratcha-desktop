#!/bin/sh
# Checks that the MPC build is unchanged by the SKR_DESKTOP branches: the preprocessed token stream of
# SKRATCHA.cpp and SKRATCHAFEED.cpp (without SKR_DESKTOP) must equal the one of the reference commit.
#   desktop/tools_check_mpc_same.sh <sdk framework dir> <reference repo dir>
set -e
FW="$1"; REF="$2"; HERE="$(cd "$(dirname "$0")/.." && pwd)"
norm() { g++ -std=c++17 -E -P -I "$FW" -I "$2" "$1" | tr -s ' \t\n' '\n\n\n' | grep -v '^$'; }
for f in plugin/src/SKRATCHA.cpp feed/src/SKRATCHAFEED.cpp; do
  norm "$REF/$f" "$REF/$(dirname $f)" > /tmp/ref.tok
  norm "$HERE/$f" "$HERE/$(dirname $f)" > /tmp/new.tok
  if cmp -s /tmp/ref.tok /tmp/new.tok; then echo "MPC unveraendert: $f"; else echo "MPC GEAENDERT: $f"; diff /tmp/ref.tok /tmp/new.tok | head -20; exit 1; fi
done
