#!/bin/bash
set -euo pipefail

home=$(mktemp -d)
trap 'rm -rf "$home"' EXIT
export HOME="$home"
unset WM_PROJECT_DIR WM_PROJECT_VERSION
rc=$HOME/.bashrc
setup=scripts/setup_openfoam_env.sh

bash "$setup" OFF
[[ ! -e $rc ]]
echo 'alias foam9="source /opt/openfoam9/etc/bashrc"' > "$rc"
bash "$setup" ON
cp "$rc" "$home/first"
bash "$setup" ON
cmp "$rc" "$home/first"
bash -c 'source ~/.bashrc; [[ $WM_PROJECT_VERSION == 11 ]] && alias foam9'

mkdir -p "$home/foam9/etc"
echo 'export WM_PROJECT_VERSION=9' > "$home/foam9/etc/bashrc"
cat > "$rc" <<'BASH'
FOAM_ROOT=$HOME/foam9
source "$FOAM_ROOT/etc/bashrc"
BASH
cp "$rc" "$home/original"
bash "$setup" OFF
cmp "$rc" "$home/original"
bash -c 'source ~/.bashrc; [[ $WM_PROJECT_VERSION == 9 ]]'
bash "$setup" ON
bash -c 'source ~/.bashrc; [[ $WM_PROJECT_VERSION == 11 && $WM_PROJECT_DIR == /opt/openfoam11 ]]'
