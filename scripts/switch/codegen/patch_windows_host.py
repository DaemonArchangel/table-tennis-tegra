#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Apply/verify exact Windows-host filesystem compatibility edits."""
import argparse
from pathlib import Path
import subprocess

PIN = "650e14ef109fb0d39bd68ba8d7af61fe459265b8"
RENAME_FILE = "sdk/src/filesystem/devices/host_path_index.cpp"
POOL_FILE = "sdk/src/filesystem/devices/startup_trace.cpp"
OLD = """  if (std::rename(temporal.c_str(), path.c_str()) != 0) {
    std::filesystem::remove(path, ec);
    if (std::rename(temporal.c_str(), path.c_str()) != 0) {"""
NEW = """  std::filesystem::rename(temporal, path, ec);
  if (ec) {
    std::filesystem::remove(path, ec);
    std::filesystem::rename(temporal, path, ec);
    if (ec) {"""

# MSVC deque move construction is not noexcept; vector growth tries copying
# deque<unique_ptr<...>>, which is ill-formed. Outer deque supports the same
# indexed access/resize/iteration without relocating existing inner queues.
POOL_OLD = "  std::vector<std::deque<std::unique_ptr<FileHandle>>> pool;"
POOL_NEW = "  std::deque<std::deque<std::unique_ptr<FileHandle>>> pool;"
EDITS = {RENAME_FILE: (OLD, NEW), POOL_FILE: (POOL_OLD, POOL_NEW)}


def git(candidate, *args):
    return subprocess.check_output(["git", "-C", str(candidate), *args], text=True, encoding="utf-8")


def expected(candidate):
    if git(candidate, "rev-parse", "HEAD").strip() != PIN:
        raise ValueError("Unexpected SDK revision")
    result = {}
    for file, (old, new) in EDITS.items():
        original = git(candidate, "show", PIN + ":" + file)
        if original.count(old) != 1:
            raise ValueError("Windows patch does not match pinned source: " + file)
        result[file] = (original, original.replace(old, new))
    return result


def verify(candidate):
    changes = expected(candidate)
    status = set(git(candidate, "status", "--porcelain", "--untracked-files=no").splitlines())
    if status != {" M " + file for file in changes}:
        raise ValueError("Unexpected SDK tracked modifications: " + repr(status))
    for file, (_, patched) in changes.items():
        if (candidate / file).read_text(encoding="utf-8") != patched:
            raise ValueError("Windows host patch differs from expected source: " + file)


def apply(candidate):
    changes = expected(candidate)
    if git(candidate, "status", "--porcelain", "--untracked-files=no").strip():
        raise ValueError("Windows host patch requires a clean pinned SDK")
    for file, (original, _) in changes.items():
        if (candidate / file).read_text(encoding="utf-8") != original:
            raise ValueError("Windows host source differs from pinned revision: " + file)
    for file, (_, patched) in changes.items():
        (candidate / file).write_text(patched, encoding="utf-8", newline="\n")
    verify(candidate)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--candidate", type=Path, required=True)
    args = parser.parse_args()
    apply(args.candidate.resolve())
