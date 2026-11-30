# Signed AI model manifest

The production manifest belongs here, outside the ignored `/models/` weights directory:

- `manifest.json`: versioned artifact metadata.
- `manifest.json.sig`: detached RSA/SHA-256 signature.
- `manifest.schema.json`: schema for required metadata.
- Trusted public key: `keys/model-manifest-public.pem` (must be provisioned and reviewed separately).
- Downloaded weights: `/models/<model_id>/<path>` (ignored by Git; never commit model binaries).

The downloader rejects a missing manifest, signature, public key, unsupported schema, non-HTTPS URL, missing exact byte count, invalid SHA-256, or total download budget above 1.3 GiB. This leaves up to 500 MiB for the APK while respecting the 1.8 GiB combined application + model ceiling.

**Do not create a production manifest from the estimated sizes in planning documents.** Every artifact must first have a fixed upstream revision, commercial-use license review, validated FP16 conversion, exact byte size, SHA-256, ONNX input/output signature, and Android/iOS/desktop compatibility evidence. The same model artifact and hash must be used on Android and iOS.

No production manifest is committed yet. The 12 Core catalog entries now identify concrete model families, including FANI Mobile RRN for temporal video super-resolution. They remain marked pending and cannot be downloaded or installed until exact converted artifacts, signed manifest metadata and catalog values are reviewed.
