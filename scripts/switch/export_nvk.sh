#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Export ONLY game-independent ARM64 driver and target ABI information.
set -euo pipefail
[[ $# == 3 ]] || { echo "usage: export_nvk.sh MESA_SDK CANDIDATE OUTPUT"; exit 2; }
mesa="$(cd "$1" && pwd -P)"
candidate="$(cd "$2" && pwd -P)"
out="$3"
pin=d4a00ea0ab3f59afb967cc5d779e4263d237bd77
sdk=650e14ef109fb0d39bd68ba8d7af61fe459265b8
rel=opt/devkitpro/portlibs/switch/lib/libvulkan.a
[[ "$(git -C "$candidate" rev-parse HEAD)" == "$sdk" ]]
(cd "$mesa" && sha256sum -c SHA256SUMS)
grep -F "$pin" "$mesa/SOURCE.txt"
grep -F 'mesa-switch-masseffect.patch' "$mesa/SOURCE.txt"
mkdir -p "$out/$(dirname "$rel")" "$out/source-notices"
out="$(cd "$out" && pwd -P)"
cp "$mesa/$rel" "$out/$rel"
cp "$mesa/SOURCE.txt" "$out/"
cp "$candidate/mesa/mesa-switch-masseffect.patch" "$out/source-notices/"
# Include exact upstream license texts, also on a Mesa cache hit.
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
curl --fail --location --retry 3 --silent --show-error \
  "https://github.com/danfromtico/mesa-switch/archive/$pin.tar.gz" -o "$tmp/source.tar.gz"
tar -xzf "$tmp/source.tar.gz" --strip-components=1 -C "$out/source-notices" \
  --wildcards '*/licenses/*' '*/docs/license.rst'
printf '%s\n' \
  "https://github.com/danfromtico/mesa-switch/tree/$pin" \
  "https://github.com/nebadasSwifty/masseffect-nx/tree/$sdk/mesa" \
  "https://github.com/DaemonArchangel/table-tennis-tegra/blob/$GITHUB_SHA/.github/workflows/horizon-smoke.yml" \
  > "$out/source-notices/SOURCES.txt"
printf '%s\n' "$sdk" > "$out/sdk-pin.txt"
printf '%s\n' "$GITHUB_SHA" > "$out/source-commit.txt"
# Same devkitPro base image that built the successful smoke probes.
docker run --rm --entrypoint /bin/bash devkitpro/devkita64:latest -c \
  '/opt/devkitpro/devkitA64/bin/aarch64-none-elf-g++ -dumpfullversion' > "$out/gcc-version.txt"
docker run --rm --entrypoint /bin/bash devkitpro/devkita64:latest -c \
  'set -e; cd /opt/devkitpro; sha256sum libnx/lib/libnx.a libnx/switch.specs libnx/switch.ld portlibs/switch/lib/libz.a portlibs/switch/lib/libzstd.a portlibs/switch/lib/libexpat.a' \
  > "$out/target-sha256.txt"
(cd "$out" && sha256sum "$rel" > SHA256SUMS)
echo "TT_GAME PASS nvk-export"
