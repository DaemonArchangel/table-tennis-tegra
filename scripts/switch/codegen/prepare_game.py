#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Private game codegen and native-edit compatibility report. No upload or build."""
import argparse
import collections
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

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
    # Compare canonical paths on both sides (Windows TEMP may use aliases).
    kit = kit.resolve(strict=True)
    if (kit / "sdk-pin.txt").read_text().strip() != PIN:
        raise ValueError("Generator kit SDK revision mismatch")
    entries = set()
    for line in (kit / "SHA256SUMS").read_text(encoding="utf-8").splitlines():
        match = re.fullmatch(r"([0-9a-f]{64}) [ *](.+)", line)
        if not match:
            raise ValueError("Invalid kit checksum entry")
        expected, name = match.groups()
        path = (kit / name).resolve()
        if not path.is_relative_to(kit):
            raise ValueError(f"Kit checksum path escapes root: {name!r}; resolved={path}; root={kit}")
        if path in entries:
            raise ValueError(f"Duplicate kit checksum path: {name!r}; resolved={path}")
        if not path.is_file():
            raise ValueError(f"Kit checksum path is not a file: {name!r}; resolved={path}")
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


def resolve_xex(path):
    """Accept either an executable or the root of an already extracted disc."""
    path = path.resolve(strict=True)
    if path.is_dir():
        path = path / "default.xex"
    if not path.is_file():
        raise ValueError("Select the extracted game directory containing default.xex, or default.xex itself")
    return path


@contextmanager
def open_kit(path):
    """Use an unpacked kit or a trusted CI Windows ZIP (including the outer artifact)."""
    path = path.resolve(strict=True)
    if path.is_dir():
        yield path
        return
    if path.suffix.lower() != ".zip":
        raise ValueError("Select the extracted kit directory or the Windows kit ZIP")
    inner_name = "tt-host-codegen-windows-x86_64.zip"
    with tempfile.TemporaryDirectory(prefix="tt-codegen-kit-") as tmp:
        root = Path(tmp).resolve()
        with zipfile.ZipFile(path) as archive:
            if [m.orig_filename for m in archive.infolist()] == [inner_name]:
                inner = root / inner_name
                with archive.open(inner_name) as source, inner.open("xb") as target:
                    shutil.copyfileobj(source, target)
                path = inner
        with zipfile.ZipFile(path) as archive:
            seen = set()
            for member in archive.infolist():
                # ZipInfo.filename normalizes backslashes on Windows; validate raw name.
                name = member.orig_filename
                parts = name.rstrip("/").split("/")
                if (len(parts) < 2 or parts[0] != "tt-host-codegen"
                        or any(not part or part in (".", "..") or "\\" in part
                               or ":" in part or "\0" in part or part.endswith((".", " ")) for part in parts)):
                    raise ValueError("Unexpected kit archive path: " + name)
                target = root.joinpath(*parts)
                if not target.resolve().is_relative_to(root) or name.rstrip("/").casefold() in seen:
                    raise ValueError("Unsafe or duplicate kit archive path")
                seen.add(name.rstrip("/").casefold())
                if member.is_dir():
                    target.mkdir(parents=True, exist_ok=True)
                else:
                    target.parent.mkdir(parents=True, exist_ok=True)
                    with archive.open(member) as source, target.open("xb") as dest:
                        shutil.copyfileobj(source, dest)
        yield root / "tt-host-codegen"


def main():
    p = argparse.ArgumentParser(description=__doc__)
    game = p.add_mutually_exclusive_group(required=True)
    game.add_argument("--xex", type=Path, help="Your extracted retail default.xex")
    game.add_argument("--game-root", type=Path, help="Extracted disc directory containing default.xex")
    p.add_argument("--kit", type=Path, required=True, help="Extracted CI kit directory or Windows kit/artifact ZIP")
    p.add_argument("--run-name", default="first", help="New directory name under build/switch-private")
    args = p.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9_-]+", args.run_name):
        raise ValueError("run-name must be a single safe name")
    xex = resolve_xex(args.xex or args.game_root)
    if not xex.is_file() or xex.stat().st_size > 16 * 1024 * 1024 or sha(xex) != XEX_SHA256:
        raise ValueError("Unsupported retail XEX; expected the desktop project's USA/Europe revision (545407DF)")
    with open_kit(args.kit) as kit:
        return prepare(args, xex, check_kit(kit))


def prepare(args, xex, generator):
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
    except (ValueError, OSError, zipfile.BadZipFile, subprocess.CalledProcessError) as exc:
        print("TT_GAME FAIL:", exc, file=sys.stderr)
        sys.exit(1)
