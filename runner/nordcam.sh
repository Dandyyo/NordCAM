#!/usr/bin/env bash
# Tests, merges and releases NordCAM. Runs on Daniel's computer, in /home/daniel/cnc-cam. See runner/LES-MEG.md.
#
#   runner/nordcam.sh oppdater GREN           tests, merge to main, local folder, wiki
#   runner/nordcam.sh utgivelse X.Y.Z GREN    the same, and a release built on GitHub for Linux and Windows
#   runner/nordcam.sh prov GREN               tests only: nothing is merged, published or changed
#   runner/nordcam.sh vent                    keep waiting for a run that is going
#
# The work goes on in the background. The command waits up to 9 minutes, and the last line is always one of these:
#   KJØRER    not finished: run «runner/nordcam.sh vent»                    (code 75)
#   FERDIG    everything is done                                            (code 0)
#   STOPPET   something failed, and the line says what. Nothing more is done (code 1)
# The same command can be run again after a stop. What is finished is not done twice.
set -Eeuo pipefail

repo=Dandyyo/NordCam
self=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")
local_dir=${LOKAL:-$(dirname "$(dirname "$self")")}     # the folder that is kept equal to main
home=${RUNNER_MAPPE:-$HOME/.cache/nordcam-runner}      # own copy of the code, logs and state
wiki_url=${WIKI:-https://github.com/$repo.wiki.git}
pause=${PAUSE:-30}                                     # seconds between each look at GitHub
code=$home/kode wiki_dir=$home/wiki
status=$home/status progress=$home/framdrift pid=$home/pid
private=$local_dir/testdata/privat
words=$private/ikke-paa-github.txt                     # one word per line that must never reach GitHub

say() { echo "[$(date +%H:%M)] $*" >> "$progress"; }
stop() {
  trap - ERR EXIT
  local text="STOPPET: $*"
  text=${text//$'\n'/; }
  say "$text"; echo "$text" > "$status"
  exit 1
}
rev() { git -C "$code" rev-parse --verify -q "$1"; }
last_line() { grep -v '^[[:space:]]*$' "$1" | tail -1 || true; }

# ---------- The steps ----------
check() {
  say "Kontrollerer grenen"
  local x
  for x in git gh cmake ctest xvfb-run flock setsid tar; do command -v "$x" > /dev/null || stop "programmet $x mangler på maskinen"; done
  gh api "repos/$repo" --jq .full_name > /dev/null || stop "gh får ikke kontakt med $repo på GitHub. Innloggingen må kontrolleres (gh auth status)"
  [[ $(git -C "$local_dir" branch --show-current) == main ]] || stop "$local_dir står ikke på main"
  [[ -z $(git -C "$local_dir" status --porcelain --untracked-files=no) ]] || stop "$local_dir har ulagrede endringer. De må avklares med Daniel"
  git -C "$local_dir" fetch -q origin main "+refs/heads/$branch:refs/remotes/origin/$branch" || stop "finner ikke grenen $branch på GitHub"
  sha=$(git -C "$local_dir" rev-parse "refs/remotes/origin/$branch")

  # The work is done in a copy of the code that is kept between runs, so only what changed is built.
  [[ -d $code/.git ]] || { rm -rf "$code"; git clone -q --no-checkout "$local_dir" "$code"; }
  fetch_copy
  git -C "$code" -c advice.detachedHead=false checkout -q -f "$sha"
  git -C "$code" clean -fdq
  main=$(rev refs/remotes/gh/main)

  pr='' pr_state=''
  local pr_sha=''
  IFS=$'\t' read -r pr pr_state pr_sha < <(gh pr list -R "$repo" --head "$branch" --base main --state all --limit 1 \
    --json number,state,headRefOid --jq '.[]|[.number,.state,.headRefOid]|@tsv') || true
  if [[ $what != prov ]]; then
    [[ -n $pr ]] || stop "det finnes ingen pull request fra $branch til main"
    [[ $pr_sha == "$sha" ]] || stop "pull request $pr gjelder en annen commit enn den nyeste på $branch"
    [[ $pr_state != CLOSED ]] || stop "pull request $pr er lukket uten å være slått sammen"
  fi
  base=$main
  if [[ $pr_state == MERGED ]]; then # an earlier run came that far
    [[ $(rev "$main^{tree}") == "$(rev "$sha^{tree}")" ]] || stop "main er endret etter at pull request $pr ble slått sammen. Det trengs en ny gren"
    base=$(rev "$main^1")
  else
    git -C "$code" merge-base --is-ancestor "$main" "$sha" || stop "grenen $branch mangler det nyeste fra main. Den må oppdateres i prosjektet NordCAM"
  fi
  git -C "$code" -c core.quotePath=false diff --no-renames --name-only "$base" "$sha" > "$log/endret.txt"

  check_private
  check_revision
  if [[ $what == utgivelse ]]; then check_version; fi
  if [[ $what != prov ]]; then check_wiki; fi
}

fetch_copy() { git -C "$code" fetch -q "$local_dir" "+refs/remotes/origin/*:refs/remotes/gh/*"; }

# The repository is public: nothing private may be in it.
check_private() {
  local found f h
  git -C "$code" -c core.quotePath=false ls-tree -r "$sha" > "$log/filer.txt"
  found=$(cut -f2 "$log/filer.txt" | grep -iE '^testdata/|\.(eia|nc|min|stl|step|stp|igs|iges|brep|x_t|sldprt|docx|xlsx|pdf)$' || true)
  [[ -z $found ]] || stop "NC-program, modell eller dokument ligger i git: $found"
  [[ -d $private ]] || stop "mappen testdata/privat mangler i $local_dir. De private testene kan ikke kjøres"
  while IFS= read -r -d '' f; do
    h=$(git hash-object --no-filters "$f")
    ! grep -q "$h" "$log/filer.txt" || stop "en av de private filene er lagt i git under et annet navn"
  done < <(find "$private" -type f -size +0 -print0)
  found=$(git -C "$code" log --format='%ae%n%ce' "$base..$sha" | grep -vE '^noreply@(github|anthropic)\.com$|@users\.noreply\.github\.com$' || true)
  [[ -z $found ]] || stop "en commit på $branch har en e-postadresse som ikke er noreply-adressen"
  [[ -s $words ]] || stop "ordlisten testdata/privat/ikke-paa-github.txt mangler i $local_dir"
  grep -v '^[[:space:]]*$' "$words" | tr -d '\r' > "$home/ord"
  { echo "$branch"; git -C "$code" log --format=%B "$base..$sha"
    cat "$log/endret.txt"; git -C "$code" diff --no-renames "$base" "$sha" | grep -a '^+' || true
    [[ -z $pr ]] || gh pr view "$pr" -R "$repo" --json title,body --jq '.title,.body'; } > "$home/tekst"
  ! grep -aqiFf "$home/ord" "$home/tekst" || stop "et ord fra ordlisten over det som ikke skal på GitHub, står i grenen, en commit eller pull requesten"
  rm -f "$home/ord" "$home/tekst"
}

# A change of the program needs a new revision in the revision history.
check_revision() {
  grep -qE '^(src|posts|mdd|jaws|resources|i18n)/' "$log/endret.txt" || return 0
  local file=docs/revision-history.md old new
  old=$(git -C "$code" show "$base:$file" | grep -oE '^\| \[[0-9]+' | head -1 | tr -dc 0-9 || true)
  new=$(grep -oE '^\| \[[0-9]+' "$code/$file" | head -1 | tr -dc 0-9 || true)
  ((${new:-0} > ${old:-0})) && grep -q "^## Rev\. $new\$" "$code/$file" || stop "programmet er endret, men $file har ingen ny revisjon"
  [[ -z $pr ]] || grep -q "/pull/$pr)" "$code/$file" || stop "revisjon $new i $file viser ikke til pull request $pr"
}

check_version() {
  local in_code newest
  in_code=$(sed -n 's/^project(NordCAM VERSION \([0-9.]*\).*/\1/p' "$code/CMakeLists.txt")
  [[ $in_code == "$version" ]] || stop "CMakeLists.txt sier versjon $in_code, ikke $version"
  gh release list -R "$repo" --limit 100 --json tagName --jq '.[].tagName' > "$log/utgivelser.txt" || stop "listen over utgivelser kunne ikke leses"
  if grep -qx "v$version" "$log/utgivelser.txt"; then
    [[ $pr_state == MERGED && $(gh api "repos/$repo/commits/v$version" --jq .sha) == "$main" ]] || stop "utgivelsen v$version finnes allerede"
  else
    newest=$(sed 's/^v//' "$log/utgivelser.txt" | sort -V | tail -1)
    [[ $(printf '%s\n' "$newest" "$version" | sort -V | tail -1) == "$version" ]] || stop "$version er ikke nyere enn $newest"
  fi
}

# The wiki is made from docs/wiki. If its pages are not from any version of that folder, someone changed them on GitHub.
check_wiki() {
  rm -rf "$wiki_dir"
  git clone -q "$wiki_url" "$wiki_dir" 2> "$log/wiki.log" || stop "wikien kunne ikke hentes: $(last_line "$log/wiki.log")"
  local now c
  now=$(git -C "$wiki_dir" rev-parse 'HEAD^{tree}')
  for c in $(git -C "$code" log --full-history --format=%H "$sha" -- docs/wiki); do
    [[ $(rev "$c:docs/wiki" || true) != "$now" ]] || return 0
  done
  stop "wikien er endret på GitHub. Endringene må inn i docs/wiki før den kan oppdateres"
}

# The tests read docs/postprosessor.md, so it counts as part of the program.
only_text() { [[ -z $(grep -vE '^(docs|runner|\.github)/|\.md$' "$log/endret.txt" || true) ]] && ! grep -qx docs/postprosessor.md "$log/endret.txt"; }

test_all() {
  local tree done_file=$home/testet
  tree=$(rev "$sha^{tree}")
  if [[ $(head -1 "$done_file" 2> /dev/null) == "$tree" ]]; then
    tests=$(tail -1 "$done_file"); say "Testene besto i en tidligere kjøring: $tests"; return
  fi
  if grep -q '^runner/' "$log/endret.txt"; then
    say "Prøver skriptene til Runner"
    "$code/runner/prov-skriptet.sh" > "$log/skript.log" 2>&1 || stop "prøven av skriptene feilet: $(grep FEIL "$log/skript.log" | head -1 || true). Se $log/skript.log"
  fi
  if [[ $what == oppdater ]] && only_text; then
    tests='ikke kjørt, for bare tekst og skript er endret'; say "Tester: $tests"; return
  fi

  say "Bygger (noen minutter første gang)"
  mkdir -p "$code/testdata/privat"
  cp -R "$private/." "$code/testdata/privat/"
  # The build never replaces machine definitions and jaws next to the program, so old ones are taken away first.
  rm -rf "$code"/build/release/src/app/{mdd,jaws,nordcam}
  build "$code" "$log/bygg.log" || stop "byggingen feilet: $(grep -m1 -E 'error:|CMake Error|FAILED' "$log/bygg.log" || true). Se $log/bygg.log"

  say "Kjører kjernetestene"
  local ok=0 core window
  ctest --test-dir "$code/build/release" -j8 -E '^App$' --output-on-failure > "$log/kjernetester.log" 2>&1 || ok=1
  ((ok == 0)) || stop "kjernetestene feilet: $(grep -E '\((Failed|Timeout|SEGFAULT|Subprocess aborted|Not Run)\)' "$log/kjernetester.log" | sed 's/^[^-]*- //' | head -5 || true). Se $log/kjernetester.log"
  core=$(sed -n 's/^100% tests passed.* out of \([0-9]*\).*/\1/p' "$log/kjernetester.log")
  ((${core:-0} > 0)) || stop "kjernetestene ble ikke fullført. Se $log/kjernetester.log"
  ! grep -qE '\*\*\*(Skipped|Not Run)|\((Skipped|Not Run|Disabled)\)' "$log/kjernetester.log" || stop "noen kjernetester ble hoppet over. Se $log/kjernetester.log"

  say "Kjører vindustestene"
  local pictures=$log/bilder
  "$code/tools/vindustest.sh" -o "$pictures" > "$log/vindustester.log" 2>&1 || ok=1
  ((ok == 0)) || stop "vindustestene feilet: $(grep '^FAIL' "$log/vindustester.log" | head -5 || true). Se $log/vindustester.log"
  window=$(cat "$pictures"/log-*.txt | grep '^PASS' | grep -vcE '::(init|cleanup)TestCase\(\)' || true)
  ((window > 0)) || stop "vindustestene ble ikke fullført. Se $log/vindustester.log"
  ! grep -qh '^SKIP' "$pictures"/log-*.txt || stop "noen vindustester ble hoppet over. Se $log/vindustester.log"
  tests="$core kjernetester og $window vindustester besto"
  printf '%s\n%s\n' "$tree" "$tests" > "$done_file"
  say "Tester: $tests"
}

build() { (cd "$1" && export LC_ALL=C.UTF-8 && cmake --preset release && cmake --build --preset release) > "$2" 2>&1; }

merge() {
  if [[ $pr_state == MERGED ]]; then say "Pull request $pr er slått sammen fra før"
  else
    say "Slår pull request $pr sammen med main"
    gh pr merge "$pr" -R "$repo" --merge --match-head-commit "$sha" > "$log/sammen.log" 2>&1 || stop "pull request $pr ble ikke slått sammen: $(last_line "$log/sammen.log")"
  fi
  git -C "$local_dir" fetch -q origin main
  fetch_copy
  main=$(rev refs/remotes/gh/main)
  [[ $(rev "$main^{tree}") == "$(rev "$sha^{tree}")" ]] || stop "pull request $pr er slått sammen, men main er ikke lik det som ble testet"
}

update_local() {
  say "Oppdaterer og bygger $local_dir"
  git -C "$local_dir" pull -q --ff-only origin main > "$log/lokal.log" 2>&1 || stop "pull request $pr er slått sammen, men $local_dir ble ikke oppdatert: $(last_line "$log/lokal.log")"
  [[ $(git -C "$local_dir" rev-parse HEAD) == "$main" ]] || stop "pull request $pr er slått sammen, men $local_dir er ikke lik main"
  build "$local_dir" "$log/lokal-bygg.log" || stop "$local_dir er oppdatert, men byggingen der feilet. Se $log/lokal-bygg.log"
}

update_wiki() {
  if [[ $(git -C "$wiki_dir" rev-parse 'HEAD^{tree}') == "$(rev "$sha:docs/wiki")" ]]; then wiki='Wikien var allerede oppdatert'; say "$wiki"; return; fi
  say "Oppdaterer wikien"
  local login mail
  login=$(gh api user --jq .login)
  mail=$(gh api user --jq '"\(.id)+\(.login)@users.noreply.github.com"')
  git -C "$wiki_dir" rm -rq .
  mkdir -p "$wiki_dir" # git removes a folder that becomes empty
  git -C "$code" archive "$sha:docs/wiki" | tar x -C "$wiki_dir"
  git -C "$wiki_dir" add -A
  git -C "$wiki_dir" -c user.name="$login" -c user.email="$mail" commit -q -m "Update from pull request $pr"
  git -C "$wiki_dir" push -q origin HEAD > "$log/wiki.log" 2>&1 || stop "wikien ble ikke oppdatert: $(last_line "$log/wiki.log")"
  wiki='Wikien er oppdatert'
}

release() {
  if grep -qx "v$version" "$log/utgivelser.txt"; then say "Utgivelsen v$version er lagt ut fra før"
  else
    find_run
    local state=
    wait_run
  fi
  local files
  files=$(gh release view "v$version" -R "$repo" --json isDraft,assets --jq 'select(.isDraft|not)|.assets[]|select(.size>0)|.name' | sort | tr '\n' ' ') || stop "utgivelsen v$version finnes ikke på GitHub"
  [[ $files == "NordCAM-$version-linux.zip NordCAM-$version-windows.zip " ]] || stop "utgivelsen v$version mangler filer. Den har: $files"
  [[ $(gh api "repos/$repo/commits/v$version" --jq .sha) == "$main" ]] || stop "utgivelsen v$version er lagt ut, men peker ikke på main"
}

newest_run() { gh run list -R "$repo" --workflow bygg.yml --event workflow_dispatch --commit "$main" --limit 1 --json databaseId --jq '.[].databaseId'; }

# Starts the build on GitHub, or finds the one an earlier run started for the same commit and version.
find_run() {
  local saved=$home/github-kjoring old i
  run=
  if [[ $(cut -d' ' -f1,2 "$saved" 2> /dev/null) == "$main $version" ]]; then
    run=$(cut -d' ' -f3 "$saved")
    case $(gh run view "$run" -R "$repo" --json status,conclusion --jq '.status+" "+(.conclusion // "")') in
      'completed success' | queued* | in_progress* | waiting* | pending* | requested*) say "Fortsetter med byggingen som er i gang på GitHub"; return ;;
    esac
  fi
  say "Starter bygging og tester for Linux og Windows på GitHub (en halv time eller mer)"
  old=$(newest_run)
  gh workflow run bygg.yml -R "$repo" --ref main -f release=true > "$log/github.log" 2>&1 || stop "byggingen på GitHub ble ikke startet: $(last_line "$log/github.log")"
  for ((i = 0; i < 24; i++)); do
    sleep $((pause / 6))
    run=$(newest_run || true)
    [[ -z $run || $run == "$old" ]] || { echo "$main $version $run" > "$saved"; return 0; }
  done
  stop "byggingen er startet, men ble ikke funnet på GitHub. Se https://github.com/$repo/actions"
}

wait_run() {
  local failed=0 end=$((SECONDS + 7200)) jobs url=https://github.com/$repo/actions/runs/$run
  say "Venter på $url"
  while ((SECONDS < end)); do
    if state=$(gh run view "$run" -R "$repo" --json status,conclusion --jq '.status+" "+(.conclusion // "")' 2>> "$log/github.log"); then
      failed=0
      [[ $state != 'completed success' ]] || return 0
      if [[ $state == completed* ]]; then
        jobs=$(gh run view "$run" -R "$repo" --json jobs --jq '[.jobs[]|select(.conclusion=="failure")|.name+": "+([.steps[]|select(.conclusion=="failure")|.name]|join(", "))]|join("; ")' || true)
        stop "byggingen på GitHub feilet (${jobs:-${state#completed }}). Ingen utgivelse er lagt ut, men pull request $pr er slått sammen. Se $url"
      fi
    else
      ((++failed < 20)) || stop "mistet kontakten med GitHub mens byggingen gikk. Se $url"
    fi
    sleep "$pause"
  done
  stop "byggingen på GitHub ble ikke ferdig på to timer. Se $url"
}

# ---------- The run in the background ----------
work() {
  exec 9> "$home/las"
  flock -n 9 || exit 1
  log=$home/logg/$(date +%Y%m%d-%H%M%S)-$what
  mkdir -p "$log"
  exec > "$log/annet.log" 2>&1
  # In a subshell only the command there has failed. The line that uses the answer decides what that means.
  trap '((BASH_SUBSHELL)) || stop "uventet feil i «$BASH_COMMAND» (linje $LINENO). Se $log/annet.log"' ERR
  trap 'stop "kjøringen ble avbrutt. Se $log"' EXIT
  trap 'exit 1' TERM INT HUP
  local text
  check
  test_all
  if [[ $what == prov ]]; then
    text="prøven av $branch er bestått: $tests. Ingenting er slått sammen eller lagt ut"
  else
    merge
    update_local
    # The wiki describes the program, so with a release it waits until the release is out.
    if [[ $what == utgivelse ]]; then release; fi
    update_wiki
    text="pull request $pr er slått sammen med main. Tester: $tests. $wiki. $local_dir er oppdatert og bygget"
    [[ $what != utgivelse ]] || text="NordCAM $version er ute for Linux og Windows: https://github.com/$repo/releases/tag/v$version. P${text:1}"
  fi
  trap - ERR EXIT
  say "Ferdig"
  echo "FERDIG: $text" > "$status"
}

running() { [[ $(cat "$status" 2> /dev/null) == KJØRER ]] && kill -0 "$(cat "$pid")" 2> /dev/null; }

wait_work() {
  [[ -f $status ]] || { echo "STOPPET: ingen kjøring er startet"; exit 1; }
  local end=$((SECONDS + ${VENT:-540})) s
  while running && ((SECONDS < end)); do sleep 0.2; done
  if [[ $(cat "$status") == KJØRER ]] && ! running; then echo "STOPPET: kjøringen ble avbrutt utenfra. Den samme kommandoen kan kjøres på nytt" > "$status"; fi
  s=$(cat "$status")
  cat "$progress"
  echo "$s"
  case $s in KJØRER) exit 75 ;; FERDIG*) exit 0 ;; *) exit 1 ;; esac
}

