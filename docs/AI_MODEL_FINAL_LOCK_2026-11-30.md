> **SUPERSEDED BY THE 2026-12-02 USER DECISION:** NairoClip will adopt existing third-party pretrained checkpoints where their exact weight license, training-data provenance, redistribution rights, dependencies and mobile deployment are cleared. Do not use the from-scratch training decision below as the current strategy. This historical document is retained for audit history only; the new controlling policy is `docs/AI_PRETRAINED_MODEL_ADOPTION_2026-12-02.md`. No model is production-enabled solely by this strategy change.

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
| 3D camera tracking | COLMAP-based classical SfM pipeline, pinned and dependency-audited; **not an AI model** | Feature tracks, camera poses, intrinsics and sparse reconstruction; no VGGSfM/MapAnything weights |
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

## 8. Exact reference architecture and training-source lock (2026-12-02)

This appended audit section refines the architecture families listed in section 1; it does not imply that any weights have been produced.

Reference repositories provide permissively licensed **implementation/architecture code only**. Their public checkpoints are not selected. Every NairoClip model below starts from random initialization and receives only the data listed in the machine-readable lock.

| Capability | Reference implementation | Code licence | Approved clean training/evaluation source route |
|---|---|---|---|
| Image SR | SPAN (6-SPAB) | Apache-2.0 | PxHere CC0 source images only after per-image exclusion/review of identifiable people, brands, artworks and protected property; retain source-image-to-crop manifest and SHA-256; NairoClip-owned consented portrait captures; Poly Haven CC0 synthetic detail |
| Video SR | NanoVSR-1.7M architecture | MIT | TartanAir V2 CC-BY-4.0; Spring CC-BY-4.0; NairoClip-owned 4K/1080p footage with commercial ML-training and derived-weight rights. Do not use Vimeo-90K or REDS splits absent explicit grants |
| Image denoise | NAFNet width-32 | MIT; BasicSR Apache-2.0 | Official SIDD dataset/code MIT after per-file screening and archive hashes; synthetic noise from approved CC0 images; NairoClip-owned multi-ISO paired captures |
| Video denoise | FastDVDnet 5-frame topology | MIT | TartanAir V2 and Spring CC-BY-4.0 sequences; NairoClip-owned paired/burst-averaged videos; generated camera noise. Do not use GoPro-trained public weights or uncleared GoPro/REDS footage |
| Speech enhancement | DeepFilterNet3 | MIT or Apache-2.0 (dual licence) | Common Voice v27.0 validated zh/en clips (CC0, Data Collective access only); LibriSpeech and FLEURS zh/en (CC-BY-4.0); MUSAN noise clips only after per-file rights filtering; NairoClip-recorded environmental noise |
| OCR | DBNet + SVTR-Tiny components from PaddleOCR | Apache-2.0 | NairoClip-generated text and templates; individually pinned Noto fonts under OFL-1.1 with notices; NairoClip-owned documented capture evaluation |
| Human matting | MODNet architecture + NairoClip temporal refinement | Apache-2.0 | MakeHuman core graphical assets CC0 only (never AGPL/GPL source code); Poly Haven CC0; NairoClip-generated human/cloth/hair scenes; consenting NairoClip portrait video |
| Depth | Lite-Mono 3.1M | MIT | TartanAir V2 RGB/depth/pose CC-BY-4.0; Spring depth/stereo CC-BY-4.0; NairoClip procedural CC0 scenes. No ImageNet or KITTI checkpoint |
| Point tracking | TAPNext++ 512 architecture | Apache-2.0 | TartanAir V2 and Spring CC-BY-4.0; NairoClip-generated MakeHuman CC0 human and Poly Haven CC0 object trajectories; consenting NairoClip footage. No PointOdyssey/Kubric-trained checkpoint |
| Bilingual ASR | Zipformer2 encoder + RNN-T | Apache-2.0 (icefall/k2) | Common Voice v27.0 validated zh/en clips (CC0, no re-hosting); FLEURS zh/en train split and LibriSpeech English (CC-BY-4.0). Exclude WenetSpeech, AISHELL-1, THCHS-30, MagicData and other research-only/non-commercial corpora |

### Dataset-specific safeguards

