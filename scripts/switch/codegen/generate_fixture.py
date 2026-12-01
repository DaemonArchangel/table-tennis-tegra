#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Original PPC instruction fixtures, big-endian, for the pinned recompile-tests CLI."""
from pathlib import Path
import argparse
import struct
import subprocess
import hashlib

p = argparse.ArgumentParser()
p.add_argument("--generator", type=Path, required=True)
p.add_argument("--output", type=Path, required=True)
a = p.parse_args()
out = a.output.resolve()
bin_dir, asm_dir, gen_dir = (out / x for x in ("bin", "asm", "generated"))
for directory in (bin_dir, asm_dir, gen_dir):
    directory.mkdir(parents=True, exist_ok=True)
# Independent leaf functions, with no branch-discovery ambiguity.
# The offsets in nm-style map are relative to the CLI's 0x82010000 base.
functions = [
    ("test_add", [0x7C632214, 0x4E800020],
     "add 3,3,4", ["#_REGISTER_IN r3 0x100000000", "#_REGISTER_IN r4 0x23"],
     ["#_REGISTER_OUT r3 0x100000023"]),
    ("test_memory", [0x90640000, 0x80640000, 0x4E800020],
     "stw 3,0(4)\n    lwz 3,0(4)", ["#_REGISTER_IN r3 0x12345678", "#_REGISTER_IN r4 0x10000"],
     ["#_REGISTER_OUT r3 0x12345678", "#_MEMORY_OUT 0x10000 12345678"]),
    ("test_immediate", [0x3863FFFB, 0x4E800020],
     "addi 3,3,-5", ["#_REGISTER_IN r3 0x9"], ["#_REGISTER_OUT r3 0x4"]),
]
data = bytearray()
maps, asm, names = [], [], []
for name, words, instructions, inputs, outputs in functions:
    maps.append(f"{len(data):08x} T {name}")
    names.append(f"tt_fixture_{0x82010000 + len(data):X}")
    data.extend(struct.pack(f">{len(words)}I", *words))
    asm.extend([name + ":", *inputs, "    " + instructions, "    blr", *outputs, ""])
(bin_dir / "tt_fixture.bin").write_bytes(data)
(bin_dir / "tt_fixture.map").write_text("\n".join(maps) + "\n")
(asm_dir / "tt_fixture.s").write_text("\n".join(asm) + "\n")
subprocess.run([str(a.generator.resolve()), "recompile-tests", "--bin-dir", str(bin_dir),
                "--asm-dir", str(asm_dir), "--output", str(gen_dir)], check=True)
required = ["ppc_config.h", "ppc_test_decls.h", "ppc_test_functions.cpp", "ppc_test_cases.cpp"]
for filename in required:
    path = gen_dir / filename
    if not path.is_file() or not path.stat().st_size:
        raise SystemExit(f"Missing generated output: {path}")
decls = (gen_dir / "ppc_test_decls.h").read_text()
body = (gen_dir / "ppc_test_functions.cpp").read_text()
for name in names:
    if f"DECLARE_REX_FUNC({name})" not in decls or f"DEFINE_REX_FUNC({name})" not in body:
        raise SystemExit(f"Missing generated implementation: {name}")
if "REX_UNIMPLEMENTED(" in body:
    raise SystemExit("Unexpected unsupported opcode")
# Guard against successful CLI exit with no generated test bodies.
if "REX_STORE_U32" not in body or "REX_LOAD_U32" not in body:
    raise SystemExit("Expected emitted guest memory operations absent")
for path in sorted(out.rglob("*")):
    if path.is_file():
        print(hashlib.sha256(path.read_bytes()).hexdigest(), path.relative_to(out))
print("TT_CODEGEN PASS synthetic-generation")
