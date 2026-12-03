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
8. Runtime compatibility evidence. The signed manifest now supports ONNX FP16 and GGUF Q8_0 as distinct formats. GGUF artifacts require an explicitly pinned llama.cpp runtime and role-tagged multi-file set; format support alone does not mean the runtime has been integrated or the model is approved.
9. Identical model bytes and SHA-256 on Android and iOS.
10. Measured latency, peak memory, thermal/long-session stability, task-quality benchmarks and real-device validation.
11. The distributable APK itself no greater than 500,000,000 bytes (500 MB decimal).\n12. Actual combined installed app plus all model files no greater than 1,800,000,000 bytes (1.8 GB decimal).

Until every gate is satisfied, the artifact must remain unavailable in the signed production manifest and must not be downloaded, installed or used for inference by release builds.

## Technical constraints discovered during initial implementation review

These are engineering gates, not final model selections:

- NERVE publishes ONNX variants, but the available ONNX files surfaced in the repository are FP32. A reproducible true-FP16 graph conversion and source-data rights review are still required. The LUCID/PxHere lineage requires source-level screening; a CC0 dataset label alone does not clear every identifiable-person or third-party asset.
- GaterV3 1x restoration is a single-image restoration model with a CC-BY-4.0 release and an upstream statement that it was trained on CC0/public-domain images. Its exact source manifest and attribution must be pinned. Frame-wise use on video is not proof of temporal denoising quality.
- The ESPnet BSRNN commercial-use checkpoint declares CC-BY-4.0 and documents a 16 kHz mono pipeline with a per-file commercial-use subset and attribution ledger. NairoClip's former 48 kHz audio contract must be reconciled through an explicit resampling/runtime design or a separately cleared 48 kHz checkpoint.
- Microsoft DAViD publishes MIT-licensed model/runtime artifacts and identifies SynthHuman under CDLA-Permissive-2.0. Its documented tasks are human-centric soft foreground and relative depth; it must not be represented as a general arbitrary-object matting model.
- PP-OCRv6 Small detector/recognizer model cards declare Apache-2.0, but the inspected upstream materials do not provide the complete pinned training-data rights ledger. Keep blocked until that gap is resolved.
- Qwen3-ASR-0.6B Q8_0 is a GGUF quantized artifact. The manifest/preflight/downloader now recognize GGUF Q8_0 and require a weights + audio_projector pair for this model ID, but the llama.cpp runtime adapter and Android/iOS builds are not yet implemented. The inspected model information does not yet establish a complete source-level training-data rights ledger. Do not package it until both rights and runtime/device compatibility are resolved.
- Classical KLT/optical-flow point tracking and incremental SfM camera tracking are non-model pipelines. They still require implementation, dependency review and quality testing; they are not substitutes for an unimplemented production feature.

## 2026-12-03 verification update for the previously selected model set

The selected model families remain unchanged: NERVE for image/video super-resolution; GaterV3 for image/video restoration/denoising; BSRNN for audio denoising; PP-OCRv6 Small for OCR; DAViD Base Soft Foreground and DAViD Base Relative Depth; Qwen3-ASR-0.6B Q8_0 for Chinese/English ASR; OpenCV KLT for user-selected point tracking; and ORB-SfM-PnP for 3D camera tracking. This records the selected direction, not production approval. Do not silently substitute a different model family.

Newly confirmed constraints and blockers:

