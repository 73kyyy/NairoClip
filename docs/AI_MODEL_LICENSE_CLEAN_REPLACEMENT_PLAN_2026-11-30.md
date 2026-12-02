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


## 2026-12-02 additional primary-source audit — bilingual speech, synthetic humans, OCR and SfM

This section records newly checked primary-source terms and corrects one dependency issue. It does not approve any pretrained checkpoint or claim that training data has been downloaded.

### Chinese + English ASR corpus

- **Mozilla Common Voice Scripted Speech v27.0** is the fixed public speech-corpus source for the first clean-room ASR training pass: English (en) is listed as 88.43 GB and Chinese (China, zh-CN) as 21.40 GB, both CC0-1.0 on the Mozilla Data Collective. The official release announcement records v27.0 and v5.0 publication in September 2026. Pin the individual locale dataset IDs, archive version, validated-clip lists, exact downloaded bytes and SHA-256 before training; do not use the aggregate multi-language release indiscriminately. Primary evidence: https://commonvoice.mozilla.org/lss/datasets ; https://mozilladatacollective.com/datasets?locale=en&q=Common+Voice+Spontaneous+Speech ; https://discourse.mozilla.org/t/common-voice-scripted-speech-v27-0-and-spontaneous-speech-v5-0-released/149490
- The Common Voice dataset rules expressly prohibit attempting to identify speakers and prohibit re-hosting/re-sharing the dataset. NairoClip may use the permitted source locally for model development, but must not redistribute the raw corpus. Retain its CC0 and access-rule records with the training manifest. Primary evidence: https://common-voice.github.io/common-voice-docs/en/datasets/
- **Spontaneous speech coverage is asymmetric**: v5.0 English is listed at 519.05 MB; Chinese (China) is only one clip / 121.91 KB, with zero validated hours. It is not a meaningful spontaneous-Mandarin corpus. A separate NairoClip-owned, opt-in Mandarin conversational recording programme is required for robust natural Chinese speech; capture consent and transcript rights per speaker/clip. Primary evidence: https://mozilladatacollective.com/datasets?locale=en&q=Common+Voice+Spontaneous+Speech ; https://mozilladatacollective.com/datasets/cmu60so4600hto107mg006pl7
- **AISHELL-1 is rejected for commercial training under the currently available primary terms** even though some mirrors label the dataset Apache-2.0: the publisher's own data portal says the database is for academic research only and commercial use is prohibited without permission. Do not admit it absent a signed commercial licence. Primary evidence: https://opendata.aishelltech.com/ ; secondary catalogues must not override the publisher's restriction.
- The Zipformer2 architecture/training implementation in k2-fsa/icefall is Apache-2.0 and has both English and Mandarin recipes. Use the code/training recipe only after pinning a commit and auditing its Python/C++ dependency lock; do not use any existing exported/pretrained Zipformer checkpoint whose upstream weight licence is missing or ambiguous. An open upstream issue documents precisely this checkpoint-licence chain-of-title problem. Primary evidence: https://github.com/k2-fsa/icefall ; https://github.com/k2-fsa/icefall/issues/2102

### OCR data generation

- Do not promote NVIDIA OCR-Synthetic-Multilingual-v1 into the clean-room corpus yet. Although its card declares CC-BY-4.0 and commercial/non-commercial readiness, the exact component provenance for fonts, text corpora, templates and generator inputs still needs a pinned manifest.
- The cleaner route is NairoClip-generated synthetic text: generate Chinese/English strings internally, render them with individually pinned commercial-usable fonts, and place them into NairoClip-owned document, sign, UI and scene-text templates. Noto fonts are SIL Open Font License 1.1; the OFL permits commercial bundling/use subject to its font-specific notice and reserved-name conditions, and explicitly does not impose the font licence on documents created with the fonts. Keep the OFL font package and notice in the training-source ledger, but do not bundle font files into the app merely for model inference. Primary evidence: https://github.com/notofonts/noto-fonts/blob/main/LICENSE ; https://notofonts.github.io/noto-docs/website/use/
- Synthetic OCR images must include perspective, blur, compression, glare, low-light, curved/rotated text, mixed scripts and small fonts. A generated dataset is only a training route; hold out independently authored real documents and captured scene text with documented consent/rights for evaluation.

### Human matting and deformable-object / person tracking

