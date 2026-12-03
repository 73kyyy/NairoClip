#!/usr/bin/env python3
import tempfile
import unittest
import zipfile
from pathlib import Path

from audit_release_footprint import DEFAULT_APK_LIMIT, DEFAULT_LIMIT, inspect


class ReleaseFootprintTests(unittest.TestCase):
    def test_default_combined_budget_is_decimal_1_8_gb(self):
        self.assertEqual(DEFAULT_LIMIT, 1_800_000_000)

    def make_apk(self, path: Path, payload=b"apk-entry"):
        with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            archive.writestr("classes.dex", payload)
            archive.writestr("assets/models/tiny/model.onnx", b"embedded-model")

    def test_counts_apk_and_downloaded_models_together(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            apk = root / "app.apk"
            models = root / "models" / "whisper"
            models.mkdir(parents=True)
            (models / "model.onnx").write_bytes(b"downloaded")
            self.make_apk(apk)
            report = inspect(apk, root / "models")
            self.assertTrue(report["complete"])
            self.assertEqual(report["apk_uncompressed_bytes"], len(b"apk-entry") + len(b"embedded-model"))
            self.assertEqual(report["downloaded_models_bytes"], len(b"downloaded"))
            self.assertEqual(
                report["conservative_installed_bytes"],
                report["apk_compressed_bytes"] + report["apk_uncompressed_bytes"] + len(b"downloaded"),
            )

    def test_standalone_apk_ceiling_is_enforced(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            apk = root / "app.apk"
            self.make_apk(apk, b"small")
            report = inspect(
                apk,
                root / "models",
                max_bytes=DEFAULT_LIMIT,
                max_apk_bytes=1,
            )
            self.assertFalse(report["complete"])
            self.assertFalse(report["apk_size_budget_passed"])
            self.assertEqual(report["max_apk_bytes"], 1)
            self.assertTrue(any("standalone APK exceeds 500 MB ceiling" in x for x in report["blockers"]))
            self.assertEqual(DEFAULT_APK_LIMIT, 500_000_000)

    def test_combined_footprint_overflow_fails(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            apk = root / "app.apk"
            models = root / "models"
            models.mkdir()
            (models / "large.bin").write_bytes(b"x" * 64)
            self.make_apk(apk, b"small")
            report = inspect(apk, models, max_bytes=10)
            self.assertFalse(report["complete"])
            self.assertTrue(any("combined installed-footprint upper bound exceeds budget" in x for x in report["blockers"]))

    def test_partial_download_blocks_release(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            apk = root / "app.apk"
            models = root / "models"
            models.mkdir()
            (models / "model.onnx.part").write_bytes(b"partial")
            self.make_apk(apk)
            report = inspect(apk, models)
            self.assertFalse(report["complete"])
            self.assertTrue(any("incomplete downloaded model" in x for x in report["blockers"]))

    def test_missing_models_directory_is_allowed(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            apk = root / "app.apk"
            self.make_apk(apk)
            report = inspect(apk, root / "not-yet-downloaded")
            self.assertTrue(report["complete"])
            self.assertEqual(report["downloaded_models_bytes"], 0)


if __name__ == "__main__":
    unittest.main()
