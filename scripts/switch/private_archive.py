#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Validate private generated source ZIP or trusted game-free NVK artifact.
No networking, upload, generation or compilation.
"""
import argparse
import collections
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import zipfile

REQUIRED = {"sources.cmake", "tabletennis_init.cpp", "tabletennis_init.h",
            "tabletennis_pch.h", "tabletennis_funcs.h"}
META = {"codegen.build.stamp", "codegen.d", "codegen.partition.json", "codegen.stamp"}
FUNCTION = re.compile(r"^DEFINE_REX_FUNC\((\w+)\) \{", re.M)
SOURCE = re.compile(r"\$\{CMAKE_CURRENT_LIST_DIR\}/([A-Za-z0-9_.-]+\.cpp)")


def extract(archive, output, nvk=False):
    output = output.resolve(strict=True)
    if any(output.iterdir()):
        raise ValueError("Extraction destination must be empty")
    seen = set()
    with zipfile.ZipFile(archive) as z:
        files = [m for m in z.infolist() if not m.is_dir()]
        if len(files) > 10000 or sum(m.file_size for m in files) > 1024**3:
            raise ValueError("Unexpected archive size")
        for m in files:
            name = m.orig_filename
            parts = name.split("/")
            if (any(not p or p in (".", "..") or "\\" in p or ":" in p or "\0" in p
                    or p.endswith((".", " ")) for p in parts)
                    or name.casefold() in seen
                    or stat.S_ISLNK(m.external_attr >> 16)):
                raise ValueError("Unsafe or duplicate ZIP entry")
            seen.add(name.casefold())
            if nvk:
                # Preserve only the files exported by the game-free CI job.
                if name not in {"SOURCE.txt", "sdk-pin.txt", "source-commit.txt",
                                "gcc-version.txt", "target-sha256.txt", "SHA256SUMS",
                                "opt/devkitpro/portlibs/switch/lib/libvulkan.a"}:
                    if parts[0] != "source-notices":
                        raise ValueError("Unexpected NVK artifact member")
                relative = PurePosixPath(name)
            else:
                if name == "generated/rexglue.cmake":
                    continue
                if len(parts) != 3 or parts[:2] != ["generated", "default"]:
                    raise ValueError("Unexpected generated archive member")
                if parts[2] in META:
                    continue
                if parts[2] != "sources.cmake" and not re.fullmatch(r"[A-Za-z0-9_.-]+\.(?:cpp|h)", parts[2]):
                    raise ValueError("Unexpected generated file type")
                relative = PurePosixPath(*parts[1:])
            dst = output.joinpath(*relative.parts)
            if not dst.resolve().is_relative_to(output):
                raise ValueError("Unsafe extraction destination")
            dst.parent.mkdir(parents=True, exist_ok=True)
            with z.open(m) as source, dst.open("xb") as target:
                shutil.copyfileobj(source, target)
    if nvk:
        for name in ("SOURCE.txt", "sdk-pin.txt", "gcc-version.txt", "target-sha256.txt",
                     "SHA256SUMS", "opt/devkitpro/portlibs/switch/lib/libvulkan.a"):
            if not (output / name).is_file():
                raise ValueError("Incomplete NVK artifact")
        print("TT_GAME PASS nvk-input")
        return
    folder = output / "default"
    if not REQUIRED <= {p.name for p in folder.iterdir()}:
        raise ValueError("Incomplete generated source set")
    manifest = (folder / "sources.cmake").read_text(encoding="utf-8")
    names = SOURCE.findall(manifest)
    # Accept the known declarative source-list grammar, not arbitrary CMake.
    if not re.fullmatch(r"set\(GENERATED_SOURCES\s*(?:\$\{CMAKE_CURRENT_LIST_DIR\}/[A-Za-z0-9_.-]+\.cpp\s+)+\)", 
                        re.sub(r"(?m)^\s*#.*$", "", manifest).strip()):
        raise ValueError("Unexpected generated CMake source-list grammar")
    if len(names) != len(set(names)) or set(names) != {p.name for p in folder.glob("*.cpp")}:
        raise ValueError("Generated CMake source list mismatch")
    functions = collections.Counter()
    for p in folder.glob("*.cpp"):
        functions.update(FUNCTION.findall(p.read_text(encoding="utf-8")))
    if not functions or any(v != 1 for v in functions.values()):
        raise ValueError("Missing or duplicate generated function definitions")
    print(f"TT_GAME PASS generated-input ({len(functions)} unique functions, {len(names)} source files)")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--nvk", action="store_true")
    p.add_argument("archive", type=Path)
    p.add_argument("output", type=Path)
    a = p.parse_args()
    extract(a.archive, a.output, a.nvk)
