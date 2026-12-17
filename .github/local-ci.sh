#!/usr/bin/env bash
# Free, local replacement for GitHub Actions (switched off 16 Dec 2026: Tony
# won't pay for CI minutes). Run it in your own container before you open or
# update a PR, and paste its last lines into the PR's Proof section.
#
#   .github/local-ci.sh                 # everything (sim on GCC+Clang, all libs/tools incl. nested standalone
#                                       #   projects like Tools/QA/LibFuzz, Python tools)
#   .github/local-ci.sh Libs/UI         # just these libs/tools (plus nothing else)
#   .github/local-ci.sh --changed       # what your branch changed vs origin/main (PIP-08):
#                                       #   Sim/, Runner/, Config/, Data/, CMakeLists.txt or .github/ -> everything;
#                                       #   otherwise the changed Libs/Tools dirs, the libs that compile them, and Town tools
#   .github/local-ci.sh --changed main  # ... vs another base
#   A --changed run that stays partial ends with "LOCAL CI (changed only) PASSED": a quick pre-push check,
#   not the merge proof. Only a full run prints "LOCAL CI PASSED at <sha>".
#
# Speed (PIP-08): GCC and Clang sims build side by side, the 30 seeded histories run in parallel, and
# Libs/Tools build and test several at a time (output stays in order). ccache is used when installed
# (apt-get install -y ccache), which makes repeat runs and the many copies of the sim compile fast.
# IH_CI_JOBS=N caps the parallelism (default: nproc).
#
# MSVC is checked on Tony's PC through Slice's runner queue, not here.
set -u
# pipefail: a failing test before a '| tail' must still fail the run (it didn't before 16 Dec).
set -o pipefail
cd "$(git rev-parse --show-toplevel)"
fail=0
jobs=${IH_CI_JOBS:-$(nproc 2>/dev/null || echo 4)}
t_start=$(date +%s)
note() { printf '\n== %s\n' "$*"; }
launcher=()
if command -v ccache >/dev/null; then launcher=(-DCMAKE_CXX_COMPILER_LAUNCHER=ccache -DCMAKE_C_COMPILER_LAUNCHER=ccache); fi

# Standalone CMake projects nested one level down (e.g. Tools/QA/LibFuzz, PIP-10): built on their own
# unless their parent already add_subdirectory()s them.
nested_projects() {
  local cm d parent
  for cm in Libs/*/*/CMakeLists.txt Tools/*/*/CMakeLists.txt; do
    [ -f "$cm" ] || continue
    d=$(dirname "$cm"); parent=$(dirname "$d")
    grep -qiE '^[[:space:]]*project[[:space:]]*\(' "$cm" || continue
    grep -qE "add_subdirectory\([[:space:]]*\"?$(basename "$d")[\"[:space:])]" "$parent/CMakeLists.txt" 2>/dev/null && continue
    echo "$d"
  done
}

