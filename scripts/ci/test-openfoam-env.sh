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

# Model an older OpenFOAM setup added after the first installation.
mkdir -p "$home/foam9"/{etc,bin,lib}
ln -s /bin/false "$home/foam9/bin/wmake"
cat > "$home/foam9/etc/bashrc" <<'BASH'
export WM_PROJECT_VERSION=9 WM_PROJECT_DIR=$FOAM_ROOT
export PATH="$FOAM_ROOT/bin:$PATH"
export LD_LIBRARY_PATH="$FOAM_ROOT/lib:${LD_LIBRARY_PATH:-}"
BASH
cat >> "$rc" <<'BASH'
FOAM_ROOT=$HOME/foam9
source "$FOAM_ROOT/etc/bashrc"
BASH
cp "$rc" "$home/original"
bash "$setup" OFF
cmp "$rc" "$home/original"
bash -c 'source ~/.bashrc; [[ $WM_PROJECT_VERSION == 9 && $(command -v wmake) == "$HOME/foam9/bin/wmake" ]]'
bash "$setup" ON
[[ $(grep -Fxc '# WindNinja OpenFOAM 11 initialization' "$rc") == 1 ]]
bash -c '
    source ~/.bashrc
    set -eu
    [[ $FOAM_ROOT == "$HOME/foam9" ]]
    [[ $WM_PROJECT_VERSION == 11 && $WM_PROJECT_DIR == /opt/openfoam11 ]]
    [[ $(command -v wmake) == /opt/openfoam11/wmake/wmake ]]
    [[ $(command -v simpleFoam) == /opt/openfoam11/bin/simpleFoam ]]
    [[ $FOAM_LIBBIN == /opt/openfoam11/* && -f $FOAM_LIBBIN/libOpenFOAM.so ]]
    [[ :$LD_LIBRARY_PATH: == *:"$FOAM_LIBBIN":* ]]
    [[ :$LD_LIBRARY_PATH: == *:"$FOAM_USER_LIBBIN":* ]]
    [[ :$LD_LIBRARY_PATH: != *:"$FOAM_ROOT/lib":* ]]
'
