# NairoClip AI clean-license model replacement plan — 2026-11-30

Status: replacement policy and source disposition. This document does not claim that replacement binaries have been downloaded, trained, converted, or accepted.

## 1. Non-negotiable product requirements

Preserve the existing approved feature scope:
- Image and video super-resolution.
- Audio and video denoising.
- OCR.
- Video human/subject cutout with a true alpha matte; generic object masks are not an equivalent replacement.
- Depth map.
- AE-style user-selected multi-point tracking for people and objects.
- 3D camera tracking.
- Chinese and English ASR / automatic subtitles only. No forced-alignment model and no translation model are added by this decision.
- Android and iOS must use identical model artifact bytes and SHA-256. Desktop may use a separately packaged model.
- Runtime model precision remains real FP16 graph computation. FP16 initializer storage alone does not qualify.
- Installed application + APK-resident models + downloaded models must total no more than 1.8 GiB. There is no separate APK or downloaded-model partition ceiling.
- Existing online account/entitlement gate remains mandatory. This model-license change does not weaken network or Pro checks.

## 2. License admission policy

Allowed license families for new closed-source commercial distribution:
- Apache-2.0
- MIT
- BSD-2-Clause / BSD-3-Clause
- ISC
- Zlib

The exact upstream license text, copyright notices, attribution and any patent/NOTICE obligations must be preserved.

Rejected for this project unless the user explicitly approves a separate legal review:
- GPL-2.0 / GPL-3.0, AGPL-3.0, LGPL and other copyleft licenses.
- SSPL, Commons Clause, Server Side Public License, source-available or field-of-use restrictions.
- CC-BY-NC, CC-BY-NC-SA, Research-Only, Academic-Only, non-commercial or evaluation-only terms.
- Custom model/platform licenses that require a paid enterprise add-on, restrict self-hosting, impose revenue/user caps, or prevent redistribution of weights.
- Any dependency, checkpoint, tokenizer, dictionary, dataset asset or conversion component whose terms cannot be established.

A permissive code license does not automatically license pretrained weights, training data, derived weights, tokenizer assets, labels, or third-party media. Each is a separate gate. Dataset provenance must identify the exact dataset version and subsets used, the applicable license, attribution requirements, and permission for commercial model training and redistribution of derived weights.

## 3. Current model disposition