- **NERVE:** Both official ONNX scale artifacts are pinned at file revision `5a8f833`: 2× `onnx/2x_NERVE_1x3xHxW_fp32_op20.onnx` (7.15 MB, SHA-256 `a499bc54cb9d442a94f63fab201de61c72b32bf88bab6dffffbd5abbb43cb5f7`) and 4× `onnx/4x_NERVE_1x3xHxW_fp32_op20.onnx` (7.23 MB, SHA-256 `eeecdc430db756f36096b110ee275d860feab6b5c036a7c94e55c82d2d01b616`). The model repository declares Apache-2.0. Its declared training set is `Phips/lucid-cc0-v2-hc-512`, dataset revision `6acd43f65023c3f08c48918cb4b3ebc703e3f644`, CC0-1.0, 100,866 512×512 tiles in 51 shards. The upstream files are FP32. The locked target paths are `onnx/2x_NERVE_1x3xHxW_fp16_op20.onnx` and `onnx/4x_NERVE_1x3xHxW_fp16_op20.onnx`; conversion must keep model I/O tensors FP32 while storing eligible weights as FP16, because the current AiSession deliberately rejects FP16 I/O. Numerical parity/quality tests are still required. The dataset card states PxHere as its CC0 source, but the exact 51-shard content manifest and the underlying uploader/license provenance still need a pinned audit. The model is single-image restoration; video frame-by-frame use requires temporal flicker tests. Sources: https://huggingface.co/Phips/NERVE/tree/main/onnx ; https://huggingface.co/datasets/Phips/lucid-cc0-v2-hc-512
- **GaterV3:** The selected release is `1xgaterv3_r_restore`, signed tag commit `c16e557`, with `1xgaterv3_r_restore_fp16_op17_onnxslim.onnx` (43,493,461 bytes; SHA-256 `9a295ea96472a5e130935e4c7e6148428b9f45987164847ac6fdb39b5d95f62d`). The release declares CC BY 4.0 weights and says it was trained on CC0 images using the MIT-licensed GaterV3 architecture. The precise training dataset names, immutable subset revision and content manifest are not published in the release note, so training-data provenance is still blocked. Verify the ONNX graph's actual compute dtypes despite the FP16 filename. This is a 1× still-image restoration model; video denoising remains conditional on temporal consistency tests. Source: https://github.com/Phhofm/models/releases/tag/1xgaterv3_r_restore
- **BSRNN:** The selected ESPnet checkpoint is `exp/supervised_commercial_bsrnn/export/model.pth`, exact file revision `991ee52`, 23.3 MB, SHA-256 `67913285fd99daeed8c09da8bf589f6f075ce3e5330f00fbc3ef6306e3e15c4d`; model card repository revision `fc773eb41`, weight license CC BY 4.0. It is a PyTorch `.pth` FP32 checkpoint, not an ONNX artifact; safe conversion/export and FP16 numerical validation are still required. The model card describes a 16 kHz mono **speech** denoiser, processing 20-second chunks with 50% overlap; it removes additive noise but preserves reverberation. It is not proven as a general music/effects denoiser, so the NairoClip feature must not be represented as general-purpose audio restoration without broader evaluation. The model card names CommonVoice (CC0), DNS5 read speech (CC BY 4.0), LibriTTS/MLS/VCTK URGENT subsets (CC BY 4.0), FSD50K/FMA/DNS5 Freesound per-file CC0/CC BY subsets, all 929 MUSAN files under public domain/CC BY 3.0, generated URGENT wind noise, and DNS5 RIRs SLR26/SLR28 (Apache-2.0). It publishes `data/noise_attribution.tsv` (3.75 MB, file revision `991ee52`) with per-noise-file license/author/title/source. CC BY 3.0 is now accepted only in the training-data allowlist with attribution, but exact pinned content-manifest SHA, all speech-subset revisions and third-party asset review are still required. Sources: https://huggingface.co/espnet/urgent25_snoar_supervised_commercial_bsrnn ; https://huggingface.co/espnet/urgent25_snoar_supervised_commercial_bsrnn/blob/main/exp/supervised_commercial_bsrnn/export/model.pth ; https://huggingface.co/espnet/urgent25_snoar_supervised_commercial_bsrnn/blob/main/data/noise_attribution.tsv
- **PP-OCRv6 Small:** Official PaddleOCR 3.7.0 release commit `b03f464` documents a two-model pipeline: `PP-OCRv6_small_det` (9.6 MB) and `PP-OCRv6_small_rec` (20.4 MB), approximately 30.0 MB before dictionaries/runtime. Official inference archives are `https://paddle-model-ecology.bj.bcebos.com/paddlex/official_inference_model/paddle3.0.0/PP-OCRv6_small_det_infer.tar` and `https://paddle-model-ecology.bj.bcebos.com/paddlex/official_inference_model/paddle3.0.0/PP-OCRv6_small_rec_infer.tar`. PaddleOCR code and weights are declared Apache-2.0 and the small tier is described as mobile-suitable. The official download files are Paddle inference archives, not yet pinned ONNX FP16 artifacts; exact archive SHA-256, export/ONNX conversion provenance, the exact recognition dictionary and its license must be locked. PP-OCRv6's training corpus and per-source license ledger are not disclosed in the reviewed official docs, so weight-license clarity does not close the training-data provenance review. The official metrics are based on an internal multi-scenario test set and are not directly comparable to PP-OCRv5/v4 metrics. Sources: https://github.com/PaddlePaddle/PaddleOCR/releases/tag/v3.7.0 ; https://github.com/PaddlePaddle/PaddleOCR/blob/main/docs/version3.x/pipeline_usage/OCR.en.md ; https://github.com/PaddlePaddle/PaddleOCR/blob/main/docs/version3.x/algorithm/PP-OCRv6/PP-OCRv6.en.md
- **DAViD Base:** Microsoft model cards identify the Base soft-foreground and Base relative-depth ONNX models as MIT-licensed, each approximately 428.42 MB. SynthHuman is licensed under CDLA-Permissive-2.0. More importantly, both model cards explicitly state `Pretrained backbone: True` and identify a DPT-based network, but do not name/pin the pretrained backbone checkpoint or its complete data/license provenance. Therefore the dataset license alone does not clear the full weight lineage: both DAViD checkpoints remain blocked until the exact pretrained-backbone identity, license, source data and redistribution chain are established. The two Base artifacts total approximately 856.84 MB before any FP16 conversion; measure exact converted bytes and FP16 compute rather than assuming a 50% reduction. The models are human-centric and are not general arbitrary-object matting/depth models. Sources: https://github.com/microsoft/DAViD ; https://github.com/microsoft/DAViD/blob/main/model_cards/soft_foreground_segmentation_model.md ; https://github.com/microsoft/DAViD/blob/main/model_cards/depth_model.md
- **Qwen3-ASR-0.6B:** The official upstream model card declares Apache-2.0, describes large-scale speech training and says the model leverages Qwen3-Omni's audio understanding, but does not expose a complete training-corpus/rightsholder ledger. That provenance remains a hard commercial-rights blocker. The selected Q8_0 GGUF conversion requires two files: `Qwen3-ASR-0.6B-Q8_0.gguf` (805 MB, SHA-256 `05c9e10cecb37f6fc0cac0e786195dba82f12c15021f0b8a09473dbf3b6f090d`) and `mmproj-Qwen3-ASR-0.6B-Q8_0.gguf` (214 MB, SHA-256 `41a342b5e4c514e968cb756de6cd1b7be39eff43c44c57a2ef5fc6522e36603d`). The two-file payload is approximately 1,019 MB, not 805 MB. The conversion repository declares Apache-2.0 at revision `b98bf43`; its `.src_sha` pins the official source model revision `5eb144179a02acc5e5ba31e748d22b0cf3e303b0`. The signed manifest now supports GGUF Q8_0, enforces both `weights` and `audio_projector` roles, and pins the runtime to llama.cpp release `b12760` / commit `d9dae03`. That exact source revision contains both `Qwen3ASRTextModel` and `Qwen3ASRMmprojModel` conversion registrations. Its release artifacts include Android arm64 CPU and an iOS XCFramework; Android's upstream build guidance disables `GGML_NATIVE`, OpenMP, llamafile and OpenSSL for the portable NDK build. This is sufficient to select a reproducible runtime source baseline, not proof of NairoClip integration or device performance. The actual NairoClip adapter, embedded build, memory/latency tests and Android/iOS device validation remain outstanding. The official Qwen docs say streaming is currently supported only by the vLLM backend, so native mobile streaming cannot be assumed from the GGUF listing. Limit NairoClip exposure to Chinese and English only; do not include the forced aligner. Sources: https://huggingface.co/Qwen/Qwen3-ASR-0.6B ; https://huggingface.co/ggml-org/Qwen3-ASR-0.6B-GGUF ; https://github.com/QwenLM/Qwen3-ASR
- **KLT and ORB-SfM-PnP:** These are classical CV pipelines, not model downloads. OpenCV 4.5.0 and newer is Apache-2.0. Pin the exact OpenCV subset/revision and audit all transitive dependencies; implementation, tracking-loss recovery, camera calibration, robust estimation, bundle adjustment, and real-device quality tests remain required. Source: https://opencv.org/license/

