#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Prepare fetched FFmpeg configuration for the pinned Horizon SDK.

Only modifies untracked third-party material in the external SDK checkout.
"""
import hashlib
from pathlib import Path
import subprocess
import sys

PIN = "650e14ef109fb0d39bd68ba8d7af61fe459265b8"
ORIGINAL = "b6a504a887f5c933eddfb68d88c906e9f41de323"
SWITCH = "c2a507ccff96ad072bb4c971bbd21448ddc94592"
WMV3 = "396ad9d0e05b7f432cee2bcddd59b9f442bc1952"


def blob(data):
    return hashlib.sha1(f"blob {len(data)}\0".encode() + data).hexdigest()


def main():
    if len(sys.argv) != 2:
        sys.exit("Usage: prepare_sdk.py /path/to/masseffect-nx")
    root = Path(sys.argv[1]).resolve()
    head = subprocess.check_output(["git", "-C", str(root), "rev-parse", "HEAD"], text=True).strip()
    if head != PIN:
        sys.exit("Unexpected SDK revision")
    folder = root / "sdk/thirdparty/FFmpeg"
    path = folder / "config.h"
    for name, expected in [("config_switch_aarch64.h", SWITCH),
                           ("config_masseffect_wmv3.h", WMV3)]:
        if blob((folder / name).read_bytes()) != expected:
            sys.exit("Unexpected configuration header: " + name)
    original = path.read_bytes()
    prefix = b'#if defined(__SWITCH__) && defined(__aarch64__)\n#include "config_switch_aarch64.h"\n#include "config_masseffect_wmv3.h"\n#else\n'
    suffix = b'\n#endif /* Horizon configuration */\n'
    if original.startswith(prefix) and original.endswith(suffix):
        if blob(original[len(prefix):-len(suffix)]) != ORIGINAL:
            sys.exit("Modified underlying FFmpeg config")
        print("Horizon FFmpeg config already prepared")
        return
    if blob(original) != ORIGINAL:
        sys.exit("Unexpected fetched FFmpeg config.h; refusing to overwrite")
    # Do not impersonate Linux or disable codecs. Select upstream Horizon config
    # and its matching WMV3 codec configuration before desktop branches.
    path.write_bytes(prefix + original + suffix)
    print("Prepared Horizon FFmpeg configuration:", blob(path.read_bytes()))


if __name__ == "__main__":
    main()
