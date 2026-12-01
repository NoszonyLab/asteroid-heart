#!/bin/bash
# package.sh <output directory>: the packages, built with the SDK
set -euo pipefail
cd "$(dirname "$0")/.."
# shellcheck source=/dev/null
. "$ASTEROID_SDK_ENV"

# From the environment above.
: "${sdk_work:?}"
out=$1
version=$(sdk_version layer/recipes-heart/asteroid-heart/asteroid-heart_git.bb)
root=$sdk_work/root

# The SDK has no nemo-keepalive: that of the same feed
feed=https://release.asteroidos.org/archive/2026-10-30/ipk/armv7vehf-neon
keepalive=$sdk_work/keepalive
mkdir -p "$keepalive"
while read -r sum file; do
    sdk_fetch "$sum" "$feed/$file" "$sdk_work/$file"
    (cd "$sdk_work" && ar x "$file" && tar -xf data.tar.* -C "$keepalive" && rm data.tar.* control.tar.* debian-binary)
done <<L
8ca5b7a32084e0b102c990841aad3f56b35cd906cb1a0a54a12b54e9399d1c1f libkeepalive-dev_+git0+c38d05b5eb-r1_armv7vehf-neon.ipk
b7dfe142854d48d23c15f14df9be81a80931bf4265ee329fae4f3287848a1efb libkeepalive1_+git0+c38d05b5eb-r1_armv7vehf-neon.ipk
f3df463fd5969f9e6cfd1f927727de1c08f3ced3a510991a575deba38f098a82 libiphb0_+git0+69f059da35-r1_armv7vehf-neon.ipk
L

sdk_cmake . "$sdk_work/build" "$root" -DBUILD_TESTING=OFF -DUSER_UNIT_DIR=lib/systemd/user \
    -DKEEPALIVE_ROOT="$keepalive/usr"
mkdir -p "$root/usr/lib/systemd/user/default.target.wants"
ln -s ../heartd.service "$root/usr/lib/systemd/user/default.target.wants/heartd.service"
sdk_text "$root" asteroid-heart COPYING
sdk_ipk .github/packages/asteroid-heart "$root" "$version" "$out"
