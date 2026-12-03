# NairoClip AI model selection review — 2026-11-29

This is an engineering review, not a production lock. All catalog entries remain blocked until an exact artifact is pinned, the model-weight license is reviewed, an FP16 ONNX export is produced, its tensor signature and numerical parity are checked, and exact size/SHA-256 are recorded.

## Product limits

- Android APK: no independent 500 MiB ceiling; final installed application plus all model artifacts must remain within 1.8 GiB.
- APK + all model files: maximum 1.8 GiB.
- Mobile Android and iOS must use the same model artifact bytes and SHA-256. Platform-specific execution providers may differ, but model weights may not.
- The production delivery precision is FP16. Source checkpoints may be FP32/BF16 only as conversion inputs; they are not runtime deliverables.
- A model that fails FP16 parity/quality checks is not silently changed to INT8/FP32. It remains blocked pending an approved alternative.

## Reviewed model families

| Capability | Current candidate | License / evidence | Size and deployment assessment | Gate |
|---|---|---|---|---|
| Image super-resolution | Real-ESRGAN x4plus FP16 ONNX | Upstream code/model family BSD-3-Clause; official model zoo includes x4plus | Third-party FP16 ONNX exports exist, but exact provenance and numerical parity must be checked. Treat frame-by-frame video use as image restoration, not temporally consistent video SR. | Candidate |
| Higher-quality image SR | HAT-S x4 FP16 ONNX | HAT repository is Apache-2.0; pretrained HAT-S checkpoint is published | FP32 checkpoint is about 81.1 MB; FP16 raw-weight estimate about 40.5 MB before ONNX graph overhead. Not a pinned production ONNX artifact yet. | Candidate |
| Video frame interpolation | Practical-RIFE 4.26 FP16 ONNX | Upstream Practical-RIFE is MIT | A community ONNX conversion is listed around 22.7 MB. Pin the upstream revision and independently verify the converted graph against official weights. | Candidate |
| Chinese/English ASR | Whisper Small multilingual FP16 | OpenAI Whisper code and weights are MIT | 244M parameters; FP16 raw weights are approximately 488 MB before graph/tokenizer overhead. Supports Chinese and English without a separate forced-alignment model. This is the conservative commercial-license choice; benchmark against Whisper Base before locking size/quality. | Candidate |
| Vocal separation | Mini-BS-RoFormer V2.5 FP16 | Model card declares MIT, but discloses MUSDB18-HQ training data whose official terms restrict commercial use without copyright-holder permission | 46.2M parameters; FP16 raw-weight estimate about 92.4 MB. **Rights hold:** do not ship these weights without explicit commercial training/derived-weight redistribution clearance. Preserve stem-separation feature and replace with a commercially cleared retrained checkpoint if permission is unavailable. | Blocked — training-data rights |
| Audio denoise | GTCRN FP16 | Official code repository is MIT; trained weights disclose DNS3 and VCTK-DEMAND datasets, but commercial training/derived-weight redistribution rights have not been established | 48.2K parameters and very low compute. Exact exported ONNX bytes, dataset permissions and streaming-state parity still required. | Blocked — training-data rights |
| OCR | PP-OCRv6 Small detector + recognizer FP16 | Official PP-OCRv6 artifacts/repository use Apache-2.0 | Two-model pipeline plus dictionary; combined source ONNX size is roughly 32 MB. Validate Chinese/English mixed text, rotated text and small fonts. | Candidate |
| Video object segmentation / mask propagation | EdgeTAM FP16 | Qualcomm model card declares Apache-2.0; official Meta repository documents on-device video segmentation | Encoder, memory encoder and video decoder are separate components (about 61 MB total in FP32 per Qualcomm's model listing). The upstream repository provides CoreML export, not a validated shared ONNX package; mobile Android support must be proven. | Candidate / export risk |
| Point tracking | TAPNext++ 512 FP16 | Checkpoint is Apache-2.0, but it was fine-tuned on PointOdyssey v1.2 and Kubric-1024; PointOdyssey official page currently says all rights reserved and Kubric-1024 asset-level rights are not established | Exact 512 checkpoint bytes/SHA-256 and ONNX export are unverified. **Rights hold:** preserve point tracking but do not ship this checkpoint until both training-data rights are cleared or weights are retrained on cleared data. | Blocked — training-data rights |
| Depth map | Depth Anything 3 Small FP16 | Official model zoo lists DA3-SMALL as Apache-2.0, 0.08B parameters; complete training dataset inventory/commercial derivative-weight rights are not established | The previous ~131 MB FP32 figure is not verified and must not be used as an artifact size. Exact checkpoint bytes/SHA-256, FP16 ONNX export and Android/iOS peak RAM/latency are pending. DA3-Large/Giant/Nested CC BY-NC variants are excluded. | Blocked — dataset rights + mobile validation |
| Object detection | RF-DETR Nano FP16 | RF-DETR documentation states Apache-2.0 | Nano is preferred over Large to avoid unnecessary model size; exact checkpoint bytes, ONNX export and Android/iOS latency remain unverified. | Candidate |

## Selected model identities (2026-11-30)\n\nThe following names are concrete model families/checkpoints, not generic placeholders. “Selected” means the model identity and intended task are fixed; it does **not** mean the converted NairoClip artifact is production-ready. All remain fail-closed until the exact converted file, SHA-256, size, license bundle, tensor signature and Android/iOS runtime tests are complete.\n\n| Selected model | What it does | Exact model identity / required components | License evidence |\n|---|---|---|---|\n| Whisper Small multilingual ASR | Converts speech to text for automatic subtitles; NairoClip only exposes Chinese and English transcription, not translation or forced alignment. | OpenAI Whisper `small` multilingual encoder-decoder checkpoint; tokenizer and decoder assets are part of the same versioned package. | OpenAI upstream code/weights MIT; preserve upstream license and tokenizer attribution. |\n| GTCRN | Lightweight speech enhancement / noise reduction; not ASR and not source separation. | Official GTCRN stream ONNX source pinned in `docs/AI_MODEL_SOURCE_ARTIFACT_LOCK_2026-11-30.md`; determine correct streaming graph, then create NairoClip FP16 artifact. | Upstream code MIT; trained-weight rights remain blocked pending DNS3/VCTK-DEMAND commercial training and derived-weight distribution evidence. |\n| PP-OCRv6 Small | Chinese/English text detection plus text recognition. | Official `PP-OCRv6_small_det_onnx` + `PP-OCRv6_small_rec_onnx` + matching official dictionary/config; install and update atomically as one model group. | Official small ONNX model cards declare Apache-2.0. |\n| EdgeTAM | Promptable video object segmentation and temporal mask propagation; it produces object masks, not hair/portrait alpha mattes. | Official EdgeTAM encoder + memory encoder + video decoder as one compatible artifact group. | Code/model listing Apache-2.0; **trained weights blocked** because training includes SA-1B (research-only) and MOSE (CC BY-NC-SA 4.0). Requires commercial rights clearance or retraining on cleared data. |\n| TAPNext++ 512 | Tracks user-selected points across video frames and estimates visibility/occlusion; not object detection. | Official Google TAPNet `tapnextpp_512.ckpt` 512×512 checkpoint. | Checkpoint Apache-2.0; training data PointOdyssey v1.2 + Kubric-1024 not cleared for commercial derived weights; blocked pending rights evidence. |\n| RF-DETR Nano | General real-time object detection for people and other objects; returns boxes/classes/scores, not point trajectories or masks. | Official `RFDETRNano` COCO-pretrained detection checkpoint, 384×384 input. Do not use Atto/Femto/Pico/XL/2XL weights. | RF-DETR Nano detection weights and package are Apache-2.0; other size families can have different terms. |\n| NanoVSR-644k | 4× temporal video super-resolution for low-resolution footage; bidirectional recurrent propagation with additive feature propagation and reparameterized convolution blocks. | Official `nanovsr_644k.pth`, 644,245 parameters; upstream release `v1.0`, immutable commit `6b9ec0159f533eb07d03bddaf3130136b932aae1`; source checkpoint 3,001,663 bytes. Official ONNX export uses a 15-frame temporal window and 4× output. Convert to shared FP16 ONNX. | Upstream repository and checkpoint release MIT. |\n\n## Explicit exclusions and unresolved capabilities

1. **RVM is excluded** from the commercial closed-source bundle. Its official repository states that the code was re-released under GPL-3.0. A separate weight license has not been established, so do not assume the weights are commercially redistributable.
2. **PP-MattingV2 is not yet approved for redistribution.** PaddleSeg publishes the source and pretrained weights, but the specific pretrained-weight commercial redistribution terms have not been clearly confirmed in the upstream issue tracker. Do not equate the repository license with the weight license.
3. **3D camera tracking is not automatically a neural model download.** COLMAP is an SfM/MVS pipeline under BSD-3-Clause; its README explicitly warns that third-party dependencies have separate licenses. Integrate it as a separate native pipeline only after dependency/license and Android/iOS feasibility review. Keep the `CameraTracking3D` capability enum, but do not create a fake model artifact for it.
4. **Video temporal super-resolution is selected as NanoVSR-644k.** The 2026 ECCV model has 644,245 parameters, a released pretrained checkpoint, an official ONNX export script and MIT licensing. The v1.0 source checkpoint is pinned at commit `6b9ec0159f533eb07d03bddaf3130136b932aae1` (3,001,663 bytes). It replaces the generic placeholder and is not interchangeable with frame-by-frame Real-ESRGAN/HAT. The upstream 27.2 FPS result is measured on Jetson Orin NX 16GB at 25W with 180×320 input and T=15, not on phones; Android/iOS performance, memory and temporal-quality tests remain mandatory before download is enabled.
5. **Video human matting remains blocked.** Do not substitute generic object segmentation for alpha matting; they are different tasks. Find a commercially redistributable weight set and validate temporal stability before adding a model ID.

## References

- Real-ESRGAN upstream: https://github.com/xinntao/Real-ESRGAN
- HAT upstream: https://github.com/XPixelGroup/HAT
- Practical-RIFE: https://github.com/hzwer/Practical-RIFE
- Whisper: https://github.com/openai/whisper
- Mini-BS-RoFormer V2.5 model card: https://huggingface.co/HiDolen/Mini-BS-RoFormer-V2.5
- GTCRN: https://github.com/Xiaobin-Rong/gtcrn
- PP-OCRv6: https://github.com/PaddlePaddle/PaddleOCR
- EdgeTAM: https://github.com/facebookresearch/EdgeTAM and https://aihub.qualcomm.com/compute/models/edgetam
- TAPNext++: https://huggingface.co/google/tapnet
- Depth Anything 3: https://github.com/ByteDance-Seed/Depth-Anything-3
- RF-DETR: https://rfdetr.roboflow.com/\n- NanoVSR: https://github.com/filippawlicki/nanovsr (MIT; v1.0 commit `6b9ec0159f533eb07d03bddaf3130136b932aae1`)
- COLMAP: https://github.com/colmap/colmap
- RVM license statement: https://github.com/PeterL1n/RobustVideoMatting

## Runtime integration boundary (verified 2026-11-29)

The current `ModelRuntimeFacade` on Android and iOS exposes catalog, download lifecycle, installation/removal and storage statistics. Both platform facades block `aiTaskBegin`; Core `nc_ai_task_begin` and `nc_ai_task_begin_ex` also enforce app-online/Pro gates and then return `NC_ERROR_UNSUPPORTED` until a real feature-to-model resolver, verified artifact set, execution provider and inference session are integrated. This prevents WebView/native callers from creating a bookkeeping-only task that looks like real inference. The lower-level task state machine remains available to a future verified executor.

Consequently:

- `nc_ai_task_begin` and `nc_ai_task_begin_ex` currently cannot succeed; `NC_ERROR_UNSUPPORTED` is the intentional fail-closed result until the real inference runtime is ready.
- `artifact_ready` in the catalog and the C ABI pending-artifact checks govern model availability; they must not be bypassed by UI task state.
- Before any feature is exposed as operational, add a feature-to-model/runtime binding that checks the exact installed model revision and hash, verifies platform backend availability, creates the inference session, and only then starts the task.
- Feature families with multiple artifacts (for example OCR detector + recognizer, and EdgeTAM encoder + memory encoder + decoder) must validate the complete compatible artifact set atomically.
- Until those adapters and device smoke tests exist, the UI must present the capability as unavailable/not yet downloaded rather than starting a placeholder task and reporting progress.

This is a confirmed runtime integration gap. The task state machine is retained for orchestration, but external C ABI task-start calls remain fail-closed until a real inference adapter owns task start and completion.

## Production lock criteria

A row cannot move from Candidate to Locked until all of the following are attached to the exact revision:
- source repository and immutable commit/model revision;
- separate source-code and model-weight license evidence, including NOTICE/attribution obligations;
- conversion recipe and toolchain version;
- FP16 ONNX file(s), input/output tensor contract and opset;
- exact file bytes and SHA-256;
- numerical parity and task-quality test report;
- Android arm64 and iOS arm64 runtime smoke test using the identical file hash;
- desktop compatibility evidence;
- measured peak RAM, latency and thermal behavior on low/mid/high device tiers;
- cumulative size-budget report for the complete installed app plus APK-resident and downloaded model payloads (<=1.8 GiB); do not impose a separate APK or download-partition ceiling.

No model binary or production manifest is created by this review. The downloader remains fail-closed until those gates pass.


## Feature-to-model binding matrix (engineering gate)

This matrix distinguishes a catalog candidate from an executable feature binding. A candidate model ID is not a promise that an adapter, session, or production artifact exists. Every row remains unavailable to inference until the runtime verifies the complete installed artifact set and opens the platform session.

| Product capability / current task enum | Candidate artifact(s) | Binding decision | Current gate |
|---|---|---|---|
| Image super-resolution / `SuperResolution` (3) — Pro | `real_esrgan_x4plus_fp16`; optional quality tier `hat_s_x4_fp16` | Image-only SR binding. Select exactly one profile by explicit policy; never silently run both. | Pro required; blocked: pending artifacts and no inference adapter. |
| Video frame interpolation / `FrameInterpolation` (2) — Pro | `practical_rife_426_fp16` | Frame interpolation only; validate frame-pair input contract and output timing. | Pro required; blocked: pending artifact and no inference adapter. |
| Video temporal super-resolution | `nanovsr_644k_fp16` | NanoVSR-644k; 4× temporal video SR, 644,245 parameters, official ONNX export. | Selected model; FP16 ONNX conversion, parity and phone-device validation pending. |
| Speech-to-subtitle / `SpeechToSubtitle` (10) | `whisper_small_multilingual_fp16` | Local Chinese/English ASR; tokenizer and decoder assets must be version/hash-locked with the graph. | Blocked: pending artifact and no inference adapter. |
| Stem separation / `StemSeparation` (4) — Pro | `mini_bs_roformer_v2_5_fp16` | Vocal/instrumental separation; chunk overlap, sample rate and reconstruction contract required. | Pro required; blocked: pending artifact and no inference adapter. |
| Audio denoise / `AudioDenoise` (11) | `gtcrn_fp16` | Local audio-denoise capability; task ID 11 is already appended to the common enum. | Free-tier policy; blocked: pending artifact and adapter. |
| OCR / `Ocr` (12) | `pp_ocrv6_small_fp16` (detector + recognizer + dictionary) | Atomic multi-artifact group. All members must share one manifest release and compatible tensor contracts. Task ID 12 is already appended to the common enum. | Free-tier policy; blocked: artifact group pending. |
| Video object segmentation / mask propagation / `ObjectSegmentation` (13) | `edgetam_fp16` (encoder + memory encoder + decoder) | Atomic multi-artifact group. This produces object masks, not soft alpha mattes. | Free-tier policy; blocked: pending artifacts, shared mobile export/runtime not proven. |
| Human alpha matting | None approved | Must use a separately licensed matting model with alpha output and temporal validation. EdgeTAM is not a fallback. | Unavailable; do not expose as operational. |
| Point tracking / `PointTracking` (14) | `tapnextpp_512_fp16` | Multi-point tracking adapter; selected point coordinates, frame geometry and track IDs need a stable contract. | Pro; blocked: artifact + training-data rights pending. |
| Object detection / `ObjectDetection` (15) | `rf_detr_nano_fp16` | Detection adapter only; do not treat detections as point tracks or segmentation masks. | Free-tier policy; blocked: artifact pending. |
| Depth map / `DepthMap` (8) — Pro | `depth_anything_3_small_fp16` | Monocular depth estimation only. | Pro required; blocked: pending artifact and mobile memory gate. |
| 3D camera tracking / `CameraTracking` (7) | No neural artifact; COLMAP/SfM pipeline is a separate candidate | Requires a separate native pipeline and dependency-license audit. Depth Anything output cannot replace camera pose/SfM. | Unavailable pending pipeline integration and mobile feasibility. |
| Smart matting / `Matting` (1) — Pro | None approved | Do not bind to EdgeTAM or an unapproved PP-Matting/RVM weight. | Pro required; unavailable until a licensed alpha-matting model is approved. |
| Subtitle translation / `SubtitleTranslate` (5) | No local model selected | Existing remote-service integration, if any, must be verified separately; no local-model binding is implied. | Not covered by this local catalog. |
| TTS / `Tts` (6) | No local model selected | Existing remote-service integration, if any, must be verified separately; no local-model binding is implied. | Not covered by this local catalog. |
| Reference edit / `ReferenceEdit` (9) | No local model selected | Workflow/service contract is separate from the local model catalog. | Not covered by this local catalog. |

### Required runtime resolution order

1. Resolve the product feature to a stable capability binding. Reject unknown or currently unsupported feature IDs.
2. Resolve the binding to an explicit model ID list and immutable manifest release. Never select by display name or capability label alone.
3. Verify every required artifact is installed, has the expected model revision, exact byte count and SHA-256, and belongs to the same compatible release. Multi-artifact groups fail as a whole if any member is missing or mismatched.
4. Verify the platform execution provider and required operators are available before allocating the session. Android and iOS must load the identical artifact bytes; provider selection may differ.
5. Create or retrieve a session keyed by model ID, artifact hash, provider and tensor-contract version. A failed session creation must not create a running task.
6. Only after steps 1–5 succeed may the adapter begin the AI task and report measured inference progress. Only the adapter may mark success after output validation and durable result handoff.
7. If any gate fails, return a typed unavailable/error result to the UI. Do not call the generic task-begin API and then simulate progress.

The generic task state machine remains a ledger, not a capability resolver. External `nc_ai_task_begin` / `nc_ai_task_begin_ex` calls remain fail-closed. This matrix is a binding specification; it does not claim any row is already executable.

### Additive Core task IDs

To avoid leaving local capabilities outside the common task contract, the Core enum now appends IDs 11–16 without changing the existing 0–10 values:

| ID | Feature name | Candidate model ID | Status |
|---:|---|---|---|
| 11 | `audio_denoise` | `gtcrn_fp16` | Candidate only; pending artifact |
| 12 | `ocr` | `pp_ocrv6_small_fp16` | Candidate only; detector/recognizer must be atomic |
| 13 | `object_segmentation` | `edgetam_fp16` | Candidate only; not alpha matting |
| 14 | `point_tracking` | `tapnextpp_512_fp16` | Candidate only |
| 15 | `object_detection` | `rf_detr_nano_fp16` | Candidate only |
| 16 | `video_super_resolution` | `nanovsr_644k_fp16` | Selected NanoVSR-644k; FP16 ONNX artifact pending validation |

IDs 0–10 retain their existing numeric values for C ABI and serialized-project compatibility.

### Local feature authentication boundary

The feature-specific cloud-inference predicate returns `false` for local-model features: IDs 2–4, 8, and 10–18. This only means those inference paths do not require a cloud AI inference backend. **It does not permit offline app use**: NairoClip has a separate mandatory application-wide online heartbeat that checks account and membership status before any screen, model, or feature can be used. If the network is unavailable or the heartbeat expires, the entire app remains locked, including APK-bundled models and already-installed downloads. Features without an approved local binding (IDs 1, 5–7, and 9) retain their feature-specific remote-service requirement in addition to the global app gate.

Pro entitlement is a separate policy. AI feature IDs 1, 2, 3, 4, 8, 14, 17, and 18 require a valid server-confirmed Pro entitlement. The model catalog mirrors this for local artifacts: `practical_rife_426_fp16`, `real_esrgan_x4plus_fp16`, `hat_s_x4_fp16`, `mini_bs_roformer_v2_5_fp16`, `depth_anything_3_small_fp16`, `tapnextpp_512_fp16`, `deeplpf_fp16`, and `neuflow_v2_fp16` are marked `requiresPro=true`. Free-tier model entries include Whisper ASR, GTCRN, PP-OCRv6, EdgeTAM, RF-DETR Nano, and NanoVSR-644k.

The accepted integer range is now 0–18. Existing IDs 0–16 retain their numeric values; IDs 17 (`ai_color_grading`) and 18 (`motion_compensation`) are additive Core enum values with candidate-model and Pro-gate wiring. This does not imply that every UI entry point, inference adapter, model artifact, or production entitlement integration is complete.

## 2026-11-30 Pro policy and future capability addendum

This addendum supersedes earlier free/Pro statements in this review where they conflict.

- TAPNext++ 512 point tracking (feature ID 14; `tapnextpp_512_fp16`) is now **Pro**, not Free. Core `aiFeatureRequiresPro`, the model catalog `requiresPro`, C API access checks and regression tests are aligned.
- The Free model set is now six model entries: Whisper Small multilingual ASR, GTCRN, PP-OCRv6 Small, EdgeTAM, RF-DETR Nano and NanoVSR-644k.
- Existing Pro model entries include RIFE 4.26, Real-ESRGAN x4plus, HAT-S x4, Mini-BS-RoFormer V2.5, Depth Anything 3 Small and TAPNext++ 512. Core now also registers DeepLPF (`deeplpf_fp16`, Feature ID 17) and NeuFlow v2 (`neuflow_v2_fp16`, Feature ID 18) as Pro candidates. Both new catalog entries remain `pending-artifact-validation`; smart matting remains unavailable until a commercially redistributable alpha-matting model is approved.
- The future Pro feature/model roadmap is maintained in `docs/AI_FUTURE_CAPABILITIES_PLAN_2026-11-30.md`. It selects BOPBTL + DDColor (reusing Real-ESRGAN) for old-photo restoration, NAFNet GoPro width32 for image deblur, DeepLPF for smart color grading, NeuFlow v2 for optical-flow motion compensation, GPU shaders (no model) for user-applied motion blur, and IMU/rolling-shutter geometry with NeuFlow fallback for jelly/rolling-shutter correction.
- Background generation and intelligent expansion are deliberately grouped as one later Pro capability; no model is selected in this phase.
- Model-backed new capabilities remain unavailable until exact revision, checkpoint and training-data rights, FP16 ONNX bytes/hash, numerical/visual parity and Android/iOS device tests pass. Model-free GPU motion blur and IMU-only basic rolling-shutter correction remain Free.
- All model artifacts, whether APK-resident or downloaded after installation, share the single 1.8 GiB installed-app-plus-model ceiling; no separate APK or download-partition cap applies. The combined installed app plus all models must not exceed 1.8 GiB. No estimated byte count may be written as an exact manifest size.

## 2026-11-30 Core feature ID 17/18 integration and release gates

- Feature ID 17 maps to DeepLPF (`deeplpf_fp16`), Pro; ID 18 maps to NeuFlow v2 (`neuflow_v2_fp16`), Pro. Both are local inference capabilities but remain subject to the mandatory application-wide online heartbeat and server-confirmed Pro entitlement.
- Core enum/string/integer parsing, candidate model mapping, model capability catalog, C ABI Pro gate, and regression tests now cover both IDs. ID 19 remains invalid.
- The official NeuFlow v2 mixed checkpoint is blocked for commercial release because its listed training sources include FlyingChairs and SceneFlow/FlyingThings3D (research-only / no commercial use), KITTI (CC BY-NC-SA 3.0), and Sintel (non-commercial scientific research only). Do not reuse the upstream checkpoint. A possible clean route is to retrain the Apache-2.0 NeuFlow v2 architecture from scratch on TartanAir V2 and Spring, both published under CC BY 4.0 and both providing optical-flow data; dataset version/assets, attribution, commercial-training rights and model performance must still be audited before approval.
- Both catalog entries remain `pending-artifact-validation`, `sizeBytes=0`, and unavailable for download/install/inference. DeepLPF checkpoint/data rights and NeuFlow checkpoint/training-data rights are not cleared. No production weights, ONNX, hashes, or final byte sizes are claimed.

## 2026-11-30 correction: point tracking entitlement and model-free features

- TAPNext++ 512 / feature ID 14 is Pro-only. Any earlier table row or sentence that calls PointTracking free is superseded by this correction.
- GPU motion-blur effect is Free: it is a user-applied visual effect implemented with shader/time sampling and has no model artifact.
- Basic rolling-shutter / jelly correction is Free when implemented using synchronized IMU data and sensor readout-time geometry only; no neural model is required.
- NeuFlow v2 optical-flow motion compensation and optical-flow-assisted rolling-shutter correction are Pro because they require the NeuFlow model.
- The combined model-size budget review is in `docs/AI_FUTURE_CAPABILITIES_PLAN_2026-11-30.md` section 9. The known estimated set is 1,076.24 MB (~1.05 GiB), but this is only an estimate of model payloads and does not establish remaining space under the 1.8 GiB combined installed-app budget; BOPBTL and conversion overhead remain unmeasured. This is not a final size guarantee.


## 2026-11-30 clean-license replacement decision

The clean-license replacement policy in `docs/AI_MODEL_LICENSE_CLEAN_REPLACEMENT_PLAN_2026-11-30.md` supersedes any earlier statement that a candidate is production-approved merely because its repository or model card says MIT/Apache/BSD.

- RVM is excluded because GPL-3.0 is incompatible with the project's closed-source commercial distribution policy.
- EdgeTAM, Mini-BS-RoFormer V2.5, GTCRN, TAPNext++ 512, Depth Anything 3 Small, NanoVSR-644k, Real-ESRGAN/HAT-S, Practical-RIFE 4.26, DeepLPF and NeuFlow v2 checkpoints are not admitted until their exact training-data and derived-weight commercial redistribution rights are established. Where rights cannot be established, replace the checkpoint by retraining on fully documented commercially cleared data.
- PP-OCRv6 Small, Whisper Small and RF-DETR Nano remain conditional candidates only. Their permissive code/weight license declarations do not waive checkpoint-specific, dataset, dictionary, tokenizer, NOTICE or third-party asset review.
- RF-DETR PML 1.0 variants and all CC-BY-NC / research-only variants remain excluded.
- Preserve all product capabilities. A blocked checkpoint must not be represented as a ready model, and a substitute must pass the same task-quality contract before replacing its model ID.
- There is one capacity ceiling only: installed application + APK-resident models + downloaded models <= 1.8 GiB. No separate 1.3 GiB download limit applies.
- No replacement binary is claimed delivered by this decision. All affected catalog entries remain fail-closed until exact, rights-cleared FP16 artifacts and Android/iOS parity tests exist.

 
## 2026-11-30 execution correction — clean replacements only

This section is the controlling decision for implementation. Earlier candidate tables in this historical review are discovery records only; they do not authorize selecting, downloading, converting, or shipping those pretrained checkpoints.

### Checkpoints removed from the active replacement set

The following previously named checkpoints are **not active production selections** and must remain unavailable to download/install/inference until the specific rights gate is resolved. If it cannot be resolved, replace the checkpoint rather than weakening the policy:

- Real-ESRGAN x4plus and Anime 6B; HAT-S x4 — source image/training corpus and derivative-weight redistribution rights are not fully evidenced.
- Practical-RIFE 4.26 — training-data and derived-weight rights are not fully evidenced.
- NanoVSR-644k — Vimeo-90K subset/source-video and derived-weight rights are not fully evidenced.
- GTCRN — DNS3/VCTK-DEMAND training-data and derived-weight rights are not fully evidenced.
- Mini-BS-RoFormer V2.5 — MUSDB18-HQ commercial-use restriction blocks the current checkpoint absent express permissions.
- EdgeTAM — SA-1B research-only and MOSE non-commercial provenance blocks the current checkpoint.
- TAPNext++ 512 — PointOdyssey/Kubric-1024 asset and derived-weight rights are not fully evidenced.
- Depth Anything 3 Small — complete training-data rights inventory is absent; all CC-BY-NC variants are excluded outright.
- DeepLPF and official NeuFlow v2 checkpoints — training/checkpoint rights are not cleared; only a clean retrain using fully documented commercially cleared data may be reconsidered.
- RVM — excluded outright because GPL-3.0 is outside the project's approved license policy.

PP-OCRv6 Small, Whisper Small and RF-DETR Nano are **conditional audit targets only**, not approved shipping models. Their exact checkpoint, tokenizer/dictionary, dataset, third-party assets, notices and redistribution scope must all clear before they can be reselected. RF-DETR PML 1.0 variants remain excluded.

### Replacement engineering rule

Do not bind a new model ID to a guessed public checkpoint. For each affected capability, use this order:

1. Search for a checkpoint whose exact weights, training data, third-party assets and commercial redistribution rights are explicitly documented under an allowed permissive license.
2. If no such checkpoint exists, retain only a permissively licensed architecture/codebase and train NairoClip-owned weights from scratch using an itemized, version-pinned dataset with explicit commercial training and derived-weight distribution rights.
3. Keep the feature's existing quality contract: image/video SR must preserve detail and temporal consistency; denoise and separation must preserve speech/music quality; matting must output a soft alpha matte rather than a binary object mask; point tracking must retain multi-point visibility/occlusion; depth and 3D camera tracking remain distinct tasks; ASR remains Chinese/English only.
4. Convert to real FP16-compute ONNX, pin all sidecars, record exact byte counts/SHA-256, and validate numerical/task parity on Android and iOS using identical artifact bytes.
5. Only then create the signed manifest entry. Until then, catalog entries remain fail-closed (sizeBytes=0, not downloadable/installable/inferable).

The only hard size limit is the combined installed application + APK-resident models + downloaded models <= 1.8 GiB. No separate APK or download partition ceiling is permitted. The mandatory application-wide online heartbeat and server-confirmed Pro entitlement remain unchanged.

**Current delivery status:** no replacement weights, retrained checkpoints, FP16 ONNX files, signed production manifest, or exact final model footprint are claimed delivered by this correction. CI validates the guards and build; it does not validate model quality or confer dataset rights.

## Depth replacement follow-up — ZipDepth architecture only

The official ZipDepth implementation is now recorded as a possible lightweight mobile architecture, not as an approved pretrained model. Its code is MIT at inspected revision `91f3fd21e131641f51e8d35736d1958350180e3a`, with a 6.1M-parameter NPU-oriented ONNX export path. Its published weights are excluded: the upstream README says they were distilled from Depth Anything V2 Large pseudo-depth and trained on 14.1M samples across 17 public datasets, including SA-1B, with no single commercial derived-weight redistribution grant. Only a fresh NairoClip-trained checkpoint on a fully cleared corpus and a cleared teacher may be evaluated. No upstream ZipDepth or Depth Anything V2 Large weights may enter staging. Mobile parity, FP16 graph compute and quality remain untested.

## Matting replacement research — Longpipe conditional candidate (2026-11-30)

Longpipe is the strongest candidate found in this pass for the required soft-alpha video matting path: its project declares MIT code/weights, publishes ONNX exports for native runtimes, and documents an optical-flow-guided temporal alpha stabilizer. It is **not approved for production yet**. The published training list includes P3M-10k, AISegment Matting Human Dataset, COCO, OpenImages, synthetic Z-Image data, consented webcam video, BiRefNet pseudo-labels and an EfficientNet-Lite initialization. AISegment's own README describes source images from Flickr, Baidu and Taobao, so its per-image commercial training/derived-weight chain needs independent evidence. Exact weight release files, notices and hashes plus device/FP16/quality validation are also pending.

The candidate is recorded in the source lock as conditional only. Do not download or package its checkpoint, and do not switch the C++ MattingEstimator API. If the training-data chain cannot be cleared, retain architecture-level research only and train NairoClip-owned weights from a cleared corpus.

RVM remains excluded because its official repository is GPL-3.0. AllTracker is not approved as a point-tracking replacement because the inspected project-level MIT declaration does not by itself establish a separate license for its distributed checkpoint or the complete training-data provenance. Do not ship either until its weight-specific rights are independently evidenced; under the current policy, the default is exclusion.


## Audio denoise replacement follow-up — DeepFilterNet3 conditional only (2026-11-30)

DeepFilterNet3 is recorded as a conditional speech-enhancement candidate, not a production selection. Its upstream README explicitly licenses code and model weights under MIT or Apache-2.0, both permitted by the NairoClip allowlist. However, the inspected upstream training guide describes an HDF5 pipeline without a complete pinned inventory of the data actually used for the released checkpoint. Checkpoint-specific scope should also be confirmed against the exact pinned release; an open upstream issue asks for clarification despite the README's broad code-and-weights statement.

Do not download, convert, package or add DeepFilterNet3 to the signed manifest yet. Required gates: exact checkpoint/sidecar hashes, full notices, complete speech/noise/RIR dataset manifest and commercial derived-weight rights, checkpoint-specific redistribution confirmation where needed, true FP16 ONNX validation, and Android/iOS quality/performance parity. It is a speech enhancement model, not a substitute for music-source separation. The existing deterministic spectral denoiser remains the working baseline. No model binary was added.


## Image/video denoise follow-up — clean-source direction (2026-11-30)

VRT is excluded from NairoClip's commercial candidate pool because its official repository declares CC-BY-NC for the project. Do not use its code, pretrained weights or checkpoints as teacher assets. SCUNet's Apache-2.0 architecture may be reviewed, but its exact pretrained checkpoint/data provenance has not been cleared. NAFNet's released checkpoint remains conditional pending explicit checkpoint-specific license and redistribution clarification.

The official SIDD dataset page declares the dataset and associated code repositories MIT. It may be evaluated as a clean training source for a NairoClip-owned image-denoising model after pinning the exact dataset release, source files, notices and any third-party asset dependencies. A public checkpoint is not automatically approved merely because its architecture is permissively licensed.

No image/video denoising weights were downloaded or added. Video denoising remains without an approved commercial checkpoint; use a clean retraining path only after the dataset manifest and derived-weight commercial rights are established.


## OCR and super-resolution source re-audit (2026-11-30)

**PP-OCRv6 Small:** The official Hugging Face cards for both PP-OCRv6_small_det and PP-OCRv6_small_rec explicitly declare Apache-2.0. The small family supports Chinese, English and Japanese among 50 languages and is designed for mobile/desktop. Upstream-reported small-tier benchmark values are 84.1 detection Hmean and 81.3 recognition accuracy. However, neither the inspected model cards nor the technical report provides a complete pinned training-data source/license inventory or a commercial derived-weight rights matrix. Therefore the weight-level license declaration is now evidenced, but the models remain CONDITIONAL/BLOCKED for production pending training-data rights evidence, immutable revision pins, exact hashes/notices, dictionary/sidecar audit, true-FP16 ONNX and Android/iOS parity. No binaries were downloaded.

**Real-ESRGAN:** The source code is BSD-3-Clause, but the official training guide names DF2K (DIV2K + Flickr2K) and OST. An open upstream issue explicitly asks whether pretrained checkpoints and their training data are cleared for commercial use, citing DIV2K's academic-research-only terms and OST's ImageNet provenance. Exclude the published pretrained weights and all converted derivatives from commercial distribution until the checkpoint and dataset rights are authoritatively resolved. Architecture-level research may continue only without importing uncleared weights or using them as teachers. No binaries were downloaded.


## Point tracking and 3D camera tracking follow-up (2026-11-30)

**TAPIR:** Official Google DeepMind source and checkpoint model card explicitly grant Apache-2.0 to software and released checkpoints. TAPIR is a direct fit for user-selected point trajectories and visibility/occlusion estimates. Its training uses Kubric; although Kubric source code is Apache-2.0, the exact point-tracking training asset manifest and third-party rendered-source rights are not yet pinned. Keep TAPIR CONDITIONAL/BLOCKED until those rights are documented, then require immutable checkpoint hashes, ONNX true-FP16 conversion and mobile parity. No weights downloaded.

**VGGSfM:** Official Hugging Face checkpoint is CC-BY-NC-4.0; exclude pretrained weights and converted derivatives from commercial use.

**MapAnything:** Distinguish the Apache-2.0 commercial checkpoint from the CC-BY-NC research variant. The Apache checkpoint is listed at 4.91 GB, which alone exceeds NairoClip's complete 1.8 GiB app-plus-model budget; do not download/package it. It is architecture/reference only. The paper documents the Apache variant's separate training-data composition and dataset-owner permissions.

**COLMAP:** BSD-licensed classical SfM/MVS pipeline is a possible non-neural camera-pose/bundle-adjustment reference, subject to dependency and notices audit. It is not a replacement AI checkpoint. No code/binary added.


### TAPIR checkpoint sizing and hash evidence (2026-11-30)

The official tapir_checkpoint_panning.pt file page reports 124 MB and publishes SHA-256 `628611c656b3bd65d4a70fbf5526b62afe82d1b085ce6044685287fb78509daa`. Upstream identifies it as offline TAPIR at 256×256 with DAVIS First AJ 58.5%. The displayed 124 MB is rounded hosting metadata, not a locally verified byte count. No download or independent hash verification has occurred. This is a materially more budget-plausible candidate than TAPNext++ 512, whose listed file size is 2.53 GB and exceeds the entire 1.8 GiB cap. TAPIR remains conditional pending exact Kubric training-asset rights, immutable revision, exact byte/hash verification, ONNX true-FP16 conversion and device tests.



## 2026-11-30 ASR candidate gate update — SenseVoiceSmall

SenseVoiceSmall is functionally relevant for Chinese/English recognition and has an official ONNX export path, but it is **excluded** from the production candidate pool. The upstream implementation repository's MIT license covers its source code; the upstream README explicitly says model weights are separately licensed and the official weight card points to FunASR Model Open Source License Agreement v1.1. That custom agreement is outside NairoClip's allowlist of Apache-2.0, MIT, BSD-2-Clause, BSD-3-Clause, ISC and Zlib. ModelScope currently displays an Apache-2.0 label, but the publisher's own model-license statements and separate-weight agreement take precedence over an inconsistent hosting metadata label. The agreement also includes attribution/model-name retention, conduct-based forfeiture and automatic revision language. Maintainer clarification says commercial use of official weights is permitted, but this does not convert the agreement into an allowlisted permissive SPDX license or conclusively settle fixed-revision ONNX/quantized redistribution scope.

The training-data provenance ledger for the released checkpoint is also not complete in the inspected primary sources. The displayed ModelScope size (940.02 MB) is rounded metadata, not an exact acquired artifact size. No checkpoint was downloaded or converted. Keep Chinese/English ASR as a required capability; seek an alternative whose exact weight license and training-data rights satisfy the existing gate, or train from cleared corpora. Do not relax the allowlist to admit SenseVoiceSmall.

See `docs/AI_MODEL_SOURCE_ARTIFACT_LOCK_2026-11-30.md`, section "Seventeenth source candidate".


### Chinese/English ASR replacement candidate (2026-11-30)
- SenseVoiceSmall is excluded under the current model-weight license gate: its code is MIT, but the official model card points to the custom FunASR Model Open Source License Agreement rather than an allowlisted SPDX license. The ModelScope Apache metadata conflicts with the publisher's explicit statement that weights are separately licensed. Do not bundle it.
- X-ASR-zh-en is a stronger compact candidate: its official model card declares Apache-2.0, ~0.16B Zipformer2, and supplies matched ONNX encoder/decoder/joiner/token groups for streaming/offline recognition. A third-party OpenASR pack lists FP16 at 315 MB, q8 at 176 MB and q4 at 112 MB, but these are rounded repackaging figures, not verified upstream ONNX artifact sizes.
- X-ASR remains conditional, not approved: the model card says approximately one million hours of open-source and collected speech data but does not disclose a complete pinned dataset/rightsholder inventory; the technical report is forthcoming; the card says research/evaluation/demo/deployment experiments. Obtain the training-data rights ledger and publisher clarification for production commercial use before download/admission.
- No ASR candidate binaries were downloaded. Keep the existing ASR catalog entry blocked. Do not change runtime interfaces or license allowlist.


### X-ASR-zh-en corpus-rights follow-up (2026-11-30)
- Upstream issue #11 now provides a direct maintainer answer: training includes WenetSpeech, LibriSpeech, GigaSpeech plus approximately 1 million hours of in-house data (at the time: ~470K English and ~539K Chinese). The issue asks for a source list and whether all data are open-source; the maintainer did not provide the in-house source inventory or rights ledger. This makes the data-rights gap concrete, not merely an absence in the model card.
- Keep X-ASR-zh-en CONDITIONAL / DO NOT SHIP. Require written evidence covering all in-house recordings, source/rightsholder permissions, consent/collection basis, commercial training rights, and commercial redistribution/use of derived weights and converted ONNX artifacts. If unavailable, exclude this checkpoint and train a NairoClip-owned Zipformer model on cleared data.
- GitHub and Hugging Face currently publish different benchmark values for the same named X-ASR release (e.g. 160 ms LibriSpeech clean WER 3.49 vs 3.91; offline 2.56 vs 2.69). Treat both as unverified upstream claims until evaluation revision, test split and protocol are pinned and reproducible.
- No binaries downloaded; no catalog/runtime changes. Evidence recorded in `docs/AI_MODEL_SOURCE_ARTIFACT_LOCK_2026-11-30.md`.


### Clean-room bilingual ASR training data feasibility (2026-11-30)
- Potential CC0 seed sources: Common Voice 27.0 Chinese (Taiwan, 2.96 GB), Chinese (Hong Kong, 3.43 GB), and English (88.43 GB), all publisher-listed CC0-1.0. Taiwan Mandarin and Hong Kong Cantonese are distinct varieties; do not claim these equal Mainland Mandarin coverage. Common Voice prohibits speaker re-identification and raw-dataset re-hosting/re-sharing. Pin exact release, source manifest and download terms before training.
- Correction: Common Voice Scripted Speech 27.0 Chinese (China) is available under CC0-1.0 and is 21.40 GB, with 1,074.96 recorded hours, but only 240.11 hours are validated and the published train split contains 29,814 clips; 602,622 clips remain unresolved and 92.3% of validated sentence sources are wiki. Treat it as a usable Mandarin seed corpus only after clip-level quality filtering, speaker-disjoint split reconstruction and no-rehosting/privacy checks. The separate Spontaneous Speech 5.0 package is only 121.91 KB. WenetSpeech is explicitly non-commercial and retains underlying audio copyright with original source owners; MAGICDATA 755h is non-commercial/academic-only; MAGICDATA-RAMC is CC-BY-NC-ND. Exclude these from commercial training absent separate rights.
- LibriSpeech (CC-BY-4.0, ~960h) is a potential attributed English supplement, but narrated audiobook domain is not enough to represent spontaneous editor/user speech.
- No clean-room recipe is approved yet. Dataset release pinning, per-file/source rights, training permissions, derived-weight distribution, corpus balance, and final NairoClip quality validation remain required. See source lock document for primary links.


### ASR placeholder catalog correction (2026-11-30)
- Replaced the blocked `whisper_small_multilingual_fp16` placeholder in the built-in catalog with `x_asr_zh_en_zipformer2`. This is a pending/blocked candidate label only, not an approved checkpoint. The catalog description records the unresolved ~1M-hour in-house corpus rights, unpublished technical report and inconsistent upstream benchmark tables.
- Updated the model-manager regression test to require the X-ASR entry and keep it invalid with sizeBytes=0 until a signed, fully verified manifest exists. No ASR runtime implementation, model download, artifact hash or inference capability was added.


- Mainland Mandarin Common Voice 27.0 source record: `cmu5lcunh00qimh078sdd5so8`; CC0-1.0; 21.40 GB; 852,410 clips / 1,074.96 recorded hours / 240.11 validated hours. Raw dataset re-hosting and speaker re-identification are prohibited. No data downloaded and no training started. See the source-artifact lock for the full split/quality analysis.


## 2026-11-30 consolidated selection gate — batch decision, not per-model release

The user requirement is to finish selecting the complete model set first, then run one coordinated end-to-end validation matrix. Per-model smoke tests may be used privately to diagnose export/runtime problems, but they do not constitute acceptance and must not be reported as a finished model selection. No model is production-approved until the complete set, rights evidence, final artifact hashes and aggregate footprint are locked.

### Current model-family decisions

| Capability | Current disposition | Selection rule / next accepted path |
|---|---|---|
| Image super-resolution | No production checkpoint approved | Exclude Real-ESRGAN/HAT published weights while training-data rights are unresolved. Select one compact architecture only after cleared-data retraining and comparative quality/size evaluation. |
| Video super-resolution | No production checkpoint approved | Exclude NanoVSR-644k until Vimeo-90K rights are cleared. Preserve temporal SR; retrain a compact temporal model on cleared video sources if rights cannot be proven. |
| Audio speech denoise | Conditional architecture candidate only | DeepFilterNet3 code/weight declaration is permissive, but its released checkpoint's complete dataset ledger is missing. Keep deterministic DSP fallback; do not admit the checkpoint until rights and true-FP16 runtime gates clear. |
| Video/image denoise | No production checkpoint approved | Exclude VRT (CC-BY-NC). SIDD is a potential clean image-denoise source subject to pinned files/third-party audit; select a compact NairoClip-owned checkpoint after clean retraining. Video denoise requires its own temporal data and quality gate. |
| OCR | PP-OCRv6 Small is conditional | Official detector/recognizer Apache-2.0 declarations are evidenced, but training-data/derived-weight rights, dictionary sidecars and true-FP16/mobile parity are not. Keep blocked until all are cleared. |
| Human video matting | Longpipe is conditional; no approved weights | Preserve true soft-alpha output and temporal stabilization. AISegment source image rights remain unresolved; if not cleared, train NairoClip-owned weights on an itemized, cleared matting corpus. Binary segmentation masks are not acceptable. |
| Depth map | ZipDepth architecture reference only | Exclude its published weights because the teacher/data chain includes unresolved/restricted sources. Retrain a compact NairoClip depth model with cleared labels/teacher; do not substitute a binary mask or camera pose for depth. |
| User-selected multi-point tracking | TAPIR is conditional | Semantically preferred for point trajectories and occlusion visibility, but Kubric training asset rights are not fully pinned. Require complete asset ledger or train a clean checkpoint; TAPNext++ 512 is excluded by size. |
| 3D camera tracking | No neural checkpoint approved | Exclude VGGSfM non-commercial weights and MapAnything 4.91 GB checkpoint (over the entire budget). Evaluate a compact clean model against a classical COLMAP/SfM fallback; keep this distinct from 2D point tracking. |
| Chinese/English ASR | X-ASR checkpoint blocked; clean-room Zipformer2 is the preferred build path | X-ASR's upstream in-house corpus rights are unresolved. Use pinned CC0 Common Voice Mandarin/English seed sources, add separately cleared conversational/noisy-domain recordings, and train NairoClip-owned compact Zipformer2. No forced-alignment model. |

### Bilingual ASR source set correction

- Common Voice Scripted Speech 27.0 English is publisher-listed CC0-1.0, 88.43 GB; Common Voice Spontaneous Speech 5.0 English is CC0-1.0, 519.05 MB. The surfaced catalogue does not provide English-specific validated-hour/speaker/split statistics; do not infer them from the all-language 27.0 totals.
- Mainland Mandarin Scripted Speech 27.0 is CC0-1.0, 21.40 GB, but only 240.11 hours of the 1,074.96 recorded hours are validated. Use as a filtered seed, not as a claim of 1,075 hours of clean speech.
- Corpus acquisition remains a separate authorized training task: pin release manifests, record per-file hashes and source/consent metadata, preserve speaker-disjoint train/dev/test partitions, comply with Common Voice no-rehosting/no-speaker-identification terms, and do not mix evaluation data into training. Add licensed conversational/noisy/mobile audio rather than overfitting to read speech.

### One-shot release validation matrix

After all selections and final artifacts are locked, run the complete matrix as a coordinated batch:
1. Legal/provenance: SPDX license allowlist, exact weight license, complete dataset and third-party asset inventory, commercial training and derived-weight redistribution grants, notices and model card provenance.
2. Artifact integrity: immutable source revisions, exact byte counts, SHA-256 for every model and sidecar, reproducible export/conversion recipe, ONNX checker, graph signatures and FP16 compute-graph audit.
3. Platform identity: Android/iOS consume byte-identical model files; compare all SHA-256 values and runtime/operator support on both platforms.
4. Task quality: fixed held-out datasets and agreed metrics for SR, denoise, OCR, soft-alpha matting, depth, multi-point tracking, 3D camera tracking and zh/en ASR; compare against current deterministic/reference baselines and reject regressions.
5. Runtime: correctness, latency, peak RSS, cold-start, sustained thermal behavior, long-video/chunk-boundary stability, cancellation/resume and concurrent task handling on representative low/mid/high Android devices and supported iOS devices.
6. Product integration: signed-manifest verification, download/resume/hash failure, model missing/unsupported handling, mandatory online entitlement check, Pro gating, export warning when a required model is unavailable, and no manual per-model download flow.
7. Capacity: measure actual installed app + APK-resident models + every downloaded model on clean install and fully provisioned install; enforce the single 1.8 GiB ceiling. Do not substitute estimates or sum rounded hosting display sizes.

**Current result:** selection is not complete and no batch model test has been run. The existing CI covers code/build/guard regressions only; it cannot establish model quality, data rights, final FP16 artifact identity or installed footprint. Keep all candidate entries fail-closed until this entire matrix can be executed against the locked artifact set.


## Mandatory commercial-use and clean-license policy (user-confirmed, 2026-11-30)

This is a hard product requirement, not a preference or a later legal-review item: **every model shipped by NairoClip must be usable commercially, without copyleft/reciprocal, non-commercial, research-only, source-available, field-of-use, custom model-use or other restrictive/unclear terms.** The same requirement applies to model weights, tokenizer/vocabulary/dictionary files, adapters, quantized/FP16 conversions, teacher checkpoints used to produce the shipped weights, and every runtime component needed to execute them.

### Accepted path

1. Prefer model/runtime code under Apache-2.0, MIT, BSD-2-Clause, BSD-3-Clause, ISC or Zlib, with the exact license text and notices pinned to the immutable revision.
2. Prefer model weights under the same explicit permissive license family. A repository license does not automatically license its checkpoints. If weight licensing is missing, custom, contradictory or ambiguous, reject the artifact.
3. Training datasets must be explicitly cleared for commercial model training and for the intended downstream use/distribution of derived model weights. Record dataset version, source files, source-owner rights, contributor terms/consent basis, third-party asset terms and immutable content hashes. CC0 is preferred for training data; an attribution-bearing source is only eligible if its terms are fully compatible and all attribution obligations can be fulfilled. NC/ND, research-only, non-commercial and unclear source data are excluded.
4. A model trained by NairoClip on cleared data is eligible only after the complete data ledger, training code/dependencies, initialization/teacher lineage, and final weight ownership/redistribution position are documented. Clean-room training must not silently inherit uncleared teacher weights, pseudo-labels, synthetic assets or pretrained feature encoders.
5. License and rights evidence must cover export/conversion and redistribution of the exact Android/iOS artifact bytes, not only upstream research use. Preserve all notices and attribution required by the accepted license.

### Automatic rejection list

Reject without exception: GPL, AGPL, LGPL, SSPL, CC-BY-NC, CC-BY-NC-ND, any `-NC`/`-ND` or research-only/custom non-commercial license; source-available or field-of-use restrictions; model-specific agreements that impose use restrictions, usage reporting, attribution/model-name lock-in beyond accepted permissive terms, termination/forfeiture clauses or unilateral revision; missing/contradictory checkpoint license; unclear training-data rights; unclear third-party assets; and any license whose commercial redistribution implications cannot be established. Do not relax this rule to keep a particular architecture or benchmark score.

The current code-level SPDX allowlist remains Apache-2.0, MIT, BSD-2-Clause, BSD-3-Clause, ISC and Zlib. This is a necessary filter, not proof of complete legal clearance. CC0-1.0 is accepted as a dataset source license where the exact dataset terms and source integrity are verified; it is not being added as a model-code/weight license. No model is accepted merely because its SPDX string passes.

### Consequence for current candidates

All third-party checkpoints currently marked conditional remain **not selected / not shippable** until every requirement above is satisfied. If a checkpoint fails, select another permissively licensed artifact or train a NairoClip-owned model from cleared data. The final selected model set must contain zero unresolved license/data-rights exceptions. If any required capability cannot be supplied under these terms and within the size/performance limits, report it as a blocker rather than shipping a legally uncertain model.

The batch acceptance matrix must include a legal gate that checks every model, sidecar, teacher, tokenizer, dataset, runtime dependency and converted artifact as one set before the single coordinated technical validation run. No model-level success may override a failed legal gate.


### Training-data license machine gate (2026-11-30)

The artifact verifier and schema-v2 manifest now require every training dataset license identifier to match this explicit allowlist: CC0-1.0, CC-BY-2.0, CC-BY-3.0, CC-BY-4.0, Apache-2.0, MIT, BSD-2-Clause, BSD-3-Clause, ISC or Zlib. CC0 remains preferred. CC-BY requires its attribution and source-specific conditions to be satisfied. CC-BY-SA, all NC/ND variants, research-only identifiers, custom terms and unrecognized licenses are rejected by default. A listed identifier is still not sufficient by itself: exact source terms, commercial training permission, derived-weight distribution permission, per-file provenance and third-party asset clearance must all be evidenced. This is a conservative machine admission list, not legal approval of a dataset.


## 2026-12-01 source-audit follow-up

The source-level follow-up is recorded in `docs/AI_MODEL_SOURCE_ARTIFACT_LOCK_2026-11-30.md` under “2026-12-01 follow-up”. Longpipe is now the priority conditional soft-alpha portrait-video-matting lead because its publisher identifies MIT code/weights, an explicit training-source ledger, official ONNX exports, alpha outputs and small model tiers. NAFNet-SIDD is a conditional still-image-denoise lead only. Track-On is not admitted: current DINOv3 releases require separately gated backbone weights, while the DINOv2 route still lacks a fully cleared Kubric MOVi-F asset ledger. COLMAP remains a separate conditional classical SfM/camera-pose pipeline reference, not a neural model.

No candidate in this follow-up is production-locked. No model binaries or datasets were downloaded, no training started, and no batch validation or exact aggregate installed-footprint measurement has been performed. All catalog entries remain fail-closed pending complete legal provenance, exact artifact bytes/hashes, reproducible true-FP16 conversion, and Android/iOS parity and performance testing.
