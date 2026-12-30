#!/usr/bin/env bash
# Unpacks the Linux zip and starts it on a hidden screen, without anything from the build environment.
#   tools/pakke/prov.sh build/pakke/NordCAM-0.1.0-linux.zip picture.png
set -euo pipefail
zip=$(realpath "$1") picture=$(realpath -m "$2")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/home" "$(dirname "$picture")"
unzip -q "$zip" -d "$work"
cat > "$work/start.sh" <<'S'
"$1"/NordCAM-*/nordcam > "$1/log" 2>&1 & p=$!
sleep 8
import -window root "$2"
kill -0 $p || exit 1
! awk '{print $6}' /proc/$p/maps | grep -i nordcam-miljo || exit 1
kill $p
S
env -i HOME="$work/home" LANG=C.UTF-8 PATH=/usr/local/bin:/usr/bin:/bin xvfb-run -a -s "-screen 0 1440x900x24" bash "$work/start.sh" "$work" "$picture" || { cat "$work/log"; echo "The program did not start"; exit 1; }
echo "Starts: $picture"
