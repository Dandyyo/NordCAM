#!/usr/bin/env bash
# Makes a build environment on a Linux machine without the packages, such as a cloud session.
#   tools/oppsett.sh                 the first time, about a minute
#   source ~/.nordcam-miljo/aktiver  in every new shell, before cmake
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
home=${NORDCAM_MILJO:-$HOME/.nordcam-miljo}
clipper=2.0.1
mkdir -p "$home"
export MAMBA_ROOT_PREFIX=$home/mamba
mamba=$home/micromamba
[[ -x $mamba ]] || { curl -fsSL https://github.com/mamba-org/micromamba-releases/releases/latest/download/micromamba-linux-64 -o "$mamba.new"; chmod +x "$mamba.new"; mv "$mamba.new" "$mamba"; }
what=create; [[ -d $MAMBA_ROOT_PREFIX/envs/nordcam ]] && what=install
"$mamba" $what -y -q -n nordcam -f "$root/tools/miljo.yml" gxx_linux-64 xorg-libx11 libgl-devel ccache patchelf
cat > "$home/aktiver" <<EOF
export MAMBA_ROOT_PREFIX=$MAMBA_ROOT_PREFIX
eval "\$($mamba shell hook -s bash)"
micromamba activate nordcam
export CMAKE_PREFIX_PATH=\$CONDA_PREFIX LD_LIBRARY_PATH=\$CONDA_PREFIX/lib CMAKE_CXX_COMPILER_LAUNCHER=ccache
EOF
set +u; source "$home/aktiver"; set -u
if [[ ! -d $CONDA_PREFIX/lib/cmake/clipper2 ]]; then
  src=$(mktemp -d)
  trap 'rm -rf "$src"' EXIT
  curl -fsSL "https://github.com/AngusJohnson/Clipper2/archive/refs/tags/Clipper2_$clipper.tar.gz" | tar xz -C "$src" --strip-components=1
  cmake -G Ninja -S "$src/CPP" -B "$src/build" -DCMAKE_BUILD_TYPE=Release -DCLIPPER2_TESTS=OFF -DCLIPPER2_EXAMPLES=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_INSTALL_PREFIX="$CONDA_PREFIX" > /dev/null
  cmake --build "$src/build" --target install > /dev/null
fi
command -v xvfb-run > /dev/null || echo "The window tests also need xvfb-run (package xvfb) and import (package imagemagick)."
echo "Ready. Run: source $home/aktiver && cmake --preset release && cmake --build --preset release"
