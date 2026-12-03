> **2026-12-02 strategy update:** The from-scratch model policy and historical screening tables below are superseded. The controlling policy is `docs/AI_PRETRAINED_MODEL_ADOPTION_2026-12-02.md`; the machine-readable selected set is `config/ai-models/selected-pretrained-models.json`. Existing third-party pretrained checkpoints may be admitted only after exact weight-license, training-data, redistribution, sidecar, dependency, hash and mobile-runtime gates pass. CC-BY-4.0 model weights are accepted only with exact attribution text in the signed manifest. No model is production-enabled by this note.

# Signed AI model manifest

> **2026-11-30 clean-license decision:** This file's earlier screening tables are historical discovery notes, not production approvals. The current authoritative disposition is `docs/AI_MODEL_LICENSE_CLEAN_REPLACEMENT_PLAN_2026-11-30.md`. In particular, EdgeTAM and NanoVSR-644k pretrained checkpoints are blocked pending training-data/derived-weight rights; RVM GPL-3.0 is excluded; the currently listed rights-held checkpoints remain `sizeBytes=0` and unavailable for download/install/inference. No model is production-ready merely because its repository code license is Apache/MIT/BSD.


The production manifest belongs here, outside the ignored `/models/` weights directory:

- `manifest.json`: versioned artifact metadata.
- `manifest.json.sig`: detached RSA/SHA-256 signature.
- `manifest.schema.json`: schema for required metadata.
- Trusted public key: `keys/model-manifest-public.pem` (must be provisioned and reviewed separately).
- Downloaded weights: `/models/<model_id>/<path>` (ignored by Git; never commit model binaries).

The signed downloader has two explicit delivery modes. `NC_MODEL_DELIVERY=download` stages post-install models under `/models/<model_id>/`; `NC_MODEL_DELIVERY=apk` stages APK-resident models under `android/app/src/main/assets/models/<model_id>/`. Both staging modes use the signed manifest and verify exact bytes and SHA-256. The distributable APK itself must remain ≤500,000,000 bytes (500 MB decimal). The combined installed application plus every APK-resident and downloaded model must remain ≤1.8 GB. CI enforces both limits: the APK byte ceiling and a conservative upper bound of compressed APK bytes + all uncompressed APK entries + separately downloaded model files. This intentionally over-counts APK content that Android does not separately extract. It is not a substitute for final real-device installed-storage measurement, which must also remain ≤1.8 GB.

**Do not create a production manifest from the estimated sizes in planning documents.** Every artifact must first have a fixed upstream revision, commercial-use license review, exact byte size and SHA-256, plus format-specific validation. ONNX artifacts require verified FP16 graph computation and input/output tensor signatures. GGUF artifacts require an exact Q8_0 quantization, role-tagged complete multi-file set, original source-model revision, immutable llama.cpp source revision and matching runtime integration. The same model artifact bytes and hashes must be used on Android and iOS.

## Exact artifact footprint audit

After the final FP16 ONNX artifacts and all sidecar files (ONNX external-data shards, tokenizers, OCR dictionaries, configs and other runtime payloads) are staged under `models/<model_id>/`, run:

```bash
python3 tools/audit_model_artifacts.py --root models --json reports/model-artifact-sizes.json
python3 tools/test_audit_model_artifacts.py
```

The auditor measures actual file bytes and SHA-256 values. It counts every physical file once, including sidecars; two separate physical copies count twice even if their hashes match. Shared features must reference one physical artifact path to avoid duplicate storage. Any `.part` download, empty file, symlink or model-artifact total above 1.8 GB makes the report incomplete and exits non-zero. The limit is configurable with `--max-bytes`, but production acceptance must retain the unified 1.8 GB decimal installed-app-plus-model ceiling.

This is a disk-footprint measurement tool, not a model exporter: it cannot turn source checkpoints into FP16 ONNX artifacts.

