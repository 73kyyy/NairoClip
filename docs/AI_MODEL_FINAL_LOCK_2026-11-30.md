# NairoClip final AI model architecture lock — 2026-12-02

Status: **architecture and replacement strategy locked; model weights are NOT yet release artifacts**. This document replaces the open-ended candidate-shopping phase for the required feature set. It does not claim that checkpoints have been trained, downloaded, converted, tested, or accepted.

Repository scope: `73kyyy/NairoClip`, branch `work/ai-model-runtime-lock`, PR #33 only. Do not touch PR #32, S5/native UI, timeline work, formal Activity entry, or the WebView fallback.

## 1. Final decision

NairoClip will ship **NairoClip-owned checkpoints trained from scratch** for every learned capability below. No third-party pretrained checkpoint is selected for production. This is the only route that currently satisfies the user's hard requirement without relying on unresolved third-party checkpoint/data provenance.

The following architecture families and task contracts are now the fixed implementation targets. They are not a menu of candidates:

| Product capability | Final model / implementation | Artifact contract |
|---|---|---|
| Image super-resolution | NairoClip Image SR: SPAN 6-SPAB parameter-free-attention SISR architecture, 48 feature channels, 4x PixelShuffle; trained from scratch | Single-image 4x output; tiled inference for large frames; FP16 ONNX compute graph; no public SPAN weights |
| Video super-resolution | NairoClip Temporal SR: NanoVSR-1.7M bidirectional recurrent video SR topology (20 blocks, 64 channels; reparameterized training blocks fused to plain 3x3 inference convolutions), trained from scratch | 4x temporally consistent output, chunk overlap and scene-cut reset; 2x is derived by high-quality downsampling of the 4x result; no public NanoVSR weights and no Vimeo/REDS data |
| Image denoise | NairoClip Image Denoise: NAFNet width-32 image-restoration encoder-decoder, SIDD denoising configuration, trained from scratch | Noise-level robust restoration; preserve texture and text edges; no public NAFNet weights |
| Video denoise | NairoClip Temporal Denoise: FastDVDnet five-frame, two-stage, no-optical-flow video denoising topology, trained from scratch | Stable temporal denoise; motion/scene-cut handling; mobile tile inference; no public FastDVDnet weights |
| Audio denoise | NairoClip Speech Enhance: DeepFilterNet3 full-band 48 kHz causal speech-enhancement/deep-filtering architecture, trained from scratch | Streaming stateful 48 kHz path; speech enhancement only, not music stem separation; no public weights |
| OCR | NairoClip OCR: PP-OCR-style DB text detector + compact SVTR-style recognizer, both trained from scratch | Chinese/English mixed text; detector, recognizer and dictionary are one versioned artifact set |
| Human/subject video matting | NairoClip Alpha Matting: MODNet-style trimap-free portrait matte decomposition with lightweight encoder, detail/semantic/alpha branches and recurrent temporal refinement, trained from scratch | Continuous soft alpha, hair/detail preservation, stable edges; binary masks are not accepted; no public MODNet weights |
| Depth map | NairoClip Mobile Depth: Lite-Mono 3.1M lightweight CNN/transformer monocular-depth architecture, trained from scratch | Relative depth map with calibrated output contract; no ImageNet/KITTI-pretrained weights |
| User-selected multi-point tracking | NairoClip Point Tracker: TAPNext++ recurrent next-token point-tracking architecture at 512 input resolution, trained from scratch | Arbitrary user seed points, per-frame trajectories, occlusion visibility and re-detection; no PointOdyssey/Kubric-trained checkpoint |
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


## 8. Exact reference architecture and training-source lock (2026-12-02)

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