- **MakeHuman core assets** provide a useful clean-room human-geometry source: the official project separates AGPL source code from CC0 graphical assets (base mesh, proxies, targets, textures, clothes, poses and expressions). Use only the separately licensed CC0 asset files; do not copy, link, bundle or depend on MakeHuman/MPFB AGPL/GPL program code in NairoClip's training or runtime toolchain. Each asset pack and any downloaded community add-on must be checked individually; the core-asset statement does not clear third-party repository content. Primary evidence: https://github.com/makehumancommunity/makehuman/blob/master/LICENSE.md ; https://www.makehumancommunity.org/about/license.html
- Combine the CC0 human assets with NairoClip-authored procedural skeleton/cloth/hair motion and CC0 Poly Haven environments/props. Render ground-truth soft alpha, depth, camera pose and arbitrary point trajectories. For real-world hair/skin/occlusion generalisation, add opt-in NairoClip-captured portrait/video sequences with explicit consent covering commercial ML training and derived-weight distribution. Synthetic-only scores must not be presented as proof of real-person matting quality.
- Panda3D is a BSD-3-Clause rendering-engine source worth using for an isolated offline synthetic-data generator; its upstream project explicitly permits commercial use. This is not yet a full dependency approval: pin the exact release, enumerate bundled/runtime dependencies and shader/tool assets, and exclude any dependency outside the project's allowlist. It is a training-data generator only, not a NairoClip mobile runtime dependency. Primary evidence: https://www.panda3d.org/license/ ; https://github.com/panda3d/panda3d
- CMU Motion Capture Database terms allow inclusion in commercially sold products but prohibit resale of the raw data; they do not expressly resolve commercial ML training and redistribution of derived model weights. Therefore it is not admitted to the training corpus unless the rights holder confirms those two uses in writing. Do not infer ML-training rights from the general commercial-product sentence. Primary evidence: https://mocap.cs.cmu.edu/

### 3D camera tracking — COLMAP dependency correction

- COLMAP's own library is BSD-3-Clause, but its documented normal build depends on Eigen3 (MPL-2.0) and a substantial set of separately licensed libraries. COLMAP's own licence page explicitly says its licence is independent of third-party dependencies. Under NairoClip's current closed allowlist (Apache-2.0, MIT, BSD-2-Clause/3-Clause, ISC, Zlib), the untrimmed COLMAP stack is **not approved**; do not treat the top-level BSD badge as a clean dependency chain. Primary evidence: https://colmap.github.io/license.html ; https://colmap.github.io/install.html ; https://github.com/colmap/colmap/blob/main/vcpkg.json
- The replacement implementation direction is a **NairoClip-owned classical incremental SfM pipeline** using only a pinned Apache-2.0 OpenCV build for image features and calibrated geometry primitives (essential matrix, recoverPose, triangulation, PnP), plus NairoClip-owned incremental mapping, loop handling and bundle-adjustment code. OpenCV 4.5.0+ is Apache-2.0; exclude optional modules and third-party components not needed by the selected build, and audit the exact OpenCV build manifest. This avoids importing COLMAP/Eigen/MPL-2.0 as an application dependency. This is a software algorithm, not an AI model. It remains an implementation target until reconstruction accuracy, drift, rolling-shutter robustness, Android/iOS performance and dependency closure are tested. Primary evidence: https://opencv.org/license/ ; https://docs.opencv.org/4.x/d9/d0c/group__calib3d.html

### Consequences for the final model lock

- ASR: Zipformer2 from scratch + Common Voice v27.0 validated English/Chinese clips; add a separately consented Mandarin spontaneous corpus. No forced alignment and no translation model.
- OCR: NairoClip-owned DB-style detector + SVTR-style recognizer trained from generated Chinese/English scene/document text; retain font provenance and notices.
- Matting / human tracking: NairoClip-owned lightweight alpha-matting and TAPIR-style point-tracking families trained on CC0 synthetic human/scene assets plus opt-in real capture; no AGPL MakeHuman code and no unlicensed public checkpoints.
- Depth / optical flow / point tracking / video restoration: TartanAir V2 + Spring + CC0 Poly Haven renders remain the clean geometric/video source route; use exact release manifests and keep evaluation sequences disjoint.
- 3D camera tracking: replace the earlier COLMAP-based pipeline selection with the NairoClip-owned OpenCV-based incremental SfM implementation described above; COLMAP is research/reference-only unless a separately compliant dependency build is proven.
- No dataset has been staged and no model has been trained by this audit. The exact per-file manifests, training configs, measured checkpoint sizes, FP16 ONNX exports and full Android/iOS batch validation remain hard release gates.


## 2026-12-02 model-code and dataset provenance cross-check

### Exact reference-code scope (weights remain excluded)