- PxHere terms say CC0 but expressly warn that identifiable-person images may lack model releases and may retain trademark/property rights. Therefore, only individually reviewed non-person/rights-clean images enter general SR pretraining; portraits come from NairoClip-owned consented capture. Do not use the public LUCID pretrained weights.
- SIDD's official publisher page says the dataset and associated code are MIT. Keep the original archive and exact file hashes; do not substitute mirrors with incomplete provenance.
- Common Voice Scripted Speech v27.0 is the bilingual ASR seed. The Common Voice Spontaneous Speech v5.0 Chinese release is only one clip / 121.91 KB and is not a usable conversational corpus. Do not identify speakers or re-host/re-share Common Voice audio.
- FLEURS provides around 10 hours of supervised data per language and is CC-BY-4.0; use only the train split for training and reserve dev/test for evaluation.
- WenetSpeech's official site explicitly says its audio is downloadable for non-commercial purposes only, notwithstanding metadata mirrors that show Apache/CC-BY. AISHELL-1 and THCHS-30 publisher/primary descriptions say academic-only. These are rejected.
- MUSAN's overall CC-BY listing is not enough: inspect its per-file LICENSE mappings. Admit only CC0, public-domain and CC-BY files; reject any BY-SA, NC, ND, custom or missing rights record.
- TartanAir V2 is CC-BY-4.0 and its toolkit is MIT. Spring's rendered dataset/movie assets are CC-BY-4.0; the Blender GPL software used to render the movie is not bundled or used as NairoClip source code.
- Panda3D may be used only as an isolated offline synthetic renderer after exact release/dependency pruning; its BSD-3-Clause top-level licence does not approve every optional or bundled dependency.
- The exact source revisions, per-file hashes, notices, dependency lockfiles and source-to-derived-sample mappings remain required before any training job is approved.

This exact architecture/source lock does not mean weights exist. Training, FP16 ONNX export, Android/iOS byte-identity and full-suite device tests remain outstanding.


## 9. 3D camera-tracking dependency correction and synthetic-renderer build lock

- The earlier COLMAP row in section 1 is superseded: COLMAP's BSD-3-Clause top-level licence does not clear its ordinary Eigen3 MPL-2.0 dependency chain. Do not ship or link the untrimmed COLMAP stack.
- 3D camera tracking remains a classical, non-AI pipeline: NairoClip-owned incremental SfM, feature-track management, loop handling and bundle adjustment; use only a pinned OpenCV 4.5+ Apache-2.0 subset for core, imgproc, features2d, calib3d and video primitives. Disable Eigen, sfm, DNN, video I/O and optional third-party modules; media decoding remains on system codec APIs. Audit the actual built shared/static dependency closure and notices.
- The MakeHuman/Poly Haven synthetic training renderer is locked to a minimal **Panda3D 1.10.16 C++-only offline build**, not the standard full SDK. Build from the source tag with --nothing, then enable only OpenGL/EGL, zlib and PNG support; disable Python bindings, Direct/Python tooling, FreeType, OpenAL, Eigen, ODE, FFmpeg, OpenSSL/networking, TIFF, OpenEXR, JPEG, proprietary DirectX/Cg/SpeedTree and every other optional package. Use only OBJ/Egg assets and PNG textures. Do not bundle the renderer in NairoClip mobile/desktop runtime.
- Panda3D's own licence is Modified BSD; its dependency register confirms that FreeType, GTK, OpenAL, Eigen, FFmpeg, ODE, DirectX and several other optional libraries have licences outside the accepted allowlist, while Bullet is zlib and Assimp is BSD. The minimal renderer must therefore be built with an explicit feature allowlist, not --everything. Do not enable Assimp unless its exact build and dependency manifest is separately approved.
- After building, produce an SBOM and inspect the actual linked libraries (ldd/platform equivalent); fail the generator build if any GPL, AGPL, LGPL, MPL, proprietary or unknown component is present. Keep the Panda3D source commit, build flags, compiler, linker map, third-party manifest and binary SHA-256 with every generated dataset release.
- This is a training-data generator only. It does not alter the mobile runtime dependency list or permit use of Blender/MakeHuman program code; only CC0 MakeHuman core asset files and individually reviewed CC0 Poly Haven assets are admitted.


## 10. NanoVSR output and benchmark boundary

- NanoVSR-1.7M is a native **4x-only** video-SR architecture. NairoClip's 2x export is produced by deterministic high-quality downsampling of the 4x result; it is not a separately trained/native 2x checkpoint.
- NanoVSR's published 19.58 FPS result for the 1.7M variant is measured on Jetson Orin NX 16GB at 25 W, TensorRT FP16, 180x320 input, T=15. It is not a mobile-phone performance claim. The upstream README explicitly warns that feeding HD input is slow and memory-heavy. NairoClip must implement tiled/chunked inference and measure actual Android/iOS devices before any performance claim.
- The published NanoVSR checkpoint and Vimeo-90K/REDS training curriculum remain excluded. NairoClip's weights must be trained from scratch on the approved licensed data route.


