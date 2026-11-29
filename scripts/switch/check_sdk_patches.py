#!/usr/bin/env python3
"""Read-only, independent Git patch checks against a Mass Effect NX checkout."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

PIN = "650e14ef109fb0d39bd68ba8d7af61fe459265b8"
ROOT = Path(__file__).resolve().parents[2]
PRIORITY = {"0005", "0006", "0028"}


def git(root, *args):
    return subprocess.run(["git", "-C", str(root), *args], text=True,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("checkout", type=Path, help="Mass Effect NX repository root (contains sdk/)")
    ap.add_argument("--patch-dir", type=Path, default=ROOT / "project/sdk-patches")
    ap.add_argument("--expected-revision", default=PIN, help="Override only for an intentional re-audit")
    ap.add_argument("--priority-only", action="store_true")
    args = ap.parse_args()
    checkout = args.checkout.resolve()
    head = git(checkout, "rev-parse", "HEAD")
    top = git(checkout, "rev-parse", "--show-toplevel")
    if head.returncode or top.returncode or Path(top.stdout.strip()).resolve() != checkout:
        ap.error("checkout must be the root of a Git working tree")
    if head.stdout.strip() != args.expected_revision:
        ap.error("unexpected candidate revision: " + head.stdout.strip())
    if not (checkout / "sdk/CMakeLists.txt").is_file():
        ap.error("expected sdk/CMakeLists.txt in the candidate checkout")
    status = git(checkout, "status", "--porcelain", "--untracked-files=all")
    if status.returncode or status.stdout.strip():
        ap.error("candidate checkout must be clean, including untracked files")
    patches = sorted(args.patch_dir.resolve().glob("*.patch"))
    if args.priority_only:
        patches = [p for p in patches if p.name.split("-", 1)[0] in PRIORITY]
        if len(patches) != len(PRIORITY):
            ap.error("priority patch set incomplete")
    if not patches:
        ap.error("no patches found")
    results = []
    for patch in patches:
        fwd = git(checkout, "apply", "--check", "--directory=sdk", str(patch))
        rev = git(checkout, "apply", "--check", "--reverse", "--directory=sdk", str(patch))
        state = {(True, False): "forward", (False, True): "reverse",
                 (True, True): "ambiguous", (False, False): "context-mismatch"}[
                     (fwd.returncode == 0, rev.returncode == 0)]
        results.append({"patch": patch.name, "sha256": hashlib.sha256(patch.read_bytes()).hexdigest(),
                        "state": state, "forward_error": fwd.stderr.strip(),
                        "reverse_error": rev.stderr.strip()})
    after = git(checkout, "status", "--porcelain", "--untracked-files=all")
    if after.returncode or after.stdout.strip():
        ap.error("candidate checkout changed during audit")
    print(json.dumps({"revision": head.stdout.strip(), "independent_checks": True,
                      "results": results}, indent=2))
    # This is an inventory, not a build verdict. Priority mode fails closed.
    return int(args.priority_only and any(r["state"] != "forward" for r in results))


if __name__ == "__main__":
    raise SystemExit(main())
