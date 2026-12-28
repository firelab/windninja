#!/bin/bash
wnFoamVersion=${1:-11}
case "$wnFoamVersion" in
    11|14) ;;
    *) echo "Expected OpenFOAM 11 or 14." >&2; exit 2 ;;
esac
wnFoamRoot=/opt/openfoam$wnFoamVersion
# OpenFOAM startup probes may return nonzero under errexit.
if [[ ! -r $wnFoamRoot/etc/bashrc ]]; then
    echo "Missing $wnFoamRoot/etc/bashrc. Install openfoam$wnFoamVersion first." >&2
    exit 1
fi
source "$wnFoamRoot/etc/bashrc"
set -euo pipefail
[[ ${WM_PROJECT_VERSION:-} == "$wnFoamVersion" && ${WM_PROJECT_DIR:-} == "$wnFoamRoot" ]] || {
    echo "WindNinja requires OpenFOAM $wnFoamVersion at $wnFoamRoot." >&2
    exit 1
}

# Keep wmake intermediates out of the checkout and install in the user's OpenFOAM tree.
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp -R "$(dirname "$0")/../src/ninjafoam/$wnFoamVersion" "$work/"
mkdir -p "$FOAM_USER_APPBIN" "$FOAM_USER_LIBBIN"
cd "$work/$wnFoamVersion"
wmake -j 2 libso
wmake utility/applyInit
test -s "$FOAM_USER_LIBBIN/libWindNinja.so"
test -x "$FOAM_USER_APPBIN/applyInit"
