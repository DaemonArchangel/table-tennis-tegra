#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Private native ARM64 build; never uploads game data or generated code."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

from codegen.prepare_game import PIN, XEX_SHA256, audit, sha

ROOT = Path(__file__).resolve().parents[2]
MESA_PIN = "d4a00ea0ab3f59afb967cc5d779e4263d237bd77"
DRIVER = "opt/devkitpro/portlibs/switch/lib/libvulkan.a"
TARGET_FILES = {"libnx/lib/libnx.a", "libnx/switch.specs", "libnx/switch.ld",
                "portlibs/switch/lib/libz.a", "portlibs/switch/lib/libzstd.a",
                "portlibs/switch/lib/libexpat.a"}
CANDIDATE_URL = "https://github.com/nebadasSwifty/masseffect-nx.git"


def output(*args, env=None):
    return subprocess.check_output(list(map(str, args)), text=True, env=env).strip()


def run(args, env=None):
    print("+", " ".join(map(str, args)), flush=True)
    subprocess.run(list(map(str, args)), check=True, env=env)


def verify_hashes(root, manifest, names):
    root = root.resolve(strict=True)
    seen = set()
    for line in manifest.read_text(encoding="utf-8").splitlines():
        match = re.fullmatch(r"([0-9a-f]{64}) [ *](.+)", line)
        if not match:
            raise ValueError("Invalid checksum manifest: " + str(manifest))
        expected, name = match.groups()
        if name not in names or name in seen:
            raise ValueError("Unexpected or duplicate checksum entry: " + name)
        path = (root / name).resolve(strict=True)
        if not path.is_relative_to(root) or not path.is_file() or sha(path) != expected:
            raise ValueError("Dependency checksum mismatch: " + name)
        seen.add(name)
    if seen != names:
        raise ValueError("Incomplete checksum manifest: " + str(manifest))


def verify_private(work):
    if not work.is_dir() or work.resolve() != work:
        raise ValueError("Missing or redirected private codegen run")
    run(["git", "-C", ROOT, "check-ignore", "-q", (work / "arm64/tt-tegra-game.nro").relative_to(ROOT).as_posix()])
    report = json.loads((work / "compatibility.json").read_text(encoding="utf-8"))
    if (report.get("sdk_pin") != PIN or report.get("codegen_pass") is not True
            or report.get("supported_xex") is not True or report.get("codegen_exit") != 0
            or report.get("native_edits_applied") is not False):
        raise ValueError("Expected a successful unpatched 006A run")
    if sha(work / "private_work/default.xex") != XEX_SHA256:
        raise ValueError("Staged XEX fingerprint mismatch")
    for name in ("tabletennis_manifest.toml", "overrides.toml"):
        # Compare text rather than checkout-specific CRLF bytes.
        if (work / "project" / name).read_text(encoding="utf-8") != (ROOT / "project" / name).read_text(encoding="utf-8"):
            raise ValueError("Codegen input changed since 006A: " + name)
    generated = work / "project/generated/default"
    for name in ("sources.cmake", "tabletennis_init.cpp", "tabletennis_init.h",
                 "tabletennis_pch.h", "tabletennis_funcs.h"):
        if not (generated / name).is_file() or not (generated / name).stat().st_size:
            raise ValueError("Missing generated output: " + name)
    rules = json.loads((ROOT / "project/tools/native_edits.json").read_text(encoding="utf-8"))
    current = audit(generated, rules)
    for name in ("function_definitions", "rule_counts", "rules"):
        if current[name] != report[name]:
            raise ValueError("Generated code no longer matches 006A audit: " + name)
    # Audit checks specific functions and counts, not the hash of every generated file.
    return generated


