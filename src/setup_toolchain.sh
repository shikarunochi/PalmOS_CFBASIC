#!/bin/sh
# Fetch gcc-m68k-linux-gnu into /tmp/m68kroot without apt locks.
set -e
cat > /tmp/apt-src.list <<'SRC'
deb http://azure.archive.ubuntu.com/ubuntu noble main universe
deb http://azure.archive.ubuntu.com/ubuntu noble-updates main universe
SRC
mkdir -p /tmp/aptlists/partial /tmp/aptcache/archives/partial /tmp/m68kroot
apt-get -o Dir::Etc::sourcelist=/tmp/apt-src.list -o Dir::Etc::sourceparts=/dev/null -o Dir::State::lists=/tmp/aptlists -o Dir::Cache=/tmp/aptcache -o Acquire::Languages=none update -qq
apt-get -o Dir::Etc::sourcelist=/tmp/apt-src.list -o Dir::Etc::sourceparts=/dev/null -o Dir::State::lists=/tmp/aptlists -o Dir::Cache=/tmp/aptcache install -y --download-only gcc-m68k-linux-gnu >/dev/null 2>&1
for d in /tmp/aptcache/archives/*.deb; do dpkg-deb -x "$d" /tmp/m68kroot; done
echo "export PATH=/tmp/m68kroot/usr/bin:\$PATH LD_LIBRARY_PATH=/tmp/m68kroot/usr/lib/x86_64-linux-gnu"
