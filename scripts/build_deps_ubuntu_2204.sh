#!/bin/bash
set -euo pipefail

packages=(pkg-config libboost-program-options-dev libboost-date-time-dev
          libboost-test-dev libshp-dev libomp-dev libgdal-dev libnetcdf-dev libhwloc-dev)
if [[ ${NINJA_GUI:-ON} == ON ]]; then
    packages+=(libgl1-mesa-dev qt6-base-dev qt6-webengine-dev
               qt6-webengine-dev-tools libqt6webenginecore6-bin)
fi

if [[ ${INSTALL_OPENFOAM:-ON} == ON ]]; then
    wget -qO- https://dl.openfoam.org/gpg.key | sudo tee /usr/share/keyrings/openfoam.asc >/dev/null
    echo 'deb [signed-by=/usr/share/keyrings/openfoam.asc] http://dl.openfoam.org/ubuntu jammy main' |
        sudo tee /etc/apt/sources.list.d/openfoam.list >/dev/null
    packages+=(openfoam11)
fi
sudo apt-get update
sudo apt-get install -y "${packages[@]}"
