# NairoClip third-party pretrained model adoption policy — 2026-12-02

Status: **strategy adopted; exact production model set and artifacts remain gated by per-artifact verification**.

Repository: `73kyyy/NairoClip`. This policy supersedes the prior from-scratch model-training decision. NairoClip will prefer existing third-party pretrained models. Do not initiate training from scratch, purchase weights, rent paid GPU compute, or incur paid services without the user's explicit approval.

## Product scope retained

- Image super-resolution
- Video super-resolution
- Image denoising
- Video denoising
- Audio denoising
- Chinese/English OCR
- Video human/subject matting and cutout
- Depth maps
- User-selected multi-point tracking for people and objects
- 3D camera tracking
- Chinese and English ASR; no forced alignment and no translation model

Do not add frame interpolation, music stem separation, or other unapproved AI features.

## Accepted model-weight license policy

Permitted model-weight license identifiers, subject to exact artifact review:

- Apache-2.0
- MIT
- BSD-2-Clause
- BSD-3-Clause
- ISC
- Zlib
- CC-BY-4.0

CC-BY-4.0 is commercially usable, but is **not** an exclusive/closed model license. NairoClip must preserve the required author and copyright attribution, provide the license reference, indicate modifications where applicable, and must not impose additional restrictions that prevent recipients from exercising CC-BY-4.0 rights. The app's own EULA cannot override those third-party rights.

Reject CC-BY-NC, CC-BY-ND, CC-BY-SA under the current project policy, GPL/AGPL/LGPL, SSPL, research-only, custom/unclear licenses, and any artifact whose commercial redistribution rights are not explicit.

Code, checkpoint weights, training data, tokenizer/dictionary/config sidecars, teacher models, conversion tools and runtime dependencies are separate rights objects. A repository-level LICENSE or a model-card badge does not automatically clear every object.

## Mandatory artifact admission gates

Every model artifact record must now include the canonical upstream repository URL and the exact model-card/release-evidence URL, in addition to the immutable upstream commit. Every training dataset record must include both the SHA-256 and HTTPS location of the exact dataset/subset content manifest. A dataset homepage or a generic license page is not a substitute for the pinned content manifest. The downloader and staged-artifact verifier reject missing provenance URLs before a model can be staged.


Every production artifact must have:

1. Exact upstream repository URL, model-card/release URL, and immutable revision.
2. Exact checkpoint and every required sidecar pinned by path, byte count and SHA-256.
3. Explicit model-weight commercial-use and redistribution grant.
4. Training-data provenance with source/version/license evidence, an immutable or archived URL for the exact dataset/subset file manifest, its SHA-256, and any per-file attribution obligations; unknown or non-commercial sources block admission.
5. Third-party teacher, pseudo-label, tokenizer, dictionary, font, codec and dependency review where applicable.
6. Exact model attribution text stored in the signed manifest and shipped with the app/model package.
7. Conversion reproducibility and model input/output tensor signatures.
8. Runtime compatibility evidence. The current ONNX Runtime contract requires true FP16 graph computation; a Q8 GGUF file is not an ONNX FP16 artifact and cannot be silently admitted.
9. Identical model bytes and SHA-256 on Android and iOS.
10. Measured latency, peak memory, thermal/long-session stability, task-quality benchmarks and real-device validation.
11. The distributable APK itself no greater than 500,000,000 bytes (500 MB decimal).\n12. Actual combined installed app plus all model files no greater than 1.8 GiB.

Until every gate is satisfied, the artifact must remain unavailable in the signed production manifest and must not be downloaded, installed or used for inference by release builds.

## Technical constraints discovered during initial implementation review

These are engineering gates, not final model selections:

