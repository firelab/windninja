#!/bin/bash
set -euo pipefail
[[ $1 == ON ]] || exit 0

rc=$HOME/.bashrc
marker='# WindNinja OpenFOAM 11 initialization'
if [[ -f $rc ]] && grep -Fxq "$marker" "$rc"; then
    exit 0
fi

# Run after existing startup commands without rewriting user-managed settings.
{
    printf '\n%s\n' "$marker"
    cat <<'BASH'
if [[ ${WM_PROJECT_DIR:-} != /opt/openfoam11 || ${WM_PROJECT_VERSION:-} != 11 ]] && [[ -r /opt/openfoam11/etc/bashrc ]]; then
    source /opt/openfoam11/etc/bashrc
fi
BASH
} >> "$rc"
echo "Configured OpenFOAM 11 as the default in $rc for future Bash sessions."