| Capability | Previously listed source | Decision now | Replacement route |
|---|---|---|---|
| Image super-resolution | Real-ESRGAN x4plus / HAT-S | Do not ship the existing checkpoints until exact training-data and derived-weight rights are proven. BSD/Apache code alone is insufficient. | Keep the capability and architecture only as a research candidate; retrain or select a checkpoint with explicit commercial weight redistribution rights and fully inventoried training data. |
| Video super-resolution | NanoVSR-644k | Existing checkpoint remains blocked until Vimeo-90K subset rights are evidenced. MIT code/checkpoint notice does not settle source-video rights. | Retain the 4x temporal video-SR requirement; retrain on commercially cleared video clips or replace with an explicitly cleared checkpoint. |
| Frame interpolation | Practical-RIFE 4.26 | MIT project/model statement is not a substitute for training-data and third-party asset clearance. Not production-approved. | Keep frame interpolation; require cleared training provenance or an independently licensed replacement checkpoint. |
| Chinese/English ASR | Whisper Small multilingual | MIT code/weight declaration has no identified copyleft restriction. Training corpus provenance remains a separate unresolved commercial-rights gate; do not call it fully cleared yet. | Keep Whisper Small as a conditional candidate while auditing provenance. In parallel evaluate Apache-2.0/BSD-licensed ASR checkpoints with explicit commercial weight rights; no language expansion beyond Chinese/English. |
| Audio denoise | GTCRN | Exclude the current pretrained checkpoint until DNS3 and VCTK-DEMAND training/derived-weight rights are evidenced. MIT code may be retained only if dependency review passes. | Retrain the same lightweight streaming enhancement task on owned or explicitly commercially licensed speech/noise pairs. |
| Vocal separation | Mini-BS-RoFormer V2.5 | Exclude current checkpoint: MUSDB18-HQ terms do not establish commercial redistribution rights. | Preserve source separation; train a compact model on owned/licensed multitrack stems with documented rights for all four stems. |
| OCR | PP-OCRv6 Small | No prohibited license identified in the reviewed model-card declarations (Apache-2.0), but keep conditional until dictionary, notices and training-data provenance are checked. | Prefer this model if its full artifact/data chain clears; otherwise use an Apache/MIT/BSD OCR pipeline with commercially cleared weights. |
| Video human matting | EdgeTAM / RVM / PP-MattingV2 | Exclude EdgeTAM checkpoint due to SA-1B/MOSE restrictions; exclude RVM GPL-3.0; PP-MattingV2 remains unapproved until exact weight rights are documented. Edge/object masks are not alpha mattes. | Select or train a true alpha-matting model using commercially cleared portrait/video data; preserve hair, motion-edge and temporal-stability quality requirements. |
| User-selected point tracking | TAPNext++ 512 | Exclude current checkpoint pending PointOdyssey/Kubric-1024 dataset and derivative-weight clearance. | Retrain a point-tracking model on owned/licensed synthetic and real sequences, or use a separately cleared Apache/MIT/BSD checkpoint. Must preserve multi-point coordinates, visibility and occlusion handling. |
| Depth map | Depth Anything 3 Small | Exclude current checkpoint pending complete training-data rights inventory. Do not use CC-BY-NC variants. | Replace with a small mobile depth model whose exact checkpoint and training corpus permit commercial use and weight redistribution, or train on fully cleared data. |
| Object detection support | RF-DETR Nano | Nano detection package/checkpoint is provisionally acceptable under Apache-2.0; do not use Atto/Femto/Pico/XL/2XL or PML-restricted variants. COCO data attribution and exact artifact chain still require review. | Keep only Apache-2.0 Nano/Small/Medium/Large detection or segmentation variants if per-checkpoint terms and data notices pass. |
| Smart color grading | DeepLPF | Exclude public checkpoint until Adobe FiveK and derived-weight rights are confirmed. | Train the same editable local-filter parameter prediction task on NairoClip-owned or commercially licensed images/edits. |
| Optical-flow motion compensation | NeuFlow v2 | Exclude official checkpoint due to research/non-commercial training sources. Apache code does not clear checkpoint provenance. | Retrain architecture on fully cleared commercial-use optical-flow datasets; retain the same Pro feature and motion-compensation contract. |
| 3D camera tracking | COLMAP / classical SfM pipeline | No model checkpoint is required. COLMAP BSD-3-Clause is a candidate, subject to a full third-party dependency and platform build audit. | Implement a native SfM pipeline with cleared dependencies; do not invent a model artifact for it. |

## 4. Hard exclusions

The following must not be fetched into production staging, packaged in APK/iOS/desktop bundles, installed, or exposed as runtime-ready:
- RVM code or weights under GPL-3.0.
- EdgeTAM weights whose training provenance includes research-only SA-1B or CC-BY-NC-SA MOSE material without separate commercial clearance.
- Mini-BS-RoFormer V2.5 weights trained on MUSDB18-HQ without written rights covering commercial use and redistribution of derived weights.
- TAPNext++ weights until PointOdyssey and Kubric-1024 rights are cleared.
- Depth Anything 3 non-commercial variants; DA3-Small also remains blocked until its full training-data provenance is established.
- Official NeuFlow v2 checkpoint trained with research/non-commercial dataset sources.
- Any model variant under Roboflow PML 1.0 where commercial self-hosting requires an enterprise add-on.
- Any replacement discovered under GPL/AGPL/SSPL, NC, research-only or custom restrictive terms.

## 5. Execution order

1. Mark the above checkpoints as blocked/excluded in the model-selection and source-artifact records. Keep Core model IDs fail-closed (sizeBytes=0, no download/install/inference) until an approved replacement is pinned; do not silently map an old ID to a different tensor contract.
2. For each replacement, inspect the exact repository revision, LICENSE, model card, checkpoint-specific terms, all bundled dependencies, training datasets and third-party assets.
3. Require an explicit rights record before downloading weights into production staging. If dataset provenance is unavailable, train from scratch/fine-tune only on a fully documented commercially cleared corpus.
4. Build a reproducible export to ONNX; record source and output SHA-256, exact bytes, opset, input/output signature, toolchain and all retained notices.
5. Prove FP16 graph computation and numerical/visual parity; test the same bytes on Android and iOS. Desktop may have a separate artifact but must pass the same rights gates.
6. Recalculate the actual installed-app + all-model total from real files. Do not use parameter-count arithmetic, rounded model-card sizes or third-party estimates as actual capacity evidence.
7. Only then admit an artifact into the signed production manifest and enable its download/install/runtime status.

## 6. Evidence notes

