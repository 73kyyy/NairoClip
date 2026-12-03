#!/usr/bin/env python3
"""Unit tests for the pre-download model-manifest admission gate."""
import copy
import json
import unittest
from pathlib import Path

from validate_model_manifest import MAX_MODEL_BYTES, validate


def fixture():
    return {
        "schema_version": 2,
        "manifest_version": "test-1",
        "max_models_bytes": 1024,
        "artifacts": [{
            "model_id": "fixture_model",
            "version": "1.0",
            "upstream_revision": "d9dae03",
            "upstream_repo_url": "https://github.com/example/model",
            "model_card_url": "https://example.test/model-card",
            "path": "weights/model.onnx",
            "url": "https://example.test/model.onnx",
            "size_bytes": 10,
            "sha256": "a" * 64,
            "precision": "fp16",
            "storage_precision": "fp16",
            "license": "CC-BY-4.0",
            "license_url": "https://creativecommons.org/licenses/by/4.0/",
            "attribution_text": "Author, CC BY 4.0; unchanged.",
            "runtime_version": "onnxruntime-1.22.0",
            "opset": 17,
            "input_signature": [{"name": "input", "dtype": "float32", "shape": [1, 3, 64, 64]}],
            "output_signature": [{"name": "output", "dtype": "float32", "shape": [1, 3, 64, 64]}],
            "platforms": ["android-arm64", "ios-arm64"],
            "delivery": "download",
            "commercial_use_approved": True,
            "weight_redistribution_approved": True,
            "training_data_rights": {
                "status": "approved",
                "commercial_training_approved": True,
                "derived_weights_distribution_approved": True,
                "third_party_assets_reviewed": True,
                "datasets": [{
                    "name": "Dataset",
                    "version": "1.0",
                    "license": "CC0-1.0",
                    "license_url": "https://creativecommons.org/publicdomain/zero/1.0/",
                    "source_url": "https://example.test/dataset",
                    "attribution_text": "Dataset source.",
                    "content_manifest_sha256": "b" * 64,
                    "content_manifest_url": "https://example.test/dataset/manifest.json",
                    "commercial_use": True,
                    "derived_weights_allowed": True,
                }],
                "evidence_urls": ["https://example.test/rights"],
            },
        }],
    }


