#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Game-free tests for the private codegen compatibility report."""
import tempfile
import unittest
import zipfile
from pathlib import Path
from prepare_game import PATTERN, audit, digest, open_kit, resolve_xex


class AuditTest(unittest.TestCase):
    def test_classifications_and_redaction(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            a = "DEFINE_REX_FUNC(a) {\n  original();\n}\n"
            b = "DEFINE_REX_FUNC(b) {\n  changed();\n}\n"
            c = "DEFINE_REX_FUNC(c) {\n  different();\n}\n"
            d = "DEFINE_REX_FUNC(d) {\n}\n"
            # The production regex stops just before the separator newline
            # preceding the next DEFINE_REX_FUNC, not after it.
            fixture = "\n".join((a, b, c, d, d))
            self.assertEqual([m.group(0) for m in PATTERN.finditer(fixture)], [a, b, c, d, d])
            (root / "test.cpp").write_text(fixture)
            (root / "test.h").write_text("header\n")
            rules = [
                {"name": "a", "input_sha256": digest(a), "output_sha256": "x"},
                {"name": "b", "input_sha256": "x", "output_sha256": digest(b)},
                {"name": "c", "input_sha256": "x", "output_sha256": "y"},
                {"name": "d", "input_sha256": digest(d), "output_sha256": "x"},
                {"name": "e", "input_sha256": "x", "output_sha256": "y"},
                {"name": "test.h", "input_sha256": digest("header\n"), "output_sha256": "x"},
            ]
            report = audit(root, rules)
            self.assertEqual(report["function_definitions"], 5)
            self.assertEqual(report["rule_counts"], {"exact-input": 2, "already-patched": 1,
                                                     "different": 1, "duplicate": 1, "missing": 1})
            self.assertNotIn("original()", str(report))
            self.assertNotIn(digest(a), str(report))


class LocalInputTest(unittest.TestCase):
    def test_extracted_game_root(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            with self.assertRaises(ValueError):
                resolve_xex(root)
            xex = root / "default.xex"
            xex.write_bytes(b"synthetic")
            self.assertEqual(resolve_xex(root), xex)
            self.assertEqual(resolve_xex(xex), xex)

    def test_inner_and_outer_kit_archives(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            inner = root / "tt-host-codegen-windows-x86_64.zip"
            outer = root / "artifact.zip"
            with zipfile.ZipFile(inner, "w") as archive:
                archive.writestr("tt-host-codegen/rexglue.exe", b"synthetic")
            with zipfile.ZipFile(outer, "w") as archive:
                archive.write(inner, inner.name)
            for path in (inner, outer):
                with open_kit(path) as kit:
                    self.assertEqual((kit / "rexglue.exe").read_bytes(), b"synthetic")
                self.assertFalse(kit.exists())

    def test_reject_unsafe_archive_paths(self):
        with tempfile.TemporaryDirectory() as tmp:
            archive = Path(tmp) / "bad.zip"
            for name in ("tt-host-codegen/../escape", "tt-host-codegen/a\\b", "outside/file"):
                with zipfile.ZipFile(archive, "w") as z:
                    # Preserve deliberately malformed raw ZIP name on Windows.
                    member = zipfile.ZipInfo("placeholder")
                    member.filename = name
                    z.writestr(member, "synthetic")
                with self.assertRaises(ValueError):
                    with open_kit(archive):
                        self.fail("Unsafe archive accepted")


if __name__ == "__main__":
    unittest.main()