No production manifest is committed yet. The Core catalog now contains the seven selected model IDs across six model families as zero-size, blocked entries: NERVE, GaterV3, BSRNN, PP-OCRv6 Small, DAViD Base Soft Foreground, DAViD Base Relative Depth and Qwen3-ASR. They are metadata bindings only; `sizeBytes=0` keeps download/install/inference fail-closed until each exact artifact and rights chain is admitted. Their current artifact/legal blockers are recorded in `selected-pretrained-models.json` and detailed in `docs/AI_PRETRAINED_MODEL_ADOPTION_2026-12-02.md`. KLT multi-point tracking and ORB-SfM-PnP camera tracking are selected classical algorithms, not model downloads, and remain unimplemented pending OpenCV integration. Frame interpolation, music stem separation, object detection, AI color grading and standalone optical-flow model entries remain excluded; their legacy enum values remain for compatibility.

## Manifest-to-disk completeness verification

The footprint auditor measures what is physically present. Before accepting a release artifact set, also verify that the disk contents exactly match every entry in the signed manifest:

```bash
python3 tools/verify_model_artifact_set.py --manifest config/ai-models/manifest.json --root models --delivery download --json reports/model-artifact-verification.json
python3 tools/test_verify_model_artifact_set.py
```

This second check rejects missing manifest files, unlisted payloads (including forgotten ONNX external-data shards), duplicate manifest paths, unsafe/non-canonical relative paths, symlink roots, and size/hash mismatches. The APK-resident model files are also subject to the standalone 500 MB APK ceiling. All model artifacts together with the application must additionally satisfy the 1.8 GB decimal combined installed-footprint limit. The verifier also requires a non-empty manifest_version. It does not replace detached-signature verification: production downloads must still pass `tools/fetch_models.sh` signature validation. A release is not accepted unless the conservative combined APK/model gate passes and a real-device installed-storage measurement confirms the same 1.8 GB ceiling.


## Delivery commands

Stage post-install downloads (the default):

```bash
NC_MODEL_DELIVERY=download tools/fetch_models.sh
```

Stage APK-resident models into Android assets before assembling the APK:

```bash
NC_MODEL_DELIVERY=apk tools/fetch_models.sh
```

Both commands require a production signed manifest, signature, and trusted public key. The APK staging mode is a build-time operation; it is not part of the post-install model downloader.


## Initial upstream license review (not final release approval)

This is a source-level screening record. A permissive repository license is not, by itself, proof that every linked checkpoint, training dataset, or third-party component is cleared for redistribution. Production manifest entries remain blocked until the exact checkpoint and immutable source revision are recorded and the weight/data rights are reviewed.

