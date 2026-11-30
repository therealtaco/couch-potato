#!/bin/bash
# Build Couch Potato as a real Arch package and install it, the way an end user would.
#   ./install-arch.sh        build and install (asks for your password to install)
# To remove it again:        sudo pacman -R couch-potato
# Your settings in ~/.config/couch-potato are left alone by both.
set -e
cd "$(dirname "$0")"
export COUCH_POTATO_SRC="$PWD"
cd packaging/arch
makepkg -fsi
