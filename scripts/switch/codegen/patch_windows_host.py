#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Apply/verify the exact Windows-host filesystem compatibility edit."""
import argparse
from pathlib import Path
import subprocess

PIN = "650e14ef109fb0d39bd68ba8d7af61fe459265b8"
FILE = "sdk/src/filesystem/devices/host_path_index.cpp"
OLD = """  if (std::rename(temporal.c_str(), path.c_str()) != 0) {
    std::filesystem::remove(path, ec);
    if (std::rename(temporal.c_str(), path.c_str()) != 0) {"""
NEW = """  std::filesystem::rename(temporal, path, ec);
  if (ec) {
    std::filesystem::remove(path, ec);
    std::filesystem::rename(temporal, path, ec);
    if (ec) {"""


def git(candidate, *args):
    return subprocess.check_output(["git", "-C", str(candidate), *args], text=True, encoding="utf-8")


def expected(candidate):
    if git(candidate, "rev-parse", "HEAD").strip() != PIN:
        raise ValueError("Unexpected SDK revision")
    original = git(candidate, "show", PIN + ":" + FILE)
    if original.count(OLD) != 1:
        raise ValueError("Windows rename patch does not match pinned source")
    return original, original.replace(OLD, NEW)


def verify(candidate):
    _, patched = expected(candidate)
    if git(candidate, "status", "--porcelain", "--untracked-files=no").strip() != "M " + FILE:
        raise ValueError("Unexpected SDK tracked modifications")
    if (candidate / FILE).read_text(encoding="utf-8") != patched:
        raise ValueError("Windows host patch differs from expected source")


def apply(candidate):
    original, patched = expected(candidate)
    if git(candidate, "status", "--porcelain", "--untracked-files=no").strip():
        raise ValueError("Windows host patch requires a clean pinned SDK")
    path = candidate / FILE
    if path.read_text(encoding="utf-8") != original:
        raise ValueError("Windows host source differs from pinned revision")
    path.write_text(patched, encoding="utf-8", newline="\n")
    verify(candidate)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--candidate", type=Path, required=True)
    args = parser.parse_args()
    apply(args.candidate.resolve())
