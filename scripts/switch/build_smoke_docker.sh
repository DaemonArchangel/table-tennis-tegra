#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Build the game-free probe inside devkitPro's container, not on the Switch.
set -euo pipefail
if (( $# < 2 )); then
  echo "Usage: bash $0 /path/to/masseffect-nx /path/to/mesa-sdk [build_smoke.py options]" >&2
  exit 2
fi
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd -P)"
candidate="$(cd "$1" && pwd -P)"
mesa="$(cd "$2" && pwd -P)"
shift 2
command -v docker >/dev/null || { echo "Docker is required" >&2; exit 1; }
docker info >/dev/null || { echo "Start Docker first" >&2; exit 1; }
[[ -f "$candidate/sdk/CMakeLists.txt" && -f "$mesa/SOURCE.txt" ]] || {
  echo "Prepare the pinned candidate and patched Mesa SDK first (see handoff/G2_SMOKE_TEST.md)" >&2
  exit 1
}
image="${TT_SMOKE_IMAGE:-tt-tegra-smoke-build:local}"
if ! docker image inspect "$image" >/dev/null 2>&1; then
  docker build -t "$image" - <<'DOCKERFILE'
FROM devkitpro/devkita64:latest
RUN apt-get update && apt-get install -y --no-install-recommends python3 git cmake ninja-build glslang-tools && rm -rf /var/lib/apt/lists/*
DOCKERFILE
fi
echo "Build image:"
docker image inspect --format '{{.Id}} {{json .RepoDigests}}' "$image"
# Same absolute paths inside the container keep CMake caches and upstream paths valid.
# Candidate is writable: the SDK writes its archives into sdk/out.
# The Mesa input is read-only. No privileged mode or device passthrough.
docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -e DEVKITPRO=/opt/devkitpro \
  -v "$root:$root" -v "$candidate:$candidate" -v "$mesa:$mesa:ro" -w "$root" "$image" \
  python3 scripts/switch/build_smoke.py --candidate "$candidate" --mesa-sdk "$mesa" "$@"