def prepare_candidate(candidate, fetch, env):
    if not candidate.exists():
        if not fetch:
            raise ValueError("SDK missing; rerun with --prepare-sdk to fetch game-free dependencies")
        candidate.parent.mkdir(parents=True, exist_ok=True)
        run(["git", "init", candidate], env)
        run(["git", "-C", candidate, "config", "core.autocrlf", "false"], env)
        run(["git", "-C", candidate, "remote", "add", "origin", CANDIDATE_URL], env)
        run(["git", "-C", candidate, "fetch", "--depth=1", "origin", PIN], env)
        run(["git", "-C", candidate, "checkout", "--detach", "FETCH_HEAD"], env)
    if Path(output("git", "-C", candidate, "rev-parse", "--show-toplevel", env=env)).resolve() != candidate:
        raise ValueError("Candidate must be the root of its own Git checkout")
    if output("git", "-C", candidate, "rev-parse", "HEAD", env=env) != PIN:
        raise ValueError("SDK revision mismatch")
    if output("git", "-C", candidate, "status", "--porcelain", "--untracked-files=no", env=env):
        raise ValueError("Tracked SDK sources changed; use a clean Horizon checkout")
    if fetch:
        run([sys.executable, candidate / "tools/fetch_thirdparty.py"], env)
    run([sys.executable, ROOT / "scripts/switch/prepare_sdk.py", candidate], env)
    if output("git", "-C", candidate, "status", "--porcelain", "--untracked-files=no", env=env):
        raise ValueError("SDK preparation changed tracked sources")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--run-name", default="first")
    p.add_argument("--mesa-sdk", type=Path, required=True, help="Extracted tt-nvk-sdk artifact")
    p.add_argument("--devkitpro", type=Path,
                   default=Path("C:/devkitPro" if os.name == "nt" else os.environ.get("DEVKITPRO", "/opt/devkitpro")))
    p.add_argument("--prepare-sdk", action="store_true", help="Fetch pinned game-free SDK dependencies (network)")
    p.add_argument("--configure-only", action="store_true")
    p.add_argument("--jobs", type=int, default=4)
    a = p.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9_-]+", a.run_name) or a.jobs < 1:
        raise ValueError("Invalid run name or parallel job count")
    for tool in ("git", "cmake", "ninja"):
        if not shutil.which(tool):
            raise ValueError("Missing host tool on PATH: " + tool)
    work = ROOT / "build/switch-private" / a.run_name
    generated = verify_private(work)
    mesa = a.mesa_sdk.resolve(strict=True)
    dkp = a.devkitpro.resolve(strict=True)
    if (mesa / "sdk-pin.txt").read_text().strip() != PIN:
        raise ValueError("NVK SDK pin mismatch")
    provenance = (mesa / "SOURCE.txt").read_text()
    if MESA_PIN not in provenance or "mesa-switch-masseffect.patch" not in provenance:
        raise ValueError("Unexpected Mesa source provenance")
    verify_hashes(mesa, mesa / "SHA256SUMS", {DRIVER})
    verify_hashes(dkp, mesa / "target-sha256.txt", TARGET_FILES)
    suffix = ".exe" if os.name == "nt" else ""
    compiler = dkp / ("devkitA64/bin/aarch64-none-elf-g++" + suffix)
    nm = dkp / ("devkitA64/bin/aarch64-none-elf-nm" + suffix)
    env = dict(os.environ, DEVKITPRO=dkp.as_posix())
    if os.name == "nt":
        env["PATH"] = str(dkp / "msys2/usr/bin") + os.pathsep + env.get("PATH", "")
    # Native Windows git may default to CRLF; the pinned FFmpeg header is byte-checked.
    fetch_env = dict(env, GIT_CONFIG_COUNT="1", GIT_CONFIG_KEY_0="core.autocrlf", GIT_CONFIG_VALUE_0="false")
    expected_gcc = (mesa / "gcc-version.txt").read_text().strip()
    if output(compiler, "-dumpfullversion", env=env) != expected_gcc:
        raise ValueError("devkitA64 GCC version mismatch; expected " + expected_gcc)
    for name in ("elf2nro", "nacptool"):
        if not (dkp / ("tools/bin/" + name + suffix)).is_file():
            raise ValueError("Missing Switch packaging tool: " + name)
    archive = mesa / DRIVER
    other = dkp / "portlibs/switch/lib/libvulkan.a"
    if other.exists() and sha(other) != sha(archive):
        raise ValueError("Conflicting libvulkan.a in devkitPro portlibs; use an isolated install")
    symbols = output(nm, "-g", "--defined-only", archive, env=env)
    if not re.search(r" [BD] nvk_switch_draw$", symbols, re.M):
        raise ValueError("NVK archive missing expected patched symbol")
    candidate = (ROOT / ".tools/masseffect-nx-horizon").resolve()
    if not candidate.is_relative_to(ROOT / ".tools"):
        raise ValueError("SDK directory is redirected outside .tools")
    prepare_candidate(candidate, a.prepare_sdk, fetch_env)
    build = work / "arm64"
    if build.resolve() != build:
        raise ValueError("Redirected private build directory")
    build.mkdir(exist_ok=True)
    print("TT_GAME BEGIN arm64-configure", flush=True)
    run(["cmake", "-S", ROOT / "scripts/switch/game", "-B", build, "-G", "Ninja",
         "-DCMAKE_BUILD_TYPE=Release",
         "-DCMAKE_TOOLCHAIN_FILE=" + (candidate / "tools/switch/cmake/switch-devkitA64.cmake").as_posix(),
         "-DDEVKITPRO=" + dkp.as_posix(), "-DREXSDK_DIR=" + (candidate / "sdk").as_posix(),
         "-DREXGLUE_SWITCH_NVK_SDK=" + archive.parent.parent.as_posix(),
         "-DTT_GENERATED_DIR=" + generated.as_posix()], env)
    if a.configure_only:
        print("TT_GAME PASS arm64-configure (no NRO built)", flush=True)
        return
    run(["cmake", "--build", build, "--target", "tt-tegra-game", "--parallel", a.jobs], env)
    elf = build / "tt-tegra-game"
    nro = build / "tt-tegra-game.nro"
    if not elf.is_file() or not nro.is_file() or not nro.stat().st_size:
        raise ValueError("Missing private ELF or NRO")
    if not re.search(r"^0000000000000000 T _start$", output(nm, elf, env=env), re.M):
        raise ValueError("ELF entry _start not at zero; do not deploy")
    print("TT_GAME PASS private-arm64-link", flush=True)
    print("Private NRO:", nro, flush=True)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, KeyError, subprocess.CalledProcessError) as exc:
        print("TT_GAME FAIL:", exc, file=sys.stderr)
        sys.exit(1)
