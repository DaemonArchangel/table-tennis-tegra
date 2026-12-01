#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Convert validated little-endian SPIR-V binary into a C++ uint32_t array."""
import argparse
from pathlib import Path
import struct

p = argparse.ArgumentParser()
p.add_argument("input", type=Path)
p.add_argument("output", type=Path)
p.add_argument("name", choices=["probe_vert", "probe_frag"])
a = p.parse_args()
data = a.input.read_bytes()
if len(data) < 20 or len(data) % 4 or data[:4] != b"\x03\x02\x23\x07":
    raise SystemExit("invalid SPIR-V header or size")
words = struct.unpack(f"<{len(data)//4}I", data)
rows = ["    " + ", ".join(f"0x{x:08x}u" for x in words[i:i+8]) + ","
        for i in range(0, len(words), 8)]
a.output.write_text("#pragma once\n#include <cstdint>\n"
                    f"inline constexpr uint32_t {a.name}[] = {{\n"
                    + "\n".join(rows) + "\n};\n")