No item above is promoted into the signed production manifest by this update. Rights, exact files, SHA-256, runtime conversion, model size and device acceptance remain fail-closed requirements.

## 2026-12-03 classical tracking implementation audit

The selected KLT and ORB-SfM-PnP items are algorithms, not downloadable AI models. The current repository audit found no OpenCV package lookup/link in `core/CMakeLists.txt`, no OpenCV references in the Android native CMake file, and no KLT/SfM/PnP implementation source in the Core tree. Existing editor track/timeline data structures are not computer-vision feature tracks.

Required implementation work remains:
- Pin OpenCV 4.5+ with the smallest audited Apache-2.0 module set: core, imgproc, features2d, video and calib3d. Exclude videoio and DNN; media decoding continues through the existing system/FFmpeg media path.
- User-selected multi-point tracking: pyramidal Lucas-Kanade sparse optical flow, per-point status/error, forward-backward consistency rejection, configurable re-detection, occlusion/loss state and stable point IDs. This is not a neural model download.
- 3D camera tracking: calibrated intrinsics; ORB detection/descriptors; robust descriptor matching; two-view essential-matrix initialization and pose recovery; triangulation; incremental map/landmark management; solvePnPRansac for subsequent camera poses; local pose refinement; outlier/relocalization handling and explicit scale ambiguity. A complete SfM solution also needs loop/revisit handling and bundle-adjustment quality gates.
- Add Android arm64 and iOS arm64 OpenCV builds with exact source tag, build flags, module closure, hashes and notices. The desktop/CI OpenCV library must not be assumed to prove mobile availability.
- Until these implementations and device tests exist, keep KLT and ORB-SfM-PnP marked as selected-but-not-implemented; never show them as model downloads or claim tracking is operational.

