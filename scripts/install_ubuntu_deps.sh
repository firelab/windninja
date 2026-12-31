#!/bin/bash
# Shared by the Ubuntu 22.04, 24.04 and 26.04 installers. Requires Universe.
set -euo pipefail

source /etc/os-release
if [[ ${ID:-} != ubuntu || ${VERSION_CODENAME:-} != "${1:-}" ]]; then
    echo "Use the dependency script matching your Ubuntu release." >&2
    exit 2
fi

foam_version=11
repo_arch=
if [[ $VERSION_CODENAME == resolute ]]; then
    foam_version=14
    # The Foundation repository publishes amd64, not Resolute's amd64v3 index.
    repo_arch="arch=amd64 "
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
    if [[ $VERSION_CODENAME == resolute ]]; then
        packages+=(qt6-webchannel-dev)
    fi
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
        echo "Using the existing OpenFOAM repository in $legacy."
    else
        if ! command -v wget >/dev/null || [[ ! -s /etc/ssl/certs/ca-certificates.crt ]]; then
            "${as_root[@]}" apt-get update --error-on=any
            "${as_root[@]}" apt-get install -y ca-certificates wget
        fi

        key=$(mktemp)
        trap 'rm -f "$key"' EXIT
        wget -O "$key" https://dl.openfoam.org/gpg.key
        grep -q '^-----BEGIN PGP PUBLIC KEY BLOCK-----' "$key"
        "${as_root[@]}" install -m 0644 "$key" /usr/share/keyrings/openfoam.asc
        echo "deb [${repo_arch}signed-by=/usr/share/keyrings/openfoam.asc] http://dl.openfoam.org/ubuntu $VERSION_CODENAME main" |
            "${as_root[@]}" install -m 0644 /dev/stdin /etc/apt/sources.list.d/openfoam.list
    fi
    packages+=("openfoam$foam_version")
fi

"${as_root[@]}" apt-get update --error-on=any
"${as_root[@]}" apt-get install -y "${packages[@]}"

if [[ $NINJAFOAM == ON || $INSTALL_OPENFOAM == ON ]]; then
    # Keep OpenFOAM outputs and shell configuration owned by the invoking user.
    scripts=$(dirname "$0")
    as_user=()
    if (( EUID == 0 )) && [[ -n ${SUDO_USER:-} ]]; then
        as_user=(sudo -H -u "$SUDO_USER" --)
    fi
    if [[ $NINJAFOAM == ON ]]; then
        "${as_user[@]}" bash "$scripts/build_openfoam.sh" "$foam_version"
    fi
    "${as_user[@]}" bash "$scripts/setup_openfoam_env.sh" "$SETUP_OPENFOAM_ENV" "$foam_version"
    echo "To enable OpenFOAM $foam_version in the current shell, run:"
    echo "source /opt/openfoam$foam_version/etc/bashrc"
fi
echo "cmake -S . -B build -DNINJA_GUI=$NINJA_GUI -DNINJAFOAM=$NINJAFOAM -DBUILD_TESTING=ON"
echo "cmake --build build --parallel"
