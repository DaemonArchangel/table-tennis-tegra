#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Private game codegen and native-edit compatibility report. No upload or build."""
import argparse
import collections
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[3]
PIN = "650e14ef109fb0d39bd68ba8d7af61fe459265b8"
# Same executable fingerprint enforced by project/tools/disc_image.py.
XEX_SHA256 = "04a98280c688ae4208ae20e2983dbe2aa094b943d935509035efe1931a7679b8"
PATTERN = re.compile(r'DEFINE_REX_FUNC\((\w+)\) \{.*?(?=\nDEFINE_REX_FUNC|\Z)', re.S)


def sha(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def digest(text):
    return hashlib.sha256(text.encode()).hexdigest()


def audit(folder, rules):
    by_name = {rule["name"]: rule for rule in rules}
    if len(by_name) != len(rules):
        raise ValueError("Duplicate rules in native edit manifest")
    seen = collections.defaultdict(list)
    count = 0
    for path in sorted(folder.glob("*.cpp")):
        for match in PATTERN.finditer(path.read_text(encoding="utf-8")):
            count += 1
            if match.group(1) in by_name:
                seen[match.group(1)].append(digest(match.group(0)))
    for name in by_name:
        if name.endswith(".h") and (folder / name).is_file():
            seen[name].append(digest((folder / name).read_text(encoding="utf-8")))
    result = []
    for name, rule in by_name.items():
        hashes = seen[name]
        state = "missing" if not hashes else "duplicate" if len(hashes) != 1 else (
            "exact-input" if hashes[0] == rule["input_sha256"] else
            "already-patched" if hashes[0] == rule["output_sha256"] else "different")
        # Report only project-authored symbol names and classifications; no
        # game bytes, generated text, file paths or proprietary hashes.
        result.append({"rule": name, "state": state})
    return {"function_definitions": count,
            "rule_counts": dict(collections.Counter(row["state"] for row in result)),
            "rules": result}


def check_kit(kit):
    if (kit / "sdk-pin.txt").read_text().strip() != PIN:
        raise ValueError("Generator kit SDK revision mismatch")
    entries = set()
    for line in (kit / "SHA256SUMS").read_text(encoding="utf-8").splitlines():
        match = re.fullmatch(r"([0-9a-f]{64}) [ *](.+)", line)
        if not match:
            raise ValueError("Invalid kit checksum entry")
        expected, name = match.groups()
        path = (kit / name).resolve()
        if not path.is_relative_to(kit) or path in entries or not path.is_file():
            raise ValueError("Invalid or duplicate kit checksum path")
        if sha(path) != expected:
            raise ValueError("Kit checksum mismatch: " + name)
        entries.add(path)
    executable = kit / ("rexglue.exe" if os.name == "nt" else "rexglue")
    if executable.resolve() not in entries or (kit / "sdk-pin.txt").resolve() not in entries:
        raise ValueError("Kit executable or SDK pin missing from checksum manifest")
    for path in kit.glob("*.dll"):
        if path.resolve() not in entries:
            raise ValueError("Unchecked DLL in generator kit: " + path.name)
    if not executable.is_file():
        raise ValueError("Generator executable missing")
    return executable


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--xex", type=Path, required=True, help="Your extracted retail default.xex")
    p.add_argument("--kit", type=Path, required=True, help="Extracted CI tt-host-codegen directory")
    p.add_argument("--run-name", default="first", help="New directory name under build/switch-private")
    args = p.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9_-]+", args.run_name):
        raise ValueError("run-name must be a single safe name")
    xex = args.xex.resolve(strict=True)
    if not xex.is_file() or xex.stat().st_size > 16 * 1024 * 1024 or sha(xex) != XEX_SHA256:
        raise ValueError("Unsupported retail XEX; expected the desktop project's USA/Europe revision (545407DF)")
    kit = args.kit.resolve(strict=True)
    generator = check_kit(kit)
    work = ROOT / "build/switch-private" / args.run_name
    if work.resolve() != work or work.exists():
        raise ValueError("Use a new private run directory (no symlinks or overwrites)")
    # Refuse to stage original-derived files unless Git actually ignores them.
    subprocess.run(["git", "check-ignore", "-q", (work.relative_to(ROOT) / "private_work/default.xex").as_posix()],
                   cwd=ROOT, check=True)
    project = work / "project"
    inputs = work / "private_work"
    inputs.mkdir(parents=True)
    project.mkdir()
    shutil.copy2(xex, inputs / "default.xex")
    if sha(inputs / "default.xex") != XEX_SHA256:
        raise ValueError("Staged XEX hash mismatch")
    for name in ("tabletennis_manifest.toml", "overrides.toml"):
        shutil.copy2(ROOT / "project" / name, project / name)
    # No game-specific codegen optimizations, no forced continuation after errors,
    # no edits to tracked project files. Preserve the original function overrides.
    print("TT_GAME BEGIN production-codegen", flush=True)
    with (work / "codegen.log").open("wb") as log:
        rc = subprocess.run([str(generator), "codegen", str(project / "tabletennis_manifest.toml")],
                            cwd=project, stdout=log, stderr=subprocess.STDOUT).returncode
    report = {"sdk_pin": PIN, "codegen_exit": rc, "supported_xex": True}
    if rc == 0:
        folder = project / "generated/default"
        required = ("sources.cmake", "tabletennis_init.h", "tabletennis_init.cpp",
                    "tabletennis_pch.h", "tabletennis_funcs.h")
        report["missing_outputs"] = [name for name in required if not (folder / name).is_file()
                                     or not (folder / name).stat().st_size]
        if not report["missing_outputs"]:
            rules = json.loads((ROOT / "project/tools/native_edits.json").read_text())
            report.update(audit(folder, rules))
    report["codegen_pass"] = rc == 0 and report.get("missing_outputs") == [] and report.get("function_definitions", 0) > 0
    report["native_edits_applied"] = False
    report["nro_built"] = False
    (work / "compatibility.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    print("Private outputs:", work)
    print("Share only compatibility.json; do not share generated files or the raw codegen log.")
    print("TT_GAME " + ("PASS" if report["codegen_pass"] else "FAIL") + " production-codegen")
    return 0 if report["codegen_pass"] else 1


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (ValueError, OSError, subprocess.CalledProcessError) as exc:
        print("TT_GAME FAIL:", exc, file=sys.stderr)
        sys.exit(1)
