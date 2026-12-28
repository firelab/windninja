#!/bin/bash
# For CLI only without NinjaFoam, set NINJA_GUI=OFF NINJAFOAM=OFF.
# Set SETUP_OPENFOAM_ENV=OFF to leave ~/.bashrc unchanged.
exec bash "$(dirname "$0")/install_ubuntu_deps.sh" jammy