full=0
town=1
label="LOCAL CI"
if [ "${1:-}" = "--changed" ]; then
  # Never mistaken for the full check that the merge rule's "LOCAL CI PASSED at <sha>" means.
  label="LOCAL CI (changed only)"
  base=${2:-origin/main}
  changed=$( { git diff --name-only "$base"...HEAD 2>/dev/null; git diff --name-only HEAD; git ls-files --others --exclude-standard; } | sort -u)
  if [ -z "$changed" ]; then echo "nothing changed vs $base"; fi
  if echo "$changed" | grep -qE '^(Sim/|Runner/|Config/|Data/|CMakeLists\.txt$|\.github/)'; then
    echo "changed: core files -> full run"
    set --
  else
    dirs=$(echo "$changed" | grep -oE '^(Libs|Tools)/[^/]+' | sort -u)
    nested=$(nested_projects | tr "\n" " ")
    for np in $nested; do echo "$changed" | grep -q "^$np/" && dirs="$dirs $np"; done
    # Libs that compile another lib's sources (e.g. UI builds Build/Private) are rebuilt too.
    for d in $dirs; do
      n=${d#*/}
      for cm in Libs/*/CMakeLists.txt Tools/*/CMakeLists.txt $(for np in $nested; do echo "$np/CMakeLists.txt"; done); do
        grep -qE "(\.\./$n/|Libs/$n[/\"}])" "$cm" && dirs="$dirs $(dirname "$cm")"
        # Nested QA harnesses name libs bare, e.g. qa_lib(qa_lighting Lighting).
        case " $nested " in *" $(dirname "$cm") "*) grep -qE "[( ]$n\)" "$cm" && dirs="$dirs $(dirname "$cm")";; esac
      done
    done
    dirs=$(echo $dirs | tr ' ' '\n' | sort -u | while read -r d; do [ -f "$d/CMakeLists.txt" ] && echo "$d"; done)
    echo "$changed" | grep -q '^SourceArt/Town/' || town=0
    echo "changed: $(echo ${dirs:-no Libs/Tools})$( [ $town -eq 1 ] && echo ' + Town tools')"
    # shellcheck disable=SC2086
    set -- $dirs
    [ $# -eq 0 ] && set -- --none
  fi
fi

if [ $# -eq 0 ]; then
  full=1
  t0=$(date +%s)
  note "sim (g++ and clang++ side by side)"
  build_sim() {  # $1 = compiler, $2 = -j
    local b="build-ci-sim-$1"
    { cmake -S . -B "$b" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER="$1" "${launcher[@]}" >/dev/null &&
      cmake --build "$b" -j"$2" >/dev/null && "./$b/its_history_tests" | tail -1; } > "ci-sim-$1.log" 2>&1
  }
  compilers=()
  for cxx in g++ clang++; do command -v "$cxx" >/dev/null && compilers+=("$cxx") || echo "skip $cxx (not installed)"; done
  half=$(( (jobs + 1) / 2 ))
  pids=()
  for cxx in "${compilers[@]}"; do build_sim "$cxx" "$half" & pids+=($!); done
  ok_c=()
  for i in "${!compilers[@]}"; do
    cxx=${compilers[$i]}
    if wait "${pids[$i]}"; then echo "$cxx: $(tail -1 "ci-sim-$cxx.log")"; ok_c+=("$cxx"); else tail -20 "ci-sim-$cxx.log"; echo "FAIL sim ($cxx)"; fail=1; fi
    rm -f "ci-sim-$cxx.log"
  done
  # The seeded histories, all at once (each is one process; order is fixed by sorting).
  for cxx in "${ok_c[@]}"; do
    b="build-ci-sim-$cxx"
    {
      for seed in 1 2 3; do
        for policy in family saboteur ownfather mixed; do echo "$seed $policy"; done
        echo "$seed narrative"
      done
    } | xargs -P "$jobs" -L 1 sh -c '
      b=$0; seed=$1; p=$2
      if [ "$p" = narrative ]; then
        h=$("./$b/its_history_runner" --seed $seed --lives 3 --policy mixed --narrative Data/Narrative --likeness | grep "State hash" | awk "{print \$3}")
        echo "seed=$seed narrative+likeness $h"
      else
        h=$("./$b/its_history_runner" --seed $seed --lives 4 --policy $p | grep "State hash" | awk "{print \$3}")
        echo "seed=$seed policy=$p $h"
      fi' "$b" | sort > "hashes-$cxx.txt"
  done
  if [ -f hashes-g++.txt ] && [ -f hashes-clang++.txt ]; then
    note "determinism"
    if grep -qE ' $' hashes-g++.txt hashes-clang++.txt; then echo "FAIL: a seeded run printed no State hash"; fail=1
    elif diff -u hashes-g++.txt hashes-clang++.txt; then echo "GCC = Clang on $(wc -l < hashes-g++.txt) runs"; else echo "FAIL: GCC and Clang disagree"; fail=1; fi
  fi
  rm -f hashes-g++.txt hashes-clang++.txt
  echo "(sim and determinism: $(( $(date +%s) - t0 )) s)"
  # shellcheck disable=SC2046
  set -- Libs/*/ Tools/*/ $(nested_projects)
fi

# Libs/Tools: several at a time, each with a share of the cores; results printed in order.
t0=$(date +%s)
dirs=()
for d in "$@"; do d=${d%/}; [ -f "$d/CMakeLists.txt" ] && dirs+=("$d"); done
if [ ${#dirs[@]} -gt 0 ]; then
  par=$(( jobs < ${#dirs[@]} ? jobs : ${#dirs[@]} ))
  [ "$par" -gt 4 ] && par=4
  per=$(( jobs / par )); [ "$per" -lt 1 ] && per=1
  one_dir() {  # $1 = dir; writes build-ci-<dir>/ci.log and ci.ok
    local d=$1 b
    b="build-ci-$(echo "$d" | tr / -)"
    mkdir -p "$b"; rm -f "$b/ci.ok"
    { s=$(date +%s)
      cmake -S "$d" -B "$b" -DCMAKE_BUILD_TYPE=Release "${launcher[@]}" >/dev/null && cmake --build "$b" -j"$per" >/dev/null &&
        { ctest --test-dir "$b" --output-on-failure --no-tests=error > "$b/ctest.log" 2>&1 && tail -3 "$b/ctest.log" && touch "$b/ci.ok"; } ||
        tail -40 "$b/ctest.log" 2>/dev/null
      echo "($(( $(date +%s) - s )) s)"
    } > "$b/ci.log.tmp" 2>&1
    mv "$b/ci.log.tmp" "$b/ci.log"
  }
  export -f one_dir; export per; export IH_LAUNCHER="${launcher[*]}"
  printf '%s\n' "${dirs[@]}" | xargs -P "$par" -I{} bash -c 'launcher=($IH_LAUNCHER); one_dir "$1"' _ {}
  for d in "${dirs[@]}"; do
    b="build-ci-$(echo "$d" | tr / -)"
    note "$d"
    cat "$b/ci.log" 2>/dev/null
    [ -f "$b/ci.ok" ] || { echo "FAIL $d"; fail=1; }
  done
  echo "(libs and tools: $(( $(date +%s) - t0 )) s, $par at a time)"
fi

# PIP-11: the packaged game links every lib and the sim into ONE exe, so two libs defining the same
# global symbol break the package link even though each lib passes alone (Vehicles + VFX, 16 Dec).
# A full run fails on a clash. A partial run also reads older build-ci-* dirs, so there it only warns.
if [ -f Tools/Pipeline/symclash.py ] && ls -d build-ci-Libs-* >/dev/null 2>&1; then
  note "one-exe link check (symbol clashes between libs)"
  sym_dirs=(build-ci-Libs-*)
  [ -d build-ci-sim-g++ ] && sym_dirs+=(build-ci-sim-g++)
  if ! python3 Tools/Pipeline/symclash.py --root . "${sym_dirs[@]}"; then
    if [ $full -eq 1 ]; then echo "FAIL one-exe link check: rename or make static/inline the symbols above"; fail=1
    else echo "WARN (partial run, may include stale build dirs): check the clashes above"; fi
  fi
fi

if [ $town -eq 1 ] && [ -d SourceArt/Town/Tools/tests ]; then
  note "Town tools"
  python3 -m unittest discover SourceArt/Town/Tools/tests 2>&1 | tail -1 && python3 SourceArt/Town/Tools/towngen.py --check | tail -1 || { echo "FAIL Town tools"; fail=1; }
fi

note "result"
scope="full"; [ $full -eq 1 ] || scope="partial: ${dirs[*]:-none}"
echo "($(( $(date +%s) - t_start )) s, $scope$( [ ${#launcher[@]} -gt 0 ] && echo ', ccache'))"
[ $full -eq 1 ] && [ "$label" != "LOCAL CI" ] && label="LOCAL CI"   # --changed that went full is a full check
[ $fail -eq 0 ] && echo "$label PASSED at $(git rev-parse --short HEAD)" || echo "$label FAILED at $(git rev-parse --short HEAD)"
exit $fail
