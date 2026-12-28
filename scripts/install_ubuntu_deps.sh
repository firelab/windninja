#!/bin/bash
# Shared by the Ubuntu 22.04 and 24.04 installers. Requires Universe.
set -euo pipefail

source /etc/os-release
if [[ ${ID:-} != ubuntu || ${VERSION_CODENAME:-} != "${1:-}" ]]; then
    echo "Use the dependency script matching your Ubuntu release." >&2
    exit 2
fi

NINJA_GUI=${NINJA_GUI-ON}
NINJAFOAM=${NINJAFOAM-ON}
# A build using an existing OpenFOAM installation still needs hwloc.
INSTALL_OPENFOAM=${INSTALL_OPENFOAM-$NINJAFOAM}
SETUP_OPENFOAM_ENV=${SETUP_OPENFOAM_ENV-ON}
for option in NINJA_GUI NINJAFOAM INSTALL_OPENFOAM SETUP_OPENFOAM_ENV; do
    case ${!option} in
        ON|OFF) ;;
        *) echo "$option must be ON or OFF." >&2; exit 2 ;;
    esac
done

packages=(build-essential cmake git python3
          libboost-program-options-dev libboost-date-time-dev libboost-test-dev
          libshp-dev libomp-dev libgdal-dev libnetcdf-dev)
# Jammy also provides pkg-config through the conflicting pkgconf package.
if ! command -v pkg-config >/dev/null; then
    packages+=(pkg-config)
fi
if [[ $NINJA_GUI == ON ]]; then
    packages+=(libgl-dev qt6-base-dev qt6-webengine-dev
               qt6-webengine-dev-tools libqt6webenginecore6-bin)
fi
if [[ $NINJAFOAM == ON ]]; then
    packages+=(libhwloc-dev)
fi

as_root=()
if (( EUID != 0 )); then
    as_root=(sudo)
fi
if [[ $INSTALL_OPENFOAM == ON ]]; then
    # Older installers used add-apt-repository without a signed-by option.
    legacy=/etc/apt/sources.list.d/archive_uri-http_dl_openfoam_org_ubuntu-${VERSION_CODENAME}.list
    if [[ -f $legacy ]] && grep -q '^deb http://dl.openfoam.org/ubuntu ' "$legacy"; then
        echo "Existing OpenFOAM source in $legacy conflicts with a scoped key." >&2
        echo "Disable that source first or use INSTALL_OPENFOAM=OFF with an existing installation." >&2
        exit 1
    fi
    if ! command -v wget >/dev/null || [[ ! -s /etc/ssl/certs/ca-certificates.crt ]]; then
        "${as_root[@]}" apt-get update --error-on=any
        "${as_root[@]}" apt-get install -y ca-certificates wget
    fi

    key=$(mktemp)
    trap 'rm -f "$key"' EXIT
    wget -O "$key" https://dl.openfoam.org/gpg.key
    grep -q '^-----BEGIN PGP PUBLIC KEY BLOCK-----' "$key"
    "${as_root[@]}" install -m 0644 "$key" /usr/share/keyrings/openfoam.asc
    echo "deb [signed-by=/usr/share/keyrings/openfoam.asc] http://dl.openfoam.org/ubuntu $VERSION_CODENAME main" |
        "${as_root[@]}" install -m 0644 /dev/stdin /etc/apt/sources.list.d/openfoam.list
    packages+=(openfoam11)
fi

"${as_root[@]}" apt-get update --error-on=any
"${as_root[@]}" apt-get install -y "${packages[@]}"

if [[ $INSTALL_OPENFOAM == ON ]]; then
    if [[ $SETUP_OPENFOAM_ENV == ON ]]; then
        # Run the redirect as the invoking user, including when sudo launched the installer.
        as_user=()
        if (( EUID == 0 )) && [[ -n ${SUDO_USER:-} ]]; then
            as_user=(sudo -H -u "$SUDO_USER" --)
        fi
        "${as_user[@]}" bash -eu <<'BASH'
rc=$HOME/.bashrc
if [[ -f $rc ]] && grep -Eiq '^[^#]*(source|[.])[[:space:]]+[^#]*openfoam[^#]*/etc/bashrc' "$rc"; then
    echo "Keeping existing OpenFOAM setup in $rc."
else
    printf '\n# OpenFOAM 11\n[ -r /opt/openfoam11/etc/bashrc ] && source /opt/openfoam11/etc/bashrc\n' >> "$rc"
    echo "Enabled OpenFOAM 11 in $rc for future Bash sessions."
fi
BASH
    fi
    echo "To enable OpenFOAM 11 in the current shell, run:"
    echo "source /opt/openfoam11/etc/bashrc"
fi
echo "cmake -S . -B build -DNINJA_GUI=$NINJA_GUI -DNINJAFOAM=$NINJAFOAM -DBUILD_TESTING=ON"
echo "cmake --build build --parallel"
