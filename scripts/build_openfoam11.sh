#!/bin/bash
# OpenFOAM startup probes may return nonzero under errexit.
if [[ ! -r /opt/openfoam11/etc/bashrc ]]; then
    echo "Missing /opt/openfoam11/etc/bashrc. Re-run with INSTALL_OPENFOAM=ON." >&2
    exit 1
fi
source /opt/openfoam11/etc/bashrc
set -euo pipefail
[[ ${WM_PROJECT_VERSION:-} == 11 && ${WM_PROJECT_DIR:-} == /opt/openfoam11 ]] || {
    echo "WindNinja requires OpenFOAM 11 at /opt/openfoam11." >&2
    exit 1
}

# Keep wmake intermediates out of the checkout and install in the user's OpenFOAM tree.
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp -R "$(dirname "$0")/../src/ninjafoam/11" "$work/"
mkdir -p "$FOAM_USER_APPBIN" "$FOAM_USER_LIBBIN"
cd "$work/11"
wmake -j 2 libso
wmake utility/applyInit
test -s "$FOAM_USER_LIBBIN/libWindNinja.so"
test -x "$FOAM_USER_APPBIN/applyInit"
