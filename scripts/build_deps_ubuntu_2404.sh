#!/bin/bash
# For CLI only without NinjaFoam, set NINJA_GUI=OFF NINJAFOAM=OFF.
# NinjaFoam builds libWindNinja.so and applyInit against /opt/openfoam11.
# INSTALL_OPENFOAM=OFF skips package installation when 11 is already installed.
# By default new Bash sessions select OpenFOAM 11 after existing startup settings.
# Set SETUP_OPENFOAM_ENV=OFF to leave ~/.bashrc unchanged.
exec bash "$(dirname "$0")/install_ubuntu_deps.sh" noble
