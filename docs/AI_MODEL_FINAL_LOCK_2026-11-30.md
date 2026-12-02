# NairoClip final AI model architecture lock — 2026-11-30

Status: **architecture and replacement strategy locked; model weights are NOT yet release artifacts**. This document replaces the open-ended candidate-shopping phase for the required feature set. It does not claim that checkpoints have been trained, downloaded, converted, tested, or accepted.

Repository scope: `73kyyy/NairoClip`, branch `work/ai-model-runtime-lock`, PR #33 only. Do not touch PR #32, S5/native UI, timeline work, formal Activity entry, or the WebView fallback.

## 1. Final decision

NairoClip will ship **NairoClip-owned checkpoints trained from scratch** for every learned capability below. No third-party pretrained checkpoint is selected for production. This is the only route that currently satisfies the user's hard requirement without relying on unresolved third-party checkpoint/data provenance.

The following architecture families and task contracts are now the fixed implementation targets. They are not a menu of candidates:

| Product capability | Final model / implementation | Artifact contract |
|---|---|---|
| Image super-resolution | NairoClip Image SR: RRDB-style 4x residual dense network, trained from scratch | Single-image 4x output; tiled inference for large frames; FP16 ONNX compute graph |
| Video super-resolution | NairoClip Temporal SR: compact recurrent alignment + multi-frame residual fusion network, trained from scratch | 2x/4x temporal output, chunk overlap and scene-cut reset; no NanoVSR checkpoint |
| Image denoise | NairoClip Image Denoise: compact multi-scale residual encoder-decoder, trained from scratch | Noise-level robust restoration; preserve texture and text edges |
| Video denoise | NairoClip Temporal Denoise: recurrent multi-frame feature fusion network, trained from scratch | Stable temporal denoise; motion/scene-cut handling; no VRT checkpoint |
| Audio denoise | NairoClip Speech Enhance: compact causal complex-spectral recurrent mask network, trained from scratch | Streaming stateful 48 kHz path; speech enhancement only, not music stem separation |
| OCR | NairoClip OCR: PP-OCR-style DB text detector + compact SVTR-style recognizer, both trained from scratch | Chinese/English mixed text; detector, recognizer and dictionary are one versioned artifact set |
| Human/subject video matting | NairoClip Alpha Matting: MobileNetV3-class lightweight encoder + trimap-free multi-scale alpha decoder + temporal refinement, trained from scratch | Continuous soft alpha, hair/detail preservation, stable edges; binary masks are not accepted |
| Depth map | NairoClip Mobile Depth: compact encoder + lightweight multi-scale depth decoder, trained from scratch | Relative depth map with calibrated output contract; no Depth Anything checkpoint |
| User-selected multi-point tracking | NairoClip Point Tracker: TAPIR-style correspondence/trajectory/visibility architecture, trained from scratch | Arbitrary user seed points, per-frame trajectories, occlusion visibility and re-detection |
| 3D camera tracking | NairoClip-owned incremental classical SfM using a pinned Apache-2.0 OpenCV build for calibrated geometry primitives plus NairoClip-owned mapping, loop handling and bundle adjustment; **not an AI model** | Feature tracks, camera poses, intrinsics and sparse reconstruction; no COLMAP/Eigen-MPL2 runtime dependency and no VGGSfM/MapAnything weights |
| Chinese + English ASR/subtitles | NairoClip Bilingual ASR: compact Zipformer2 encoder + RNN-T predictor/joiner, trained from scratch | Chinese and English only; offline/streaming; no translation and no forced-alignment model |

No third-party weights, teachers, pseudo-labels, tokenizer assets, dictionaries or pretrained encoders may be used unless their complete rights chain is independently cleared and explicitly added to a new approved lock. The current decision is from-scratch training; do not silently initialize from a blocked checkpoint.

## 2. License and training-data lock

- Model source code, training code and runtime dependencies must use the project's accepted permissive licenses: Apache-2.0, MIT, BSD-2-Clause, BSD-3-Clause, ISC or Zlib.
- NairoClip-owned model weights will be released under a compatible permissive commercial license only after confirming NairoClip owns or controls all necessary rights.
- Training datasets must have an explicit license permitting commercial use and must support the intended training and distribution of derived weights. CC0-1.0 is preferred. CC-BY is permitted only with recorded attribution and source-specific obligations.
- Each dataset must be pinned by release/version and file manifest, with per-file hashes, source owner, contributor/consent basis, third-party asset review and a rights record.
- Common Voice CC0 is an eligible ASR seed, not a complete conversational corpus. Use its published release without re-hosting raw source material or attempting speaker identification; supplement it with NairoClip-owned recordings and other separately cleared speech. The publisher documents CC0 and the no-speaker-identification rule. See the Mozilla dataset rights and dataset access documentation.
- No Common Voice data, weights, model binaries or converted artifacts are approved merely by naming the corpus. Exact source release and terms must be pinned in the training ledger.
- Exclude GPL/AGPL/LGPL/SSPL, NC/ND, research-only, academic-only, source-available, field-of-use, custom restrictive or ambiguous rights. No exception for benchmark quality or convenience.
- Dataset license allowlisting is only a first-pass machine gate; legal provenance is a separate required gate.