- Google AI Edge Model Garden lists Whisper Small as MIT and several alternative speech/OCR/SR families under Apache-2.0 or BSD licenses. This is a discovery index, not proof of checkpoint-specific training-data or redistribution rights: https://developers.google.com/edge/tensor-sdk/model-garden
- RF-DETR explicitly splits permissive Apache variants from PML 1.0 variants; only Apache variants are eligible for further review: https://github.com/roboflow/RF-DETR
- Model inventories that classify model licenses are useful for discovery only. Primary upstream LICENSE files, exact model cards, dataset terms and checkpoint notices remain authoritative.

## 7. Current delivery truth

This plan is not a claim that replacements are already complete. At the time of writing, no replacement model binaries have been fetched, retrained, FP16-converted, or accepted into a production manifest by this document. The production gate remains fail-closed. The task is to replace restricted or uncleared checkpoints without reducing the specified product capabilities, not to weaken the licensing rules to meet a schedule.


## 2026-11-30 clean training-data routes identified

These are **dataset/asset routes for NairoClip-owned retraining**, not ready-made model checkpoints. They do not clear any previously trained public weights, and they do not authorize downloading a blocked checkpoint.

### Depth, optical flow, camera geometry and synthetic video

- **TartanAir V2** is a viable first dataset candidate for depth and optical-flow training: its official documentation lists RGB, depth, optical flow, camera pose, LiDAR, segmentation and IMU modalities, and states the dataset is CC BY 4.0 while its toolkit is MIT. Pin the exact release, download manifest, subsets and per-file checksums before use. Preserve CC BY attribution. Official evidence: https://tartanair.org/
- **Spring** is a second optical-flow/scene-flow/stereo candidate. Its official dataset page identifies the Spring movie assets as CC BY 4.0; the dataset record also states CC BY 4.0. The Blender software referenced in its processing metadata is GPL, so do not copy, bundle, link or make it a NairoClip runtime/build dependency. Use only the released dataset files after confirming the exact files and their data license. Official evidence: https://spring-benchmark.org/download and https://darus.uni-stuttgart.de/dataset.xhtml?persistentId=doi%3A10.18419%2FDARUS-3376
- **Poly Haven assets** are CC0. Poly Haven explicitly permits commercial use, redistribution and AI training. This is a strong clean source for building NairoClip-owned synthetic scenes, depth maps, segmentation masks, optical flow and controlled low/high-resolution pairs. The asset collection must still be pinned by exact asset ID, version/download URL and SHA-256; do not scrape the site or bundle the API implementation. Official evidence: https://polyhaven.com/license and https://docs.polyhaven.com/en/faq
- A controlled NairoClip synthetic-data generator can render paired clean/degraded frames and exact geometry labels from CC0 assets. The generator itself must use an approved permissive toolchain; GPL software such as Blender must not become a shipped/runtime dependency. Keep scene manifests, random seeds, asset licenses, source hashes and generated-data hashes for audit.

### Immediate retraining priority

1. Depth map: train a compact monocular depth model from scratch using TartanAir V2 depth/pose labels plus controlled Poly Haven CC0 synthetic scenes. Validate generalization on separately held-out environments and real phone footage captured/owned by NairoClip.
2. Optical flow / motion compensation: train a compact flow network from scratch using TartanAir V2 and Spring, then add CC0 synthetic motion sequences for blur, rolling shutter and occlusion coverage. Do not reuse the official NeuFlow v2 checkpoint.
3. Matting and image/video SR: use Poly Haven CC0 synthetic foreground/background composites and paired high-/low-resolution renders as an initial clean dataset route. This is not enough by itself to claim portrait hair, real-camera texture or temporal matting quality; supplement with NairoClip-owned or individually rights-cleared portrait/video captures and require human quality review.
4. Audio denoise and stem separation: do not substitute another public checkpoint merely because its code is MIT/Apache. Build a consented NairoClip-owned recording/stem corpus or license every recording and stem for commercial training and derived-weight redistribution. Until that corpus is inventoried, these weights remain blocked.
5. OCR and Chinese/English ASR: retain PP-OCRv6 and Whisper only as conditional audit targets. If their complete data/checkpoint chain cannot be cleared, train on NairoClip-owned or explicitly licensed documents, scene text, speech and transcripts; preserve the same language and accuracy requirements.

The CC BY 4.0 and CC0 dataset/asset licenses are permissive for commercial use subject to their terms and attribution obligations; they are not copyleft source-code licenses. This assessment is limited to the cited dataset/asset material and does not waive third-party files, software tools, marks, privacy/personality rights, or other embedded assets. No training has yet run, and no replacement checkpoint or model artifact is claimed to exist.
