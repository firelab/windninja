#!/bin/bash
set -euo pipefail

home=$(mktemp -d)
trap 'rm -rf "$home"' EXIT
export HOME="$home"
unset WM_PROJECT_DIR WM_PROJECT_VERSION
rc=$HOME/.bashrc
export wn_version=${1:-11}
setup=scripts/setup_openfoam_env.sh

bash "$setup" OFF "$wn_version"
[[ ! -e $rc ]]
echo 'alias foam9="source /opt/openfoam9/etc/bashrc"' > "$rc"
if [[ $wn_version == 14 ]]; then
    bash "$setup" ON 11
else
    bash "$setup" ON 14
fi
bash "$setup" ON "$wn_version"
[[ $(grep -c '^# WindNinja OpenFOAM ' "$rc") == 1 ]]
cp "$rc" "$home/first"
bash "$setup" ON "$wn_version"
cmp "$rc" "$home/first"
bash -c 'source ~/.bashrc; [[ $WM_PROJECT_VERSION == "$wn_version" ]] && alias foam9'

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
bash "$setup" OFF "$wn_version"
cmp "$rc" "$home/original"
bash -c 'source ~/.bashrc; [[ $WM_PROJECT_VERSION == 9 && $(command -v wmake) == "$HOME/foam9/bin/wmake" ]]'
bash "$setup" ON "$wn_version"
[[ $(grep -Fxc "# WindNinja OpenFOAM $wn_version initialization" "$rc") == 1 ]]
bash -c '
    source ~/.bashrc
    set -eu
    [[ $FOAM_ROOT == "$HOME/foam9" ]]
    [[ $WM_PROJECT_VERSION == "$wn_version" && $WM_PROJECT_DIR == /opt/openfoam$wn_version ]]
    [[ $(command -v wmake) == /opt/openfoam$wn_version/wmake/wmake ]]
    [[ $(command -v foamRun) == "$FOAM_APPBIN/foamRun" ]]
    [[ $FOAM_LIBBIN == /opt/openfoam$wn_version/* && -f $FOAM_LIBBIN/libOpenFOAM.so ]]
    [[ :$LD_LIBRARY_PATH: == *:"$FOAM_LIBBIN":* ]]
    [[ :$LD_LIBRARY_PATH: == *:"$FOAM_USER_LIBBIN":* ]]
    [[ :$LD_LIBRARY_PATH: != *:"$FOAM_ROOT/lib":* ]]
'
