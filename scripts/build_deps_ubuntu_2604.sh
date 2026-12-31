#!/bin/bash
# Ubuntu 26.04 with Universe enabled. Builds the experimental OpenFOAM 14 targets.
# Set NINJA_GUI=OFF to skip Qt or NINJAFOAM=OFF to skip OpenFOAM.
# INSTALL_OPENFOAM=OFF uses an existing /opt/openfoam14 installation.
# SETUP_OPENFOAM_ENV=OFF leaves ~/.bashrc unchanged.
exec bash "$(dirname "$0")/install_ubuntu_deps.sh" resolute