| Selected model | Public upstream evidence | Current decision |
|---|---|---|
| EdgeTAM | Official README explicitly says both model checkpoints and code are Apache-2.0: https://github.com/facebookresearch/EdgeTAM | **License evidence strongest in this group.** Pin the exact checkpoint/revision and complete ONNX/mobile validation before release. |
| NanoVSR-644k | Official repository is MIT-licensed and publishes the 644k checkpoint in its v1.0 releases: https://github.com/filippawlicki/nanovsr | **Provisional.** Record the exact release asset hash and confirm checkpoint coverage and training-data provenance before production. |
| DDColor Tiny | Official repository contains an Apache-2.0 LICENSE, publishes the Tiny checkpoint, and documents ONNX export: https://github.com/piddnad/DDColor | **Provisional.** Confirm the Tiny checkpoint is covered by the repository grant and review its training-data provenance. |
| NAFNet GoPro width32 | Official repository code LICENSE is MIT and README lists the GoPro width32 checkpoint hosted externally. A public upstream issue opened 2026-10-22 explicitly asks the authors to clarify whether the exact pretrained checkpoint is MIT-covered and whether commercial redistribution / ONNX conversion is allowed; no author answer is recorded in that issue: https://github.com/megvii-research/NAFNet/issues/194. The GoPro training dataset has separate terms and must be reviewed independently. | **Blocked.** Do not ship, mirror, convert for redistribution, or include the GoPro checkpoint in the production manifest until the rights holder confirms checkpoint redistribution and converted-model terms in writing. Repository source MIT is insufficient. |
| NeuFlow v2 | Official Apache-2.0 architecture repository publishes `neuflow_mixed.pth`, but the official mixed checkpoint's training sources include research/non-commercial datasets (FlyingChairs, FlyingThings3D, KITTI, Sintel): https://github.com/neufieldrobotics/NeuFlow_v2. Commercial retraining candidates: TartanAir V2 (optical-flow modality, CC BY 4.0: https://tartanair.org/) and Spring (ground-truth optical flow, CC BY 4.0: https://darus.uni-stuttgart.de/dataset.xhtml?persistentId=doi%3A10.18419%2FDARUS-3376). | **Official checkpoint blocked; retraining path only.** Do not download, mirror or convert `neuflow_mixed.pth`. A NairoClip-owned checkpoint may be evaluated only after pinning dataset versions/assets, verifying third-party rights, retaining attribution, training from scratch, and passing model-quality/Android/iOS/runtime tests. |
| DeepLPF | Original `parisots/DeepLPF` source files identify BSD-0-Clause; author-maintained `sjmoran/deeplpf-image-enhancement` identifies MIT and includes Adobe-DPE checkpoints: https://github.com/parisots/DeepLPF ; https://github.com/sjmoran/deeplpf-image-enhancement | **Blocked for production distribution.** Reconcile code-source provenance, checkpoint redistribution terms and Adobe FiveK data/derivative-weight commercial rights; source license alone is insufficient. |
| BOPBTL + DDColor Tiny restoration chain | Official Microsoft repository states that both code and pretrained model are MIT-licensed. Its v1.0 release contains face_checkpoints.zip (684,354,563 bytes) and global_checkpoints.zip (2,036,400,762 bytes): https://github.com/microsoft/Bringing-Old-Photos-Back-to-Life/releases/tag/v1.0 | **Full BOPBTL release rejected on capacity.** The two official v1.0 archives total 2,720,755,325 bytes before extraction; global_checkpoints.zip alone is 2,036,400,762 bytes. A separately mirrored scratch-detector checkpoint is 451,663,663 bytes (SHA-256 b2d7ab04e9b3885c6b1991bb7a0b823129dd6e3ac078a9fd059ebd2a7ba59a95). The upstream repository was archived on 2026-10-03. The official archives total 2,720,755,325 bytes before extraction, exceeding the 1.8 GB product ceiling even before application/runtime storage; do not include the full pipeline. Only a separately exported and measured minimal subset could be reconsidered. |

EdgeTAM and BOPBTL have explicit upstream statements covering pretrained checkpoints as well as code, but the full BOPBTL release is excluded by the capacity ceiling. None of these entries is yet a production artifact: exact checkpoint bytes, SHA-256, fixed revisions, converted FP16 ONNX files, tensor signatures, mobile runtime tests, and the signed manifest are still required.


### Capacity-driven fallback under evaluation

LaMa is **not approved for NairoClip commercial distribution at this stage**. Although the code and published weights are described as Apache-2.0, its training provenance points to Places365/Places2 material whose dataset terms have been reported as non-commercial research/education only. The training-data rights conflict is unresolved, so neither the 106,291,403-byte FP16-weight-only ONNX export nor the newer full-compute FP16 export may enter the production manifest without written rights clearance or a clean commercial-data retrain. Sources: https://huggingface.co/HiggityPiggity/lama-onnx-fp16 ; https://huggingface.co/g-ronimo/lama ; https://huggingface.co/imagingforgood/lama-512-onnx. The newer `g-ronimo/lama_512_fp16.onnx` is reported at approximately 107 MB and full FP16 compute for fixed 512×512 input, but its exact byte count/SHA-256 and immutable file revision have not yet been established. LaMa also performs masked inpainting only; it does not detect scratches. Keep it as a technical benchmark candidate, not a production model selection.


### Mobile inpainting alternative under license review: MI-GAN

The official Picsart AI Research MI-GAN implementation is designed for mobile image inpainting and publishes a separate MIT LICENSE-WEIGHTS file. Its ICCV 2023 paper reports training on Places2 and FFHQ; therefore the permissive code/weight notice does not by itself clear the source datasets for commercial redistribution. Keep the upstream checkpoint blocked until dataset rights are confirmed or a clean retrain is completed using commercially cleared training images. Official sources: https://github.com/Picsart-AI-Research/MI-GAN ; https://github.com/Picsart-AI-Research/MI-GAN/blob/main/LICENSE-WEIGHTS ; https://openaccess.thecvf.com/content/ICCV2023/html/Sargsyan_MI-GAN_A_Simple_Baseline_for_Image_Inpainting_on_Mobile_Devices_ICCV_2023_paper.html .