## 2026-12-03 selected-set capacity risk

The currently published unconverted size figures already create a severe budget constraint:
- DAViD Base soft foreground + Base relative depth: about 856.84 MB combined.
- Qwen3-ASR Q8_0 weights + required Q8_0 audio projector: about 1,019 MB combined.
- These four files alone total about 1,875.84 MB, exceeding the 1.8 GB (1,800 MB) installed-app-plus-model ceiling by about 75.84 MB. This is before NERVE, GaterV3, BSRNN, PP-OCRv6, the APK, runtime libraries, and sidecars.
- Therefore the selected set is **not yet demonstrated to fit**. A measured FP16-compute conversion of both DAViD Base models may reduce the total substantially, but no 50% size reduction is assumed. Qwen's selected Q8_0 pair is not to be silently changed to a smaller quantization.
- The final decision must use exact downloaded/converted file bytes and the actual APK/runtime footprint. If the locked set still exceeds the limit, report the conflict rather than quietly removing a model or relaxing the 1.8 GB decimal cap.

## Runtime and delivery policy

- Free public weights only; no paid model/API service.
- Do not download or package a model until the exact artifact passes the admission gates above.
- Keep signed-manifest verification, immutable revision pinning, SHA-256 validation and fail-closed behavior.
- CC-BY-4.0 model attribution is mandatory in the manifest and distribution notices.
- Keep the APK at or below 500,000,000 bytes (500 MB decimal).\n- Keep the combined installed-app-plus-all-models budget at or below 1.8 GB decimal.
- Keep the same model file bytes on Android and iOS wherever the selected runtime supports the format.
- No production model binaries are added to Git. Model payloads remain outside the repository and are staged only from a reviewed signed manifest.

## Current implementation status

- The signed manifest schema and downloader/verifier have been updated to recognize CC-BY-4.0 model weights only when an attribution notice is supplied. The tensor contract is explicit: each input/output entry has a unique name, dtype and shape; dimensions must be positive fixed integers or `null` for dynamic axes, and the same model must declare both Android arm64 and iOS arm64. The manifest also requires canonical upstream repository/model-card URLs and a retrievable exact dataset-subset manifest URL paired with its SHA-256.
- The artifact verifier and test fixtures have corresponding CC-BY-4.0 coverage.
- No pretrained model binary has been downloaded, converted, added to the signed production manifest or enabled in a release build by this policy update.
- No Android/iOS device performance or quality result is claimed.