## 11. OpenCV build profile for the NairoClip SfM pipeline

The OpenCV dependency is a source-code subset, not the full prebuilt OpenCV distribution:

- Build only core,imgproc,features2d,calib3d,video; no imgcodecs, videoio, highgui, dnn, sfm, Python, Java, apps, tests, perf tests or examples.
- Set WITH_EIGEN=OFF, WITH_IPP=OFF, WITH_OPENCL=OFF, WITH_CUDA=OFF, WITH_VULKAN=OFF, WITH_OPENVX=OFF, WITH_FFMPEG=OFF, WITH_GSTREAMER=OFF, WITH_QT=OFF, WITH_OPENEXR=OFF, WITH_TIFF=OFF, WITH_JPEG=OFF, WITH_PNG=OFF, WITH_WEBP=OFF, WITH_OPENJPEG=OFF, WITH_PROTOBUF=OFF and WITH_ITT=OFF.
- Do not use opencv_contrib, opencv_sfm, opencv_dnn, or the OpenCV video-I/O stack. Decode source video frames through the existing system codec APIs and pass RGB/YUV buffers into the geometry pipeline.
- Pin the OpenCV tag/commit, CMake cache, compiler flags and all built third-party manifests. Verify the resulting link map and SBOM against the allowlist before approving the camera-tracking dependency.
- This profile is the intended clean replacement for the earlier COLMAP reference. It is not yet built or benchmarked; no reconstruction quality or mobile performance is claimed.


## 12. Final training-data admission boundary

To prevent a permissive top-level dataset label from masking third-party terms, the following admission rules apply to every training run:

- **Admitted only with a pinned release + source manifest:** Common Voice v27.0 CC0 (no speaker identification and no raw re-hosting); FLEURS CC-BY-4.0; LibriSpeech CC-BY-4.0; SIDD MIT; TartanAir V2 CC-BY-4.0; Spring CC-BY-4.0; Poly Haven CC0; MakeHuman core graphical assets CC0; Noto fonts OFL-1.1 for rendering only.
- **PxHere/LUCID restriction:** source photos may be used only after excluding all identifiable people, brands, protected artworks/property and any file without a traceable source record. Portrait data must come from NairoClip-owned, explicitly consented captures. Do not use pre-trained LUCID or NERVE weights.
- **Noise corpus restriction:** MUSAN is not included in the locked training set. Generate synthetic noise algorithmically and collect NairoClip-owned environmental noise recordings with rights records. This avoids ambiguous per-file third-party audio terms.
- **Explicitly excluded speech corpora:** WenetSpeech (non-commercial terms), AISHELL-1 and THCHS-30 (academic-only terms), and any other research-only/non-commercial Chinese corpus. No forced-alignment model is included.
- **Explicitly excluded restoration/tracking/matting datasets and weights:** Vimeo-90K/REDS, GoPro/DAVIS, PointOdyssey, Kubric-trained public checkpoints, PPM/VideoMatte/Storyblocks-derived public matting weights, ImageNet/KITTI pretrained depth weights, and any checkpoint with an incomplete training-data chain.
- Every training sample must have: source dataset/version, original file ID or asset ID, source URL or asset pack path, exact licence and attribution, any required consent/model-release evidence, original SHA-256, transformation recipe/version, derived sample SHA-256, split assignment and exclusion reason where applicable. No sample with a missing field enters training.
- CC-BY attribution notices and OFL font notices are preserved in the model/source notices package. Common Voice raw data is never bundled or re-hosted. No external dataset is included in the mobile application.


## 13. Mandarin speech coverage constraint

- Common Voice v27.0 and FLEURS provide commercial-usable Chinese speech, but they are predominantly read/scripted speech. Common Voice Spontaneous Speech v5.0 Chinese contains only one clip (121.91 KB), so it does not provide a spontaneous-Mandarin training corpus.
- The locked Zipformer2 architecture remains the final bilingual ASR choice; do not replace it with a research-only Chinese checkpoint. To reach robust conversational Mandarin performance, the training manifest must additionally include NairoClip-owned spontaneous Mandarin recordings with speaker consent, transcript rights, and explicit commercial ML training/derived-weight permission.
- The same clean Mandarin recordings may supplement DeepFilterNet3 speech-enhancement training. Until that in-house corpus exists, spontaneous Chinese accuracy is an unvalidated limitation; do not advertise it as benchmark-proven.