- **SPAN**: official hongyuanyu/SPAN repository is Apache-2.0; its architecture source defines six sequential SPAB blocks and a 48-channel feature width. The repository's top-level licence acknowledgement also lists unrelated subcomponents with separate terms (including DFDNet non-commercial and StyleGAN2 third-party terms). NairoClip may reuse only the SPAN architecture implementation and the necessary Apache-2.0 BasicSR helper code after file-level review; exclude DFDNet, StyleGAN2, SwinIR and every unrelated component. No upstream SPAN checkpoint or its DIV2K/LSDIR-trained weights are selected. Primary evidence: https://github.com/hongyuanyu/SPAN ; https://github.com/hongyuanyu/SPAN/blob/main/basicsr/archs/span_arch.py ; https://github.com/hongyuanyu/SPAN/blob/main/LICENSE/README.md
- **NanoVSR**: official implementation is MIT and is an edge-oriented, fully convolutional, bidirectional recurrent 4x VSR model. Its 1.7M variant has 20 blocks and 64 channels; published speed is 19.58 FPS on Jetson Orin NX 16GB/25W at 180x320 input, T=15, TensorRT FP16. It expects genuinely low-resolution input (180x320 or 270x480); feeding HD input is explicitly slow and memory-heavy. Its public checkpoint and published training recipe use Vimeo-90K then REDS, so neither checkpoint nor those training splits are approved. Use the architecture code only, train from scratch on the approved TartanAir/Spring/own-video sources, and use tile/chunk inference for larger source resolutions. These published device results are not Android/iOS phone performance claims. Primary evidence: https://github.com/filippawlicki/nanovsr
- **NAFNet**: official implementation is MIT and builds on Apache-2.0 BasicSR. The official SIDD width-32 configuration is a suitable architecture reference, but NairoClip must train from scratch and not use the published weights. The official repository's model weights and their licence/data chain have an open clarification issue; no assumption that the code licence automatically licenses a checkpoint. Primary evidence: https://github.com/megvii-research/NAFNet ; https://github.com/megvii-research/NAFNet/issues/194
- **FastDVDnet**: reference implementation is MIT and uses five-frame input without explicit motion compensation. Its public model was trained on DAVIS 2017; that dataset and checkpoint are not admitted. Use the architecture code only, audit its exact code/dependency subset, and train on the NairoClip clean video/noise source manifest. Its mobile latency is not yet proven. Primary evidence: https://github.com/m-tassano/fastdvdnet
- **DeepFilterNet3**: source code is dual-licensed MIT or Apache-2.0 and targets full-band 48 kHz speech enhancement. Use source architecture only; public model weights are excluded because their full training-data/teacher provenance has not been approved. Primary evidence: https://github.com/Rikorose/DeepFilterNet
- **MODNet**: repository explicitly releases code under Apache-2.0 and describes a trimap-free RGB portrait-matting architecture. Use the architecture code only, add a NairoClip temporal refinement module, and train from scratch; do not use PPM/other matting datasets or public weights without their own commercial rights chain. Primary evidence: https://github.com/ZHKKKe/MODNet
- **Lite-Mono**: official implementation is MIT and reports 3.1M parameters for its base model. Its released weights use ImageNet/KITTI training; NairoClip uses the architecture only, with no ImageNet/KITTI weights or data. Primary evidence: https://github.com/noahzn/Lite-Mono
- **TAPNext++**: Google DeepMind TAPNet source code and checkpoints are Apache-2.0, but the TAPNext++ public checkpoint was fine-tuned on PointOdyssey v1.2 and Kubric-1024. The checkpoint is excluded; use the Apache-2.0 architecture/code only and train from scratch on the approved synthetic and licensed data. Primary evidence: https://github.com/google-deepmind/tapnet ; https://github.com/google-deepmind/tapnet/blob/main/tapnet/tapnextpp/README.md
- **Zipformer2**: icefall, k2 and sherpa-onnx are Apache-2.0. Use a pinned Zipformer2 training recipe with a clean dependency lock; all language vocabulary/tokenizer assets are generated from the approved Chinese/English training transcripts. No existing checkpoint or recipe trained on excluded corpora is approved. Primary evidence: https://github.com/k2-fsa/icefall ; https://github.com/k2-fsa/k2 ; https://github.com/k2-fsa/sherpa-onnx
- **OCR**: PaddleOCR is Apache-2.0 at repository level. Use only reviewed DBNet/SVTR architecture code and a pinned minimal dependency set; exclude all PP-OCR/UniRec pretrained weights, dictionaries and tokenizer assets whose training-source provenance is unresolved. Primary evidence: https://github.com/PaddlePaddle/PaddleOCR

### Image restoration source safeguards