A third-party ONNX pipeline mirror reports 28,079,181 bytes and SHA-256 `6f1f3530a1a2324b19752018ce756088b07973cda8d7d890034ace5c8a48c40b`, with MIT terms claimed: https://huggingface.co/ravetools/watermark-remover. This is **not** the official artifact and must not be copied into the production manifest without verifying the exact original export revision, weight provenance, input/output contract, full precision behavior, and Android/iOS ONNX Runtime compatibility. It is a compact technical candidate, not a cleared production selection.


### LaMa export comparison and precision clarification

The earlier 106,291,403-byte candidate stores convolution weights in FP16 but casts them back to FP32 for inference. It is **weight-only FP16 storage**, not FP16 compute, and must not be described as an end-to-end FP16 runtime model.

A second public export, ipsilondev/lama-onnx, reports 106,183,330 bytes, SHA-256 f45fe5e9b535a1bead6995c19f49aee458ad1167a024b911fbc7983ba6eb4b32, with the same weight-only FP16 / FP32 compute distinction. Its model card reports a minimum 59.96 dB PSNR inside the mask against the FP32 source over ten synthetic 512×512 masked examples. It also reports 5.6 seconds CPU inference and about 33 seconds session creation on its desktop test machine; no Android or iOS device latency is provided. See https://huggingface.co/ipsilondev/lama-onnx.

The export notes explain why naïve full-graph FP16 conversion breaks this LaMa graph: FFT/Fourier-related operations and large BatchNorm running variances need FP32-safe handling. A separate g-ronimo/lama export claims a 512×512 full-FP16-compute graph with FFTs rewritten as matrix multiplications, but its published file is about 107 MB and its device/runtime performance still needs independent verification: https://huggingface.co/g-ronimo/lama.

**Decision remains: candidate only, not locked.** Prefer the full-FP16-compute export only if independent ONNX Runtime Android/iOS tests prove numerical parity and acceptable latency. Otherwise retain weight-only FP16 storage as a documented compromise, with FP32 compute explicitly declared in the manifest/runtime contract. Neither export performs automatic scratch detection; a mask-generation subsystem remains necessary.


## Additional selected-model license screening

This table separates source-code licensing from checkpoint and training-data clearance. A production manifest remains blocked until the exact weight artifact, immutable revision, SHA-256, and relevant third-party/data notices are recorded.

