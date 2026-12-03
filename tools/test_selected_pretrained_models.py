import json
import unittest
from pathlib import Path


class SelectedPretrainedModelsLockTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        root = Path(__file__).resolve().parents[1]
        cls.lock = json.loads(
            (root / "config/ai-models/selected-pretrained-models.json").read_text(encoding="utf-8")
        )

    def test_selected_model_families_are_exact_and_production_blocked(self):
        expected = {
            "NERVE",
            "GaterV3",
            "BSRNN",
            "PP-OCRv6 Small",
            "DAViD Base",
            "Qwen3-ASR-0.6B",
        }
        self.assertEqual({model["family"] for model in self.lock["models"]}, expected)
        self.assertTrue(all(model["productionEnabled"] is False for model in self.lock["models"]))
        self.assertEqual(
            self.lock["selectionStatus"],
            "SELECTED_PENDING_ARTIFACT_AND_RIGHTS_CLEARANCE",
        )

    def test_nerve_locks_both_2x_and_4x_artifacts(self):
        model = next(m for m in self.lock["models"] if m["family"] == "NERVE")
        self.assertEqual(model["id"], "nerve_2x4x_fp16")
        artifacts = model["source"]["artifacts"]
        self.assertEqual({a["role"] for a in artifacts}, {"2x", "4x"})
        self.assertTrue(all(len(a["sha256"]) == 64 for a in artifacts))
        target_paths = {a["path"] for a in model["targetArtifacts"]}
        self.assertEqual(target_paths, {"onnx/2x_NERVE_1x3xHxW_fp16_op20.onnx", "onnx/4x_NERVE_1x3xHxW_fp16_op20.onnx"})
        self.assertTrue(all(a["sha256"] is None for a in model["targetArtifacts"]))
        self.assertTrue(all(a["ioPrecision"] == "fp32" for a in model["targetArtifacts"]))

    def test_qwen_gguf_has_two_hash_locked_artifacts_and_runtime_revision(self):
        model = next(m for m in self.lock["models"] if m["family"] == "Qwen3-ASR-0.6B")
        artifacts = model["source"]["artifacts"]
        self.assertEqual({a["role"] for a in artifacts}, {"weights", "audio_projector"})
        self.assertTrue(all(len(a["sha256"]) == 64 for a in artifacts))
        self.assertEqual(model["runtime"]["name"], "llama.cpp")
        self.assertEqual(model["runtime"]["revision"], "d9dae03")
        self.assertFalse(model["productionEnabled"])

    def test_classical_tracking_is_not_misrepresented_as_downloadable_models(self):
        pipelines = self.lock["nonModelPipelines"]
        self.assertEqual(
            {p["id"] for p in pipelines},
            {"opencv_klt_multi_point", "orb_sfm_pnp_camera_tracking"},
        )
        self.assertTrue(all(p["productionEnabled"] is False for p in pipelines))

    def test_capacity_warning_is_arithmetic_consistent(self):
        capacity = self.lock["capacityAssessment"]
        max_bytes = self.lock["policy"]["maxCombinedInstalledBytes"]
        subtotal = capacity["reportedBytesForDaviDBasePairAndQwenQ8Pair"]
        self.assertEqual(capacity["remainingBytesUnder1_8GB"], max_bytes - subtotal)
        self.assertEqual(capacity["assessment"], "SOURCE_ARTIFACT_SUBTOTAL_EXCEEDS_BUDGET_BEFORE_CONVERSION")
        self.assertLess(capacity["remainingBytesUnder1_8GB"], 0)


if __name__ == "__main__":
    unittest.main()
