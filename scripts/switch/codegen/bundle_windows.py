#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Package only the pinned SDK's native Windows host tool; never game data."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile

PIN = "650e14ef109fb0d39bd68ba8d7af61fe459265b8"

def copy_thirdparty_notices(thirdparty, licenses):
    # Filter by basename before stat(): unused macOS framework links may be
    # inaccessible on Windows. Do not suppress errors on actual notice files.
    for file in thirdparty.rglob("*"):
        if file.name.lower().split(".")[0] not in ("license", "copying", "notice"):
            continue
        if file.is_file():
            dst = licenses / "thirdparty" / file.relative_to(thirdparty)
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(file, dst)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--candidate", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args()
    candidate = args.candidate.resolve()
    if subprocess.check_output(["git", "-C", str(candidate), "rev-parse", "HEAD"], text=True).strip() != PIN:
        raise ValueError("Unexpected SDK revision")
    from patch_windows_host import verify
    verify(candidate)
    binary = candidate / "sdk/out/win-amd64/rexglue.exe"
    if not binary.is_file():
        raise ValueError("Native generator missing: " + str(binary))
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve(strict=True)
        kit = root / "tt-host-codegen"
        kit.mkdir()
        shutil.copy2(binary, kit / binary.name)
        for dll in binary.parent.glob("*.dll"):
            shutil.copy2(dll, kit / dll.name)
        (kit / "sdk-pin.txt").write_text(PIN + "\n", encoding="utf-8")
        (kit / "source-commit.txt").write_text(os.environ["GITHUB_SHA"] + "\n", encoding="utf-8")
        licenses = kit / "licenses"
        licenses.mkdir()
        shutil.copy2(candidate / "sdk/LICENSE", licenses / "SDK-LICENSE")
        shutil.copy2(candidate / "THIRD_PARTY_NOTICES.md", licenses / "THIRD_PARTY_NOTICES.md")
        copy_thirdparty_notices(candidate / "sdk/thirdparty", licenses)
        shutil.copy2(Path(__file__).with_name("patch_windows_host.py"), licenses / "patch_windows_host.py")
        (licenses / "SOURCE.txt").write_text("https://github.com/nebadasSwifty/masseffect-nx/tree/" + PIN + "/sdk\nWindows host only: see patch_windows_host.py for the exact applied filesystem changes.\n", encoding="utf-8")
        # No compiler/SDK directories in the child executable's PATH.
        env = dict(os.environ, PATH=str(kit) + os.pathsep + str(Path(os.environ["SystemRoot"]) / "System32"))
        help_result = subprocess.run([str(kit / "rexglue.exe"), "codegen", "--help"],
                                     cwd=root, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (kit / "codegen-help.txt").write_bytes(help_result.stdout)
        if help_result.returncode:
            print(help_result.stdout.decode(errors="replace"), flush=True)
            raise ValueError(f"Relocated generator help failed: exit 0x{help_result.returncode & 0xffffffff:08x}")
        fixture = Path(__file__).with_name("generate_fixture.py").resolve()
        # The Python executable is absolute; only its child generator needs the staged DLLs.
        result = subprocess.run([sys.executable, str(fixture), "--generator", str(kit / "rexglue.exe"),
                                 "--output", str(root / "fixture")], cwd=root, env=env,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (kit / "self-test.txt").write_bytes(result.stdout)
        print(result.stdout.decode(errors="replace"))
        if result.returncode or b"TT_CODEGEN PASS synthetic-generation" not in result.stdout:
            raise ValueError("Relocated Windows generator self-test failed")
        lines = []
        for path in sorted(kit.rglob("*")):
            if path.is_file():
                lines.append(hashlib.sha256(path.read_bytes()).hexdigest() + "  " + path.relative_to(kit).as_posix())
        (kit / "SHA256SUMS").write_text("\n".join(lines) + "\n", encoding="utf-8")
        from prepare_game import check_kit, open_kit
        check_kit(kit)
        archive = args.output / "tt-host-codegen-windows-x86_64.zip"
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
            for path in sorted(kit.rglob("*")):
                if path.is_file():
                    z.write(path, path.relative_to(root).as_posix())
        # Validate the actual downloadable ZIP with the same loader users run.
        with open_kit(archive) as unpacked:
            check_kit(unpacked)
        print("TT_GAME PASS windows-host-kit", archive)

if __name__ == "__main__":
    main()
