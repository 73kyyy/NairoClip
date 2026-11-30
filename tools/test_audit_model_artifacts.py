#!/usr/bin/env python3
import tempfile
import unittest
from pathlib import Path

from audit_model_artifacts import inspect


class ModelArtifactAuditTests(unittest.TestCase):
    def test_counts_all_physical_files_including_sidecars(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "models"
            (root / "whisper").mkdir(parents=True)
            (root / "ocr").mkdir()
            (root / "whisper" / "model.onnx").write_bytes(b"12345")
            (root / "whisper" / "model.onnx.data").write_bytes(b"678")
            (root / "ocr" / "dictionary.txt").write_bytes(b"abc")
            report = inspect(root, 1024)
            self.assertTrue(report["complete"])
            self.assertEqual(report["file_count"], 3)
            self.assertEqual(report["total_bytes"], 11)
            self.assertEqual(report["by_model_bytes"]["whisper"], 8)
            self.assertEqual(report["by_model_bytes"]["ocr"], 3)

    def test_incomplete_download_blocks_exact_total(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "models"
            (root / "model_a").mkdir(parents=True)
            (root / "model_a" / "weights.onnx").write_bytes(b"valid")
            (root / "model_a" / "weights.onnx.part").write_bytes(b"partial")
            report = inspect(root, 1024)
            self.assertFalse(report["complete"])
            self.assertEqual(report["total_bytes"], 5)
            self.assertTrue(any("incomplete download" in item for item in report["blockers"]))

    def test_empty_file_blocks_report(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "models"
            root.mkdir()
            (root / "empty.bin").touch()
            report = inspect(root, 1024)
            self.assertFalse(report["complete"])
            self.assertEqual(report["total_bytes"], 0)
            self.assertTrue(any("empty artifact" in item for item in report["blockers"]))

    def test_budget_overflow_blocks_report(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "models"
            root.mkdir()
            (root / "weights.bin").write_bytes(b"123456")
            report = inspect(root, 5)
            self.assertFalse(report["complete"])
            self.assertTrue(report["budget_exceeded"])
            self.assertEqual(report["total_bytes"], 6)
            self.assertTrue(any("budget exceeded" in item for item in report["blockers"]))

    def test_identical_payloads_at_distinct_paths_count_twice(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "models"
            (root / "model_a").mkdir(parents=True)
            (root / "model_b").mkdir()
            payload = b"shared payload"
            (root / "model_a" / "weights.bin").write_bytes(payload)
            (root / "model_b" / "weights.bin").write_bytes(payload)
            report = inspect(root, 1024)
            self.assertTrue(report["complete"])
            self.assertEqual(report["total_bytes"], len(payload) * 2)
            self.assertEqual(report["file_count"], 2)

    def test_symlink_blocks_exact_report(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "models"
            root.mkdir()
            target = root / "real.bin"
            target.write_bytes(b"real")
            (root / "alias.bin").symlink_to(target)
            report = inspect(root, 1024)
            self.assertFalse(report["complete"])
            self.assertEqual(report["total_bytes"], 4)
            self.assertTrue(any("symlink" in item for item in report["blockers"]))


if __name__ == "__main__":
    unittest.main()
