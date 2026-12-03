#!/usr/bin/env python3
import hashlib
import json
import tempfile
import unittest
from pathlib import Path

from verify_model_artifact_set import verify


class VerifyModelArtifactSetTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.base = Path(self.temp.name)
        self.root = self.base / "models"
        (self.root / "whisper").mkdir(parents=True)
        self.payload = b"onnx-and-external-data"
        (self.root / "whisper" / "model.onnx").write_bytes(self.payload)
        self.manifest = self.base / "manifest.json"
        self.write_manifest()

    def tearDown(self):
        self.temp.cleanup()

    def license_metadata(self):
        return {
            "license": "CC-BY-4.0",
            "upstream_repo_url": "https://github.com/example/model",
            "model_card_url": "https://example.com/model-card",
            "license_url": "https://creativecommons.org/licenses/by/4.0/",
            "attribution_text": "Fixture model author, CC BY 4.0; source checkpoint unchanged.",
            "commercial_use_approved": True,
            "weight_redistribution_approved": True,
            "training_data_rights": {
                "status": "approved",
                "commercial_training_approved": True,
                "derived_weights_distribution_approved": True,
                "third_party_assets_reviewed": True,
                "datasets": [{
                    "name": "fixture dataset",
                    "version": "1.0",
                    "content_manifest_sha256": "0000000000000000000000000000000000000000000000000000000000000000",
                    "content_manifest_url": "https://example.com/dataset/manifest.json",
                    "license": "CC-BY-4.0",
                    "license_url": "https://creativecommons.org/licenses/by/4.0/",
                    "source_url": "https://example.com/dataset",
                    "attribution_text": "Fixture dataset, CC BY 4.0",
                    "commercial_use": True,
                    "derived_weights_allowed": True,
                }],
                "evidence_urls": ["https://example.com/dataset-license"],
            },
        }

    def write_manifest(self, **overrides):
        artifact = {
            **self.license_metadata(),
            "model_id": "whisper",
            "version": "1.0",
            "upstream_revision": "d9dae03",
            "path": "model.onnx",
            "url": "https://example.com/model.onnx",
            "size_bytes": len(self.payload),
            "sha256": hashlib.sha256(self.payload).hexdigest(),
            "precision": "fp16",
            "runtime_version": "onnxruntime-1.22.0",
            "opset": 17,
            "input_signature": [{"name": "input", "dtype": "float32", "shape": [1, 3, 64, 64]}],
            "output_signature": [{"name": "output", "dtype": "float32", "shape": [1, 3, 64, 64]}],
            "platforms": ["android-arm64", "ios-arm64"],
            "delivery": "download",
        }
        data = {
            "schema_version": 2,
            "manifest_version": "test",
            "max_models_bytes": 1024,
            "artifacts": [artifact],
        }
        data.update(overrides)
        self.manifest.write_text(json.dumps(data), encoding="utf-8")


    def test_legacy_manifest_schema_v1_is_rejected(self):
        data = json.loads(self.manifest.read_text(encoding="utf-8"))
        data["schema_version"] = 1
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        with self.assertRaises(ValueError):
            verify(self.manifest, self.root)

    def test_manifest_version_is_required(self):
        for invalid in (None, "", "   "):
            with self.subTest(manifest_version=invalid):
                data = json.loads(self.manifest.read_text(encoding="utf-8"))
                if invalid is None:
                    del data["manifest_version"]
                else:
                    data["manifest_version"] = invalid
                self.manifest.write_text(json.dumps(data), encoding="utf-8")
                with self.assertRaises(ValueError):
                    verify(self.manifest, self.root)

    def test_rejects_manifest_budget_above_decimal_1_8_gb(self):
        data = json.loads(self.manifest.read_text(encoding="utf-8"))
        data["max_models_bytes"] = 1_800_000_001
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "1800000000"):
            verify(self.manifest, self.root)

    def test_apk_payload_over_500_mib_is_not_rejected_by_old_cap(self):
        payload = b"apk-model"
        data = {
            "schema_version": 2,
            "manifest_version": "test",
            "max_models_bytes": 1024,
            "artifacts": [{
                **self.license_metadata(),
                "model_id": "tiny",
                "path": "encoder.bin",
                "size_bytes": 500 * 1024 * 1024 + 1,
                "sha256": hashlib.sha256(payload).hexdigest(),
                "delivery": "apk",
            }],
        }
        (self.root / "whisper" / "model.onnx").unlink()
        (self.root / "whisper").rmdir()
        (self.root / "tiny").mkdir()
        (self.root / "tiny" / "encoder.bin").write_bytes(payload)
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        report = verify(self.manifest, self.root, delivery="apk")
        self.assertGreater(report["apk_payload_bytes"], 500 * 1024 * 1024)
        self.assertFalse(any("APK model payload total exceeds staging budget" in item for item in report["blockers"]))
        self.assertTrue(any("size mismatch" in item for item in report["blockers"]))

    def test_missing_upstream_repo_or_model_card_url_fails(self):
        data = json.loads(self.manifest.read_text(encoding="utf-8"))
        data["artifacts"][0].pop("upstream_repo_url")
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        report = verify(self.manifest, self.root)
        self.assertFalse(report["complete"])
        self.assertTrue(any("upstream repository URL" in item for item in report["blockers"]))

    def test_missing_dataset_manifest_url_fails(self):
        data = json.loads(self.manifest.read_text(encoding="utf-8"))
        data["artifacts"][0]["training_data_rights"]["datasets"][0].pop("content_manifest_url")
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        report = verify(self.manifest, self.root)
        self.assertFalse(report["complete"])
        self.assertTrue(any("content-manifest evidence URL" in item for item in report["blockers"]))

    def test_exact_manifest_set_passes(self):
        report = verify(self.manifest, self.root)
        self.assertTrue(report["complete"])
        self.assertEqual(report["declared_total_bytes"], len(self.payload))
        self.assertEqual(report["verified_total_bytes"], len(self.payload))

    def test_exact_qwen_gguf_pair_passes_manifest_preflight_and_file_audit(self):
        data = json.loads(self.manifest.read_text(encoding="utf-8"))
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
            "path": "Qwen3-ASR-0.6B-Q8_0.gguf",
            "url": "https://example.com/Qwen3-ASR-0.6B-Q8_0.gguf",
        })
        for field in ("opset", "input_signature", "output_signature"):
            weights.pop(field)
        projector = dict(weights)
        projector.update({
            "artifact_role": "audio_projector",
            "path": "mmproj-Qwen3-ASR-0.6B-Q8_0.gguf",
            "url": "https://example.com/mmproj-Qwen3-ASR-0.6B-Q8_0.gguf",
            "sha256": hashlib.sha256(b"audio-projector").hexdigest(),
            "size_bytes": len(b"audio-projector"),
        })
        weights["sha256"] = hashlib.sha256(b"qwen-weights").hexdigest()
        weights["size_bytes"] = len(b"qwen-weights")
        data["artifacts"].append(projector)
        (self.root / "whisper" / "model.onnx").unlink()
        (self.root / "whisper").rmdir()
        (self.root / "qwen3_asr_06b_q8_0").mkdir()
        (self.root / "qwen3_asr_06b_q8_0" / weights["path"]).write_bytes(b"qwen-weights")
        (self.root / "qwen3_asr_06b_q8_0" / projector["path"]).write_bytes(b"audio-projector")
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        report = verify(self.manifest, self.root)
        self.assertTrue(report["complete"], report["blockers"])
        self.assertEqual(report["manifest_artifact_count"], 2)

    def test_missing_artifact_fails(self):
        (self.root / "whisper" / "model.onnx").unlink()
        report = verify(self.manifest, self.root)
        self.assertFalse(report["complete"])
        self.assertTrue(any("missing artifact" in item for item in report["blockers"]))

    def test_unlisted_sidecar_fails_until_manifested(self):
        (self.root / "whisper" / "model.onnx.data").write_bytes(b"external weights")
        report = verify(self.manifest, self.root)
        self.assertFalse(report["complete"])
        self.assertTrue(any("unlisted artifact" in item for item in report["blockers"]))

    def test_size_and_hash_mismatch_fail(self):
        (self.root / "whisper" / "model.onnx").write_bytes(b"tampered")
        report = verify(self.manifest, self.root)
        self.assertFalse(report["complete"])
        self.assertTrue(any("size mismatch" in item for item in report["blockers"]))

    def test_budget_between_1_3_and_1_8_gib_is_accepted(self):
        self.write_manifest(max_models_bytes=1_500_000_000)
        report = verify(self.manifest, self.root)
        self.assertTrue(report["complete"])
        self.assertEqual(report["max_models_bytes"], 1_500_000_000)

    def test_budget_above_1_8_gib_is_rejected(self):
        self.write_manifest(max_models_bytes=1_932_735_284)
        with self.assertRaisesRegex(ValueError, "1932735283"):
            verify(self.manifest, self.root)

    def test_apk_and_download_artifacts_share_one_manifest_budget(self):
        download_payload = b"download-model"
        apk_payload = b"apk-model"
        (self.root / "whisper" / "model.onnx").write_bytes(download_payload)
        (self.root / "tiny").mkdir()
        (self.root / "tiny" / "encoder.bin").write_bytes(apk_payload)
        data = {
            "schema_version": 2,
            "manifest_version": "test",
            "max_models_bytes": len(download_payload) + len(apk_payload) - 1,
            "artifacts": [
                {
                    **self.license_metadata(),
                    "model_id": "whisper",
                    "path": "model.onnx",
                    "size_bytes": len(download_payload),
                    "sha256": hashlib.sha256(download_payload).hexdigest(),
                    "delivery": "download",
                },
                {
                    **self.license_metadata(),
                    "model_id": "tiny",
                    "path": "encoder.bin",
                    "size_bytes": len(apk_payload),
                    "sha256": hashlib.sha256(apk_payload).hexdigest(),
                    "delivery": "apk",
                },
            ],
        }
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        report = verify(self.manifest, self.root)
        self.assertFalse(report["complete"])
        self.assertTrue(any("all model artifact payloads exceed shared manifest budget" in item for item in report["blockers"]))

    def test_budget_overflow_fails(self):
        self.write_manifest(max_models_bytes=1)
        report = verify(self.manifest, self.root)
        self.assertFalse(report["complete"])
        self.assertTrue(any("exceeds budget" in item for item in report["blockers"]))

    def test_path_traversal_fails(self):
        data = json.loads(self.manifest.read_text(encoding="utf-8"))
        data["artifacts"][0]["path"] = "../outside.bin"
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        report = verify(self.manifest, self.root)
        self.assertFalse(report["complete"])
        self.assertTrue(any("unsafe artifact path" in item for item in report["blockers"]))

    def test_same_size_hash_mismatch_fails(self):
        tampered = b"X" * len(self.payload)
        (self.root / "whisper" / "model.onnx").write_bytes(tampered)
        report = verify(self.manifest, self.root)
        self.assertFalse(report["complete"])
        self.assertTrue(any("SHA-256 mismatch" in item for item in report["blockers"]))

    def test_external_data_sidecar_is_verified_as_separate_payload(self):
        sidecar = b"external-weight-shard"
        (self.root / "whisper" / "model.onnx.data").write_bytes(sidecar)
        data = json.loads(self.manifest.read_text(encoding="utf-8"))
        data["artifacts"].append({
            **self.license_metadata(),
            "model_id": "whisper",
            "path": "model.onnx.data",
            "size_bytes": len(sidecar),
            "sha256": hashlib.sha256(sidecar).hexdigest(),
            "delivery": "download",
        })
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        report = verify(self.manifest, self.root)
        self.assertTrue(report["complete"])
        self.assertEqual(report["manifest_artifact_count"], 2)
        self.assertEqual(report["verified_total_bytes"], len(self.payload) + len(sidecar))


    def test_delivery_partition_excludes_apk_payloads(self):
        data = json.loads(self.manifest.read_text(encoding="utf-8"))
        data["artifacts"].append({
            **self.license_metadata(),
            "model_id": "tiny",
            "path": "encoder.bin",
            "size_bytes": len(b"bundled-model"),
            "sha256": hashlib.sha256(b"bundled-model").hexdigest(),
            "delivery": "apk",
        })
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        report = verify(self.manifest, self.root, delivery="download")
        self.assertTrue(report["complete"])
        self.assertEqual(report["manifest_artifact_count"], 1)
        self.assertEqual(report["delivery_filter"], "download")

    def test_cc_by_4_model_license_is_accepted_with_attribution(self):
        data = json.loads(self.manifest.read_text(encoding="utf-8"))
        data["artifacts"][0]["license"] = "CC-BY-4.0"
        data["artifacts"][0]["license_url"] = "https://creativecommons.org/licenses/by/4.0/"
        data["artifacts"][0]["attribution_text"] = "Model author, CC BY 4.0."
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        report = verify(self.manifest, self.root)
        self.assertTrue(report["complete"])

    def test_non_permissive_model_licenses_are_rejected(self):
        for license_id in ("GPL-3.0-only", "AGPL-3.0-only", "LGPL-3.0-only", "SSPL-1.0", "CC-BY-NC-4.0", "LicenseRef-Research-Only"):
            with self.subTest(license=license_id):
                data = json.loads(self.manifest.read_text(encoding="utf-8"))
                data["artifacts"][0]["license"] = license_id
                self.manifest.write_text(json.dumps(data), encoding="utf-8")
                report = verify(self.manifest, self.root)
                self.assertFalse(report["complete"])
                self.assertTrue(any("not on the commercial-use allowlist" in item for item in report["blockers"]))

    def test_restricted_training_data_licenses_are_rejected(self):
        for license_id in ("CC-BY-2.0", "CC-BY-NC-4.0", "CC-BY-ND-4.0", "CC-BY-NC-ND-4.0", "CC-BY-SA-4.0", "LicenseRef-Research-Only", "LicenseRef-Custom"):
            with self.subTest(license=license_id):
                self.write_manifest()
                data = json.loads(self.manifest.read_text(encoding="utf-8"))
                data["artifacts"][0]["training_data_rights"]["datasets"][0]["license"] = license_id
                self.manifest.write_text(json.dumps(data), encoding="utf-8")
                report = verify(self.manifest, self.root)
                self.assertFalse(report["complete"])
                self.assertTrue(any("training dataset[0] license is not on the commercial-use allowlist" in item for item in report["blockers"]))

    def test_cc0_training_data_license_is_accepted_with_explicit_rights(self):
        data = json.loads(self.manifest.read_text(encoding="utf-8"))
        dataset = data["artifacts"][0]["training_data_rights"]["datasets"][0]
        dataset["license"] = "CC0-1.0"
        dataset["license_url"] = "https://creativecommons.org/publicdomain/zero/1.0/"
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        report = verify(self.manifest, self.root)
        self.assertTrue(report["complete"])

    def test_cc_by_3_training_data_license_is_accepted_with_attribution(self):
        data = json.loads(self.manifest.read_text(encoding="utf-8"))
        dataset = data["artifacts"][0]["training_data_rights"]["datasets"][0]
        dataset["license"] = "CC-BY-3.0"
        dataset["license_url"] = "https://creativecommons.org/licenses/by/3.0/"
        dataset["attribution_text"] = "Author, title and source URL are retained per source file."
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        report = verify(self.manifest, self.root)
        self.assertTrue(report["complete"])

    def test_manifest_requires_explicit_commercial_and_training_data_rights(self):
        mutations = [
            (lambda artifact: artifact.update(license_url="http://example.com/license"), "HTTPS weight license evidence URL"),
            (lambda artifact: artifact.update(attribution_text=""), "missing model copyright/attribution notice"),
            (lambda artifact: artifact.update(commercial_use_approved=False), "commercial use"),
            (lambda artifact: artifact.update(weight_redistribution_approved=False), "weight redistribution"),
            (lambda artifact: artifact.pop("training_data_rights"), "missing training_data_rights review"),
            (lambda artifact: artifact["training_data_rights"].update(status="pending"), "training-data rights status"),
            (lambda artifact: artifact["training_data_rights"].update(commercial_training_approved=False), "commercial training rights"),
            (lambda artifact: artifact["training_data_rights"].update(derived_weights_distribution_approved=False), "derived-weight distribution rights"),
            (lambda artifact: artifact["training_data_rights"].update(third_party_assets_reviewed=False), "third-party training-data assets are not rights-reviewed"),
            (lambda artifact: artifact["training_data_rights"]["datasets"][0].update(commercial_use=False), "not cleared for commercial use"),
            (lambda artifact: artifact["training_data_rights"]["datasets"][0].update(derived_weights_allowed=False), "does not clear derived-weight distribution"),
            (lambda artifact: artifact["training_data_rights"]["datasets"][0].update(attribution_text=""), "has no attribution/copyright notice"),
            (lambda artifact: artifact["training_data_rights"]["datasets"][0].update(content_manifest_sha256="bad"), "no valid content-manifest SHA-256"),
            (lambda artifact: artifact["training_data_rights"]["datasets"][0].update(source_url="http://example.com/data"), "has no HTTPS source URL"),
            (lambda artifact: artifact["training_data_rights"].update(evidence_urls=[]), "evidence URLs are missing"),
        ]
        for mutate, expected in mutations:
            with self.subTest(expected=expected):
                self.write_manifest()
                data = json.loads(self.manifest.read_text(encoding="utf-8"))
                mutate(data["artifacts"][0])
                self.manifest.write_text(json.dumps(data), encoding="utf-8")
                report = verify(self.manifest, self.root)
                self.assertFalse(report["complete"])
                self.assertTrue(any(expected in item for item in report["blockers"]))

    def test_every_training_dataset_must_have_pinned_license_evidence(self):
        data = json.loads(self.manifest.read_text(encoding="utf-8"))
        data["artifacts"][0]["training_data_rights"]["datasets"][0]["license_url"] = "http://example.com/license"
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        report = verify(self.manifest, self.root)
        self.assertFalse(report["complete"])
        self.assertTrue(any("no HTTPS license URL" in item for item in report["blockers"]))

    def test_delivery_filter_does_not_hide_unapproved_other_partition(self):
        data = json.loads(self.manifest.read_text(encoding="utf-8"))
        blocked_apk = {
            **self.license_metadata(),
            "model_id": "tiny",
            "path": "encoder.bin",
            "size_bytes": len(b"bundled-model"),
            "sha256": hashlib.sha256(b"bundled-model").hexdigest(),
            "delivery": "apk",
        }
        blocked_apk["training_data_rights"]["datasets"][0]["commercial_use"] = False
        data["artifacts"].append(blocked_apk)
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        report = verify(self.manifest, self.root, delivery="download")
        self.assertFalse(report["complete"])
        self.assertTrue(any("not cleared for commercial use" in item for item in report["blockers"]))

    def test_symlink_root_is_rejected(self):
        link = self.base / "models-link"
        link.symlink_to(self.root, target_is_directory=True)
        with self.assertRaises(ValueError):
            verify(self.manifest, link)

    def test_symlink_ancestor_of_root_is_rejected(self):
        real_parent = self.base / "real-parent"
        real_parent.mkdir()
        real_root = real_parent / "models"
        real_root.mkdir()
        link_parent = self.base / "linked-parent"
        link_parent.symlink_to(real_parent, target_is_directory=True)
        with self.assertRaises(ValueError):
            verify(self.manifest, link_parent / "models")

    def test_nested_symlink_is_rejected(self):
        outside = self.base / "outside"
        outside.mkdir()
        (outside / "payload.bin").write_bytes(b"outside")
        (self.root / "whisper" / "escape").symlink_to(outside, target_is_directory=True)
        report = verify(self.manifest, self.root)
        self.assertFalse(report["complete"])
        self.assertTrue(any("symlink is not allowed" in item for item in report["blockers"]))

    def test_noncanonical_paths_are_rejected(self):
        for unsafe in ("folder//model.onnx", "folder/./model.onnx", "C:/model.onnx", "folder\\model.onnx", "./model.onnx"):
            with self.subTest(path=unsafe):
                data = json.loads(self.manifest.read_text(encoding="utf-8"))
                data["artifacts"][0]["path"] = unsafe
                self.manifest.write_text(json.dumps(data), encoding="utf-8")
                report = verify(self.manifest, self.root)
                self.assertFalse(report["complete"])
                self.assertTrue(any("unsafe artifact path" in item for item in report["blockers"]))


    def test_apk_partition_is_not_charged_to_download_budget(self):
        (self.root / "whisper" / "model.onnx").unlink()
        (self.root / "whisper").rmdir()
        apk_dir = self.root / "tiny"
        apk_dir.mkdir()
        apk_payload = b"bundled-model"
        (apk_dir / "encoder.bin").write_bytes(apk_payload)
        data = {
            "schema_version": 2,
            "manifest_version": "test",
            "max_models_bytes": 1024,
            "artifacts": [{
                **self.license_metadata(),
                "model_id": "tiny",
                "path": "encoder.bin",
                "size_bytes": len(apk_payload),
                "sha256": hashlib.sha256(apk_payload).hexdigest(),
                "delivery": "apk",
            }],
        }
        self.manifest.write_text(json.dumps(data), encoding="utf-8")
        report = verify(self.manifest, self.root, delivery="apk")
        self.assertTrue(report["complete"])
        self.assertEqual(report["download_payload_bytes"], 0)
        self.assertEqual(report["apk_payload_bytes"], len(apk_payload))

if __name__ == "__main__":
    unittest.main()
