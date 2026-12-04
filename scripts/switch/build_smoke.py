#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Configure/build the game-free Horizon probe using external, pinned dependencies.

No network downloads, patch application, clock changes or game data access.
Run from Linux/WSL with devkitPro and the patched NVK archive already prepared.
"""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

PIN = "650e14ef109fb0d39bd68ba8d7af61fe459265b8"
MESA_PIN = "d4a00ea0ab3f59afb967cc5d779e4263d237bd77"
ROOT = Path(__file__).resolve().parents[2]


def output(*args):
    return subprocess.check_output(args, text=True).strip()


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def require_file(path):
    if not path.is_file():
        raise ValueError(f"missing required file: {path}")
    return path


def run(argv, env):
    print("+", " ".join(map(str, argv)), flush=True)
    subprocess.run(list(map(str, argv)), check=True, env=env)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--candidate", type=Path, required=True,
                   help="Mass Effect NX repo at the audited revision, with thirdparty prepared")
    p.add_argument("--mesa-sdk", type=Path, required=True,
                   help="output root of the candidate mesa/build_mesa_docker.sh")
    p.add_argument("--devkitpro", type=Path, default=Path(os.environ.get("DEVKITPRO", "/opt/devkitpro")))
    p.add_argument("--build-dir", type=Path, default=ROOT / "build/switch-smoke")
    p.add_argument("--jobs", type=int, default=4)
    p.add_argument("--codegen-dir", type=Path, help="Original synthetic host-generated PPC directory")
    p.add_argument("--configure-only", action="store_true")
    args = p.parse_args()
    try:
        if args.jobs < 1:
            raise ValueError("--jobs must be positive")
        for tool in ("git", "cmake", "ninja"):
            if not shutil.which(tool):
                raise ValueError(f"{tool} not found on PATH")
        candidate, mesa, dkp, build = (x.resolve() for x in
                                     (args.candidate, args.mesa_sdk, args.devkitpro, args.build_dir))
        if output("git", "-C", str(candidate), "rev-parse", "--show-toplevel") != str(candidate):
            raise ValueError("candidate must be a Git repository root")
        if output("git", "-C", str(candidate), "rev-parse", "HEAD") != PIN:
            raise ValueError("candidate revision does not match " + PIN)
        if output("git", "-C", str(candidate), "status", "--porcelain", "--untracked-files=no"):
            raise ValueError("tracked candidate files are modified; use a clean pinned checkout")
        if build == ROOT or build == candidate or build.is_relative_to(candidate):
            raise ValueError("use a separate build directory outside the candidate checkout")
        sdk = candidate / "sdk"
        toolchain = require_file(candidate / "tools/switch/cmake/switch-devkitA64.cmake")
        require_file(sdk / "CMakeLists.txt")
        require_file(sdk / "thirdparty/CMakeLists.txt")
        portlibs = mesa / "opt/devkitpro/portlibs/switch"
        archive = require_file(portlibs / "lib/libvulkan.a")
        provenance = require_file(mesa / "SOURCE.txt").read_text()
        if MESA_PIN not in provenance or "mesa-switch-masseffect.patch" not in provenance:
            raise ValueError("Mesa SOURCE.txt does not identify the audited driver and patch")
        bin_dir = dkp / "devkitA64/bin"
        compiler = require_file(bin_dir / "aarch64-none-elf-g++")
        nm = require_file(bin_dir / "aarch64-none-elf-nm")
        require_file(dkp / "libnx/switch.specs")
        require_file(dkp / "tools/bin/elf2nro")
        require_file(dkp / "tools/bin/nacptool")
        # Same static-driver capability marker checked by the pinned upstream build.
        symbols = output(str(nm), "-g", "--defined-only", str(archive))
        if not re.search(r" [BD] nvk_switch_draw$", symbols, re.M):
            raise ValueError("NVK archive lacks patched nvk_switch_draw symbol")
        env = dict(os.environ, DEVKITPRO=str(dkp))
        print("Candidate:", PIN, flush=True)
        print("Mesa archive SHA256:", sha256(archive), flush=True)
        print("Compiler:", output(str(compiler), "--version").splitlines()[0], flush=True)
        print("CMake:", output("cmake", "--version").splitlines()[0], flush=True)
        print("Ninja:", output("ninja", "--version"), flush=True)
        generated = args.codegen_dir.resolve() if args.codegen_dir else None
        if generated:
            for filename in ("ppc_config.h", "ppc_test_decls.h", "ppc_test_functions.cpp"):
                path = require_file(generated / filename)
                print("Synthetic generated input:", path.name, sha256(path), flush=True)
        run(["cmake", "-S", ROOT / "scripts/switch/smoke", "-B", build, "-G", "Ninja",
             "-DCMAKE_BUILD_TYPE=Release", f"-DCMAKE_TOOLCHAIN_FILE={toolchain}",
             f"-DDEVKITPRO={dkp}", f"-DREXSDK_DIR={sdk}",
             f"-DREXGLUE_SWITCH_NVK_SDK={portlibs}",
             f"-DTT_CODEGEN_DIR={generated or ''}"], env)
        if not args.configure_only:
            targets = ("tt-tegra-smoke", "tt-tegra-present", "tt-tegra-shader", "tt-tegra-ppc", "tt-tegra-pm4", "tt-tegra-guest-gpu", "tt-tegra-ucode", "tt-tegra-translated-draw", "tt-tegra-guest-draw", "tt-tegra-guest-swap", "tt-tegra-gpu-timestamps")
            if generated:
                targets += ("tt-tegra-codegen",)
            run(["cmake", "--build", build, "--target", "tt-tegra-game-host-contract",
                 "--parallel", args.jobs], env)
            run(["cmake", "--build", build, "--target", *targets,
                 "--parallel", args.jobs], env)
            for target in targets:
                nro = require_file(build / (target + ".nro"))
                elf = require_file(build / target)
                elf_symbols = output(str(nm), str(elf))
                if not re.search(r"^0000000000000000 T _start$", elf_symbols, re.M):
                    raise ValueError(f"{target}: ELF entry _start is not at zero; do not deploy")
                if target == "tt-tegra-codegen":
                    # Require the overridable weak entry and strong original
                    # implementation to share the same ELF address.
                    symbols = {}
                    for line in elf_symbols.splitlines():
                        fields = line.split()
                        if len(fields) == 3:
                            addr, kind, name = fields
                            symbols[name] = (addr, kind)
                    for name in ("tt_fixture_82010000", "tt_fixture_82010008",
                                 "tt_fixture_82010014"):
                        alias = symbols.get(name)
                        body = symbols.get("__imp__" + name)
                        if not alias or not body or alias[1] != "W" or body[1] != "T" or alias[0] != body[0]:
                            raise ValueError(f"generated weak alias mismatch: {name}: {alias} vs {body}")
                        print("TT_CODEGEN PASS weak-alias", name, alias[0], flush=True)
                print("NRO:", nro, "SHA256:", sha256(nro), flush=True)
                print("ELF (keep for diagnostics):", elf, flush=True)
        else:
            print("Configuration only; no NRO built.")
        return 0
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"TT_SMOKE build error: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