## 3. Runtime and platform lock

- One canonical ONNX artifact set for Android and iOS. Every shared artifact must have identical bytes and SHA-256 on both platforms.
- FP16 means FP16 computation in the exported graph, not just FP16 stored weights. Keep a reproducible export/conversion recipe and numerical parity report.
- ONNX Runtime C/C++ is the shared inference interface. Android uses CPU/XNNPACK as the deterministic baseline and may use NNAPI where supported; iOS uses CPU/XNNPACK baseline and may use Core ML where supported. Provider acceleration is optional and device-specific; unsupported operations must not silently cause an unacceptable performance regression.
- Maintain a CPU reference path for correctness and compatibility. Never make GPU/NPU availability a hard requirement.
- Use system media codec APIs; do not bundle proprietary H.264/H.265 codecs.
- Combined installed application + APK-resident models + downloaded models must remain <= 1.8 GiB, measured from actual files. No rounded catalogue sizes or parameter-count estimates count as evidence.

## 4. Training and artifact production gates

For each locked model, the production pipeline must generate:
1. A signed dataset/source ledger with pinned releases, per-file hashes, rights and notices.
2. Reproducible training config, code revision, dependency lockfile, seeds, hardware/software versions and training logs.
3. Model card, intended-use limits, evaluation data separation and known failure modes.
4. Exported ONNX model and all required sidecars/dictionaries with exact bytes and SHA-256.
5. ONNX checker output, graph I/O signatures, opset, operator inventory and FP16-compute proof.
6. Android/iOS parity report using the same model bytes.
7. Task-specific quality report, latency, peak memory, cold start, sustained thermal and long-session stability on representative low/mid/high devices.
8. Final combined installed footprint measurement <= 1.8 GiB.

Do not mark any model production-ready until its exact artifact set passes all eight gates. Do not mark the model suite release-ready until every required capability passes the coordinated batch matrix.

## 5. Development sequence now fixed

1. Freeze the existing C++ model IDs and JNI/C ABI/Swift contracts. The machine-readable lock records legacy IDs as blocked compatibility aliases; do not delete or silently remap them. Migrate callers and tests explicitly before switching to the new NairoClip-owned artifact IDs.
2. Add one versioned training/artifact specification per model family and deterministic dataset manifests. Run `python3 tools/test_final_model_lock.py` as the lock regression test.
3. Implement reproducible data preparation and training pipelines, starting with OCR and bilingual ASR (clear dataset manifests and measurable held-out evaluation), then denoise, matting, depth, point tracking and SR.
4. Implement/complete ONNX export and the shared inference adapters against existing interfaces; keep unavailable artifacts fail-closed.
5. Acquire/train all final artifacts and compute actual aggregate bytes.
6. Run the one-shot Android/iOS batch validation. Only then enable signed production manifest entries and product download/runtime availability.

## 6. Current honest status

- This lock selects the final NairoClip-owned model families and rejects the previously discussed uncleared third-party checkpoints as production selections.
- **No final model weight files exist in this repository as a result of this decision.**
- No training corpus has yet been downloaded or staged; no training job has started; no FP16 ONNX artifact has been produced; no complete model suite has been tested.
- Therefore the final model identities are locked at the architecture/training-recipe level, but final checkpoint revisions, hashes, exact byte sizes, quality, speed and installed footprint remain unproven. Do not call this release-ready.
- The user asked for the entire model suite to be tested as one coordinated batch; individual diagnostics during development do not replace that final batch gate.

## 7. Reference documentation

- Mozilla Common Voice dataset catalogue: https://commonvoice.mozilla.org/lss/datasets
- Mozilla Common Voice data rights / CC0: https://common-voice.github.io/common-voice-docs/en/datasets/data-rights/
- Mozilla Common Voice dataset access and no speaker-identification rule: https://common-voice.github.io/common-voice-docs/en/datasets/
- ONNX Runtime mobile deployment and Android/iOS execution providers: https://onnxruntime.ai/docs/tutorials/mobile/
- ONNX Runtime Android NNAPI FP16 option: https://onnxruntime.ai/docs/execution-providers/NNAPI-ExecutionProvider.html
