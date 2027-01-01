#!/usr/bin/env bash
# Runs the window tests on hidden screens, several at a time, and keeps the pictures.
#   tools/vindustest.sh [-t dark|light] [-p points] [-j count] [-o folder] [test ...]
# Without names every test is run. The pictures end up in build/bilder/<theme>.
# -p 10 is the size of the text on a KDE desktop. Without it the text is 9 points where there is no desktop.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
theme=dark jobs=4 out= points=0
while getopts "t:p:j:o:h" o; do
  case $o in t) theme=$OPTARG ;; p) points=$OPTARG ;; j) jobs=$OPTARG ;; o) out=$OPTARG ;; *) sed -n '2,5p' "$0"; exit 1 ;; esac
done
shift $((OPTIND - 1))
out=${out:-$root/build/bilder/$theme}
mkdir -p "$out"
out=$(cd "$out" && pwd)
test=$root/build/release/src/app/nordcam_app_tests
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
if (($#)); then names=("$@"); else mapfile -t names < <(QT_QPA_PLATFORM=offscreen "$test" -functions 2>/dev/null | sed 's/()$//'); fi
((${#names[@]})) || { echo "No tests found in $test"; exit 1; }
((jobs > ${#names[@]})) && jobs=${#names[@]}
# This one measures time, so it has the machine to itself afterwards.
alone=speedSliderPlaysMoves
last=()
if ((${#names[@]} > 1)) && [[ " ${names[*]} " == *" $alone "* ]]; then
  last=("$alone")
  for i in "${!names[@]}"; do [[ ${names[i]} == "$alone" ]] && unset 'names[i]'; done
  names=("${names[@]}")
fi
run() { # number, tests
  local i=$1; shift
  # Each has a home of its own, so the settings of one do not reach another.
  mkdir -p "$work/$i"
  cd "$root/build/release"
  # Only the test gets that home. The screen closes a little later, and would write its shader cache there while the
  # folder is being deleted.
  MESA_SHADER_CACHE_DISABLE=true QT_QPA_PLATFORM=xcb NORDCAM_THEME=$theme NORDCAM_TEXT=$points NORDCAM_SHOTS=$out \
    xvfb-run -a -s "-screen 0 1440x900x24" env -u MESA_SHADER_CACHE_DISABLE HOME="$work/$i" "$test" "$@" > "$out/log-$i.txt" 2>&1
}
rm -f "$out"/log-*.txt
pids=()
for ((i = 0; i < jobs; i++)); do
  mine=()
  for ((k = i; k < ${#names[@]}; k += jobs)); do mine+=("${names[k]}"); done
  run "$i" "${mine[@]}" &
  pids+=($!)
  sleep 0.3 # xvfb-run looks for a free screen
done
bad=0
for p in "${pids[@]}"; do wait "$p" || bad=1; done
if ((${#last[@]})); then (run last "${last[@]}") || bad=1; fi
grep -hE "^(FAIL|SKIP|QFATAL)|^   Loc:|^Totals" "$out"/log-*.txt || true
for f in "$out"/log-*.txt; do grep -q "^Totals" "$f" || { echo "STOPPED before it was done: $(basename "$f"), after: $(grep "^PASS" "$f" | tail -1)"; bad=1; }; done
echo "Pictures: $out"
exit $bad
