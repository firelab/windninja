#!/bin/bash

root=${1:?installation prefix required}
work=${2:?temporary directory required}
# OpenFOAM startup probes can return nonzero under errexit.
source /opt/openfoam11/etc/bashrc
set -euo pipefail
[[ $WM_PROJECT_VERSION == 11 ]]
export FOAM_USER_APPBIN="$work/bin" FOAM_USER_LIBBIN="$work/lib"
export PATH="$FOAM_USER_APPBIN:$PATH"
export LD_LIBRARY_PATH="$FOAM_USER_LIBBIN:$LD_LIBRARY_PATH"
mkdir -p "$FOAM_USER_APPBIN" "$FOAM_USER_LIBBIN"
cp -r src/ninjafoam/11 "$work/"
(
    cd "$work/11"
    wmake -j 2 libso
    wmake utility/applyInit
)
test -s "$FOAM_USER_LIBBIN/libWindNinja.so"
test -x "$FOAM_USER_APPBIN/applyInit"

unset WINDNINJA_DATA
cd "$work"
test -x "$root/bin/WindNinja"
cli="$root/bin/WindNinja_cli"
"$cli" --help
examples="$root/etc/windninja/example-files"
for threads in 1 2; do
    out="$work/run-$threads"
    mkdir "$out"
    cp "$examples/missoula_valley.tif" "$out/"
    sed -E "s/^num_threads .*/num_threads = $threads/
        s/^elevation_file .*/elevation_file = missoula_valley.tif/
        s/^number_of_iterations .*/number_of_iterations = 50/
        s/^write_goog_output .*/write_goog_output = false/
        s/^write_ascii_output .*/write_ascii_output = true/" \
        "$examples/cli_momentumSolver_diurnal.cfg" > "$out/run.cfg"
    (
        cd "$out"
        "$cli" run.cfg 2>&1 | tee run.log
        grep -q 'Sampling at requested output height' run.log
        if compgen -G "missoula_valley_*.tif" >/dev/null; then
            echo "Unexpected GeoTIFF output in ASCII-only run" >&2
            exit 1
        fi
        grep -Eq "^nProcs[[:space:]]*:[[:space:]]*$threads$" NINJAFOAM_*/log.simpleFoam
        for field in vel ang; do
            grid=(*_"$field".asc)
            test "${#grid[@]}" -eq 1
            awk -v field="$field" '
                NR == 1 { cols = $2 }
                NR == 2 { rows = $2 }
                NR == 6 { nodata = $2 }
                NR > 6 {
                    if (NF != cols) exit 1
                    for (i = 1; i <= NF; ++i) {
                        if ($i !~ /^-?[0-9]+([.][0-9]+)?$/) exit 1
                        if ($i == nodata) continue
                        if ($i < 0 || (field == "ang" && $i > 360)) exit 1
                        valid++
                    }
                }
                END { if (!valid || NR != rows + 6) exit 1 }
            ' "${grid[0]}"
        done
    )
done