## 14. SfM bundle-adjustment implementation boundary

- Do not add Ceres Solver, g2o, TheiaSfM, COLMAP, Eigen, SuiteSparse or any other dependency whose normal build introduces MPL/GPL/LGPL or an unreviewed licence.
- Implement NairoClip bundle adjustment using a custom block-sparse Schur-complement solver (camera 6-DoF blocks and 3D point blocks), with OpenCV core matrix primitives only for small block operations. Keep the solver code NairoClip-owned and covered by the project's permissive licence.
- Required validation before production: reprojection-error convergence, degeneracy handling, rolling-shutter scenes, loop-closure drift, scale ambiguity, low-texture failure handling, and Android/iOS memory/runtime profiling. No quality claim is made until this benchmark suite runs.


## 15. NairoClip-owned model artefact licence

- All NairoClip-authored model implementations, training recipes and final model artefacts (FP16 ONNX weights, tokenizer/vocabulary files, model metadata and export tooling) are to be released under **Apache License 2.0**. No third-party pretrained weights are incorporated.
- Ship an artefact-level LICENSE and NOTICE alongside each model package. The NOTICE must preserve required CC-BY-4.0 attributions (FLEURS, LibriSpeech, TartanAir V2, Spring), MIT notices (SIDD and any MIT reference-code portions actually reused), and any other applicable notices. CC0 sources remain listed in the source manifest for provenance.
- Noto font files remain training-tool assets under OFL-1.1 and are not copied into the NairoClip app or model packages. Their font licence and reserved-name conditions remain in the training-source ledger.
- Apache-2.0 model artefacts do not erase source-dataset obligations: keep the complete source-to-sample manifest and all attribution/consent records with the model release.


## 16. CC0 synthetic-asset source handling

- Poly Haven's official FAQ explicitly permits AI training on its CC0 HDRIs, textures and 3D models, including commercial use. Admit only the asset files themselves with their asset IDs, original download URLs and SHA-256 hashes. Primary evidence: https://docs.polyhaven.com/en/faq?q=commercial
- Do not copy or bundle Poly Haven's hosted API implementation: its API code is AGPL. Do not scrape or bulk-mine the website contrary to its ToS. Use official individual asset downloads or a separately agreed bulk snapshot; the CC0 asset licence is independent of the API implementation licence.
- MakeHuman's official split licence confirms that its bundled graphical assets (base mesh, proxies, targets, textures, clothes, poses and expressions) are CC0, while the MakeHuman source code is AGPL and MPFB source code is GPL. Admit only the exact core asset files; never include the applications, plugins or community add-ons in the training generator.
- Noto fonts remain OFL-1.1 training-only assets. Their rendered document/scene images are generated data, not redistributed font software; retain the exact font version and notice.


## 17. SPAN file-level code boundary

- The SPAN repository is Apache-2.0 and its official span_arch.py implements the selected 48-feature, six-SPAB, 4x architecture using ordinary PyTorch operations. Reuse only this reviewed architecture file or a clean NairoClip port of it.
- Do not import the whole SPAN/BasicSR repository or its unrelated training/evaluation components. The repository's own acknowledgement identifies separate third-party components, including DFDNet under CC-BY-NC-SA 4.0 and StyleGAN2 under a separate NVIDIA licence, plus other borrowed code. None of those components is needed by the SPAN architecture file.
- Replace BasicSR's registry with a small NairoClip-owned registration wrapper and implement the training/data pipeline independently. Do not use SPAN's public checkpoints or its upstream training datasets.


## 18. Chinese speech corpus licence-conflict clarification

- **WenetSpeech is definitively excluded**: its own project page says downloads are for non-commercial purposes only and that the audio copyright remains with original YouTube/podcast owners. The CC-BY-4.0 label does not override the explicit non-commercial access restriction.
- **AISHELL-1 is definitively excluded**: the publisher's own data portal says the database is academic-research-only and commercial use is prohibited without permission, even though mirrors/OpenSLR metadata may show Apache-2.0.
- **THCHS-30 is excluded pending written clarification**, not labelled definitively non-commercial: OpenSLR metadata lists Apache-2.0, while the publisher's own description says it is a toy database for academic users. The conflicting primary descriptions prevent approval under the strict source-rights policy until the rights holder confirms commercial ML training and derived-weight distribution in writing.
- This clarification supersedes any wording elsewhere in this audit that describes THCHS-30 as unambiguously academic-only.
