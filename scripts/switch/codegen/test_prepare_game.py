#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Game-free tests for the private codegen compatibility report."""
import tempfile
import os
import unittest
import zipfile
from unittest.mock import Mock, patch
from bundle_windows import copy_thirdparty_notices
from pathlib import Path
from prepare_game import PIN, PATTERN, audit, check_kit, digest, open_kit, resolve_xex, sha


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


class ChecksumTest(unittest.TestCase):
    def test_canonical_root_and_zip_roundtrip(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            kit = root / "tt-host-codegen"
            kit.mkdir()
            executable = kit / ("rexglue.exe" if os.name == "nt" else "rexglue")
            executable.write_bytes(b"synthetic executable")
            pin = kit / "sdk-pin.txt"
            pin.write_text(PIN + "\n", encoding="utf-8")
            manifest = kit / "SHA256SUMS"
            lines = [f"{sha(path)}  {path.name}" for path in (executable, pin)]
            manifest.write_text("\n".join(lines) + "\n", encoding="utf-8")
            # An unresolved root with a parent component used to fail even
            # with genuine in-tree files and matching checksums.
            self.assertEqual(check_kit(kit / ".." / kit.name), executable.resolve())
            archive = root / "kit.zip"
            with zipfile.ZipFile(archive, "w") as z:
                for path in kit.iterdir():
                    z.write(path, path.relative_to(root).as_posix())
            with open_kit(archive) as unpacked:
                self.assertEqual(check_kit(unpacked).read_bytes(), b"synthetic executable")

            manifest.write_text("\n".join(lines + [lines[0]]) + "\n", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "Duplicate kit checksum path"):
                check_kit(kit)
            manifest.write_text("\n".join(lines) + "\n", encoding="utf-8")
            executable.write_bytes(b"tampered")
            with self.assertRaisesRegex(ValueError, "Kit checksum mismatch"):
                check_kit(kit)

    def test_escape_and_missing_checksum_paths(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            kit = root / "kit"
            kit.mkdir()
            (kit / "sdk-pin.txt").write_text(PIN, encoding="utf-8")
            outside = root / "outside"
            outside.write_bytes(b"synthetic")
            manifest = kit / "SHA256SUMS"
            manifest.write_text(f"{sha(outside)}  ../outside\n", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "escapes root"):
                check_kit(kit)
            manifest.write_text(f"{sha(outside)}  missing\n", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "not a file"):
                check_kit(kit)


class PackagingTest(unittest.TestCase):
    def test_skip_non_notice_before_stat(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            thirdparty = root / "thirdparty"
            notice = thirdparty / "dependency" / "LICENSE.txt"
            notice.parent.mkdir(parents=True)
            notice.write_text("synthetic license", encoding="utf-8")
            inaccessible = Mock()
            inaccessible.name = "MoltenVK"
            inaccessible.is_file.side_effect = PermissionError("synthetic WinError 5")
            with patch.object(Path, "rglob", return_value=[inaccessible, notice]):
                copy_thirdparty_notices(thirdparty, root / "licenses")
            inaccessible.is_file.assert_not_called()
            self.assertEqual((root / "licenses/thirdparty/dependency/LICENSE.txt").read_text(),
                             "synthetic license")

    def test_notice_stat_failure_is_not_suppressed(self):
        inaccessible = Mock()
        inaccessible.name = "LICENSE"
        inaccessible.is_file.side_effect = PermissionError("notice unavailable")
        with patch.object(Path, "rglob", return_value=[inaccessible]):
            with self.assertRaises(PermissionError):
                copy_thirdparty_notices(Path("thirdparty"), Path("licenses"))


if __name__ == "__main__":
    unittest.main()