| Selected model | Public evidence | Release gate |
|---|---|---|
| Whisper Small multilingual | OpenAI states both Whisper code and model weights are MIT: https://github.com/openai/whisper | **Provisional pass.** Pin the exact multilingual checkpoint and confirm its conversion/export provenance. |
| PP-OCRv6 Small detection + recognition | Official PaddlePaddle model cards for PP-OCRv6_small_det and PP-OCRv6_small_rec declare Apache-2.0; the ONNX recognition variant also declares Apache-2.0: https://huggingface.co/PaddlePaddle/PP-OCRv6_small_det ; https://huggingface.co/PaddlePaddle/PP-OCRv6_small_rec ; https://huggingface.co/PaddlePaddle/PP-OCRv6_small_rec_onnx | **Provisional pass.** Use both detection and recognition weights, include the required dictionary/config sidecars, and pin each card revision. The small-rec source checkpoint is listed at about 21.5 MB before FP16 conversion. |
| RF-DETR Nano | Roboflow's official documentation explicitly includes RF-DETR Nano detection in Apache-2.0 commercial use; other optional families (Atto/Femto/Pico/XL/2XL and NAS) use a separate PML: https://rfdetr.roboflow.com/latest/learn/pretrained/ | **Provisional pass for Nano only.** Do not substitute a PML variant. Pin the exact Nano checkpoint and inspect DINOv2/backbone notices and export dependencies. |
| Depth Anything 3 Small | Official DA3 model zoo marks DA3-SMALL Apache-2.0 (80M parameter series entry); its Hugging Face model card also declares Apache-2.0: https://github.com/ByteDance-Seed/depth-anything-3 ; https://huggingface.co/depth-anything/DA3-SMALL | **Provisional pass.** Do not replace it with DA3-LARGE/GIANT or Nested variants, which are marked CC-BY-NC 4.0. Confirm exact small checkpoint size; published metadata is inconsistent (0.08B in model zoo vs 34.3M in the model page metadata). |
| Practical-RIFE 4.26 | Official Practical-RIFE README says trained model downloads are under the same MIT license as the project: https://github.com/hzwer/Practical-RIFE | **Provisional pass.** Pin the exact 4.26 release bytes and verify the export graph and runtime parity. |
| Real-ESRGAN x4plus | Official code repository is BSD-3-Clause and publishes RealESRGAN_x4plus.pth in its release instructions: https://github.com/xinntao/Real-ESRGAN | **Provisional / weight notice review.** Repository code license is clear; preserve the release asset and license evidence for the exact checkpoint, plus audit training-data provenance. |
| HAT-S x4 | Official XPixelGroup HAT repository publishes HAT-S pretrained checkpoints; public license records identify Apache-2.0, but checkpoint hosting is via Google Drive: https://github.com/XPixelGroup/HAT | **Provisional / weight provenance review.** Pin a verified byte-identical copy, record SHA-256 and ensure the checkpoint is covered by the upstream grant. |
| GTCRN | Official Xiaobin-Rong/gtcrn repository is MIT-licensed and publishes pretrained checkpoints in its repository: https://github.com/Xiaobin-Rong/gtcrn | **Provisional pass.** Pin the exact checkpoint revision and file hash; retain MIT notice and validate streaming ONNX export. |
| Mini-BS-RoFormer V2.5 46.2M | HiDolen publishes the exact V2.5-46.2M checkpoint with an MIT model-card license; the listed safetensors weight is about 92.4 MB: https://huggingface.co/HiDolen/Mini-BS-RoFormer-V2.5-46.2M | **Provisional pass.** Pin the exact model-card revision, verify the weight bytes and conversion, and review MUSDB18-HQ dataset terms separately. Avoid similarly named V2 weights marked CC-BY-NC 4.0. |
| TAPNext++ 512 | Google DeepMind TAPNext++ repository states its checkpoint is Apache-2.0; the Google TAP model card lists the 512×512 checkpoint and says all checkpoints are Apache-2.0: https://github.com/google-deepmind/tapnet/blob/main/tapnet/tapnextpp/README.md ; https://huggingface.co/google/tapnet | **Provisional pass.** Pin the exact 512 checkpoint revision and hash; verify PointOdyssey/Kubric dataset and attribution notices, then validate mobile conversion and 512 tracking accuracy. |

Important distinction: a source repository's permissive license is not enough to clear a separately hosted checkpoint. These are screening decisions, not legal opinions or production approval. The final signed manifest must reference the exact license evidence for the exact bytes being distributed.


## Precision metadata semantics

In the production manifest, `precision: fp16` means the exported ONNX graph executes its model computation in FP16. It does **not** mean only that the initializer weights are stored as FP16. `storage_precision` separately records the precision of stored initializer weights (`fp16` or `fp32`). A weight-only FP16 artifact that casts weights back to FP32 at inference must not be labelled `precision: fp16`; it is not eligible for the current FP16-compute production gate. The exporter and ONNX graph audit must inspect node/tensor types, not infer compute precision from filename or file size.


### NAFNet GoPro checkpoint rights hold

The source repository's MIT LICENSE does not settle the pretrained checkpoint question. The upstream clarification issue #194 is still open and specifically requests permission/terms for commercial use, redistribution, and ONNX-converted weights. Until a rights-holder response is obtained, NAFNet GoPro width32 is a hard release blocker, regardless of the small estimated FP16 footprint. Do not use third-party mirrors as a substitute for upstream authorization. Consider replacing this Pro deblur model with an independently trained model on commercially cleared data if written permission is not obtained.


## Manifest schema v2: mandatory commercial-rights gate

Every artifact in a signed production manifest must explicitly set `commercial_use_approved=true` and `weight_redistribution_approved=true`. It must also carry `training_data_rights.status=approved`, explicit commercial-training and derived-weight-distribution approvals, `third_party_assets_reviewed=true`, pinned dataset names/versions and exact content-manifest SHA-256, HTTPS source/license evidence, required attribution/copyright text, and dataset-level commercial-use and derived-weight permissions. Missing, pending, non-commercial, or unproven rights block both manifest verification and downloads before any bytes are fetched. A permissive code license alone is not sufficient.
