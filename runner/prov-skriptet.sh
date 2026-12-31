#!/usr/bin/env bash
# Tries nordcam.sh with local repositories and stand-ins for gh, cmake, ctest and the window tests.
# Nothing goes out on the network. Takes under a minute. Run it after every change in this folder.
# shellcheck disable=SC2034 # is() reads the variables
set -uo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
unset I_BAKGRUNNEN OPPDATERT LOKAL
export HOME=$T/home RUNNER_MAPPE=$T/k WIKI=$T/wiki.git FAKE=$T VENT=60 PAUSE=0 GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL=$T/home/.gitconfig
mkdir -p "$HOME" "$T/bin" "$T/releases"
git config --global user.name Test
git config --global user.email 1+Test@users.noreply.github.com
git config --global init.defaultBranch main
bad=0
is() { if eval "$2"; then echo "  ok    $1"; else echo "  FEIL  $1"; bad=1; sed 's/^/        /' <<< "$out"; fi; }

# --- A small project with the same shape as the real one
git init -q --bare "$T/gh.git"
git init -q --bare "$WIKI"
git clone -q "$T/gh.git" "$T/dev" 2> /dev/null
cd "$T/dev" || exit 1
mkdir -p docs/wiki/images src tools runner
cp "$root/runner/nordcam.sh" runner/
printf 'build/\ntestdata/privat/\n' > .gitignore
echo 'project(NordCAM VERSION 0.1.0 LANGUAGES CXX)' > CMakeLists.txt
echo code > src/a.cpp
printf '| Rev. |\n| [1](#rev-1) | x |\n\n## Rev. 1\n' > docs/revision-history.md
echo a > docs/wiki/Home.md; echo b > docs/wiki/Old.md; echo p > docs/wiki/images/p.png
cat > tools/vindustest.sh <<'X'
#!/usr/bin/env bash
echo window >> "$FAKE/tests"; mkdir -p "$2"
printf 'PASS   : AppTest::initTestCase()\nPASS   : AppTest::one()\nPASS   : AppTest::two()\nPASS   : AppTest::cleanupTestCase()\n' > "$2/log-0.txt"
[[ -z ${SKIP_WINDOW:-} ]] || echo 'SKIP   : AppTest::privatePart() private model not present' >> "$2/log-0.txt"
[[ -z ${FAIL_WINDOW:-} ]] || { echo 'FAIL!  : AppTest::toolDialog() wrong'; exit 1; }
X
chmod +x tools/vindustest.sh
git add -A; git commit -qm start; git push -q origin HEAD:main
git clone -q "$WIKI" "$T/x" 2> /dev/null; cp -R docs/wiki/. "$T/x"; git -C "$T/x" add -A; git -C "$T/x" commit -qm a; git -C "$T/x" push -q origin HEAD:master
git --git-dir="$WIKI" symbolic-ref HEAD refs/heads/master
git clone -q "$T/gh.git" "$T/local"
L=$T/local
mkdir -p "$L/testdata/privat"; echo secret > "$L/testdata/privat/part.nc"; printf 'HemmeligNavn\n\n' > "$L/testdata/privat/ikke-paa-github.txt"

