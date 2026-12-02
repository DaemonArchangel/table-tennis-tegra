#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Game-free tests for the private codegen compatibility report."""
import tempfile
import unittest
from pathlib import Path
from prepare_game import audit, digest


class AuditTest(unittest.TestCase):
    def test_classifications_and_redaction(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            a = "DEFINE_REX_FUNC(a) {\n  original();\n}\n"
            b = "DEFINE_REX_FUNC(b) {\n  changed();\n}\n"
            c = "DEFINE_REX_FUNC(c) {\n  different();\n}\n"
            d = "DEFINE_REX_FUNC(d) {\n}\n"
            (root / "test.cpp").write_text(a + b + c + d + d)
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


if __name__ == "__main__":
    unittest.main()
