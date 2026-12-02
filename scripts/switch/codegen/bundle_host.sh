#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Public, game-free host compiler kit. Does not package system libraries.
set -euo pipefail
[[ $# == 2 ]] || { echo "usage: bundle_host.sh CANDIDATE OUTPUT_DIRECTORY" >&2; exit 2; }
candidate="$(cd "$1" && pwd -P)"
mkdir -p "$2"
out="$(cd "$2" && pwd -P)"
pin=650e14ef109fb0d39bd68ba8d7af61fe459265b8
[[ "$(git -C "$candidate" rev-parse HEAD)" == "$pin" ]]
[[ -z "$(git -C "$candidate" status --porcelain --untracked-files=no)" ]]
root="$(mktemp -d)"
trap 'rm -rf "$root"' EXIT
kit="$root/tt-host-codegen"
mkdir -p "$kit/lib" "$kit/licenses"
binary="$(realpath "$candidate/sdk/out/host/rexglue")"
cp "$binary" "$kit/rexglue.bin"
ldd "$binary" | tee "$kit/original-ldd.txt"
if grep -q 'not found' "$kit/original-ldd.txt"; then
  echo "Unresolved dependency in host generator" >&2
  exit 1
fi
# ldd prints transitive dependencies. Preserve the loader's SONAME spelling,
# not merely the name of the ultimate symlink target.
while read -r name arrow path rest; do
  [[ "$arrow" == '=>' && "$path" == "$candidate/"* ]] || continue
  [[ "$name" != */* && -f "$path" ]]
  cp -L "$path" "$kit/lib/$name"
done < "$kit/original-ldd.txt"
cat > "$kit/rexglue" <<'WRAPPER'
#!/usr/bin/env bash
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd -P)"
export LD_LIBRARY_PATH="$here/lib"
exec "$here/rexglue.bin" "$@"
WRAPPER
chmod +x "$kit/rexglue" "$kit/rexglue.bin"
printf '%s\n' "$pin" > "$kit/sdk-pin.txt"
printf '%s\n' "$GITHUB_SHA" > "$kit/source-commit.txt"
cp "$candidate/sdk/LICENSE" "$kit/licenses/SDK-LICENSE"
cp "$candidate/THIRD_PARTY_NOTICES.md" "$kit/licenses/THIRD_PARTY_NOTICES.md"
# Include license/notice texts from fetched dependencies, with original paths.
while IFS= read -r -d '' file; do
  rel="$(realpath --relative-to="$candidate/sdk" "$file")"
  mkdir -p "$kit/licenses/$(dirname "$rel")"
  cp -L "$file" "$kit/licenses/$rel"
done < <(find "$candidate/sdk/thirdparty" -type f \( -iname 'license' -o -iname 'license.*' -o -iname 'copying' -o -iname 'copying.*' -o -iname 'notice' -o -iname 'notice.*' \) -print0)
printf '%s\n' 'Source: https://github.com/nebadasSwifty/masseffect-nx/tree/650e14ef109fb0d39bd68ba8d7af61fe459265b8/sdk' > "$kit/licenses/SOURCE.txt"
# Ensure the relocated binary does not resolve any library from the SDK tree.
LD_LIBRARY_PATH="$kit/lib" ldd "$kit/rexglue.bin" | tee "$kit/bundle-ldd.txt"
if grep -q 'not found' "$kit/bundle-ldd.txt" || grep -Fq "$candidate/" "$kit/bundle-ldd.txt"; then
  echo "Relocated generator still has missing or checkout-local dependencies" >&2
  exit 1
fi
"$kit/rexglue" codegen --help > "$kit/codegen-help.txt"
# Retest the executable from its new location before shipping it.
script_dir="$(cd "$(dirname "$0")" && pwd -P)"
python3 "$script_dir/generate_fixture.py" --generator "$kit/rexglue" --output "$root/fixture" | tee "$kit/self-test.txt"
grep -Fx 'TT_CODEGEN PASS synthetic-generation' "$kit/self-test.txt"
(cd "$kit" && find . -type f ! -name SHA256SUMS -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS)
tar -C "$root" -czf "$out/tt-host-codegen-linux-x86_64.tar.gz" tt-host-codegen
sha256sum "$out/tt-host-codegen-linux-x86_64.tar.gz"
