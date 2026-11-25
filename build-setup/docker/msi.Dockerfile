# The Windows installer packer for one exported game (tools/packaging/make_msi.py): wixl from msitools, which writes
# .msi files on Linux from a WiX-style .wxs file. It is a build tool here: nothing of it ships inside a game or an
# installer. msitools: LGPL-2.1-or-later (gitlab.gnome.org/GNOME/msitools); the installer it writes is the plain
# Windows Installer database format, with the game's own files and licences inside (docs/DEPENDENCIES.md).
#
#   docker build -t kke-build-msi -f build-setup/docker/msi.Dockerfile build-setup/docker
FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends wixl msitools python3 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
