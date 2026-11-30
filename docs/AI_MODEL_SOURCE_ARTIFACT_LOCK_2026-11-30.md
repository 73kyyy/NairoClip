# NairoClip AI source artifact lock — 2026-11-30

Status: source provenance record only. This is not a production model manifest and does not authorize download, installation, inference, or release.

Scope: `work/ai-model-runtime-lock` / PR #33 only. Do not mix this record with timeline, S5 UI, PR #32, or obsolete NexClip work.

## Product capacity contract

- APK package ceiling: 500 MiB.
- Post-install model payload ceiling: 1.3 GiB.
- Combined installed application plus all model files: 1.8 GiB.
- Android and iOS must consume identical converted model bytes and SHA-256.
- Runtime delivery precision `fp16` means FP16 graph computation, not merely FP16 initializer storage.
- The source ONNX files below are not yet proven FP16-compute deliverables.

## First pinned source group: PP-OCRv6 Small

The two official PaddlePaddle Hugging Face repositories publish the small detector and recognizer as ONNX model repositories and declare Apache-2.0 on their model pages.

| Component | Official repository | Pinned source revision | Source file | Source bytes | SHA-256 |
|---|---|---|---|---:|---|
| Detector | https://huggingface.co/PaddlePaddle/PP-OCRv6_small_det_onnx | `28fe5895c24fd108c19eb3e8479f4ab385fbfc62` | `inference.onnx` | 9,880,512 | `d73e0058b7a8086bbd57f3d10b8bcd4ff95363f67e06e2762b5e814fe9c9410e` |
| Recognizer | https://huggingface.co/PaddlePaddle/PP-OCRv6_small_rec_onnx | `b8f84f0b80c529de40b4fbb3544b84fa7233a513` | `inference.onnx` | 21,159,378 | `5435fd747c9e0efe15a96d0b378d5bd157e9492ed8fd80edf08f30d02fa24634` |

Evidence:
- Official detector model page declares Apache-2.0 and its file listing shows the pinned revision and a 9.88 MB ONNX file: https://huggingface.co/PaddlePaddle/PP-OCRv6_small_det_onnx
- Official recognizer model page declares Apache-2.0 and its file listing shows the pinned revision and a 21.2 MB ONNX file: https://huggingface.co/PaddlePaddle/PP-OCRv6_small_rec_onnx
- Exact byte counts and SHA-256 values are cross-checked against a public mirror that identifies these exact official upstream revisions and describes the files as unchanged copies: https://huggingface.co/Q-P1NG/pp-ocrv6-onnx
- The official model cards describe PP-OCRv6 Small and its intended detector/recognizer pipeline.

Important provenance boundary: the mirror is used only as corroborating checksum evidence. It is not the selected download source and must not replace the official PaddlePaddle repositories.

Raw source pair total: 31,039,890 bytes (about 29.60 MiB). This is the upstream source ONNX pair only. It excludes dictionary/config sidecars and says nothing about the final FP16-converted package size.

## Remaining gates for this group

1. Download the two files from the pinned official revisions into an isolated staging directory.
2. Recompute both source SHA-256 values locally and reject any mismatch.
3. Retrieve the matching official PP-OCRv6 dictionary and all required configuration/NOTICE files; pin each revision, exact bytes, and SHA-256. Do not infer dictionary identity from a similarly named file.
4. Inspect source ONNX tensor/node types. Record whether each source graph is FP32 or mixed precision.
5. Produce a reproducible FP16-compute conversion, preserving conversion script, tool versions, opset, graph I/O signature, and any deliberately retained FP32 operators.
6. Run ONNX checker and Android/iOS ONNX Runtime CPU correctness tests against the source reference. Verify Chinese/English mixed text, rotated text, small fonts, and confidence/coordinate mapping.
7. Review training-data provenance and all third-party assets. The Apache-2.0 repository/model declaration alone is not treated as complete training-data and derived-weight clearance.
8. Only after all gates pass may the converted artifacts enter schema-v2 signed manifest generation.

## Explicit non-claims

- No PP-OCRv6 source binary has been downloaded into this repository by this change.
- No FP16 ONNX conversion has been performed.
- No production artifact SHA-256 or final model-group size has been generated.
- No training-data-rights approval is claimed.
- This record does not make PP-OCRv6 available in the app.

## Next source groups

Continue source-lock work independently for Whisper Small multilingual, GTCRN, Mini-BS-RoFormer V2.5, Practical-RIFE 4.26, Real-ESRGAN x4plus, NanoVSR-644k, and the remaining selected capabilities. Keep any checkpoint with unresolved commercial training-data, weight redistribution, or third-party asset rights blocked. DeepLPF and NeuFlow v2 require NairoClip-owned retraining on commercially cleared datasets; the official checkpoints remain excluded.