- NERVE publishes ONNX variants, but the available ONNX files surfaced in the repository are FP32. A reproducible true-FP16 graph conversion and source-data rights review are still required. The LUCID/PxHere lineage requires source-level screening; a CC0 dataset label alone does not clear every identifiable-person or third-party asset.
- GaterV3 1x restoration is a single-image restoration model with a CC-BY-4.0 release and an upstream statement that it was trained on CC0/public-domain images. Its exact source manifest and attribution must be pinned. Frame-wise use on video is not proof of temporal denoising quality.
- The ESPnet BSRNN commercial-use checkpoint declares CC-BY-4.0 and documents a 16 kHz mono pipeline with a per-file commercial-use subset and attribution ledger. NairoClip's former 48 kHz audio contract must be reconciled through an explicit resampling/runtime design or a separately cleared 48 kHz checkpoint.
- Microsoft DAViD publishes MIT-licensed model/runtime artifacts and identifies SynthHuman under CDLA-Permissive-2.0. Its documented tasks are human-centric soft foreground and relative depth; it must not be represented as a general arbitrary-object matting model.
- PP-OCRv6 Small detector/recognizer model cards declare Apache-2.0, but the inspected upstream materials do not provide the complete pinned training-data rights ledger. Keep blocked until that gap is resolved.
- Qwen3-ASR-0.6B Q8_0 is a GGUF quantized artifact, not the current ONNX FP16 manifest format. The inspected model information does not yet establish a complete source-level training-data rights ledger. Do not package it until both rights and runtime-format compatibility are resolved.
- Classical KLT/optical-flow point tracking and incremental SfM camera tracking are non-model pipelines. They still require implementation, dependency review and quality testing; they are not substitutes for an unimplemented production feature.

## 2026-12-03 verification update for the previously selected model set

The selected model families remain unchanged: NERVE for image/video super-resolution; GaterV3 for image/video restoration/denoising; BSRNN for audio denoising; PP-OCRv6 Small for OCR; DAViD Base Soft Foreground and DAViD Base Relative Depth; Qwen3-ASR-0.6B Q8_0 for Chinese/English ASR; OpenCV KLT for user-selected point tracking; and ORB-SfM-PnP for 3D camera tracking. This records the selected direction, not production approval. Do not silently substitute a different model family.

Newly confirmed constraints and blockers:

- **NERVE:** The published model card lists dynamic ONNX exports as FP32 and states that the released models were trained on the CC0-labelled `Phips/lucid-cc0-v2-hc-512` dataset. The exact model artifact license, immutable source revision, exact training-subset manifest/hash and attribution chain still need to be pinned. True-FP16 graph conversion and mobile parity remain required. Source: https://huggingface.co/Phips/NERVE
- **GaterV3:** The `1xgaterv3_r_restore` release is identified as GaterV3, commit `c16e557`, with CC-BY-4.0 model weights and an upstream statement that it was trained on CC0 images; ONNX conversions are published. Pin the exact ONNX file, SHA-256, dataset manifest and attribution. This is a single-image restoration model; processing video frame-by-frame does not establish temporal consistency, so video denoising remains blocked on flicker/temporal-quality tests. Source: https://github.com/Phhofm/models/releases
- **BSRNN:** The ESPnet commercial-use checkpoint is commit `fc773eb41`, CC-BY-4.0, approximately 23.07 MB in FP32, and expects 16 kHz mono audio. Its model card documents a curated commercial-use training subset, excludes NC/ND/share-alike/unknown noise clips, and publishes `data/noise_attribution.tsv` with per-file author/title/source attribution. It includes MUSAN CC-BY-3.0 files; the training-data allowlist and schema now admit CC-BY-3.0 subject to the mandatory exact per-file content manifest, attribution, commercial-use and derived-weight rights checks. This removes the blanket SPDX-version blocker but does not complete the dataset audit or admit the checkpoint. The runtime must explicitly resample the app's audio format to 16 kHz and prove quality after resampling; FP16 ONNX conversion is also required. Source: https://huggingface.co/espnet/urgent25_snoar_supervised_commercial_bsrnn
- **PP-OCRv6 Small:** Official documentation lists the Small detector at 9.6 MB and Small recognizer at 20.4 MB. The PaddleOCR repository is Apache-2.0, but the currently inspected upstream materials do not yet provide a complete pinned training-data rights ledger and exact model-weight/sidecar hashes. The detector, recognizer, character dictionary and all required configuration files remain blocked pending the full chain review. Sources: https://github.com/PaddlePaddle/PaddleOCR and https://www.paddleocr.ai/main/en/version3.x/module_usage/text_recognition.html
- **DAViD Base:** Microsoft model cards identify the Base soft-foreground and Base relative-depth ONNX models as MIT-licensed, each approximately 428.42 MB. The upstream README identifies SynthHuman data under CDLA-2.0. The current manifest dataset allowlist does not include CDLA-2.0, so these artifacts remain blocked pending a specific license/derivative-weight review and any required policy/schema change. The two Base artifacts together are approximately 856.84 MB before any FP16 conversion; measure the converted files rather than assuming a 50% reduction. The models are human-centric and must not be advertised as general arbitrary-object matting/depth models. Sources: https://github.com/microsoft/DAViD and https://github.com/microsoft/DAViD/blob/main/model_cards/soft_foreground_segmentation_model.md
- **Qwen3-ASR-0.6B:** The upstream model card identifies Apache-2.0 and the BF16 source file is approximately 1.88 GB. A third-party GGUF conversion reports a Q8_0 artifact of approximately 805 MB, but this is not the upstream original artifact and must be pinned, hash-verified and independently checked for redistribution terms. The current manifest contract accepts ONNX FP16 only; Q8_0 GGUF requires a separately reviewed runtime path and cannot be falsely declared an ONNX FP16 model. The complete training-data rights ledger is still missing. The model and runtime working-set memory must also be measured on low-memory Android/iOS devices. Sources: https://huggingface.co/Qwen/Qwen3-ASR-0.6B and https://huggingface.co/ggml-org/Qwen3-ASR-0.6B-GGUF
- **KLT and ORB-SfM-PnP:** These are classical CV pipelines, not model downloads. OpenCV 4.5.0 and newer is Apache-2.0. Pin the exact OpenCV subset/revision and audit all transitive dependencies; implementation, tracking-loss recovery, camera calibration, robust estimation, bundle adjustment, and real-device quality tests remain required. Source: https://opencv.org/license/

No item above is promoted into the signed production manifest by this update. Rights, exact files, SHA-256, runtime conversion, model size and device acceptance remain fail-closed requirements.

## Runtime and delivery policy

- Free public weights only; no paid model/API service.
- Do not download or package a model until the exact artifact passes the admission gates above.
- Keep signed-manifest verification, immutable revision pinning, SHA-256 validation and fail-closed behavior.
- CC-BY-4.0 model attribution is mandatory in the manifest and distribution notices.
- Keep the APK at or below 500,000,000 bytes (500 MB decimal).\n- Keep the combined installed-app-plus-all-models budget at or below 1.8 GiB.
- Keep the same model file bytes on Android and iOS wherever the selected runtime supports the format.
- No production model binaries are added to Git. Model payloads remain outside the repository and are staged only from a reviewed signed manifest.

## Current implementation status

- The signed manifest schema and downloader/verifier have been updated to recognize CC-BY-4.0 model weights only when an attribution notice is supplied. The tensor contract is explicit: each input/output entry has a unique name, dtype and shape; dimensions must be positive fixed integers or `null` for dynamic axes, and the same model must declare both Android arm64 and iOS arm64. The manifest also requires canonical upstream repository/model-card URLs and a retrievable exact dataset-subset manifest URL paired with its SHA-256.
- The artifact verifier and test fixtures have corresponding CC-BY-4.0 coverage.
- No pretrained model binary has been downloaded, converted, added to the signed production manifest or enabled in a release build by this policy update.
- No Android/iOS device performance or quality result is claimed.