main() {
  what=${1:-} version='' branch=''
  case $what in
    oppdater | prov) (($# == 2)) && branch=$2 ;;
    utgivelse) (($# == 3)) && [[ $2 =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] && version=$2 branch=$3 ;;
    vent) (($# == 1)) && wait_work ;;
  esac || true
  if [[ -z $branch || $branch == main ]] || ! git check-ref-format "refs/heads/$branch"; then
    sed -n '4,7s/^# *//p' "$self"
    echo "STOPPET: feil kommando"
    exit 1
  fi
  mkdir -p "$home"
  if [[ -n ${I_BAKGRUNNEN:-} ]]; then work; exit; fi
  if running; then echo "STOPPET: en annen kjøring er i gang. Kjør «runner/nordcam.sh vent» til den er ferdig, og så denne kommandoen på nytt"; exit 1; fi
  # The newest script on main is the one that is used.
  if [[ $what != prov && -z ${OPPDATERT:-} ]]; then
    git -C "$local_dir" pull -q --ff-only origin main || { echo "STOPPET: $local_dir kunne ikke oppdateres fra main. Se feilen over"; exit 1; }
    OPPDATERT=1 exec "$self" "$@"
  fi
  : > "$progress"
  echo KJØRER > "$status"
  # A copy, because the script in the folder may be replaced while it runs.
  cp "$self" "$home/kjorer.sh"
  LOKAL=$local_dir I_BAKGRUNNEN=1 setsid nohup bash "$home/kjorer.sh" "$@" > "$home/start.log" 2>&1 < /dev/null &
  echo $! > "$pid"
  wait_work
}

main "$@"
