#!/usr/bin/env bash
# Free, local replacement for GitHub Actions (switched off 16 Dec 2026: Tony
# won't pay for CI minutes). Run it in your own container before you open or
# update a PR, and paste its last lines into the PR's Proof section.
#
#   .github/local-ci.sh            # everything (sim on GCC+Clang, all libs/tools, Python tools)
#   .github/local-ci.sh Libs/UI    # just these libs/tools (plus nothing else)
#
# MSVC is checked on Tony's PC through Slice's runner queue, not here.
set -u
# pipefail: a failing test before a '| tail' must still fail the run (it didn't before 16 Dec).
set -o pipefail
cd "$(git rev-parse --show-toplevel)"
fail=0
jobs=$(nproc 2>/dev/null || echo 4)
note() { printf '\n== %s\n' "$*"; }

if [ $# -eq 0 ]; then
  for cxx in g++ clang++; do
    command -v "$cxx" >/dev/null || { echo "skip $cxx (not installed)"; continue; }
    note "sim ($cxx)"
    b="build-ci-sim-$cxx"
    cmake -S . -B "$b" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER="$cxx" >/dev/null &&
      cmake --build "$b" -j"$jobs" >/dev/null && "./$b/its_history_tests" | tail -1 || { echo "FAIL sim ($cxx)"; fail=1; continue; }
    : > "hashes-$cxx.txt"
    for seed in 1 2 3; do
      for policy in family saboteur ownfather mixed; do
        h=$("./$b/its_history_runner" --seed $seed --lives 4 --policy $policy | grep "State hash" | awk '{print $3}')
        echo "seed=$seed policy=$policy $h" >> "hashes-$cxx.txt"
      done
      h=$("./$b/its_history_runner" --seed $seed --lives 3 --policy mixed --narrative Data/Narrative --likeness | grep "State hash" | awk '{print $3}')
      echo "seed=$seed narrative+likeness $h" >> "hashes-$cxx.txt"
    done
  done
  if [ -f hashes-g++.txt ] && [ -f hashes-clang++.txt ]; then
    note "determinism"
    if diff -u hashes-g++.txt hashes-clang++.txt; then echo "GCC = Clang on $(wc -l < hashes-g++.txt) runs"; else echo "FAIL: GCC and Clang disagree"; fail=1; fi
  fi
  rm -f hashes-g++.txt hashes-clang++.txt
  set -- Libs/*/ Tools/*/
fi

for d in "$@"; do
  d=${d%/}
  [ -f "$d/CMakeLists.txt" ] || continue
  note "$d"
  b="build-ci-$(echo "$d" | tr / -)"
  cmake -S "$d" -B "$b" -DCMAKE_BUILD_TYPE=Release >/dev/null && cmake --build "$b" -j"$jobs" >/dev/null &&
    { ctest --test-dir "$b" --output-on-failure --no-tests=error > "$b/ctest.log" 2>&1 && tail -3 "$b/ctest.log"; } ||
    { tail -40 "$b/ctest.log" 2>/dev/null; echo "FAIL $d"; fail=1; }
done

if [ -d SourceArt/Town/Tools/tests ]; then
  note "Town tools"
  python3 -m unittest discover SourceArt/Town/Tools/tests 2>&1 | tail -1 && python3 SourceArt/Town/Tools/towngen.py --check | tail -1 || { echo "FAIL Town tools"; fail=1; }
fi

note "result"
[ $fail -eq 0 ] && echo "LOCAL CI PASSED at $(git rev-parse --short HEAD)" || echo "LOCAL CI FAILED at $(git rev-parse --short HEAD)"
exit $fail