class ManifestPreflightTests(unittest.TestCase):
    def test_json_schema_allowlists_match_preflight(self):
        schema_path = Path(__file__).resolve().parents[1] / "config/ai-models/manifest.schema.json"
        schema = json.loads(schema_path.read_text(encoding="utf-8"))
        artifact = schema["properties"]["artifacts"]["items"]
        model_licenses = set(artifact["properties"]["license"]["enum"])
        data_licenses = set(artifact["properties"]["training_data_rights"]["properties"]["datasets"]["items"]["properties"]["license"]["enum"])
        from validate_model_manifest import MODEL_LICENSES, DATA_LICENSES
        self.assertEqual(model_licenses, set(MODEL_LICENSES))
        self.assertEqual(data_licenses, set(DATA_LICENSES))
        self.assertNotIn("CC-BY-2.0", data_licenses)
        self.assertIn("CC-BY-3.0", data_licenses)

    def test_json_schema_tensor_shape_contract(self):
        schema_path = Path(__file__).resolve().parents[1] / "config/ai-models/manifest.schema.json"
        schema = json.loads(schema_path.read_text(encoding="utf-8"))
        artifact = schema["properties"]["artifacts"]["items"]
        tensor = artifact["properties"]["input_signature"]["items"]
        self.assertEqual(set(tensor["required"]), {"name", "dtype", "shape"})
        self.assertFalse(tensor["additionalProperties"])
        shape_items = tensor["properties"]["shape"]["items"]["oneOf"]
        self.assertEqual(shape_items[0]["type"], "integer")
        self.assertEqual(shape_items[1]["type"], "null")
        self.assertGreaterEqual(artifact["properties"]["platforms"]["minItems"], 2)

    def test_json_schema_declares_onnx_and_gguf_artifact_contracts(self):
        schema_path = Path(__file__).resolve().parents[1] / "config/ai-models/manifest.schema.json"
        schema = json.loads(schema_path.read_text(encoding="utf-8"))
        artifact = schema["properties"]["artifacts"]["items"]
        self.assertEqual(set(artifact["properties"]["format"]["enum"]), {"onnx", "gguf"})
        self.assertEqual(set(artifact["properties"]["precision"]["enum"]), {"fp16", "q8_0"})
        self.assertIn("audio_projector", artifact["properties"]["artifact_role"]["enum"])
        self.assertIn("runtime_revision", artifact["allOf"][0]["then"]["required"])
        self.assertIn("source_model_revision", artifact["allOf"][0]["then"]["required"])
        self.assertTrue(any(
            rule.get("if", {}).get("properties", {}).get("format", {}).get("const") == "gguf"
            for rule in artifact["allOf"]
        ))

    def test_accepts_fully_cleared_cc_by_artifact(self):
        self.assertEqual(validate(fixture()), [])

    def test_accepts_qwen_gguf_q8_pair_with_pinned_llama_runtime(self):
        data = fixture()
        weights = data["artifacts"][0]
        weights.update({
            "model_id": "qwen3_asr_06b_q8_0",
            "format": "gguf",
            "artifact_role": "weights",
            "precision": "q8_0",
            "storage_precision": "q8_0",
            "runtime_version": "llama.cpp-b12760",
            "runtime_revision": "d9dae03",
            "source_model_revision": "5eb144179a02acc5e5ba31e748d22b0cf3e303b0",
            "path": "qwen/Qwen3-ASR-0.6B-Q8_0.gguf",
            "url": "https://example.test/qwen/Qwen3-ASR-0.6B-Q8_0.gguf",
        })
        for field in ("opset", "input_signature", "output_signature"):
            weights.pop(field)
        projector = copy.deepcopy(weights)
        projector.update({
            "artifact_role": "audio_projector",
            "path": "qwen/mmproj-Qwen3-ASR-0.6B-Q8_0.gguf",
            "url": "https://example.test/qwen/mmproj-Qwen3-ASR-0.6B-Q8_0.gguf",
            "sha256": "c" * 64,
        })
        data["artifacts"].append(projector)
        self.assertEqual(validate(data), [])

    def test_rejects_qwen_gguf_without_audio_projector(self):
        data = fixture()
        weights = data["artifacts"][0]
        weights.update({
            "model_id": "qwen3_asr_06b_q8_0",
            "format": "gguf",
            "artifact_role": "weights",
            "precision": "q8_0",
            "storage_precision": "q8_0",
            "runtime_version": "llama.cpp-b12760",
        })
        for field in ("opset", "input_signature", "output_signature"):
            weights.pop(field)
        self.assertTrue(any("must contain exactly one weights artifact and one audio_projector" in error
                            for error in validate(data)))

    def test_rejects_gguf_with_onnx_tensor_contract(self):
        data = fixture()
        item = data["artifacts"][0]
        item.update({"format": "gguf", "artifact_role": "weights", "precision": "q8_0",
            "storage_precision": "q8_0",
                     "runtime_version": "llama.cpp-b12760"})
        self.assertTrue(any("GGUF artifacts must not declare ONNX opset/tensor signatures" in error
                            for error in validate(data)))

    def test_rejects_gguf_without_pinned_llama_cpp_runtime(self):
        data = fixture()
        item = data["artifacts"][0]
        item.update({"format": "gguf", "artifact_role": "weights", "precision": "q8_0",
            "storage_precision": "q8_0",
                     "runtime_version": "onnxruntime-1.22.0"})
        for field in ("opset", "input_signature", "output_signature"):
            item.pop(field)
        self.assertTrue(any("GGUF runtime_version must pin llama.cpp" in error
                            for error in validate(data)))

    def test_accepts_attribution_bound_cc_by_3_training_data(self):
        data = fixture()
        dataset = data["artifacts"][0]["training_data_rights"]["datasets"][0]
        dataset["license"] = "CC-BY-3.0"
        dataset["license_url"] = "https://creativecommons.org/licenses/by/3.0/"
        dataset["attribution_text"] = "Per-file author, title and source URL attribution retained."
        self.assertEqual(validate(data), [])

    def test_rejects_missing_upstream_repository_url(self):
        data = fixture()
        data["artifacts"][0].pop("upstream_repo_url")
        self.assertTrue(any("upstream_repo_url must be HTTPS" in error for error in validate(data)))

    def test_rejects_missing_model_card_url(self):
        data = fixture()
        data["artifacts"][0].pop("model_card_url")
        self.assertTrue(any("model_card_url must be HTTPS" in error for error in validate(data)))

    def test_rejects_missing_dataset_content_manifest_url(self):
        data = fixture()
        data["artifacts"][0]["training_data_rights"]["datasets"][0].pop("content_manifest_url")
        self.assertTrue(any("content_manifest_url must be HTTPS" in error for error in validate(data)))

    def test_rejects_missing_model_attribution(self):
        data = fixture()
        data["artifacts"][0]["attribution_text"] = "  "
        self.assertTrue(any("attribution_text" in error for error in validate(data)))

    def test_rejects_missing_mobile_platform(self):
        data = fixture()
        data["artifacts"][0]["platforms"] = ["android-arm64"]
        self.assertTrue(any("both Android arm64 and iOS arm64" in error for error in validate(data)))

    def test_rejects_restricted_training_data(self):
        data = fixture()
        data["artifacts"][0]["training_data_rights"]["datasets"][0]["license"] = "CC-BY-NC-4.0"
        self.assertTrue(any("dataset[0] license" in error for error in validate(data)))

    def test_rejects_unapproved_older_cc_by_dataset_licenses(self):
        for license_id in ("CC-BY-2.0",):
            with self.subTest(license=license_id):
                data = fixture()
                data["artifacts"][0]["training_data_rights"]["datasets"][0]["license"] = license_id
                self.assertTrue(any("dataset[0] license" in error for error in validate(data)))

    def test_rejects_unsafe_path(self):
        data = fixture()
        data["artifacts"][0]["path"] = "../escape.onnx"
        self.assertTrue(any("unsafe" in error for error in validate(data)))

    def test_rejects_invalid_tensor_signature(self):
        data = fixture()
        data["artifacts"][0]["input_signature"] = [{"name": "input"}]
        self.assertTrue(any("input_signature[0] must contain only name, dtype and shape" in error for error in validate(data)))

    def test_accepts_dynamic_tensor_dimensions(self):
        data = fixture()
        data["artifacts"][0]["input_signature"][0]["shape"] = [1, 3, None, None]
        self.assertEqual(validate(data), [])

    def test_rejects_zero_tensor_dimension(self):
        data = fixture()
        data["artifacts"][0]["input_signature"][0]["shape"] = [1, 3, 0, 64]
        self.assertTrue(any("positive integers or null" in error for error in validate(data)))

    def test_rejects_duplicate_tensor_names(self):
        data = fixture()
        data["artifacts"][0]["input_signature"].append(
            {"name": "input", "dtype": "float32", "shape": [1, 3, 64, 64]}
        )
        self.assertTrue(any("duplicates a tensor name" in error for error in validate(data)))

    def test_rejects_manifest_total_over_budget(self):
        data = fixture()
        data["artifacts"][0]["size_bytes"] = 1025
        self.assertTrue(any("artifact total exceeds" in error for error in validate(data)))

    def test_rejects_budget_above_decimal_1_8_gb(self):
        self.assertEqual(MAX_MODEL_BYTES, 1_800_000_000)
        data = fixture()
        data["max_models_bytes"] = MAX_MODEL_BYTES + 1
        self.assertTrue(any("max_models_bytes" in error for error in validate(data)))

    def test_rejects_missing_upstream_repository_evidence(self):
        data = fixture()
        del data["artifacts"][0]["upstream_repo_url"]
        self.assertTrue(any("upstream_repo_url" in error for error in validate(data)))

    def test_rejects_missing_dataset_content_manifest_url(self):
        data = fixture()
        del data["artifacts"][0]["training_data_rights"]["datasets"][0]["content_manifest_url"]
        self.assertTrue(any("content_manifest_url" in error for error in validate(data)))

    def test_rejects_non_https_model_url(self):
        data = fixture()
        data["artifacts"][0]["url"] = "http://example.test/model.onnx"
        self.assertTrue(any("url must be HTTPS" in error for error in validate(data)))

    def test_rejects_https_url_without_hostname(self):
        data = fixture()
        data["artifacts"][0]["url"] = "https:///model.onnx"
        self.assertTrue(any("url must be HTTPS" in error for error in validate(data)))

    def test_rejects_credentials_in_https_url(self):
        data = fixture()
        data["artifacts"][0]["url"] = "https://user:secret@example.test/model.onnx"
        self.assertTrue(any("url must be HTTPS" in error for error in validate(data)))

    def test_rejects_invalid_https_port(self):
        data = fixture()
        data["artifacts"][0]["url"] = "https://example.test:99999/model.onnx"
        self.assertTrue(any("url must be HTTPS" in error for error in validate(data)))

    def test_rejects_whitespace_in_https_url(self):
        data = fixture()
        data["artifacts"][0]["url"] = "https://example.test/model file.onnx"
        self.assertTrue(any("url must be HTTPS" in error for error in validate(data)))

    def test_rejects_duplicate_artifact_identity(self):
        data = fixture()
        data["artifacts"].append(copy.deepcopy(data["artifacts"][0]))
        self.assertTrue(any("duplicates model_id/path" in error for error in validate(data)))


if __name__ == "__main__":
    unittest.main()