# --- Stand-ins
cat > "$T/bin/cmake" <<'X'
#!/usr/bin/env bash
echo "$PWD $*" >> "$FAKE/builds"; mkdir -p build/release; [[ -z ${FAIL_BUILD:-} ]] || { echo 'a.cpp:1: error: wrong'; exit 1; }
X
cat > "$T/bin/ctest" <<'X'
#!/usr/bin/env bash
echo core >> "$FAKE/tests"; [[ -f $2/../../testdata/privat/part.nc ]] || exit 1
[[ -z ${SKIP_CORE:-} ]] || echo ' 9/9 Test #9: Cad.PrivatePart ...***Skipped   0.01 sec'
[[ -z ${FAIL_CORE:-} ]] || { printf '89%% tests passed, 1 tests failed out of 9\n\t  4 - Core.Thread (Failed)\n'; exit 8; }
echo '100% tests passed, 0 tests failed out of 9'
X
printf '#!/bin/sh\n' > "$T/bin/xvfb-run"
cat > "$T/bin/gh" <<'X'
#!/usr/bin/env bash
echo "$*" >> "$FAKE/gh.log"
g="git --git-dir=$FAKE/gh.git" r=$FAKE/releases
case "$1 $2" in
  'api repos/Dandyyo/NordCam') echo ok ;;
  'api user') case $4 in .login) echo Dandyyo ;; *) echo '1+Dandyyo@users.noreply.github.com' ;; esac ;;
  api\ repos/*/commits/v*) $g rev-parse "${2##*/}^{commit}" ;;
  'pr list') [[ ! -e $FAKE/no-pr ]] || exit 0
    s=OPEN; [[ ! -e $FAKE/merged-$6 ]] || s=MERGED; printf '7\t%s\t%s\n' $s "$($g rev-parse "$6")" ;;
  'pr view') echo "Title"; echo "${PR_BODY:-body}" ;;
  'pr merge') for b in $($g for-each-ref --format='%(refname:short)' refs/heads); do [[ $($g rev-parse "$b") != "${!#}" || $b == main ]] || name=$b; done
    t=$(mktemp -d); git clone -q "$FAKE/gh.git" "$t"; git -C "$t" merge -q --no-ff -m merge "origin/$name"; git -C "$t" push -q origin HEAD:main; rm -rf "$t"; touch "$FAKE/merged-$name" ;;
  'release list') ls "$r" ;;
  'release view') ls "$r/$3" ;;
  'workflow run') n=$(($(cat "$FAKE/run" 2> /dev/null || echo 0) + 1)); echo $n > "$FAKE/run"
    [[ -z ${FAIL_GITHUB:-} ]] || { touch "$FAKE/failed-$n"; exit 0; }
    v=$($g show main:CMakeLists.txt | sed 's/.*VERSION \([0-9.]*\).*/\1/'); mkdir "$r/v$v"; touch "$r/v$v/NordCAM-$v-linux.zip"; [[ -n ${ONE_FILE:-} ]] || touch "$r/v$v/NordCAM-$v-windows.zip"; $g tag "v$v" main ;;
  'run list') cat "$FAKE/run" 2> /dev/null || true ;;
  'run view') case $* in *jobs*) echo 'windows: Build' ;; *) [[ -e $FAKE/failed-$3 ]] && echo 'completed failure' || echo 'completed success' ;; esac ;;
  *) echo "unknown gh: $*" >&2; exit 1 ;;
