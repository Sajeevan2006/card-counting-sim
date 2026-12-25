#!/bin/sh
# Runs every study and writes results/*.csv. Each run already uses all cores, so they go in turn.
# The confirmation runs use a seed that no other study has touched.
set -e
cd "$(dirname "$0")"
make -s -j8 all
for s in $(./build/bjsim list); do
  if [ "$s" = confirm ]; then seed=99; else seed=1; fi
  ./build/bjsim exp "$s" --seed $seed "$@"
done