- The official SIDD page states that both the dataset and associated code repositories are MIT. Use the original source and exact archive hash, retain the five-device/ten-scene metadata, screen files for any unexpected personal or third-party rights issue, and split by scene/camera rather than random adjacent crops. Primary evidence: https://abdokamel.github.io/sidd/
- LUCID CC0 v2 declares 1,169,792 256x256 tiles from approximately 33,000 PxHere source photographs, but the PxHere terms explicitly warn that identifiable-person photos may lack model releases and that some images may retain third-party copyright, property or trademark rights. Therefore the pre-tiled LUCID shards are not automatically accepted. Start from the original PxHere source records, exclude all identifiable people and protected third-party material, manually review the retained source images, and create NairoClip's own crop-to-source mapping and hashes. Portrait SR training must come from separately consented NairoClip captures. Primary evidence: https://huggingface.co/datasets/Phips/lucid-cc0-v2 ; https://pxhere.com/en/terms
- No third-party pretrained checkpoint from SPAN, NanoVSR, NAFNet, FastDVDnet, DeepFilterNet3, MODNet, Lite-Mono, TAPNext++ or PaddleOCR is part of the final NairoClip artifact set. The permissive code licence is not treated as proof of weight or training-data rights.

### Bilingual speech data correction

- Common Voice v27.0 Scripted Speech is the principal CC0 seed for both zh-CN and English. The v27.0 English and Chinese release pages list 88.43 GB and 21.40 GB respectively. Common Voice Spontaneous Speech v5.0 Chinese is only 121.91 KB / one clip; it cannot be represented as a meaningful conversational Mandarin corpus. Mozilla forbids speaker identification and re-hosting/re-sharing. Primary evidence: https://mozilladatacollective.com/datasets?locale=en&q=Common+Voice+Scripted+Speech ; https://mozilladatacollective.com/datasets/cmu60so4600hto107mg006pl7 ; https://common-voice.github.io/common-voice-docs/en/datasets/
- Google FLEURS provides around 10 hours of supervised data per language across 102 languages; its dataset card declares CC-BY-4.0. Use the Mandarin/English train split for training and preserve the dev/test splits for evaluation. Primary evidence: https://huggingface.co/datasets/google/fleurs
- LibriSpeech/LibriTTS are CC-BY-4.0 sources for English speech and can supplement the English side with attribution. Primary evidence: https://www.openslr.org/12/ ; https://www.openslr.org/60/
- WenetSpeech is explicitly downloadable for non-commercial purposes only even though some mirrors show Apache/CC-BY metadata. AISHELL-1 and THCHS-30 descriptions say academic-only. These are excluded. Primary evidence: https://wenet-e2e.github.io/WenetSpeech/ ; https://www.openslr.org/33/ ; https://www.openslr.org/18/
- MUSAN is CC-BY-4.0 at the corpus listing, but each subdirectory contains source-specific LICENSE mappings. Admit only individual noise/music/speech clips whose actual file license is CC0, public domain or CC-BY and whose source URL and attribution are retained; reject missing manifests and all NC/ND/BY-SA/custom terms. Primary evidence: https://www.openslr.org/17/ ; https://huggingface.co/datasets/corypaik/musan/tree/main/licenses

### Model scope boundary

The currently machine-locked required AI model set remains the 10 model IDs in config/ai-models/final-model-lock.json. Frame interpolation, vocal/instrumental separation, and object-detection model additions are not silently added by this audit; only add them if the user has an explicit approved feature-scope record. This prevents reintroducing previously removed or assistant-suggested features.


### Offline synthetic renderer — exact build-pruning decision

- Pin Panda3D SDK **1.10.16** (official stable release) and use its canonical makepanda build with an explicit minimal feature set: --nothing --use-gl --use-egl --use-zlib --use-png --no-python --no-direct. The final exact flags must be checked against the pinned tag's makepanda --help; no prebuilt all-features wheel is accepted.
- Do not enable --everything. The official dependency register lists out-of-policy optional libraries including FreeType (special FreeType/GPL dual terms), GTK/LGPL, OpenAL/LGPL, Eigen/MPL-2.0, FFmpeg/LGPL, ODE/LGPL-or-BSD dual, DirectX proprietary, FMOD proprietary, FFTW2 GPL/proprietary and ARToolKit GPL/proprietary. These features are not required for the offline renderer and must be absent from the built artifact.
- The retained dependency set is Panda3D Modified-BSD + system OpenGL/EGL + zlib + libpng (zlib-style). Do not enable JPEG, OpenSSL, FreeType, OpenAL, Eigen, ODE, FFmpeg, TIFF, OpenEXR, Assimp, Bullet, Python bindings or any unreviewed package. The generator can consume OBJ/Egg meshes and PNG textures and can write raw RGBA/PNG frames without those features.
- Verify the exact runtime link map and SBOM after building; if the binary unexpectedly links any library outside the retained set, reject the build rather than treating Panda3D's top-level BSD licence as sufficient.
- Primary evidence: https://www.panda3d.org/download/ ; https://github.com/panda3d/panda3d/blob/master/doc/INSTALL ; https://docs.panda3d.org/1.11/cpp/distribution/thirdparty-licenses
