#!/usr/bin/env python3
"""Fail-closed regression checks for the final NairoClip AI model lock."""

import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOCK_PATH = ROOT / "config" / "ai-models" / "final-model-lock.json"


class FinalModelLockTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.lock = json.loads(LOCK_PATH.read_text(encoding="utf-8"))

    def test_lock_is_explicitly_not_release_ready(self):
        self.assertEqual(self.lock["selectionStatus"], "SUPERSEDED_BY_2026-12-03_THIRD_PARTY_PRETRAINED_SELECTION")
        self.assertEqual(self.lock["supersededBy"], "config/ai-models/selected-pretrained-models.json")
        self.assertEqual(self.lock["commercialPolicy"]["trainingMode"], "THIRD_PARTY_PRETRAINED_ONLY_NO_FROM_SCRATCH_TRAINING")
        self.assertIn("CC-BY-4.0", self.lock["commercialPolicy"]["allowedModelWeightLicenses"])
        self.assertEqual(self.lock["acceptance"]["releaseGate"], "ONE_COORDINATED_FULL_MODEL_SUITE_BATCH")
        self.assertTrue(all(not model["productionEnabled"] for model in self.lock["models"]))
        self.assertTrue(all(model["artifactStatus"] == "NOT_PINNED" for model in self.lock["models"]))

    def test_old_architecture_entries_are_historical_and_not_production_enabled(self):
        self.assertGreaterEqual(len(self.lock["models"]), 8)
        for model in self.lock["models"]:
            with self.subTest(model=model["id"]):
                self.assertEqual(model["selectionStatus"], "SUPERSEDED_HISTORICAL_ARCHITECTURE_ONLY")
                self.assertFalse(model["productionEnabled"])
                self.assertEqual(model["artifactStatus"], "NOT_PINNED")

    def test_legacy_model_ids_are_preserved_as_compatibility_aliases(self):
        mapped = {
            legacy_id
            for model in self.lock["models"]
            for legacy_id in model.get("legacyModelIds", [])
        }
        expected = {
            "real_esrgan_x4plus_fp16",
            "hat_s_x4_fp16",
            "nanovsr_644k_fp16",
            "gtcrn_fp16",
            "pp_ocrv6_small_fp16",
            "edgetam_fp16",
            "depth_anything_3_small_fp16",
            "tapnextpp_512_fp16",
            "x_asr_zh_en_zipformer2",
        }
        self.assertTrue(expected.issubset(mapped))

    def test_bilingual_asr_has_no_forced_alignment_or_translation(self):
        asr = next(model for model in self.lock["models"] if model["capability"] == "speech_to_text")
        self.assertEqual(set(asr["languages"]), {"zh", "en"})
        self.assertFalse(asr["forcedAlignment"])
        self.assertFalse(asr["translation"])

    def test_camera_tracking_is_classical_pipeline_not_a_model(self):
        camera = next(item for item in self.lock["nonModelPipeline"] if item["capability"] == "camera_tracking_3d")
        self.assertFalse(camera["isAiModel"])
        self.assertFalse(camera["productionEnabled"])

    def test_android_ios_artifact_and_capacity_contracts(self):
        platform = self.lock["platformContract"]
        self.assertTrue(platform["androidIosArtifactBytesIdentical"])
        self.assertTrue(platform["fp16MeansGraphCompute"])
        self.assertEqual(platform["format"], "ONNX")
        self.assertEqual(platform["maxCombinedInstalledBytes"], 1_800_000_000)


if __name__ == "__main__":
    unittest.main()
