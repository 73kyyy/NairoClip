# Signed AI model manifest

The production manifest belongs here, outside the ignored `/models/` weights directory:

- `manifest.json`: versioned artifact metadata.
- `manifest.json.sig`: detached RSA/SHA-256 signature.
- `manifest.schema.json`: schema for required metadata.
- Trusted public key: `keys/model-manifest-public.pem` (must be provisioned and reviewed separately).
- Downloaded weights: `/models/<model_id>/<path>` (ignored by Git; never commit model binaries).

The downloader rejects a missing manifest, signature, public key, unsupported schema, non-HTTPS URL, missing exact byte count, invalid SHA-256, or total download budget above 1.3 GiB. This leaves up to 500 MiB for the APK while respecting the 1.8 GiB combined application + model ceiling.

**Do not create a production manifest from the estimated sizes in planning documents.** Every artifact must first have a fixed upstream revision, commercial-use license review, validated FP16 conversion, exact byte size, SHA-256, ONNX input/output signature, and Android/iOS/desktop compatibility evidence. The same model artifact and hash must be used on Android and iOS.

## Exact artifact footprint audit

After the final FP16 ONNX artifacts and all sidecar files (ONNX external-data shards, tokenizers, OCR dictionaries, configs and other runtime payloads) are staged under `models/<model_id>/`, run:

```bash
python3 tools/audit_model_artifacts.py --root models --json reports/model-artifact-sizes.json
python3 tools/test_audit_model_artifacts.py
```

The auditor measures actual file bytes and SHA-256 values. It counts every physical file once, including sidecars; two separate physical copies count twice even if their hashes match. Shared features must reference one physical artifact path to avoid duplicate storage. Any `.part` download, empty file, symlink or total above 1.3 GiB makes the report incomplete and exits non-zero. The limit is configurable with `--max-bytes`, but production acceptance must retain the 1.3 GiB ceiling.

This is a disk-footprint measurement tool, not a model exporter: it cannot turn source checkpoints into FP16 ONNX artifacts.

No production manifest is committed yet. The 12 Core catalog entries identify concrete model families, including NanoVSR-644k for temporal video super-resolution. They remain marked pending and cannot be downloaded or installed until exact converted artifacts, signed manifest metadata and catalog values are reviewed.

## Manifest-to-disk completeness verification

The footprint auditor measures what is physically present. Before accepting a release artifact set, also verify that the disk contents exactly match every entry in the signed manifest:

```bash
python3 tools/verify_model_artifact_set.py --manifest config/ai-models/manifest.json --root models --delivery download --json reports/model-artifact-verification.json
python3 tools/test_verify_model_artifact_set.py
```

This second check rejects missing manifest files, unlisted payloads (including forgotten ONNX external-data shards), duplicate manifest paths, unsafe/non-canonical relative paths, symlink roots, size/hash mismatches, and manifest totals above the 1.3 GiB ceiling. The `--delivery download` partition is used for post-install payloads; `delivery: apk` artifacts are intentionally excluded from that downloader and must be packaged by the Android build from the separately staged APK artifact set. It does not replace detached-signature verification: production downloads must still pass `tools/fetch_models.sh` signature validation. A release is not accepted unless both the manifest set verifier and physical footprint auditor pass.