esac
X
chmod +x "$T"/bin/*
export PATH=$T/bin:$PATH

branch() { git fetch -q; git checkout -q -B "$1" origin/main; }
save() { git add -A -f .; git commit -qm "${2:-change}"; git push -qf origin "HEAD:$1"; }
revision() { sed -i "2i | [$1](#rev-$1) | y |" docs/revision-history.md; printf '\n## Rev. %s\n(https://github.com/Dandyyo/NordCam/pull/7)\n' "$1" >> docs/revision-history.md; }
run() { out=$("$L/runner/nordcam.sh" "$@" 2>&1); exit_code=$?; last=$(tail -1 <<< "$out"); }
stops() { is "stopper: $1" '[[ $exit_code == 1 && $last == STOPPET:*"'"$2"'"* ]]'; }
done_() { is "$1" '[[ $exit_code == 0 && $last == FERDIG:* ]]'; }
outside() { git --git-dir="$T/gh.git" rev-parse main; git --git-dir="$WIKI" rev-parse master; ls "$T/releases"; }
wiki_page() { git --git-dir="$WIKI" show "master:$1" 2> /dev/null; }

branch b1; echo new > src/a.cpp; save b1; before=$(outside)
run oppdater; stops 'gren mangler i kommandoen' 'feil kommando'
run utgivelse 1.0 b1; stops 'feil form på versjonen' 'feil kommando'
run oppdater main; stops 'main som gren' 'feil kommando'
run oppdater nowhere; stops 'ukjent gren' 'finner ikke grenen'
run oppdater b1; stops 'programmet er endret uten revisjon' 'ingen ny revisjon'
revision 2; echo c > docs/wiki/Home.md; git rm -q docs/wiki/Old.md; save b1
touch "$T/no-pr"; run oppdater b1; stops 'ingen pull request' 'ingen pull request'; rm "$T/no-pr"
echo mine >> "$L/src/a.cpp"; run oppdater b1; stops 'ulagrede endringer i den lokale mappen' 'ulagrede endringer'; git -C "$L" checkout -q .
FAIL_BUILD=1 run oppdater b1; stops 'byggingen feiler' 'error: wrong'
FAIL_CORE=1 run oppdater b1; stops 'en kjernetest feiler' 'Core.Thread'
SKIP_CORE=1 run oppdater b1; stops 'en kjernetest er hoppet over' 'hoppet over'
FAIL_WINDOW=1 run oppdater b1; stops 'en vindustest feiler' 'toolDialog'
SKIP_WINDOW=1 run oppdater b1; stops 'en vindustest er hoppet over' 'hoppet over'
PR_BODY='om hemmelignavn' run oppdater b1; stops 'ord som ikke skal på GitHub' 'ordlisten'
is 'ordet står ikke i svaret' '! grep -qi hemmelignavn <<< "$out"'
mv "$L/testdata/privat/ikke-paa-github.txt" "$T/words"; run oppdater b1; stops 'ordlisten mangler' 'mangler'; mv "$T/words" "$L/testdata/privat/ikke-paa-github.txt"
branch b2; cp "$L/testdata/privat/part.nc" docs/hello.txt; save b2; run oppdater b2; stops 'privat fil under et annet navn' 'annet navn'
branch b2; echo x > del.STEP; save b2; run oppdater b2; stops 'modell i git' 'del.STEP'
branch b2; echo x > docs/x.md; git add -A; git -c user.email=me@example.com commit -qm x; git push -qf origin HEAD:b2; run oppdater b2; stops 'privat e-postadresse' 'noreply'
is 'svaret viser ikke adressen' '! grep -q me@example.com <<< "$out"'
is 'ingenting er lagt ut etter stoppene' '[[ $before == "$(outside)" ]]'

run prov b1; done_ 'prøven blir ferdig'
is 'prøven la ikke ut noe' '[[ $before == "$(outside)" ]]'
branch b3; echo t > README.md; save b3 # made from the old main
: > "$T/tests"; run oppdater b1; done_ 'oppdater blir ferdig'
is 'testene som besto i prøven, ble ikke kjørt om igjen' '[[ ! -s $T/tests && $last == *"9 kjernetester og 2 vindustester"* ]]'
is 'den lokale mappen er lik main, og er bygget' '[[ $(cat "$L/src/a.cpp") == new ]] && grep -q "^$L --build" "$T/builds"'
is 'wikien er oppdatert, og en slettet side er borte' '[[ $(wiki_page Home.md) == c && $(wiki_page images/p.png) == p ]] && ! wiki_page Old.md'
is 'de private filene er urørt' '[[ $(cat "$L/testdata/privat/part.nc") == secret ]]'
after=$(outside); run oppdater b1; done_ 'samme kommando en gang til'
is 'den gjorde ingen endringer' '[[ $after == "$(outside)" ]]'
run oppdater b3; stops 'grenen mangler det nyeste fra main' 'mangler det nyeste'
branch b3; echo t > README.md; save b3; : > "$T/tests"; run oppdater b3; done_ 'endring av bare tekst'
is 'den ble slått sammen uten tester' '[[ ! -s $T/tests && $(cat "$L/README.md") == t ]]'
branch b4; echo p > docs/postprosessor.md; save b4; run prov b4; is 'beskrivelsen av posten blir testet' '[[ -s $T/tests && $exit_code == 0 ]]'

branch v2; sed -i s/0.1.0/0.2.0/ CMakeLists.txt; echo d > docs/wiki/Home.md; save v2
run utgivelse 0.3.0 v2; stops 'feil versjonsnummer' 'ikke 0.3.0'
FAIL_GITHUB=1 run utgivelse 0.2.0 v2; stops 'byggingen på GitHub feiler' 'windows: Build'
is 'wikien venter på utgivelsen' '[[ $(wiki_page Home.md) == c && -z $(ls "$T/releases") ]]'
run utgivelse 0.2.0 v2; done_ 'utgivelsen blir ferdig etter stoppen'
is 'utgivelsen og wikien er ute' '[[ $last == *"NordCAM 0.2.0 er ute"* && $(wiki_page Home.md) == d && -d $T/releases/v0.2.0 ]]'
runs=$(cat "$T/run"); run utgivelse 0.2.0 v2; done_ 'samme utgivelse en gang til'
is 'den ble ikke bygget om igjen' '[[ $runs == "$(cat "$T/run")" ]]'
branch v3; echo u > README.md; save v3; run utgivelse 0.2.0 v3; stops 'versjonen finnes' 'finnes allerede'
branch v3; sed -i s/0.2.0/0.1.9/ CMakeLists.txt; save v3; run utgivelse 0.1.9 v3; stops 'eldre versjon' 'ikke nyere'
branch v3; sed -i s/0.2.0/0.10.0/ CMakeLists.txt; save v3; ONE_FILE=1 run utgivelse 0.10.0 v3; stops 'en fil mangler i utgivelsen' 'mangler filer'

git clone -q "$WIKI" "$T/y"; echo e > "$T/y/Home.md"; git -C "$T/y" commit -qam e; git -C "$T/y" push -q
branch b5; echo f > docs/wiki/Home.md; save b5; run oppdater b5; stops 'wikien er endret på GitHub' 'docs/wiki'

echo KJØRER > "$T/k/status"; echo 999999 > "$T/k/pid"; run vent; stops 'kjøringen ble avbrutt utenfra' 'avbrutt'
sleep 30 & echo KJØRER > "$T/k/status"; echo $! > "$T/k/pid"; VENT=1 run vent
is 'vent sier fra når det ikke er ferdig' '[[ $exit_code == 75 && $last == KJØRER ]]'
run oppdater b5; stops 'to kjøringer samtidig' 'i gang'; kill %1
((bad)) && echo FEIL || echo 'ALT OK'
exit $bad
