> **2026-12-02 strategy update:** The earlier from-scratch-only conclusions in this audit are historical. The current strategy is to adopt existing third-party pretrained checkpoints only when their exact weight license, training-data provenance, redistribution rights, dependencies and mobile deployment are cleared. See `docs/AI_PRETRAINED_MODEL_ADOPTION_2026-12-02.md`. This source audit remains evidence history; do not treat any historical candidate as automatically approved.

# NairoClip AI source artifact lock — 2026-11-30

Status: source provenance record only. This is not a production model manifest and does not authorize download, installation, inference, or release.

Scope: `work/ai-model-runtime-lock` / PR #33 only. Do not mix this record with timeline, S5 UI, PR #32, or obsolete NexClip work.

## Product capacity contract

- APK has no independent 500 MiB ceiling; APK-resident model payloads may exceed 500 MiB.
- There is no separate post-install downloaded-model ceiling. APK-resident and downloaded models share the single 1.8 GiB hard ceiling with the installed application.
- The release-wide hard ceiling is 1.8 GiB for the installed application plus every APK-resident and downloaded model. APK staging's 1.8 GiB guard is not a claim that the complete app fits; release acceptance must measure the combined footprint.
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


## Fourth source candidate: GTCRN streaming ONNX (rights hold)

Official source repository: https://github.com/Xiaobin-Rong/gtcrn
Pinned upstream commit: `502ebfab64da7c4a9af78dcb9c6ceef1ebb01c73` (commit object; immutable source snapshot).

| Candidate | Source path | Exact source bytes (GitHub tree metadata) | Git blob SHA-1 (not SHA-256) | Status |
|---|---|---:|---|---|
| GTCRN streaming graph | `stream/onnx_models/gtcrn.onnx` | 352,084 | `613bd97557556a296f578af0a0993da191bbf8d4` | Rights hold; not admitted |
| GTCRN simplified graph | `stream/onnx_models/gtcrn_simple.onnx` | 535,190 | `015454eef64bd4328e6ff4946c231d4a4a632e93` | Alternative only; not admitted |

The upstream repository LICENSE at the pinned commit is MIT (copyright 2024 Rong Xiaobin). The upstream README identifies the project as the official GTCRN implementation, reports 48.2K parameters and 33.0 MMAC/s, and states that pretrained weights were trained on DNS3 and VCTK-DEMAND. The streaming README describes CPU ONNX inference and acknowledges the streaming conversion work.

Important distinction: the repository's MIT license is clear for the code, but the reviewed source does not independently establish the datasets' commercial-use, redistribution, and derivative-weight rights for the trained checkpoints. Therefore GTCRN weights remain blocked pending dataset and checkpoint rights evidence. The GitHub tree byte sizes and Git blob SHA-1 values are source-identification metadata only; no SHA-256 has been computed for either ONNX file.

Before any admission:
1. Obtain written/licensed provenance for DNS3/VCTK-DEMAND training material and confirm commercial distribution of derived weights is permitted.
2. Download from the pinned official repository commit, then independently calculate SHA-256 and compare file bytes.
3. Inspect graph inputs/outputs, opset, external data, tensor types and recurrent state contract; determine whether `gtcrn.onnx` or `gtcrn_simple.onnx` is the correct streaming graph.
4. Export/retain a reproducible FP16-compute variant only if operator support and numerical parity pass; preserve streaming state across frame boundaries.
5. Run Android and iOS ONNX Runtime CPU tests on the same artifact bytes, with streaming continuity and speech-quality regression tests.

No GTCRN binary has been downloaded into NairoClip, converted to FP16, or admitted to the signed model manifest by this source-lock update.



## Fifth source candidate: Mini-BS-RoFormer V2.5 46.2M (commercial-rights blocked)

Candidate source page: https://huggingface.co/HiDolen/Mini-BS-RoFormer-V2.5-46.2M
The model card identifies a 46.2M-parameter, BF16 music source-separation model, 44.1 kHz input and 8-second chunking, with bass/drums/other/vocals outputs. The model page currently declares MIT and lists a `model.safetensors` file displayed as approximately 92.4 MB (the repository's total display is approximately 189 MB). These are rounded UI values, not exact byte counts or SHA-256 values.

The decisive issue is the disclosed training dataset: CLAPv2/MUSDB18-HQ. The official MUSDB18-HQ Zenodo record states that the material is for educational purposes and must not be used commercially without express permission from the relevant copyright holders. The dataset is composite, including MedleyDB material under CC BY-NC-SA and other separately restricted recordings. Consequently, the model card's MIT label does not establish that the trained weights can be commercially redistributed or used in NairoClip. See:
- Official dataset record and explicit commercial-use restriction: https://zenodo.org/records/3338373
- Dataset composition and academic-use restriction: https://sigsep.github.io/datasets/musdb.html
- Candidate model card: https://huggingface.co/HiDolen/Mini-BS-RoFormer-V2.5-46.2M

Decision: do not download, package, or release these weights for NairoClip unless written permissions from all applicable rights holders expressly cover commercial training and redistribution of derivative weights. Preserve the four-stem separation capability in the product plan; replace this checkpoint with a model retrained on commercially cleared data or obtain a separately cleared checkpoint. No source revision, exact byte count, or SHA-256 is locked here because the commercial-rights gate fails first.



## Sixth source candidate: Real-ESRGAN ×4 checkpoints (training-data rights hold)

Official repository: https://github.com/xinntao/Real-ESRGAN (project license: BSD-3-Clause). Official training guide says the general Real-ESRGAN training pipeline uses DF2K (DIV2K + Flickr2K) plus OST; the model paper/README describes synthetic degradation, but synthetic degradation does not make the source HR images rights-free.

| Candidate | Official release tag / pinned commit | Official asset | Exact release bytes | SHA-256 checksum lead |
|---|---|---|---:|---|
| General ×4 | `v0.1.0` / `4c05b20cb30aded73ed3731848a9fbbf70c7c0ac` | `RealESRGAN_x4plus.pth` | 67,040,989 | `4fa0d38905f75ac06eb49a7951b426670021be3018265fd191d2125df9d682f1` |
| Anime ×4 6B | `v0.2.2.4` / `f83472d0113b8af82b5c5dcaa6e5a9dc88e466a7` | `RealESRGAN_x4plus_anime_6B.pth` | 17,938,799 | `f872d837d3c90ed2e05227bed711af5671a6fd1c9f7d7e91c911a61f155e99da` |

Official GitHub release metadata supplies the exact byte sizes. The SHA-256 values are corroborated by public Hugging Face Xet/LFS mirrors that identify the corresponding upstream filenames and sizes; they are checksum leads only and must be independently recomputed from the official GitHub release downloads before acceptance. Do not download from the mirrors for production.

The official training guide states that DF2K (DIV2K + Flickr2K) and OST are used for training. The inspected sources do not provide a single clear grant proving commercial training and redistribution of derived weights for the complete training image corpus. The BSD-3-Clause repository license clearly covers project code, but does not by itself clear all source image rights or the trained checkpoint's commercial redistribution. Therefore both official checkpoints remain **rights hold** until the exact dataset subsets, licenses, third-party images and derivative-weight distribution rights are documented. If rights cannot be established, retain image/video super-resolution as a product capability and retrain using a fully documented commercially cleared dataset.

The two raw source checkpoints total 84,979,788 bytes (about 81.02 MiB) before ONNX graph conversion and FP16 compute conversion. This is not the final runtime package size.

Required gates:
1. Fetch both weights only from the official pinned GitHub release URLs and independently recompute exact SHA-256.
2. Pin exact source-code tag/commit, BSD-3-Clause license and notices.
3. Obtain a file-level training-data provenance/license inventory for DF2K, OST and every included source; establish commercial training and derivative-weight distribution rights.
4. Convert to ONNX with a reproducible export script, record tool versions/opset/signatures, and verify actual FP16 compute graph types (not just FP16 stored initializers).
5. Run image-quality parity tests for photographic and anime inputs, tiled large-image inference, edge/texture preservation, and identical Android/iOS CPU outputs.

No Real-ESRGAN binary has been downloaded into NairoClip or converted to a production FP16 ONNX artifact by this source-lock update.



## Seventh source candidate: NanoVSR-644k (exact release artifact locked; training-data rights hold)

Official repository: https://github.com/filippawlicki/nanovsr
Official source commit: `6b9ec0159f533eb07d03bddaf3130136b932aae1`
Official release: `v1.0`
Project and checkpoint distribution are published under MIT at the pinned source commit. The official GitHub Release API supplies the exact asset byte count and SHA-256 digest (the digest is published by the release host, not inferred from a mirror).

| Candidate | Official release asset | Exact bytes | SHA-256 |
|---|---|---:|---|
| NanoVSR-644k baseline | `nanovsr_644k.pth` | 3,001,663 | `515eec20ff589986fc0e0da18b363962b931008ebd848d0c8fb7e256ce200cf7` |

The upstream README describes a 4× temporal video super-resolution model. NanoVSR-644k has 644,245 parameters, uses a two-stage training curriculum (50k iterations on Vimeo-90K, then 100k on REDS), and the official ONNX export example uses a fixed 15-frame temporal window. The official release reports 28.64 dB PSNR / 0.8215 SSIM on REDS4 and 27.20 FPS on Jetson Orin NX 16GB at 25 W with TensorRT FP16; these are upstream hardware figures, not Android/iOS performance guarantees.

Training-data rights:
- REDS is explicitly declared CC BY 4.0 on its maintainer's dataset page: https://seungjunnah.github.io/Datasets/reds.html
- The official Vimeo-90K page says the 89,800 clips were downloaded from Vimeo and describes the training subset, but does not provide a clear blanket license granting commercial ML training and derivative-weight redistribution: https://toflow.csail.mit.edu/
- A secondary dataset-license table describes Vimeo-90K as MIT, but the primary dataset page does not expose that license or a file-level rights manifest. The Vimeo source-video rights and uploader permissions therefore remain unresolved for the exact clips used.

Decision: the source binary is now exactly identified, but the checkpoint remains **training-data rights hold** until the precise Vimeo-90K subset and rights are evidenced, or the authors provide explicit written clearance covering commercial training and derived-weight redistribution. Do not infer commercial clearance from the repository MIT license alone. Preserve the video-super-resolution feature; if rights cannot be cleared, retrain the same model architecture on fully cleared video data.

The source checkpoint's 3,001,663 bytes are not the final runtime size. Required production work remains: official source fetch and SHA-256 verification, reproducible reparameterization/export, ONNX graph check, true FP16 compute conversion, 15-frame streaming-state and temporal-boundary parity, Android/iOS CPU equivalence, and real-device memory/performance tests. No NanoVSR binary has been added to NairoClip by this source-lock update.



## Eighth source candidate: EdgeTAM checkpoint (commercial training-data rights blocked)

Official repository: https://github.com/facebookresearch/EdgeTAM
Pinned source commit inspected: `7711e012a30a2402c4eaab637bdb00a521302c91`
The official repository license is Apache-2.0. The official checkpoint file is present in the repository tree.

| Artifact | Official source path | Exact bytes | Git blob SHA-1 (not SHA-256) |
|---|---|---:|---|
| EdgeTAM checkpoint | `checkpoints/edgetam.pt` | 56,116,523 | `abd54d22bbd22ba3e53cf59a307e59e0f3701be6` |

Qualcomm AI Hub's EdgeTAM model page reports the component FP32 sizes as encoder 33 MB, memory encoder 4.6 MB, and video decoder 23.7 MB (61.3 MB total, rounded), and declares the model Apache-2.0. Those values are source-side reference figures, not a verified converted FP16 artifact size.

The EdgeTAM paper's training section explicitly lists SA-1B image pretraining, then SA-V, DAVIS, MOSE and YouTube-VOS video training. The official Meta SA-1B dataset page states research purposes only and links a limited SA-1B Dataset Research License; its license prohibits commercial or production purposes. SA-V is CC BY 4.0, but this does not clear the SA-1B component. MOSE is CC BY-NC-SA 4.0 and is also non-commercial. Therefore the model weights cannot be treated as commercially cleared solely because the code/model repository declares Apache-2.0.

Evidence:
- EdgeTAM official repository/checkpoint: https://github.com/facebookresearch/EdgeTAM
- EdgeTAM paper training details: https://openaccess.thecvf.com/content/CVPR2025/papers/Zhou_EdgeTAM_On-Device_Track_Anything_Model_CVPR_2025_paper.pdf
- SA-1B official data card and research-only purpose: https://ai.meta.com/datasets/segment-anything
- SA-1B Dataset Research License: https://ai.meta.com/datasets/segment-anything-downloads/
- SA-V official CC BY 4.0 terms: https://ai.meta.com/datasets/segment-anything-video-downloads/
- MOSE official CC BY-NC-SA 4.0 terms: https://mose.video/MOSEv1/
- Qualcomm component-size/license reference: https://aihub.qualcomm.com/models/edgetam

Decision: **do not ship this checkpoint** unless Meta and all applicable dataset rights holders provide written permission covering commercial training and redistribution of derivative weights. Keep video object segmentation and mask propagation in the product capability plan; replace this checkpoint with a commercially cleared retrained model or a separately cleared checkpoint. The official checkpoint is exactly identified but its SHA-256 has not been computed from the official binary, and it has not been converted or admitted to the production manifest.



## Ninth source candidate: TAPNext++ 512 (checkpoint license Apache-2.0; training-data rights hold)

Official source repository: https://github.com/google-deepmind/tapnet
Official TAPNext++ implementation/checkpoint README: https://github.com/google-deepmind/tapnet/tree/main/tapnet/tapnextpp
Official checkpoint source: Google DeepMind's TAPNet model repository / linked Google Cloud Storage asset.
Checkpoint identity: `tapnextpp_512.ckpt` (512×512 PyTorch checkpoint); the 256×256 sibling is `tapnextpp_ckpt.pt`. The official TAPNext++ README states the checkpoint was fine-tuned on PointOdyssey v1.2 and Kubric-1024, and the TAPNet repository explicitly states all linked pre-trained checkpoints, including TAPNext++, are Apache-2.0.

**Important rights distinction:** Apache-2.0 is explicit for the checkpoint and code, but does not independently establish the rights to every training image/asset. The official PointOdyssey project page currently displays “Copyright © 2023. All rights reserved” and does not present an explicit commercial training/derived-weight redistribution grant on its dataset download page. Kubric's generator code is Apache-2.0, but the actual Kubric-1024 rendered dataset's asset/texture provenance and redistribution terms must be checked at the dataset release level. Therefore the exact TAPNext++ checkpoint remains **training-data rights hold** until the PointOdyssey and Kubric-1024 dataset manifests and underlying asset terms are documented or the model authors provide written clearance. Do not infer training-data rights from the checkpoint's Apache license alone.

Official evidence:
- TAPNet repository and checkpoint licensing: https://github.com/google-deepmind/tapnet
- TAPNext++ checkpoint README (512×512 and fine-tuning data): https://github.com/google-deepmind/tapnet/tree/main/tapnet/tapnextpp
- Official model checkpoint index: https://huggingface.co/google/tapnet
- PointOdyssey official dataset page and copyright notice: https://pointodyssey.com/
- PointOdyssey paper: https://openaccess.thecvf.com/content/ICCV2023/papers/Zheng_PointOdyssey_A_Large-Scale_Synthetic_Dataset_for_Long-Term_Point_Tracking_ICCV_2023_paper.pdf
- Kubric generator repository/license: https://github.com/google-research/kubric

No authoritative exact byte count or SHA-256 for the 512×512 Google Cloud Storage checkpoint has been verified in this source-lock pass. Do not copy the third-party/rounded size estimate in planning tables into the manifest. Required work: fetch the exact official 512 checkpoint, compute SHA-256 and bytes locally, inspect tensor names/shapes, export a deterministic streaming ONNX graph, verify true FP16 compute, preserve recurrent state and query-point/visibility contracts, and run Android/iOS parity plus long-sequence/occlusion/re-detection tests. Keep point tracking unavailable until those checks and the training-data rights gate pass.

## Tenth source candidate: Depth Anything 3 Small (Apache-2.0 model card; training-data rights and mobile export hold)

Official repository: https://github.com/ByteDance-Seed/Depth-Anything-3
Official model card: https://huggingface.co/depth-anything/DA3-SMALL
Official repository README's model zoo lists `DA3-SMALL` at 0.08B parameters and Apache-2.0. The same model table explicitly lists DA3-LARGE, DA3-GIANT and DA3NESTED variants under CC BY-NC 4.0; those non-commercial variants are excluded from NairoClip commercial distribution. DA3METRIC-LARGE and DA3MONO-LARGE are also listed Apache-2.0, but at 0.35B parameters and are not the compact default.

The official README says DA3 models are trained exclusively on public academic datasets, but the inspected model card does not enumerate a complete file-level training dataset inventory or establish the commercial rights and derivative-weight redistribution terms for each dataset. “Public academic dataset” is not itself a commercial-use license. Therefore DA3-SMALL's code/model-card license is permissive, but its weights remain **training-data rights hold** until the exact training-data inventory and applicable rights are documented. DA3-LARGE/GIANT/NESTED are **explicitly excluded** because CC BY-NC 4.0 is not acceptable for this commercial product.

DA3-SMALL is the compact depth-map candidate to benchmark, not a production lock. The earlier planning-table value of approximately 131 MB FP32 is not accepted as a verified artifact size: the official model zoo provides a parameter count, not an exact official checkpoint byte count in the inspected source. No official checkpoint byte count, SHA-256, FP16 ONNX size or mobile peak-memory figure has been verified in this pass. Do not enter an estimate into the production manifest. The depth feature remains in scope; if DA3-SMALL's dataset rights cannot be cleared, select a commercially cleared alternative or retrain an equivalent compact architecture on a fully documented dataset.

Required gates: obtain the official pinned DA3-SMALL checkpoint; record exact bytes/SHA-256 and complete license/NOTICE bundle; obtain the dataset manifest and commercial/derived-weight permissions; export a reproducible ONNX graph with true FP16 compute; test depth scale, confidence, portrait/video consistency, input resizing, peak RAM, thermal behavior and Android/iOS output parity. DA3 depth/pose outputs do not replace the separate 3D camera tracking/SfM pipeline.


## Next source groups

Continue source-lock work independently for Whisper Small multilingual, GTCRN, Mini-BS-RoFormer V2.5, Practical-RIFE 4.26, Real-ESRGAN x4plus, NanoVSR-644k, and the remaining selected capabilities. Keep any checkpoint with unresolved commercial training-data, weight redistribution, or third-party asset rights blocked. DeepLPF and NeuFlow v2 require NairoClip-owned retraining on commercially cleared datasets; the official checkpoints remain excluded.


## Second pinned source group: Whisper Small multilingual

The Hugging Face `openai/whisper-small` repository exposes the original multilingual checkpoint and tokenizer/configuration sidecars. The `model.safetensors` file is pinned to the file revision `1450e63`.

| Component | Source | Pinned file revision | Source bytes | SHA-256 |
|---|---|---|---:|---|
| Whisper Small weights | https://huggingface.co/openai/whisper-small/blob/main/model.safetensors | `1450e63` | 967 MB (Hugging Face rounded display; exact bytes must be read from the downloaded file metadata) | `1d7734884874f1a1513ed9aa760a4f8e97aaa02fd6d93a3a85d27b2ae9ca596b` |

Hugging Face reports the source file's Xet object hash as `62dcf690f983526bafef1805b450eeb2f7e2182f4f35c79ccb7fd82ae7d29dc0`; this is not the SHA-256 and must not be substituted for it. The source checkpoint is roughly 967 MB, not the final FP16 artifact size.

Required sidecars to pin from the same immutable repository revision include `config.json`, `generation_config.json`, `preprocessor_config.json`, `tokenizer.json`, `tokenizer_config.json`, `vocab.json`, `merges.txt`, `normalizer.json`, `special_tokens_map.json`, and `added_tokens.json`. Do not package the redundant Flax, TensorFlow, and PyTorch copies when selecting the safetensors source.

The Whisper upstream repository declares MIT licensing for the project/model distribution. Keep the exact upstream license and notices with the package. Training-data and third-party provenance still require explicit review under the schema-v2 production rights gate.

Whisper source acceptance remains pending until the complete safetensors file and all required sidecars are downloaded from the pinned source revision, their exact byte counts and hashes are recomputed, and a reproducible FP16-compute ONNX encoder/decoder export is validated. The final package must preserve Chinese/English recognition, timestamp tokens, KV-cache behavior, and deterministic tokenizer compatibility. No forced-alignment model or translation task is introduced.

## Third pinned source group: Practical-RIFE 4.26

The official Practical-RIFE README links the 4.26 trained-model archive (dated 2024-09-21) and states that linked trained models are under the same MIT license as the project. The official archive is the Google Drive file `1gViYvvQrtETBgU1w8axZSsr7YUuw31uy`.

A public technical audit reports a byte-identical v4.26 checkpoint at 24,636,301 bytes with SHA-256 `45c7f74156704769dc9f85cfcaf8552e1e926f9399dcfa3a553dee88fac6f53f`, matching the official archive. Treat this as a checksum lead only: the checkpoint must still be fetched from the official author-linked archive and independently rehashed before acceptance. The original checkpoint is a PyTorch `flownet.pkl`, not a production ONNX deliverable.

The export must preserve the v4.26 network tensor set, inference scale list, timestep semantics, padding, color handling, and multi-frame behavior. The converted ONNX must pass FP16-compute graph inspection and FP32-reference parity tests before manifest admission. The README's MIT weight statement is recorded, but the exact training-data and third-party asset provenance still requires review. No source or converted RIFE binary has been added to this repository by this documentation update.

## Eleventh source candidate: ZipDepth mobile architecture only (checkpoint excluded)

Official upstream: https://github.com/fabiotosi92/ZipDepth  
Pinned code revision inspected: `91f3fd21e131641f51e8d35736d1958350180e3a`  
Code license at that revision: MIT. The repository README documents a 6.1M-parameter monocular-depth model and a mobile/NPU-oriented checkpoint/export path (`zipdepth_base_npu.pth`, ONNX export with `--npu`).

**Decision: do not use or redistribute either upstream pretrained checkpoint.** The official README states that ZipDepth was distilled using pseudo-depth labels generated by Depth Anything V2 Large and trained on approximately 14.1 million image/depth pairs spanning ACDC, ADE20K, BDD100K, Cityscapes, COCO, DrivingStereo, Flickr1024, Gated2Depth, GoogleLandmarks, HRWSI, HoloPix50K, Mapillary, MegaDepth, Object365, OpenImagesv7, SA-1B and Trans10K. The README further says those RGB images must be obtained under the original dataset licenses. This does not provide a unified commercial-training / derived-weight redistribution grant, and the teacher checkpoint introduces a separate provenance restriction. Therefore the upstream weights are rights-blocked.

Permitted engineering use for further evaluation: inspect and potentially reuse the MIT-licensed architecture/export implementation after reviewing its dependencies and notices, then train a new NairoClip checkpoint only on a fully inventoried, commercially cleared dataset with a teacher trained on equally cleared data. Do not initialize from, distill from, or package the upstream ZipDepth / Depth Anything V2 Large weights.

Mobile suitability is promising but not yet validated for NairoClip: the upstream identifies an unfold-free NPU variant and ONNX export route. Required before acceptance: exact architecture/dependency audit, NairoClip-owned training, true FP16 graph conversion, Android/iOS identical-byte parity, peak RAM/latency tests and exact output artifact hashes. No upstream ZipDepth checkpoint has been downloaded or admitted to production staging.

Evidence:
- Official MIT LICENSE: https://github.com/fabiotosi92/ZipDepth/blob/91f3fd21e131641f51e8d35736d1958350180e3a/LICENSE
- Official README and checkpoint/mobile export instructions: https://github.com/fabiotosi92/ZipDepth/blob/91f3fd21e131641f51e8d35736d1958350180e3a/README.md
- The README's training-data and teacher provenance section identifies the 17-domain source list and Depth Anything V2 Large pseudo-label generation.

## Twelfth source candidate: Longpipe portrait/video matting — conditional, not yet admitted

Official sources:
- Model card and official ONNX exports: https://huggingface.co/Longpipe/longpipe
- Dataset/weight licensing statement: https://longpipe.dev/docs/licensing/
- ONNX runtime/export guidance: https://longpipe.dev/docs/onnx/
- Architecture and temporal-stability description: https://longpipe.dev/docs/architecture/

The official project declares MIT for its SDK and distributed pretrained weights, and publishes ONNX exports intended for native/mobile runtimes. Its architecture combines an EfficientNet-Lite-derived encoder with a matte head and optical-flow head; the temporal path warps the prior alpha matte and gates it using flow confidence. This is materially closer to NairoClip's required soft-alpha video matting than a binary segmentation model. The official model card identifies release v0.0.5 and ONNX opset 17/18.

**Status: CONDITIONAL / DO NOT SHIP YET.** The project documents P3M-10k (MIT), AISegment Matting Human Dataset (claimed MIT), COCO and OpenImages (CC BY 4.0), synthetic Z-Image data (Apache-2.0), a consented private webcam-video dataset, BiRefNet pseudo-labels and an EfficientNet-Lite Apache-2.0 initialization. However:
- the AISegment source images are described by its dataset repository as originating from Flickr, Baidu and Taobao; the complete per-image commercial training and derived-weight chain is not independently evidenced by that README;
- the exact upstream weight release files, notices, hashes and full third-party dependency notices still need to be pinned and reviewed;
- confirm the precise model/weights license text and attribution obligations from the pinned release, rather than relying only on the summary page;
- validate the ONNX model's alpha semantics, hair/edge quality, temporal occlusion handling, recurrent state behavior, Android/iOS identical bytes, FP16 graph compute, latency, peak RAM and thermal performance.

Do not silently replace the existing matting interface or mark the candidate production-ready. Preserve the current C++ MattingEstimator API while the model source is blocked. If any training-data right cannot be established, use only the architecture ideas and retrain from scratch on NairoClip-cleared portrait/video data with a cleared teacher. Longpipe's own published checkpoint must remain outside the signed production manifest until every item above is closed.

Supporting primary evidence: Longpipe's licensing page lists the training sources and states MIT for code and weights; its architecture page describes flow-guided temporal alpha stabilization; its model card describes official ONNX exports. The AISegment dataset README describes source image origins as Flickr, Baidu and Taobao.


## Thirteenth source candidate: DeepFilterNet3 speech enhancement — conditional, not admitted

Official upstream: https://github.com/Rikorose/DeepFilterNet
Official model/code license: https://github.com/Rikorose/DeepFilterNet/blob/main/DeepFilterNet/LICENSE
Official training documentation: https://github.com/Rikorose/DeepFilterNet/blob/main/README.md

The upstream README explicitly states that the code and model weights in the repository are dual-licensed under MIT or Apache-2.0. Both licenses are within NairoClip's permissive allowlist. This makes DeepFilterNet3 a materially stronger license candidate than models whose weights have no explicit grant. The project provides an ONNX route in the ecosystem and is designed for low-complexity, full-band speech enhancement; it is a candidate for speech/noise cleanup, not a replacement for general-purpose music-source separation.

**Status: CONDITIONAL / DO NOT SHIP.** The official training documentation describes a user-supplied HDF5 pipeline for speech, noise and room-impulse-response datasets, but the inspected upstream material does not provide a complete, version-pinned inventory of the actual data used for the published DeepFilterNet3 checkpoint or a per-source commercial-training/derived-weight rights matrix. A permissive weight license does not by itself establish the underlying training-data rights. A recent open upstream issue also asks for explicit confirmation that released checkpoint binaries are covered by the stated license; despite the README's broad code-and-weights wording, do not treat that open question as a substitute for an exact pinned release's complete license/NOTICE and author confirmation.

Required before reconsideration:
- pin the exact official DeepFilterNet3 release and every ONNX/config sidecar; verify exact bytes and SHA-256 locally;
- archive the exact MIT/Apache license texts, copyright notices and all transitive runtime notices;
- obtain an authoritative dataset manifest naming every speech, noise and RIR source, version and license, with commercial training and derived-weight redistribution permission;
- establish the precise checkpoint-specific redistribution grant in writing if any scope remains ambiguous;
- export reproducibly to ONNX with true FP16 graph computation, inspect recurrent/state and sample-rate contracts, and validate numerical parity;
- benchmark speech preservation, music/transient artifacts, latency, memory and thermals on Android and iOS using identical model bytes.

Do not add DeepFilterNet3 to the production model catalog or signed manifest yet. Keep the existing deterministic spectral denoiser operational as the current baseline; the candidate may be evaluated in an isolated spike only after rights evidence is obtained. No DeepFilterNet binary has been downloaded or added by this review.

Primary evidence:
- Upstream README states code and model weights are dual-licensed MIT or Apache-2.0 and documents the HDF5 training-data inputs: https://github.com/Rikorose/DeepFilterNet
- Upstream license file: https://github.com/Rikorose/DeepFilterNet/blob/main/DeepFilterNet/LICENSE
- Upstream training instructions: https://github.com/Rikorose/DeepFilterNet#training
- Open checkpoint-scope clarification issue: https://github.com/Rikorose/DeepFilterNet/issues/712


## Fourteenth source group: image/video denoising and VRT exclusion

### VRT video restoration — explicitly excluded

Official upstream: https://github.com/JingyunLiang/VRT

VRT supports video denoising, video deblurring and video super-resolution, but its official README states that the project is released under CC-BY-NC, with most of the project under that license. CC-BY-NC is not permitted for NairoClip's commercial distribution. Therefore VRT code and pretrained checkpoints are excluded from the product candidate pool; do not download, convert, bundle or use them as teacher weights. The fact that some upstream dependencies have MIT or Apache-2.0 licenses does not override VRT's project-level non-commercial restriction.

### SIDD dataset — possible clean retraining source, subject to source-asset audit

Official dataset page: https://abdokamel.github.io/sidd/

The official SIDD page states that the dataset and associated code repositories are under MIT. This is a potentially usable source for a NairoClip-owned image-denoising checkpoint, provided the exact dataset release/files, copyright notices and any embedded third-party assets are pinned and inventoried. Do not infer that a model trained on SIDD alone automatically clears unrelated datasets used by a public checkpoint.

SCUNet's official code repository declares Apache-2.0, but its exact pretrained checkpoint provenance and training-data manifest must be independently pinned before any weight is considered. NAFNet is also not approved as a pretrained checkpoint: a current upstream issue requests explicit clarification of the checkpoint-specific weight license and redistribution scope. A permissive code license is not a substitute for a checkpoint grant.

Decision: prefer an isolated clean retraining evaluation using a permissively licensed architecture and an audited SIDD-only training manifest, rather than importing VRT or assuming an upstream SCUNet/NAFNet checkpoint is cleared. Any new checkpoint must have a documented training manifest, commercial derived-weight grant, exact artifact bytes/SHA-256, true FP16 ONNX compute, and Android/iOS parity. No image/video denoising model binary was downloaded or added in this pass.

Primary evidence:
- VRT's own README identifies CC-BY-NC licensing: https://github.com/JingyunLiang/VRT
- SIDD's official dataset page states MIT: https://abdokamel.github.io/sidd/
- SCUNet official license: https://github.com/cszn/SCUNet/blob/main/LICENSE
- NAFNet checkpoint-scope clarification issue: https://github.com/megvii-research/NAFNet/issues/194


## Fifteenth source group: PP-OCRv6 and Real-ESRGAN exact checkpoint disposition (2026-11-30)

### PP-OCRv6 Small — weight license is now evidenced; training-data chain remains unresolved

Exact candidate pair:
- Detection: https://huggingface.co/PaddlePaddle/PP-OCRv6_small_det
- Recognition: https://huggingface.co/PaddlePaddle/PP-OCRv6_small_rec
- Safetensors alternatives: https://huggingface.co/PaddlePaddle/PP-OCRv6_small_det_safetensors and https://huggingface.co/PaddlePaddle/PP-OCRv6_small_rec_safetensors
- Official model family technical documentation: https://github.com/PaddlePaddle/PaddleOCR/blob/main/docs/version3.x/algorithm/PP-OCRv6/PP-OCRv6.en.md

Both official Hugging Face small model cards explicitly declare Apache-2.0. The small family supports 50 languages including Simplified/Traditional Chinese, English and Japanese, and is positioned for mobile/desktop. The official report gives PP-OCRv6_small 84.1 detection Hmean and 81.3 recognition accuracy on PaddlePaddle's in-house multi-scenario benchmark; these are upstream-reported figures, not NairoClip device results.

**Disposition: CONDITIONAL / NOT PRODUCTION-APPROVED.** The explicit Apache-2.0 model-card declarations resolve the earlier uncertainty about whether there is any weight-level license declaration. They do not resolve the separate training-data chain: the inspected model cards and technical report do not publish a complete source/version/license inventory for the training corpora or a per-source commercial training and derived-weight redistribution matrix. The report describes data-centric optimization and in-house benchmarks but does not supply that rights ledger. Thus the small detector and recognizer remain blocked from the signed NairoClip catalog until the publisher provides a sufficiently complete training-data rights statement or NairoClip trains replacement weights on fully cleared corpora.

For a later artifact review, pin the exact immutable Hugging Face commit for both repositories and all required config/dictionary files; archive Apache-2.0, copyright and notices; compute exact file sizes and SHA-256; inspect the recognizer dictionary and any sidecar licenses; export/validate ONNX with actual FP16 graph computation; and test Chinese/English/Japanese recognition, vertical/rotated text, stylized text, subtitles and editor overlays on Android and iOS. No PP-OCRv6 binaries have been downloaded or added in this review.

### Real-ESRGAN — code license is not a pretrained-weight/data clearance

The official repository's source code declares BSD-3-Clause, and its training guide says the documented training recipe uses DF2K (DIV2K + Flickr2K) and OST. However, an open upstream issue specifically asks whether released pretrained weights may be used commercially and points out unresolved restrictions in DIV2K's academic-research-only terms and OST's ImageNet provenance. The repository's BSD source license does not settle the checkpoint's derived-weight rights.

**Disposition: PRETRAINED WEIGHTS EXCLUDED / ARCHITECTURE-LEVEL RESEARCH ONLY.** Do not use RealESRGAN_x4plus, realesr-general-x4v3, anime checkpoints or converted ONNX derivatives in the commercial product unless exact checkpoint rights and all training data rights are authoritatively resolved. Architecture/code may inform an independently trained implementation only after auditing every reused source file and training component; do not initialize from uncleared ESRGAN/Real-ESRGAN checkpoints or use them as teacher weights. A clean NairoClip checkpoint requires a fully documented commercially cleared dataset and teacher chain.

Primary evidence:
- PP-OCRv6 Small detector card declares Apache-2.0: https://huggingface.co/PaddlePaddle/PP-OCRv6_small_det
- PP-OCRv6 Small recognizer card declares Apache-2.0: https://huggingface.co/PaddlePaddle/PP-OCRv6_small_rec
- PP-OCRv6 technical documentation describes language support and upstream metrics: https://github.com/PaddlePaddle/PaddleOCR/blob/main/docs/version3.x/algorithm/PP-OCRv6/PP-OCRv6.en.md
- Real-ESRGAN source code license: https://github.com/xinntao/Real-ESRGAN/blob/master/LICENSE
- Real-ESRGAN training guide names DF2K + OST: https://github.com/xinntao/Real-ESRGAN/blob/master/docs/Training.md
- Open pretrained-weight and training-data commercial-use question: https://github.com/xinntao/Real-ESRGAN/issues/1015


## Sixteenth source group: point tracking and 3D camera tracking (2026-11-30)

### TAPIR — strongest clean-license point-tracking candidate, conditional on training-data provenance

Official source: https://github.com/google-deepmind/tapnet
Official checkpoint cards: https://huggingface.co/google/tapnet
Official Kubric training source: https://github.com/google-research/kubric

Google DeepMind's official tapnet repository states that all software and released pretrained checkpoints (including TAPIR) are Apache-2.0. The official model card independently declares Apache-2.0 for all TAP-family checkpoints. TAPIR directly addresses user-selected point trajectories across video frames and returns visibility/occlusion estimates, so its task semantics match NairoClip's point-tracking requirement more closely than object-detection or segmentation models. The official repository says TAPIR training is performed on Kubric; Kubric's code repository itself declares Apache-2.0.

**Disposition: CONDITIONAL / NOT PRODUCTION-APPROVED.** The Apache grants for code and checkpoint are explicit, but the exact training-data composition and rights chain for the released TAPIR checkpoint still need a pinned inventory. Kubric's MOVi family includes asset sources such as Google Scanned Objects and Poly Haven HDRIs in some variants; the Kubric generator's Apache code license does not automatically relicense each rendered source asset. Do not assume the checkpoint's Apache declaration alone resolves every third-party data right. Require Google DeepMind/publisher confirmation or a complete Kubric Point Tracking dataset asset manifest with commercial-training and derived-weight redistribution permissions. Also pin the exact checkpoint revision, verify bytes/hashes, convert to ONNX with true FP16 graph compute, and validate interactive query-point latency, long occlusions, camera cuts, multi-point batching and Android/iOS parity. No TAPIR weights were downloaded.

### VGGSfM — pretrained checkpoint explicitly excluded

Official code: https://github.com/facebookresearch/vggsfm
Official checkpoint card: https://huggingface.co/facebook/VGGSfM

The code repository may be reviewed separately under its declared license, but the official Hugging Face checkpoint card explicitly declares CC-BY-NC-4.0. This is a non-commercial license and is not allowed for NairoClip. **Exclude the published VGGSfM weights and all converted derivatives.** Do not use them as teachers or initialize commercial checkpoints from them.

### MapAnything Apache variant — license-compatible, but exceeds the entire model budget

Official code: https://github.com/facebookresearch/map-anything
Commercial variant: https://huggingface.co/facebook/map-anything-apache
Training/data documentation: https://github.com/facebookresearch/map-anything/blob/main/train.md and https://map-anything.github.io/assets/MapAnything.pdf

MapAnything publishes a distinct facebook/map-anything-apache variant whose model card declares Apache-2.0; do not confuse it with facebook/map-anything, whose card declares CC-BY-NC-4.0 and is excluded. The paper identifies the Apache variant's training composition separately and states that dataset-owner approvals were obtained for certain otherwise non-commercial datasets to permit training/model release under a permissive license. However, the current Apache checkpoint repository lists model.safetensors at 4.91 GB. This alone exceeds NairoClip's complete 1.8 GiB installed-app-plus-all-models budget. **Do not download or package this checkpoint.** It may be used as architecture/research reference only; any smaller NairoClip model would need its own fully cleared training data, weight grant, artifact hashes and mobile validation.

### COLMAP — permissive classical SfM fallback/reference, not an AI model

Official source: https://github.com/colmap/colmap

COLMAP describes itself as a general-purpose Structure-from-Motion and Multi-View Stereo pipeline and declares the New BSD license. It is a classical geometry pipeline, not a neural model. It is a potential fallback/reference for camera-pose estimation and bundle adjustment if a compact learned model cannot meet the 1.8 GiB cap. Before reusing code or shipping a linked build, audit its full dependency tree and third-party notices (the project itself calls out Ceres, PoseLib, SiftGPU and VLFeat as relevant third-party works). No COLMAP code or binary was added in this pass.

Primary evidence:
- TAP repository license and checkpoint grant: https://github.com/google-deepmind/tapnet
- TAPIR checkpoint model card: https://huggingface.co/google/tapnet
- Kubric source license: https://github.com/google-research/kubric/blob/main/LICENSE
- Kubric MOVi dataset source asset notes: https://github.com/google-research/kubric/blob/main/challenges/movi/README.md
- VGGSfM checkpoint declares CC-BY-NC-4.0: https://huggingface.co/facebook/VGGSfM
- MapAnything Apache checkpoint size and license: https://huggingface.co/facebook/map-anything-apache/tree/main
- MapAnything dataset composition and model variants: https://map-anything.github.io/assets/MapAnything.pdf
- COLMAP BSD license description: https://github.com/colmap/colmap


### TAPIR artifact-level note

The official Hugging Face file page for tapir_checkpoint_panning.pt reports a 124 MB PyTorch checkpoint and publishes SHA-256 `628611c656b3bd65d4a70fbf5526b62afe82d1b085ce6044685287fb78509daa`. The official README identifies this as the offline TAPIR checkpoint at 256×256, with upstream DAVIS First AJ 58.5%. This is a more capacity-plausible point-tracking candidate than TAPNext++ 512, whose official file page lists 2.53 GB and therefore exceeds the entire NairoClip model budget by itself. The 124 MB figure is the hosting page's rounded display, not a locally measured byte count; NairoClip has not downloaded or independently hashed the file. Preserve the published SHA as a source-side expected hash only until a future controlled artifact acquisition verifies exact bytes, immutable revision, signatures/notices and the full Kubric asset-rights chain.

Evidence: https://huggingface.co/google/tapnet/blob/main/tapir_checkpoint_panning.pt and https://huggingface.co/google/tapnet/blob/main/README.md



## Seventeenth source candidate: SenseVoiceSmall ASR — excluded under NairoClip's license gate (2026-11-30)

Official implementation: https://github.com/QwenAudio/SenseVoice
Official upstream model family: https://huggingface.co/FunAudioLLM/SenseVoiceSmall
Official FunASR model agreement: https://github.com/modelscope/FunASR/blob/main/MODEL_LICENSE
Official model-license clarification and scope discussion: https://github.com/modelscope/FunASR/issues/3715 and https://github.com/modelscope/FunASR/issues/3795

SenseVoiceSmall is functionally relevant to NairoClip's Chinese/English ASR requirement: the official repository says the released Small checkpoint supports Mandarin, Cantonese, English, Japanese and Korean, uses a non-autoregressive architecture, and documents an ONNX export path. NairoClip only needs Chinese and English, so the additional language coverage is not itself a reason to include it. The ModelScope model page currently displays Apache License 2.0 and a rounded 940.02 MB model-size figure, while the official QwenAudio README explicitly says the source repository code is MIT but model weights are separately licensed according to their model card, which links to the FunASR Model Open Source License Agreement. The official FunASR README likewise says pretrained weights are separately licensed and that the model-card license governs.

**Disposition: EXCLUDED from NairoClip's production candidate pool under the current permissive SPDX allowlist; do not download, convert, bundle, or add to the signed manifest.** The applicable upstream weight agreement is a custom FunASR Model Open Source License Agreement v1.1, not Apache-2.0/MIT/BSD/ISC/Zlib. It contains attribution and model-name retention requirements, conduct-based automatic license forfeiture, and an automatic future-revision clause. The text also says the weights are provided for reference and learning purposes, while the SenseVoice maintainers' README contains a clarification that commercial use of the official weights is permitted. This does not make the weight license an OSI-approved permissive license or resolve the exact immutable license text and distribution scope for converted ONNX/quantized artifacts. Public issues continue to ask for fixed-revision clarification of bundling, redistribution, conversion/quantization and training-data obligations. The conflicting ModelScope metadata is not sufficient to override the upstream model card and publisher's own separate-weight-license statement.

The official README reports training at a scale exceeding 400,000 hours, but the inspected sources do not provide a complete version-pinned corpus inventory and per-source rights ledger. This is a second independent unresolved issue; it is not necessary to rely on it for the exclusion decision because the weight-license mismatch already fails NairoClip's gate.

Capacity note: ModelScope's displayed 940.02 MB is a hosting-page rounded figure, not an exact byte count or a verified ONNX/FP16 package size. The official repository documents ONNX export, but that does not prove the resulting graph performs FP16 computation. No SenseVoice checkpoint, ONNX conversion, quantized file or model binary has been downloaded into NairoClip, hashed, tested or admitted.

Keep Chinese/English ASR in scope. Continue searching for a genuinely permissive, immutable, commercially redistributable checkpoint with a clear training-data provenance ledger, or train a NairoClip-owned model from cleared corpora. Do not weaken the license allowlist merely to admit SenseVoiceSmall.

Primary evidence:
- Official SenseVoice README: checkpoint language scope, ONNX export, and explicit separation between MIT code and separately licensed weights: https://github.com/QwenAudio/SenseVoice
- Official FunASR README: pretrained model weights are licensed separately from the MIT toolkit: https://github.com/modelscope/FunASR/blob/main/README.md
- FunASR Model Open Source License Agreement v1.1: https://github.com/modelscope/FunASR/blob/main/MODEL_LICENSE
- Fixed-revision ONNX redistribution/license-scope questions: https://github.com/modelscope/FunASR/issues/3715
- Commercial Android app use, bundling and conversion questions: https://github.com/modelscope/FunASR/issues/3795
- ModelScope model page metadata (Apache label and rounded size, conflicting with upstream's weight-license statements): https://www.modelscope.cn/models/iic/SenseVoiceSmall


## Eighteenth source candidate: X-ASR-zh-en Zipformer2 — promising compact bilingual candidate, conditional (2026-11-30)

Official upstream model card: https://huggingface.co/GilgameshWind/X-ASR-zh-en
Official project source: https://github.com/Gilgamesh-J/X-ASR
Mobile/edge conversion pack reference: https://huggingface.co/OpenASR/xasr-zh-en
Runtime reference: https://github.com/k2-fsa/sherpa-onnx

This is a better task/size fit than SenseVoiceSmall and Qwen3-ASR-0.6B for NairoClip's narrow Chinese+English ASR requirement. The upstream model card explicitly declares Apache-2.0 for the weights, identifies a compact ~0.16B Zipformer2 RNN-T transducer, and provides matched ONNX encoder/decoder/joiner/token groups for 160 ms, 480 ms, 960 ms and 1920 ms streaming chunks. It supports both true streaming and offline decoding. The separate OpenASR repackaging page lists an FP16 .oasr pack at 315 MB, q8_0 at 176 MB and q4_k at 112 MB, with a reported 824 MB FP16 peak RAM on an M1 CPU. Those are publisher-displayed rounded values and third-party repackaging measurements, not NairoClip artifact or Android measurements. Prefer inspecting the upstream ONNX files for NairoClip's existing ONNX Runtime integration rather than adopting the third-party GGUF-backed .oasr runtime without a separate dependency audit.

The upstream model card reports training on approximately one million hours of open-source and collected speech data, but the technical report is marked as forthcoming and the inspected card does not provide a version-pinned corpus inventory, dataset licenses, third-party recording/source rights or a commercial derivative-weight rights matrix. It also describes the release as intended for research, evaluation, demos and deployment experiments; this wording is not treated as a commercial-production grant beyond the explicit Apache-2.0 model declaration, but should be clarified with the publisher. Thus:

**Disposition: CONDITIONAL / PRIORITY FOR FURTHER RIGHTS AND ARTIFACT AUDIT; NOT PRODUCTION-APPROVED.** The model-level Apache-2.0 declaration makes it a stronger candidate than SenseVoiceSmall under NairoClip's permissive allowlist. It is not yet safe to ship until the complete training-data provenance and commercial derived-weight distribution rights are documented and the publisher confirms the intended-use wording does not narrow production commercial use.

Required next gates:
1. Pin immutable upstream repository revision and the exact chosen ONNX chunk group, including encoder, decoder, joiner, tokens, config and any required sidecars.
2. Obtain a complete training-corpus manifest with each dataset/source/version/license, commercial training permission, source recording rights and derivative-weight redistribution grant; obtain written publisher clarification if the deployment-experiments wording is narrower than production use.
3. Download only after the rights gate; recompute exact bytes and SHA-256 locally for every file. The current model card and OpenASR page's rounded package sizes are not exact artifact evidence.
4. Inspect ONNX graph input/output/state contracts and tensor dtypes. Determine whether the upstream ONNX files are FP32 or mixed precision; produce reproducible FP16-compute graphs if supported, not merely FP16 stored weights.
5. Test Chinese, English, code-switching, accents, music/background noise, long-form chunk boundary handling, punctuation, timestamps and streaming state continuity on Android and iOS using identical artifact bytes.
6. Measure peak RAM, latency, thermal behavior and installed footprint on physical target devices. The third-party M1 figures do not predict Android/iOS results.

No X-ASR model binary has been downloaded into NairoClip, hashed locally, converted, integrated or admitted to the signed manifest. Keep the current ASR catalog entry blocked until every gate above closes.

Primary evidence:
- Official X-ASR-zh-en model card: Apache-2.0, 0.16B architecture, training-scale statement, ONNX artifact layout, chunk variants, evaluation and intended-use wording: https://huggingface.co/GilgameshWind/X-ASR-zh-en
- OpenASR pack page: FP16/q8/q4 displayed sizes, memory/RTF claims, conversion lineage and inherited Apache license: https://huggingface.co/OpenASR/xasr-zh-en
- Official X-ASR project source: https://github.com/Gilgamesh-J/X-ASR
- sherpa-onnx runtime: https://github.com/k2-fsa/sherpa-onnx


## X-ASR-zh-en follow-up: upstream confirms in-house training corpus, but no rights ledger (2026-11-30)

A direct upstream maintainer response in X-ASR issue #11 materially sharpens the training-data risk. In response to a public request for the exact list and whether all data are open-source, the maintainer stated on 2026-07-12 that the training mix includes WenetSpeech, LibriSpeech, GigaSpeech, plus approximately 1 million hours of in-house data; at that time the in-house portion was approximately 470,000 hours English and 539,000 hours Chinese. The issue remains open and the reply does not identify the in-house sources, contributors/recording contracts, consent and usage scope, provenance records, license grants, retention/deletion terms, or commercial training and derived-weight redistribution permissions. It also does not provide a per-corpus manifest or clarify whether the three named public corpora account for additional training hours outside the in-house figure. This is direct upstream evidence that a large portion is in-house data, not simply a fully enumerated open dataset collection.

**Disposition remains CONDITIONAL / DO NOT SHIP.** The Apache-2.0 model-card declaration is useful evidence for the published model artifact license, but it does not establish rights to the undisclosed in-house training recordings or a commercial grant from every source/rightsholder. Require a written, auditable rights statement from the model publisher covering the full in-house 1M-hour corpus, including lawful collection/consent, commercial model training, and commercial redistribution/use of the resulting weights and converted derivatives. If the publisher cannot provide it, exclude this checkpoint and train an equivalent Zipformer model on a NairoClip-controlled, fully rights-cleared corpus.

Additional integrity issue: the GitHub project README and Hugging Face artifact card currently publish different values for the same public benchmark table. For example, the GitHub README lists 160 ms LibriSpeech clean WER 3.49 and offline 2.56, while the HF card lists 3.91 and 2.69; the corresponding GigaSpeech/WenetSpeech columns also differ. Both sources label the results as current-release greedy-search evaluations. Until the publisher pins a single evaluation revision, test-set split, metric protocol, and reproducible result artifacts, treat all published benchmark figures as upstream self-reported claims, not a stable verified performance baseline. Do not quote a single number as independently validated.

Primary evidence:
- X-ASR upstream issue #11, question requesting the corpus list and maintainer reply identifying WenetSpeech, LibriSpeech, GigaSpeech and approximately 1M hours in-house data (470K English / 539K Chinese): https://github.com/Gilgamesh-J/X-ASR/issues/11
- GitHub project README benchmark table and report status: https://github.com/Gilgamesh-J/X-ASR
- Hugging Face artifact card benchmark table, model license and report status: https://huggingface.co/GilgameshWind/X-ASR-zh-en


## Clean-room Chinese/English ASR training data feasibility notes (2026-11-30)

The X-ASR checkpoint cannot be cleared from the public evidence currently available. A fallback is to train or fine-tune a NairoClip-owned Zipformer2 checkpoint from a dataset manifest whose individual source licenses permit commercial model training and whose notices/attribution can be shipped.

Potential lower-risk seed corpora identified from publisher/maintainer pages:
- Mozilla Common Voice Scripted Speech 27.0 Chinese (Taiwan): Mozilla Data Collective lists CC0-1.0, ASR task, 2.96 GB. The dataset page also prohibits speaker re-identification and re-hosting/re-sharing the raw dataset. It is a Taiwan Mandarin source, not proof of broad Mainland Mandarin coverage.
- Mozilla Common Voice Scripted Speech 27.0 Chinese (Hong Kong): Mozilla Data Collective lists CC0-1.0, ASR task, 3.43 GB, with the same speaker privacy and no-rehosting restrictions. It is Cantonese/HK speech and must not be treated as Mandarin.
- Mozilla Common Voice Scripted Speech 27.0 English: Mozilla Data Collective lists CC0-1.0, ASR task, 88.43 GB. It is a substantial English source but requires a pinned release download, manifest and per-file validation.
- LibriSpeech: CC-BY-4.0 and approximately 960 hours in the Hugging Face Audio Course dataset summary. It can be considered for commercial training with attribution, but its audiobook/narrated domain does not represent spontaneous video-editing voice input.

Important limitations:
- Correction after expanded Mozilla Data Collective search: Common Voice Scripted Speech 27.0 Chinese (China) exists and is a meaningful Mainland Mandarin candidate. Its official page lists CC0-1.0, 21.40 GB, 852,410 clips and 1,074.96 recorded hours, but only 240.11 hours are validated. It reports 190,406 validated clips, 59,382 invalidated and 602,622 unresolved; the published train/dev/test splits cover 51,172 clips (26.9% of validated clips), with only 29,814 in the train split. The dataset card says 92.3% of validated text sentences are sourced from wiki. Therefore use only after pinned download, clip-level validation, source/consent and no-rehosting restrictions review, speaker-disjoint re-splitting, and a real-world domain coverage assessment. The separate Chinese (China) Spontaneous Speech 5.0 record is only 121.91 KB; it is not representative of the much larger scripted 27.0 release.
- WenetSpeech explicitly says it is available for non-commercial purposes and that copyright in the source audio remains with original YouTube/podcast owners; exclude it from commercial retraining unless separate rights are obtained.
- MAGICDATA Mandarin Read Speech Corpus is explicitly non-commercial/academic-use only; MAGICDATA-RAMC is CC-BY-NC-ND 4.0; exclude both from commercial training.
- A public dataset's CC0/CC-BY metadata is only an initial gate. Pin the exact release, download terms, source-level restrictions, consent/rights provenance, dataset card and content hashes. Do not re-host restricted raw corpora; model training/weight distribution still needs separate legal review for any dataset whose terms or underlying source rights are ambiguous.

This is a clean-room direction, not an approved training recipe and not a claim that these sources alone deliver production-grade Mandarin/English accuracy. A NairoClip-owned checkpoint still needs a measured corpus balance, code-switching coverage, noisy/mobile recording data, domain tests, reproducible training provenance, weight notices, exact artifact hashes and real-device validation.

Primary evidence:
- Mozilla Common Voice dataset policy: language datasets CC0; download via Mozilla Data Collective; speaker identity restriction: https://common-voice.github.io/common-voice-docs/en/datasets/
- Common Voice Chinese (Taiwan) 27.0: CC0-1.0, 2.96 GB, restrictions: https://mozilladatacollective.com/datasets/cmu5wkw5i00c6o107jnm3t51u
- Common Voice Chinese (Hong Kong) 27.0: CC0-1.0, 3.43 GB, restrictions: https://mozilladatacollective.com/datasets/cmu5wp2bp00dgnq07ylmgbnrz
- Common Voice English 27.0: CC0-1.0, 88.43 GB: https://mozilladatacollective.com/datasets
- LibriSpeech license and scale summary: https://huggingface.co/learn/audio-course/en/chapter5/choosing_dataset
- WenetSpeech non-commercial limitation and source-owner copyright statement: https://wenet-e2e.github.io/WenetSpeech/
- MAGICDATA 755h Mandarin corpus non-commercial/academic-only terms: https://www.openslr.org/68/
- MAGICDATA-RAMC CC-BY-NC-ND 4.0: https://www.openslr.org/123/


### Mainland Mandarin Common Voice 27.0 dataset re-check (2026-11-30)

The official Mozilla Data Collective page for Common Voice Scripted Speech 27.0 Chinese (China), dataset ID `cmu5lcunh00qimh078sdd5so8`, declares CC0-1.0 and reports a 21.40 GB archive, 852,410 clips and 1,074.96 recorded hours. Only 240.11 hours are validated; 190,406 clips are validated, 59,382 invalidated and 602,622 unresolved. The current published train/dev/test splits comprise 29,814 / 10,679 / 10,679 clips, respectively, and cover 26.9% of validated clips. The sentence-source breakdown is 92.3% wiki. Raw dataset redistribution is prohibited and speaker re-identification is forbidden. This corrects the earlier incomplete search result that only surfaced the tiny 121.91 KB Chinese (China) Spontaneous Speech 5.0 package.

This 27.0 corpus is a real Mainland Mandarin seed dataset for a NairoClip-owned model, but not a turnkey 1,075-hour clean training set. The 240.11 validated hours and small published training split are the relevant initial quality gate; remaining validated clips can only be considered after clip-level review and a newly constructed speaker-disjoint split. The high wiki-text proportion also means spontaneous dialogue, noisy phone audio, overlapping speech, and creator/editor vocabulary need separate rights-cleared coverage. No dataset has been downloaded and no training has started.

Official dataset record: https://mozilladatacollective.com/datasets/cmu5lcunh00qimh078sdd5so8


### English ASR clean-room corpus feasibility correction (2026-11-30)
- Mozilla Data Collective lists Common Voice Scripted Speech 27.0 English (en) as CC0-1.0, ASR, MP3, 88.43 GB. It also lists Common Voice Spontaneous Speech 5.0 English as CC0-1.0, ASR, MP3, 519.05 MB. These are publisher-listed package sizes, not locally downloaded/verified byte counts. The dataset catalogue result does not expose English validated-hour, speaker-count or split-quality figures, so none are inferred here.
- Common Voice's own 27.0 release announcement reports 42,593 total recorded hours and 29,295 validated hours across 295 languages; this global figure must not be attributed to English alone. The release distinguishes scripted read speech from spontaneous responses; the latter is important for robustness but remains a smaller supplementary source in English.
- Training decision: use pinned Common Voice 27.0 English scripted speech as the primary clean English seed, and evaluate English spontaneous speech as a supplementary domain source after its own file-level rights/quality manifest is checked. Do not treat LibriSpeech as the only English corpus; it is audiobook-domain and CC-BY-4.0 attribution-bearing. Keep the training corpus speaker-disjoint and maintain separate held-out evaluation sets. Do not merge test/evaluation utterances into training.
- The Mainland Mandarin and English Common Voice package sizes (21.40 GB and 88.43 GB respectively) are training-data storage requirements, not app/model payloads and do not count toward the 1.8 GiB installed-app limit. Their training-data download is not authorized by this source record; exact release manifests, data-use terms and local hashes must be captured before any training job.
- Source references: https://mozilladatacollective.com/datasets?q=Common+Voice+Corpus ; https://community.mozilladatacollective.com/commonvoice-27/ ; https://common-voice.github.io/common-voice-docs/en/datasets/
- No English corpus has been downloaded; no training has started; no ASR weights are admitted.


## 2026-12-01 follow-up: new primary-source model and pipeline audit

This update records additional source checks. It does not approve a production model, enable downloads, or alter runtime/catalog behavior.

### Longpipe portrait video matting — strongest new conditional candidate

Primary sources:
- Official ONNX model card: https://huggingface.co/Longpipe/longpipe
- Publisher dataset/licensing ledger: https://longpipe.dev/docs/licensing/
- Publisher weights license: https://github.com/longpipe/longpipe/blob/main/WEIGHTS_LICENSE

The publisher states that both SDK source and pretrained weights are MIT-licensed and identifies weights release v0.0.5. It publishes official ONNX exports and a manifest containing tensor shapes, SHA-256 and PyTorch parity checks. The matting output is a true soft alpha tensor (not a binary object mask). Five tiers are listed from 3.6 MB (xs/small) to 29.2 MB (xl), with portrait and landscape graphs; the published inputs are NCHW float32, so this is not yet a NairoClip FP16-compute artifact. The model card reports P3M-10K validation alpha quality and documents temporal-stability support using optical flow.

The publisher's data ledger names P3M-10K (MIT), AISegment Matting Human datasets (MIT), COCO (CC BY 4.0), OpenImages (CC BY 4.0), Z-Image synthetic images (Apache-2.0), a Prolific-collected webcam-video dataset with explicit informed participant consent and private/deleted raw recordings, BiRefNet (MIT) pseudo-labels, and EfficientNet-Lite (Apache-2.0) initialization. This is materially more complete than the previously reviewed matting sources and makes Longpipe the priority matting candidate for exact rights verification.

**Disposition: CONDITIONAL / PRIORITY CANDIDATE; NOT LOCKED.** Remaining gates: independently pin the exact v0.0.5 ONNX files and published SHA-256 values; verify the full text/revision of every dataset and teacher license, including COCO/OpenImages attribution obligations, AISegment source asset terms and the BiRefNet teacher checkpoint/data lineage; confirm the Prolific consent scope covers commercial derivative model weights and redistribution; verify that the publisher's MIT weight grant covers all mirrored ONNX files; reproduce PyTorch parity; convert and audit true FP16-compute ONNX; then run Android/iOS identical-byte quality, latency, RAM and temporal-stability tests. Do not substitute Longpipe's browser/WebGPU speed claims for native mobile measurements. No Longpipe file has been downloaded or added to NairoClip.

### NAFNet-SIDD image denoise — conditional weight-level lead

Primary sources:
- Model card and checkpoint provenance: https://huggingface.co/LibreYOLO/LibreNAFNetl-restore-sidd
- Model NOTICE: https://huggingface.co/LibreYOLO/LibreNAFNetl-restore-sidd/blob/main/NOTICE
- NAFNet upstream: https://github.com/megvii-research/NAFNet

A published NAFNet-SIDD width-64 checkpoint is described as unchanged learned parameters repackaged with metadata only. The publisher declares MIT for the weights, identifies NAFNet code as MIT and BasicSR-derived utilities as Apache-2.0, and identifies SIDD as the training dataset under MIT. The publisher reports the upstream SIDD sRGB validation figure of PSNR 40.3045 dB / SSIM 0.9614, but this is not an independent NairoClip benchmark.

**Disposition: CONDITIONAL / IMAGE-DENOISE LEAD ONLY; NOT LOCKED.** It is a still-image denoiser, not video temporal denoise. Before use, independently verify the original NAFNet checkpoint identity and weight grant, the exact SIDD release and source-file rights, the MIT/Apache notices, exact checkpoint bytes/hash, and reproducibility of the reported metric. Export to a mobile ONNX graph and verify true FP16 computation, quality parity and Android/iOS resource use. The surfaced repackaged checkpoint is not yet a verified NairoClip artifact. No file downloaded.

### Track-On / Track-On2 point tracking — not admitted

Primary sources:
- Official implementation and training README: https://github.com/gorkaydemir/track_on
- Dataset preparation record: https://github.com/gorkaydemir/track_on/blob/main/dataset/README.md
- Track-On2 DINOv2 alternative: https://github.com/MaximilianToelle/track_on2_stream
- Kubric MOVi dataset description: https://github.com/google-research/kubric/blob/main/challenges/movi/README.md

Track-On is a technically relevant online point tracker with frame-by-frame memory and reported strong point-tracking benchmarks. However, the current official Track-On releases use a DINOv3 backbone whose pretrained weights are explicitly excluded from the released checkpoint because of licensing restrictions and require separate gated access. The Track-On2 DINOv2 variant avoids that particular backbone issue, but its training depends on Kubric MOVi-F; the exact MOVi-F asset and source-data rights ledger for the checkpoint is not established by the model repository. The available MOVi-F-derived dataset record also documents CC-BY-SA assets in its Kubric asset catalogue, which is outside NairoClip's dataset allowlist.

**Disposition: NOT SELECTED / BLOCKED.** Do not use the DINOv3 variant. Do not admit the DINOv2 variant unless the exact training-data asset ledger proves that no CC-BY-SA or otherwise disallowed assets entered the checkpoint. The MIT code license alone does not clear the weights. No Track-On files downloaded.

### 3D camera tracking — COLMAP remains a separate classical pipeline candidate

Primary sources:
- COLMAP source and BSD license statement: https://github.com/colmap/colmap
- Official feature overview: https://colmap.github.io/
- Dependency/build manifest: https://github.com/colmap/colmap/blob/main/vcpkg.json

COLMAP provides incremental Structure-from-Motion that recovers camera poses and sparse 3D structure from ordered or unordered image collections. Its own library is BSD-3-Clause, but the project explicitly warns that third-party dependencies are separately licensed and may affect the resulting build. It is not a neural model and does not count as a downloaded model artifact.

**Disposition: CONDITIONAL PIPELINE REFERENCE; NOT INTEGRATED.** Evaluate a minimal headless C++ build for Android arm64 and iOS arm64, pin and audit every enabled dependency and notice, and measure solve time/memory on real mobile devices. Keep 3D camera pose estimation distinct from 2D user-selected point tracking and monocular depth estimation. No COLMAP source or binary has been added to NairoClip.

### Video denoise and super-resolution follow-up

ViDNet's published pretrained models are trained on five-frame grayscale clips extracted from DAVIS and Vimeo-90K, and the repository currently documents Windows 10/11 plus PyTorch requirements. Its training-data commercial rights and a supported mobile FP16 export have not been established. Keep it unapproved; do not use its reported benchmark numbers as NairoClip acceptance evidence.

No new video denoising or super-resolution checkpoint passed the complete commercial training-data and mobile-artifact gates in this pass. Preserve the capabilities and continue clean-room/permissively sourced research rather than accepting a code-only permissive license.

**Batch status remains unchanged:** no production model set is approved; no model or corpus binary has been downloaded into NairoClip; no final FP16 artifacts, signed manifest, exact aggregate installed footprint or Android/iOS batch validation results exist.


## 2026-12-02 continuation — new source findings and hard exclusions

This is an append-only source audit for the independent AI model/runtime track. It does not change the production catalog, admit a candidate, download a binary, or authorize training. The mandatory commercial-use, data-rights, true-FP16, Android/iOS byte-identity and 1.8 GiB gates above remain unchanged.

### DPDFNet speech enhancement — strong technical lead, checkpoint excluded

Primary sources:
- Official implementation and Apache-2.0 project: https://github.com/ceva-ip/DPDFNet
- Official model card / checkpoint license and file listings: https://huggingface.co/Ceva-IP/DPDFNet
- Official DPDFNet paper, training section: https://ceva-ip.github.io/DPDFNet/paper/DPDFNet.pdf
- Microsoft DNS Challenge source-data license inventory: https://github.com/microsoft/DNS-Challenge

DPDFNet is a technically strong causal speech-enhancement family with 16 kHz and 48 kHz ONNX/TFLite variants. Its paper reports competitive results on its own multilingual low-SNR evaluation set; these are upstream results, not NairoClip measurements. The official paper says training used DNS4, approximately 4,000 hours of Multilingual LibriSpeech, DPCRN processing to clean speech, and noise clips from MUSAN and FSD50K. The official DNS Challenge inventory identifies mixed source terms, including ODbL and CC-BY-SA 3.0 material (among other licenses). Those terms are outside NairoClip's accepted training-data allowlist. The teacher/processed-target lineage and every underlying corpus also need clearance.

**Disposition: EXCLUDE THE PUBLISHED CHECKPOINT; ARCHITECTURE REFERENCE ONLY.** The Apache-2.0 model/code declaration does not override training-data and teacher provenance. Do not bundle the published DPDFNet checkpoint or its ONNX/TFLite derivatives. A clean-room NairoClip implementation/training run may be investigated only if it uses a fully itemized CC0/otherwise-approved corpus, no uncleared DPCRN teacher or pseudo-labels, and independently documented training code/dependency rights. No DPDFNet artifact was downloaded.

### DeepFilterNet3 and GTCRN — training-data gate remains failed

Primary sources:
- DeepFilterNet: https://github.com/Rikorose/DeepFilterNet
- GTCRN: https://github.com/Xiaobin-Rong/gtcrn
- DNS Challenge data-source inventory: https://github.com/microsoft/DNS-Challenge

DeepFilterNet3's upstream weight/code declaration is permissive, but its published training recipe uses the full multilingual DNS4 dataset plus PTDB and VCTK. GTCRN's released weights likewise identify DNS3 and VCTK-DEMAND. The DNS Challenge itself explains that constituent datasets retain their original terms and lists ODbL and CC-BY-SA sources. VCTK also has its own ODC-By terms. These mixed terms do not satisfy the current allowlist, and a checkpoint-level MIT/Apache label cannot cure the upstream data restrictions.

**Disposition: DO NOT SHIP THE PUBLISHED CHECKPOINTS.** Keep both out of the production model manifest. Do not infer commercial rights from a code or weight license alone. A separately trained NairoClip speech denoiser remains possible using cleared CC0 speech plus synthetic noise/RIR augmentation, with no restricted teacher.

### Longpipe video matting — AISegment asset provenance is a concrete blocker

Primary sources:
- Longpipe official licensing statement: https://longpipe.dev/docs/licensing/
- Longpipe official model card and ONNX release notes: https://huggingface.co/Longpipe/longpipe
- AISegment dataset's own README: https://github.com/aisegmentcn/matting_human_datasets

Longpipe's publisher declares MIT for its code and released weights, lists P3M-10k, AISegment, COCO, OpenImages, Z-Image synthetic data, Prolific participant video and BiRefNet pseudo-labels. P3M-10k has a separately published MIT dataset release agreement. However, AISegment's own README says its 34,427 source images originate from Flickr, Baidu and Taobao, while the surfaced repository-level MIT label does not provide an itemized per-image license/rightsholder ledger for those underlying photographs. A dataset repository license is not, by itself, evidence that the dataset publisher owns or can sublicense every third-party photograph. The Prolific consent description also needs the exact participant grant checked for commercial product use and derived-weight distribution.

**Disposition: CONDITIONAL LEAD REMAINS BLOCKED; NOT SELECTED.** Longpipe's MIT weight declaration and ONNX parity information are useful, but AISegment per-image rights and participant-consent scope are not cleared. Do not download or ship the Longpipe checkpoint unless the publisher supplies evidence covering these gaps, or a future clean-room checkpoint omits the uncleared sources and teachers. No binary downloaded.

### Real-ESRGAN super-resolution — published training recipe not cleared

Primary sources:
- Official training guide: https://github.com/xinntao/Real-ESRGAN/blob/master/docs/Training.md
- Official source repository: https://github.com/xinntao/Real-ESRGAN

The official recipe uses DF2K (DIV2K + Flickr2K) and OST, and initializes the first training stage from a pretrained ESRGAN model. The reviewed sources do not establish a complete, pinned commercial training/derived-weight rights ledger for every source image and the ESRGAN initialization checkpoint. The code's BSD-3-Clause license is not a substitute for those rights.

**Disposition: EXCLUDE PUBLISHED REAL-ESRGAN WEIGHTS AND DERIVATIVES.** The architecture may be studied, but no pretrained checkpoint or teacher may enter a NairoClip training lineage until all source rights are documented. Image SR and temporal video SR remain without a production-approved checkpoint.

### Model-free tracking route — promising engineering path, not a model selection

Primary sources:
- OpenCV license: https://opencv.org/LICENSE/
- OpenCV optical-flow API: https://docs.opencv.org/4.x/dc/d6b/group__video__track.html
- COLMAP license and dependency warning: https://colmap.github.io/license.html

OpenCV 4.5.0 and newer is Apache-2.0. Its pyramidal Lucas–Kanade sparse optical-flow API can propagate explicitly user-selected points without any pretrained model or training dataset. A production implementation can combine forward/backward flow consistency, feature quality, local affine checks, occlusion/lost-point state, and user reinitialization. This is a classical CV pipeline, not an AI checkpoint; it may satisfy the user-selected multi-point tracking feature if quality and device tests meet the agreed bar.

For 3D camera tracking, a sparse SfM pipeline can be built from feature matching, essential-matrix estimation, pose recovery, triangulation and bundle adjustment. COLMAP is BSD-3-Clause but explicitly warns that dependencies have separate licenses. A minimal NairoClip implementation using the already-approved OpenCV runtime primitives is a potential route; no COLMAP dependency or binary is approved by this note.

**Disposition: ENGINEERING ALTERNATIVE TO INVESTIGATE; NOT YET ACCEPTED.** Keep 2D selected-point tracking, 3D camera pose solving and monocular depth estimation as three separate capabilities. Do not create fake neural model IDs for classical algorithms. Validate accuracy, occlusion recovery, drift, rolling-shutter behavior, solve time, memory and thermal stability on real Android/iOS devices before product acceptance.

### Roboflow trackers — not a substitute for user-selected point tracking

Primary sources:
- https://github.com/roboflow/trackers

The library provides Apache-2.0 implementations of multi-object trackers such as SORT/ByteTrack/OC-SORT. It is detection-box/object-ID tracking, not dense point trajectory tracking for user-selected feature points. Its documented MOT17 dataset is CC-BY-NC-SA 3.0, outside the dataset allowlist. Do not substitute this library or MOT17-trained artifacts for TAPIR/TAPNext-style user-selected point tracking. The source code may be reviewed independently if no restricted data/checkpoint is used.

**Disposition: NOT SELECTED FOR THE REQUIRED POINT-TRACKING FEATURE.**

### PP-OCRv6, SIDD/NAFNet, depth and ASR — no gate change

- PP-OCRv6 Small remains blocked pending complete training-data and dictionary/sidecar rights, exact artifact verification, FP16 graph conversion and mobile parity.
- SIDD is a promising MIT-licensed still-image denoising dataset source, but a clean NairoClip-trained checkpoint has not been trained; the NAFNet-SIDD repackaged checkpoint remains unverified for the full original weight and data lineage.
- Depth Anything V2 Small and Longpipe remain unapproved until their complete training-source and derived-weight rights are evidenced.
- X-ASR-zh-en remains blocked by its undisclosed in-house corpus rights. Clean-room bilingual Zipformer2 training on pinned, cleared Mandarin/English data remains a possible build path, not an existing model.

### 2026-12-02 disposition

No new model has passed every legal, technical, mobile and capacity gate. No production model is selected by this update. No model or dataset binary was downloaded; no training or FP16 conversion was performed; no exact installed footprint or Android/iOS batch test is claimed. The complete model set remains fail-closed. Continue source research and rights verification; do not merge PR #33 or alter PR #32 as part of this audit.


### DAViD synthetic human depth / alpha — technically relevant, not admitted

Primary sources:
- Microsoft DAViD repository and dataset license: https://github.com/microsoft/DAViD
- Relative-depth model card: https://github.com/microsoft/DAViD/blob/main/model_cards/depth_model.md
- Multi-task depth/normal/soft-foreground model card: https://github.com/microsoft/DAViD/blob/main/model_cards/multi_task_model.md
- Official project/paper page: https://microsoft.github.io/DAViD/

DAViD is a useful technical discovery because it releases MIT-licensed ONNX models for human-centric relative depth, soft foreground segmentation and surface normals, trained from synthetic human imagery. The associated SynthHuman dataset has about 298,008 rendered samples with alpha, depth, normals and camera intrinsics. However, the dataset is explicitly licensed CDLA-2.0, which is not in NairoClip's current dataset allowlist. The released depth model is human-only and relative-depth (not general scene/metric depth); the model card lists Base at 428.42 MB and Large at 1,314.13 MB, while the multi-task Large model is 1,316.66 MB. Those are publisher display sizes, not downloaded exact bytes. The model cards also state a pretrained backbone is used, so its exact initialization lineage must be separately pinned.

**Disposition: NOT SELECTED UNDER CURRENT POLICY.** Do not ship the released DAViD weights or train on SynthHuman unless the dataset license is explicitly reviewed and added to the approved dataset policy by the user/legal review, and the pretrained-backbone rights are fully established. Do not confuse human-relative depth with general scene depth or assume the 1.3 GB multi-task model can fit alongside the rest of the NairoClip model set. Its architecture and synthetic-data methodology may be studied without copying the checkpoint or restricted dataset.

### OCR model-family follow-up — smaller tiers do not resolve provenance

Primary sources:
- Official PaddleOCR model catalogue: https://www.paddleocr.ai/main/en/version3.x/module_usage/text_recognition.html
- Official PP-OCRv6 repository: https://github.com/PaddlePaddle/PaddleOCR
- Official PP-OCRv6 Small ONNX repositories: https://huggingface.co/PaddlePaddle/PP-OCRv6_small_det_onnx and https://huggingface.co/PaddlePaddle/PP-OCRv6_small_rec_onnx

The official catalogue now documents PP-OCRv6 Tiny and Small recognition tiers (about 4.4 MB and 20.4 MB respectively in the publisher's table) and reports PP-OCRv6 Small recognition accuracy of 81.3% on its internal multi-scenario evaluation set. The same documentation explicitly warns that PP-OCRv6 metrics use an internal evaluation set and are not directly comparable to PP-OCRv5/v4 general evaluation results. The smaller model tier helps capacity planning but does not resolve the missing complete training-data/rightsholder ledger or the dictionary/sidecar provenance. Do not treat the published metric as an independent benchmark.

**Disposition: PP-OCRv6 Small remains blocked; Tiny is not promoted as a replacement.** Keep the exact detector/recognizer and dictionary group fail-closed until all provenance and mobile quality gates clear. No OCR artifact downloaded.


### NAFNet-SIDD clean-room still-image denoiser — strongest new training path

Primary sources:
- Official NAFNet implementation and MIT source: https://github.com/megvii-research/NAFNet
- Official SIDD dataset page and MIT declaration: https://abdokamel.github.io/sidd/index.html
- Official NAFNet SIDD training instructions: https://github.com/megvii-research/NAFNet/blob/main/docs/SIDD.md
- Exact official width-32 SIDD training configuration: https://github.com/megvii-research/NAFNet/blob/main/options/train/SIDD/NAFNet-width32.yml

This is materially stronger than adopting the third-party NAFNet-SIDD checkpoint. The official SIDD site states that the dataset and associated code repositories are MIT-licensed. The official NAFNet SIDD training configuration specifies the NAFNet width-32 architecture, uses paired SIDD noisy/ground-truth crops, and explicitly sets both `pretrain_network_g: ~` and `resume_state: ~`; this is a from-scratch training configuration with no pretrained generator checkpoint or teacher dependency. The upstream NAFNet repository is MIT, while the referenced BasicSR-derived training components are separately permissively licensed and must be pinned/audited with the build environment.

**Disposition: PREFERRED CLEAN-ROOM TRAINING ROUTE FOR STILL-IMAGE DENOISE; NOT A SELECTED/BUILT MODEL YET.** Use the official MIT SIDD release and the official NAFNet width-32 architecture/config as a starting point, but create a NairoClip-owned training run with a pinned SIDD revision, per-file manifest/hashes, speaker/subject/privacy-safe handling, audited MIT/Apache dependencies, fixed train/validation/test splits, and no imported third-party checkpoint. Then export a shared Android/iOS ONNX artifact, verify actual FP16 graph computation, and benchmark against SIDD and independent real-phone footage. The official checkpoint and third-party LiteRT conversion are not the NairoClip artifact and are not approved by this entry. This path covers still-image denoise only; it does not solve temporal video denoise. No SIDD data or model binary was downloaded and no training was started.

### Video denoise remains a separate unresolved task

Do not extend the still-image SIDD/NAFNet result to video denoising by simply processing frames independently. Temporal video denoise requires motion-aware temporal consistency and explicit tests for ghosting, detail loss, occlusion/disocclusion, scene cuts and flicker. Published ViDNet weights remain excluded pending complete DAVIS/Vimeo-90K rights and mobile FP16 support. A clean temporal model may be trained from procedurally generated, rights-cleared video sequences, but the synthetic asset/source ledger and generalization to real mobile footage must be established before it can be selected.


### CC0-trained SISR family: NERVE / HEART / PULSE — strongest new image-SR provenance lead, not yet admitted

Primary sources:
- NERVE model card and release files: https://huggingface.co/Phips/NERVE
- HEART model card and release files: https://huggingface.co/Phips/HEART
- PULSE model card and release files: https://huggingface.co/Phips/PULSE
- LUCID CC0 training corpus: https://huggingface.co/datasets/Phips/lucid-cc0-v2
- High-complexity 512px corpus: https://huggingface.co/datasets/Phips/lucid-cc0-v2-hc-512
- Upstream PxHere terms: https://pxhere.com/en/terms

This is the strongest new still-image super-resolution source trail found in this pass. The publisher states that NERVE and HEART released checkpoints were trained only on LUCID CC0 v2 HC 512; PULSE states its pretrains use curated CC0/public-domain images. The LUCID dataset card declares CC0-1.0 and traces its source images to the PxHere dataset, which also declares CC0-1.0. The upstream PxHere terms say images are released CC0 and commercial use is permitted, but explicitly warn that identifiable-person publicity/privacy rights and third-party rights (including trademarks/property rights) may still require separate clearance. Therefore a CC0 dataset label alone is not a complete model-release/personality-rights clearance for every image.

Technical comparison from the publisher's BODY suite report (upstream results, not NairoClip measurements): NERVE is about 1.80M parameters and has a dynamic ONNX path plus ncnn FP16 files; its model card says CoreML and actual on-device Android/iOS benchmarks have not been tested. HEART is about 16.68M parameters and reports stronger image-SR quality than NERVE, but its own documentation positions it as a desktop/workstation tier, and CoreML/mobile device performance is not tested. PULSE is much smaller but explicitly trades quality for size/speed. These are still-image SISR models; none is a temporal video-SR model.

**Disposition: PRIORITY SOURCE/TECHNICAL LEAD; NOT A FINAL MODEL.** Do not silently admit the published weights. First pin exact model/dataset revisions and all hashes; obtain or build a source-image manifest linking each used PxHere image ID to the platform CC0 grant; exclude identifiable persons without adequate model releases and images with unresolved trademarks/property rights; verify the dataset processing pipeline and all architecture/training dependencies; then convert one chosen variant to a single true-FP16-compute ONNX artifact and test that identical file on Android and iOS. Compare NERVE and HEART quality/runtime on the same NairoClip test suite before deciding. No NERVE/HEART/PULSE files or dataset shards downloaded.

### Temporal video denoise / video super-resolution — newly checked public datasets remain blocked

Primary sources:
- PVDD paper and dataset release: https://journal.hep.com.cn/fcs/EN/10.1007/s11704-025-50966-0 and https://github.com/Marinyyt/PVDD
- FastDVDnet repository: https://github.com/m-tassano/fastdvdnet
- UVG dataset terms: https://ultravideo.fi/dataset.html
- DOVE-VSR training data instructions: https://github.com/zdyshine/DOVE-VSR
- OpenVid-1M dataset card: https://huggingface.co/datasets/ad1t7a/OpenVid-1M

PVDD is technically relevant because it provides 200 noisy/clean dynamic-video pairs in sRGB and RAW and a recent video-denoising network, but its paper describes the data/code as released for research and the public repo does not provide a clear commercial dataset grant. FastDVDnet code is MIT in the primary repository, but the README says its sequences are Copyright GoPro 2018 and does not establish a commercial training grant for those videos. The UVG 4K video dataset is explicitly CC-BY-NC and is excluded. DOVE-VSR's HQ-VSR training corpus is extracted from OpenVid-1M; OpenVid-1M's card requires users to follow upstream source licenses and explicitly identifies CelebvHQ as unknown, so a blanket CC-BY-4.0 label does not clear all source videos.

**Disposition: DO NOT USE THESE PUBLISHED DATASETS/CHECKPOINTS FOR COMMERCIAL TRAINING OR SHIPPING.** Continue with a rights-cleared synthetic temporal-video corpus or obtain explicit commercial permissions for every upstream video. No PVDD, FastDVDnet, UVG, OpenVid or DOVE artifacts downloaded.



## 2026-12-02 continuation — depth teacher chain, matting datasets, NERVE license correction

### ZipDepth — explicitly excluded despite MIT code and mobile-oriented checkpoint

Primary sources:
- Official repository / training / mobile export: https://github.com/fabiotosi92/ZipDepth
- Official v1.0 release and exact training file list: https://github.com/fabiotosi92/ZipDepth/releases/tag/v1.0
- Official paper: https://arxiv.org/abs/2607.08771

ZipDepth is technically attractive: 6.1M parameters, a dedicated NPU-friendly checkpoint, ONNX export, and a mobile deployment route. The official repository code is MIT. However, its README explicitly states that training used knowledge distillation from Depth Anything V2 Large to create pseudo-depth labels for approximately 14.1 million images across 17 domains (ACDC, ADE20K, BDD100K, Cityscapes, COCO, DrivingStereo, Flickr1024, Gated2Depth, GoogleLandmarks, HRSI, HoloPix50K, Mapillary, MegaDepth, Object365, OpenImagesv7, SA-1B and Trans10K). The DA V2 Large teacher is explicitly CC-BY-NC-4.0 in its official model license, and the source datasets have mixed and separately applicable terms. The public training file list does not grant rights to the source images or teacher-generated labels.

**Disposition: EXCLUDE THE RELEASED ZIPDEPTH CHECKPOINT AND ITS DERIVATIVES.** Its MIT source-code license does not cure the non-commercial teacher lineage or mixed 17-dataset rights. Do not ship the official checkpoint, use its pseudo-labels, or claim its training data as commercially cleared. A fresh model could reuse only the independently audited architecture after training from scratch on a fully cleared dataset with no DA V2 teacher or other restricted teacher; that would be a new NairoClip model and require fresh training/validation. No ZipDepth artifact downloaded.

### NERVE image super-resolution — correct the license record and keep blocked on source-image rights

Primary sources:
- Official model card and checkpoint files: https://huggingface.co/Phips/NERVE
- Official model LICENSE: https://huggingface.co/Phips/NERVE/blob/main/LICENSE
- Official LUCID CC0 HC 512 dataset card: https://huggingface.co/datasets/Phips/lucid-cc0-v2-hc-512
- Original AISegment source README (relevant to matting, not NERVE): https://github.com/aisegmentcn/matting_human_datasets

**License correction:** the NERVE model repository metadata and checked LICENSE file declare **Apache-2.0**, not MIT. Use Apache-2.0 for the model code/weights unless a specific file in the release declares a different license. The LUCID HC 512 dataset card declares CC0-1.0. The publisher documents dynamic ONNX and ncnn conversion, and says ONNX Runtime/ncnn parity has been checked; CoreML and other runtimes are described as expected but untested. The repository listing is approximately 265 MB in total, which is not the size of a single production checkpoint; exact artifact sizes must be obtained per file and hash.

The CC0 dataset declaration is useful, but a release-wide CC0 label still does not establish that every source image is free of third-party privacy, publicity, trademark, property or other rights. The exact image manifest and upstream source rights have not yet been audited. The earlier report's claim that this was a model-level MIT license is superseded by this correction.

**Disposition: PRIORITY TECHNICAL LEAD; NOT SELECTED.** Do not bundle until the image-level source manifest and rights are verified, exact 2x/4x ONNX/ncnn files and SHA-256 are pinned, and NairoClip confirms real Android and iOS execution using identical bytes. The publisher's ncnn FP16 files do not by themselves prove true FP16 computation across the entire graph or CoreML parity.

### AISegment / Longpipe matting — upstream README confirms the source-rights gap

Primary sources:
- AISegment dataset upstream README: https://github.com/aisegmentcn/matting_human_datasets
- Longpipe's own licensing page: https://longpipe.dev/docs/licensing/

The AISegment upstream README says its 34,427 portrait images originate from Flickr, Baidu and Taobao, with face detection/cropping and alpha annotation. Its repository contains a LICENSE file, but the README does not provide an itemized image-level source license/rightsholder/consent manifest for those third-party photographs. Longpipe's licensing page lists AISegment as MIT and separately says its weights are MIT. The source repository's MIT label alone does not prove that the dataset publisher can grant MIT rights in every original photograph, nor does it document model-training consent for every identifiable subject.

**Disposition: LONGPIPE RELEASED WEIGHTS REMAIN BLOCKED.** The exact upstream rights gap is now documented rather than inferred. Require a source-image manifest and evidence of sublicensing/consent, or train a new NairoClip matting model using only a fully cleared dataset and consented synthetic/commissioned footage. No Longpipe/AISegment files downloaded.

### BackgroundMattingV2 — code is MIT, but its training data is not cleared for NairoClip

Primary sources:
- Official BackgroundMattingV2 repository: https://github.com/PeterL1n/BackgroundMattingV2
- Official training documentation and data list: https://github.com/PeterL1n/BackgroundMattingV2/blob/master/documentation/training.md
- Official license: https://github.com/PeterL1n/BackgroundMattingV2/blob/master/LICENSE

The source code is MIT. Its official training recipe, however, includes VideoMatte240K, Distinctions-646, Adobe Image Matting, DVM Background Set, a background set of 8,000 images crawled from Google and Flickr (not published), COCO, YouTubeVIS 2021 and Supervisely Person. The documentation tells users to contact the Distinctions-646 and Adobe Image Matting authors to acquire those image datasets. The repository does not establish one blanket commercial redistribution/training grant for this entire mixed-source corpus.

**Disposition: DO NOT ADOPT THE PUBLISHED CHECKPOINT OR REPRODUCE THE PUBLISHED TRAINING MIX.** The MIT code is reusable as an architecture reference only after dependency review. A new NairoClip model must use a fully rights-cleared training set and independently generated labels/teachers. This does not override the earlier RVM GPL-3.0 exclusion.

### Depth training-data fallback — Hypersim is not in the current allowlist

Primary source:
- Hypersim official dataset/repository license information: https://github.com/apple/ml-hypersim

Hypersim provides high-quality synthetic RGB/depth pairs, but its published license is CC-BY-SA 3.0. This is a share-alike license and outside the current NairoClip approved dataset allowlist. Do not use it for NairoClip training unless the user explicitly changes the licensing policy after legal review. It is not a substitute for a CC0 or independently commissioned synthetic depth corpus.

### Updated disposition

- ZipDepth: excluded due to Depth Anything V2 Large teacher (CC-BY-NC) and mixed 17-domain source data.
- NERVE: Apache-2.0 model, CC0-labeled data; source-image rights and exact artifact/dual-platform validation remain open. Priority lead only.
- Longpipe: blocked by AISegment source-image rights/consent evidence gap.
- BackgroundMattingV2: MIT code only; published training data mix not cleared.
- Hypersim: CC-BY-SA 3.0, outside current dataset allowlist.
- No new model is approved by this update. No model/data binaries downloaded, no training or conversion performed, and no Android/iOS test or exact aggregate footprint is claimed.


### Clean-room bilingual ASR route — Common Voice 27 + Zipformer2 + sherpa-onnx

Primary sources:
- Mozilla Common Voice dataset access/licensing: https://common-voice.github.io/common-voice-docs/en/datasets/
- Mozilla Common Voice data rights / CC0 explanation: https://common-voice.github.io/common-voice-docs/en/datasets/data-rights/
- Mozilla Data Collective Common Voice 27 catalogue: https://commonvoice.mozilla.org/en/datasets
- k2-fsa/icefall source and Apache-2.0 license: https://github.com/k2-fsa/icefall
- Official Zipformer2 architecture: https://github.com/k2-fsa/icefall/blob/master/egs/librispeech/ASR/zipformer/zipformer.py
- sherpa-onnx source, Apache-2.0 and Android/iOS support: https://github.com/k2-fsa/sherpa-onnx

Mozilla's current dataset documentation says Common Voice language datasets are CC0-1.0, and the Common Voice 27 catalogue lists Chinese (China) scripted speech as CC0-1.0. The data-rights page says released recordings and sentences are CC0, while requiring users not to attempt to identify speakers. The 27.0 Chinese (China) scripted corpus is listed at 21.40 GB; this is a training-corpus download size, not an installed model size. Exact English 27.0 corpus version, archive hash, accepted split and size must be pinned before training.

The Zipformer2 architecture and icefall training code are Apache-2.0. sherpa-onnx is Apache-2.0 and supports local streaming/non-streaming ASR on Android and iOS. The official exporter supports FP16 ONNX streaming components. These establish a permissive code/runtime route, not a pre-trained checkpoint that is automatically suitable: previous bilingual Zipformer2/X-ASR weights remain blocked by their original training-data lineage and must not be reused.

**Disposition: PREFERRED CLEAN-ROOM BILINGUAL ASR TRAINING ROUTE; NOT A COMPLETED OR SELECTED MODEL.** Train a new Mandarin + English Zipformer2 from scratch or with only independently cleared initialization; use pinned CC0 Common Voice 27 corpora, maintain the no-speaker-identification constraint, and document each release, split, checksum, transcript normalization, tokenizer/BPE vocabulary and any supplementary corpus. Evaluate Mandarin simplified-script punctuation, code-switching, numbers/names, noisy mobile audio, long-form speech and WER/CER. Export a single shared ONNX model set for Android/iOS, test true FP16 compute and measure the total tokenizer/model/runtime footprint. Common Voice alone may not deliver flagship transcription quality; do not add WenetSpeech, GigaSpeech, LibriSpeech or any other corpus until its exact data rights are separately cleared. No Common Voice data downloaded, no model trained, and no ASR artifact selected.

### 2026-12-02 ASR disposition

- Existing X-ASR-zh-en published weights remain blocked; do not reuse them.
- Existing Whisper, MMS, SenseVoice and other third-party weights are not admitted by this route.
- The approved direction is a new NairoClip bilingual Zipformer2 trained on pinned CC0 Mandarin/English Common Voice releases, with Apache-2.0 icefall/sherpa-onnx code/runtime, subject to full corpus/tokenizer/build audit and quality/device validation.


### OCR / video matting / video denoising follow-up — 2026-12-02

Primary sources:
- OpenOCR upstream README and license: https://github.com/Topdu/OpenOCR
- UniRec40M dataset card and training instructions: https://huggingface.co/datasets/topdu/UniRec40M
- Oxford VGG SynthText official terms: https://www.robots.ox.ac.uk/~vgg/data/scenetext/
- SynthText generator repository: https://github.com/ankush-me/SynthText
- TextRecognitionDataGenerator: https://github.com/Belval/TextRecognitionDataGenerator
- NVIDIA OCR-Synthetic-Multilingual-v1 dataset card: https://huggingface.co/datasets/YuanHo/OCR-Synthetic-Multilingual-v1
- SynHairMan dataset card: https://huggingface.co/datasets/geyongtao/SynHairMan
- VideoMaMa official repository: https://github.com/SangbeomLim/VideoMaMa_cvlab
- UVG dataset terms: https://ultravideo.fi/dataset.html

#### OCR: OpenOCR / UniRec40M is not admitted as a ready-made model/data package

OpenOCR source code is Apache-2.0 and offers Chinese/English detection-recognition, mobile models and ONNX export. Its UniRec-0.1B claims training from scratch on UniRec40M and supports Chinese/English text and formula recognition. The UniRec40M dataset card declares Apache-2.0, but its own training instructions identify multiple component corpora/directories (including HierText, HWDB2Train, Chinese/English PDF corpora) and describe a 3.5 TB full dataset. A top-level Apache-2.0 dataset-card label is not sufficient evidence that every upstream image/document, derived page render, handwritten sample, annotation, tokenizer and redistributed artifact has compatible commercial rights. The complete component-level source and rights ledger has not yet been verified. The 0.1B model is also too large to accept without exact artifact-size and mobile-runtime profiling.

**Disposition: OpenOCR code is an architecture/training reference only; UniRec40M and published UniRec weights remain blocked pending a component-by-component rights ledger, tokenizer audit, exact checkpoint license/hash and mobile profiling. No OpenOCR model or data is selected.**

#### OCR synthetic data: generator code is not a blanket data license

The Oxford SynthText page states that selected background images retain their original source terms and must comply with the dataset Terms of Access; its download links are no longer available. The generator repository explicitly says the authors do not own the background-image copyright. Therefore the Apache-2.0 generator code does not clear the generated image corpus for commercial training.

TextRecognitionDataGenerator is an MIT-licensed generator, but every bundled/selected font and every text corpus still needs its own license and provenance. It is a viable tool to generate a new clean-room synthetic corpus only after pinning permissively licensed fonts and text sources and auditing all generator dependencies.

NVIDIA OCR-Synthetic-Multilingual-v1 declares CC-BY-4.0 and commercial/non-commercial intended use. This is a promising independent data lead, not an approved corpus: verify exact files/release hash, source text and font provenance, language/Chinese coverage, redistribution conditions and any embedded assets before use.

**Disposition: do not use the existing SynthText image corpus or any unverified OCR dataset. Prefer a NairoClip-owned synthetic pipeline using individually audited fonts, licensed text sources and generated backgrounds; evaluate NVIDIA's CC-BY-4.0 corpus only after its full provenance audit.**

#### Video matting: new candidates still fail the commercial-rights gate

SynHairMan declares BSD-2-Clause for academic use and explicitly directs commercial users to contact the authors. It is not cleared for commercial training. VideoMaMa's official repository declares CC-BY-NC-4.0 for code and Stability AI Community License for its principal checkpoints; it also depends on Stable Video Diffusion and SAM2. Exclude it from NairoClip commercial deployment.

Longpipe remains blocked as previously recorded: its MIT weight declaration does not resolve the AISegment upstream photo-level copyright/consent gap. BackgroundMattingV2 remains architecture-reference-only because its published training mixture is not fully cleared.

**Disposition: no public video-matting checkpoint is approved. Continue a clean-room training route using commissioned/consented footage and synthetic human/hair/foreground assets whose generator, assets, labels and redistribution rights are all documented.**

#### Video denoising: do not use popular benchmark footage without explicit rights

The UVG dataset page explicitly states its sequences are CC-BY-NC and therefore cannot be used for NairoClip commercial training. The surfaced video-denoising benchmark index also lists CRVD and several other datasets without a verified permissive license; missing license metadata is not permission. Any candidate video corpus must document commercial model-training rights, frame extraction, derivative/label rights and redistribution before admission.

**Disposition: no video-denoising dataset or checkpoint is approved by this update. Continue searching for CC0, CC-BY, Apache/MIT-compatible, or commissioned/consented video sources; record frame-level provenance and exact hashes.**

#### Updated gate status

- OpenOCR: code reference only; UniRec40M / UniRec-0.1B not admitted pending upstream dataset ledger, artifact and tokenizer audit.
- SynthText corpus: excluded; background image rights remain with original sources and access terms.
- TRDG: MIT generator reference only; font and text inputs require independent clearance.
- NVIDIA OCR-Synthetic-Multilingual-v1: promising CC-BY-4.0 data lead; not approved until provenance and release files are audited.
- SynHairMan: academic-only commercial inquiry required; excluded for now.
- VideoMaMa: CC-BY-NC code and Stability AI Community License checkpoints; excluded.
- UVG: CC-BY-NC footage; excluded for commercial training.
- No new model is selected. No model/data binaries downloaded, no training/export performed, and no Android/iOS runtime or device tests performed. Exact model sizes and aggregate 1.8 GiB footprint remain unmeasured.


### OCR synthetic corpus refinement — NVIDIA multilingual release (2026-12-02)

Primary source:
- Dataset card: https://huggingface.co/datasets/YuanHo/OCR-Synthetic-Multilingual-v1

The dataset card declares CC-BY-4.0, names NVIDIA Corporation as dataset owner, states commercial and non-commercial intended use, and reports 12,258,146 synthetic samples across English, Japanese, Korean, Russian, Simplified Chinese and Traditional Chinese. The Chinese subsets contain 2,335,343 and 2,214,304 samples respectively. The card reports 5.45 TB of dataset storage; this is training data, not a model/app footprint. The dataset is generated from a heavily modified SynthDoG pipeline.

This materially improves the OCR clean-room data lead compared with SynthText, but the card does not provide a detailed provenance ledger for the source text corpora, font files/licenses, generator dependency/license inventory or any human/automated source material in its hybrid collection-method field. The published CC-BY-4.0 grant is promising, but NairoClip must verify the actual downloadable repository owner/release identity, file hashes, attribution requirements, text/font inputs and full generator provenance before using the corpus or derived weights. Its 5.45 TB size also makes wholesale training-data mirroring impractical; a documented, rights-audited subset may be evaluated after approval.

**Disposition: NVIDIA OCR-Synthetic-Multilingual-v1 is upgraded to a high-priority rights-audit lead, not approved training data or a selected model.** Do not use Nemotron OCR v2 weights as a shortcut; this audit concerns the dataset only. No corpus downloaded and no training performed.


### Commercial synthetic video-data lead — NVIDIA PhysicalAI SynHuman / OpenMDW-1.1 (2026-12-02)

Primary sources:
- NVIDIA PhysicalAI-WorldModel-Synthetic-Digital-Human-Scenes dataset card: https://huggingface.co/datasets/nvidia/PhysicalAI-WorldModel-Synthetic-Digital-Human-Scenes
- Dataset files/shards listing: https://huggingface.co/datasets/nvidia/PhysicalAI-WorldModel-Synthetic-Digital-Human-Scenes/tree/main/shards
- OpenMDW-1.1 license FAQ: https://github.com/OpenMDW/OpenMDW/blob/main/1.1/FAQ-1.1.md
- OpenMDW-1.1 FAQ: https://openmdw.ai/faq/
- NVIDIA PhysicalAI Synthetic Physical Interaction Scenes: https://huggingface.co/datasets/nvidia/PhysicalAI-WorldModel-Synthetic-Physical-Interaction-Scenes

The NVIDIA SynHuman card states that v1.0.0 is fully synthetic, contains no real-world imagery, personally identifiable information or real human subjects, and is released for commercial/non-commercial use under OpenMDW-1.1. Its documented records include 236,937 synthetic video samples (~5,841 hours), RGB H.264 MP4 at 1080p/30fps, lossless FFV1 metric-depth MKV, per-frame camera intrinsics/extrinsics, scene configuration and asset provenance metadata. It reports ~155.98 TB total storage (the current Hugging Face repository listing reports 171 TB), so it is a large training source and not a deployable model or a corpus to mirror wholesale.

OpenMDW-1.1 FAQ describes a permissive, royalty-free grant covering copyright, patent, database and trade-secret rights in the distributed Model Materials, with no field-of-use or share-alike restriction; redistribution requires retaining the license and applicable origin notices. However, OpenMDW is a relatively new, non-SPDX-listed license and its FAQ explicitly says providers remain responsible for clearing applicable third-party rights; the license cannot override external rights. Therefore the dataset's OpenMDW tag is not treated as a substitute for checking its referenced SceneSmith environments, Blender CityGenerator outputs, digital-human assets, animations, and each per-sample asset-provenance record.

**Disposition: HIGH-PRIORITY CONDITIONAL DATA LEAD, NOT YET APPROVED.** If the per-asset provenance and NVIDIA's authority to grant the required rights are confirmed, a small, version-pinned subset could support synthetic human-scene depth/camera-motion training and clean-video degradation synthesis. The public card documents RGB/depth/camera data, but does not establish a ready-made alpha-matte ground truth; do not claim it solves video matting. H.264 RGB source clips are lossy, so they are not automatically pristine denoising targets; prefer lossless rerender/source frames if available and model sensor noise/compression separately. No bulk download or training has been performed.

The companion NVIDIA PhysicalAI Synthetic Physical Interaction Scenes dataset is also marked OpenMDW-1.1 and fully synthetic, with RGB video, depth and per-frame segmentation/physics metadata, but it is an object/physics scene corpus rather than a human-hair matting dataset. It may be useful for generic depth, motion and restoration augmentation only after its own asset provenance and subset audit. Its listed total is ~15.27 TB.

### Video-denoising benchmark rights correction

The official CRVD/RViDeNet repository explicitly states that CRVD data and software are CC-BY-NC-SA 4.0 and for academic/non-commercial use only. **CRVD is excluded** from NairoClip commercial model training and weight derivation. The UVG official dataset page likewise explicitly states that all sequences are non-commercial CC-BY-NC. DAVIS video rights remain unclear despite differing license statements for annotations and page metadata; do not use DAVIS frames for commercial training absent written clarification. Benchmark availability is not commercial permission.

**Disposition:** do not use CRVD, UVG or DAVIS as training sources for released NairoClip weights. Continue with rights-cleared commissioned footage and/or a narrowly selected synthetic corpus whose per-asset rights are verified; maintain separate synthetic-noise training and real-device held-out evaluation sets.

### Updated status

- NVIDIA SynHuman / OpenMDW-1.1: conditional lead for synthetic depth/camera/motion and possibly clean-video degradation training; third-party asset provenance and legal grant verification required; no alpha labels established.
- NVIDIA Synthetic Physical Interaction Scenes / OpenMDW-1.1: conditional object/physics/depth/motion data lead; not a human matting dataset; audit its source assets separately.
- CRVD: confirmed CC-BY-NC-SA 4.0; excluded.
- UVG: confirmed CC-BY-NC; excluded.
- DAVIS: video-media rights unresolved; excluded pending written permission.
- No new checkpoint or training corpus approved; no downloads/training/export/runtime changes or device tests performed.


### User-selected point tracking / 3D camera tracking — TAPNext++ rights-lineage check (2026-12-02)

Primary sources:
- Official Google DeepMind TAP repository: https://github.com/google-deepmind/tapnet
- Official TAPNext++ checkpoint/training README: https://github.com/google-deepmind/tapnet/blob/main/tapnet/tapnextpp/README.md
- Official PointOdyssey repository: https://github.com/y-zheng18/point_odyssey
- PointOdyssey dataset card mirror: https://huggingface.co/datasets/aharley/pointodyssey
- COLMAP license and dependency notice: https://colmap.github.io/license.html

TAPNext++ is technically relevant: it supports per-frame point tracking, long occlusion handling and re-detection; the official Google model card reports 256px and 512px checkpoints and declares the checkpoints Apache-2.0. The official TAPNext++ README explicitly states, however, that the released checkpoint was fine-tuned on PointOdyssey v1.2 and Kubric-1024. The official PointOdyssey project download page identifies the dataset as CC-BY-NC-SA 4.0 and says it contains RGB, depth, instance segmentation, 2D/3D point trajectories and camera parameters. A Hugging Face mirror has a 129-byte dataset card with an MIT metadata badge, which conflicts with the official project page. Do not treat that mirror badge as overriding the original dataset terms.

**Disposition: DO NOT ADOPT THE PUBLISHED TAPNext++ CHECKPOINT under the current strict training-lineage policy.** This is a conservative provenance exclusion because its fine-tuning set includes PointOdyssey CC-BY-NC-SA 4.0; it is not a claim that CC-BY-NC-SA automatically attaches to every model weight under all legal interpretations. Do not use PointOdyssey frames/annotations for NairoClip training or validation unless a separate commercial permission is obtained. TAPNext++ architecture and inference design may be studied without copying restricted weights or data.

A clean-room point tracker remains possible: train from scratch using a rights-cleared long-sequence synthetic set (e.g. a provenance-cleared subset of NVIDIA SynHuman if its asset-level grant is verified, plus NairoClip-generated synthetic sequences). For user-selected point trajectories, required labels include 2D tracks, visibility/occlusion, re-detection, and preferably world-space 3D tracks/camera poses. SynHuman publicly documents depth and camera intrinsics/extrinsics but does not document ready-made point-trajectory labels; those labels would need to be generated from verified scene geometry or by a clean-room renderer. Kubric-1024 itself requires its exact asset list and licenses (including Google Scanned Objects and Polyhaven HDRIs) to be pinned before it can enter the approved corpus.

### 3D camera tracking / SfM — classical fallback, not a selected learned model

COLMAP's own library is BSD-3-Clause and provides incremental Structure-from-Motion to recover camera poses and sparse 3D structure from ordered or unordered images. Its license page explicitly warns that third-party dependencies have separate licenses and can affect the resulting build. The official dependency manifest includes Ceres, Eigen, Boost, glog, gflags, OpenImageIO and other packages; each exact version/build feature must be audited before embedding. COLMAP is a desktop/general-purpose pipeline, not yet demonstrated as a low-latency Android/iOS editor component.

**Disposition: COLMAP is an architecture/reference candidate for offline camera reconstruction only, not an approved mobile runtime.** For NairoClip, investigate a minimal BSD-3/Apache/BSD dependency subset and a mobile-optimized incremental SfM implementation; preserve a CPU geometric fallback. No learned 3D camera-tracking checkpoint is approved by this update.

### Updated tracking status

- TAPNext++ public weights: Apache-2.0 checkpoint declaration, but PointOdyssey v1.2 fine-tuning lineage is officially CC-BY-NC-SA 4.0; excluded under current conservative policy.
- PointOdyssey: excluded as a training/validation corpus absent commercial permission; official license conflicts with a minimal HF mirror metadata badge.
- SynHuman: conditional synthetic data source for depth/camera/motion; point labels not documented and asset-rights audit still required.
- COLMAP: BSD-3-Clause library reference; dependency-by-dependency audit and Android/iOS performance work outstanding.
- No point-tracking or 3D camera model is selected, downloaded, converted or device-tested.


### RoboTrack-15M / RoboTracker — primary-source audit and scope correction (2026-12-02)

Primary sources:
- Ai2 official RoboTrack repository and model/data documentation: https://github.com/allenai/robotrack
- Official RoboTrack-15M dataset card: https://huggingface.co/datasets/allenai/RoboTrack-15M
- Official RoboTracker model card: https://huggingface.co/allenai/RoboTracker
- Ai2 MolmoSpaces license and asset policy: https://github.com/allenai/molmospaces
- Ai2 Responsible Use Guidelines: https://allenai.org/responsible-use
- AllTracker upstream code/training documentation: https://github.com/aharley/alltracker

The primary-source audit confirms RoboTrack-15M is fully simulator-generated (3,000 H.264 videos, 15 million point tracks, 624×352 at 15 fps, 42–177 frames; 17–18.8 GB as currently published). The dataset card declares ODC-BY 1.0, says no real people or personal data appear, and states that only THOR assets cleared for commercial use were used. The official generator command explicitly sets `MLSPACES_LICENSE_POLICY=commercial_safe`; MolmoSpaces explains that this filters non-commercial Objaverse assets and that the resulting selected scenes/objects use commercially licensed assets. The dataset therefore has a substantially better documented source chain than the earlier Kubric/PointOdyssey leads.

However, the same dataset card states that it is intended for research and educational use in accordance with Ai2 Responsible Use Guidelines. Those Guidelines describe Ai2 tools/artifacts as intended for research and educational purposes and impose additional use restrictions. The ODC-BY 1.0 database license alone does not resolve this separate provider policy. Obtain written clarification from Ai2 that training a consumer video-editor model and distributing the resulting commercial application are permitted before production use.

The dataset's task coverage is narrow: one Franka robot arm picks one object in ProcTHOR household scenes; there are no people, no deformable objects/liquids, no moving background actors, no camera noise or motion blur, and only 15 fps / short clips. The card explicitly says not to use it to train/evaluate tracking, identifying or surveilling people, and says it is not a benchmark for real-world accuracy. Visibility labels use a 3 cm depth tolerance and miss about half of real occlusions. It is useful as an auxiliary object/robot point-track source, not a complete dataset for NairoClip's general object-and-person point tracking feature.

The released RoboTracker checkpoint is 16.5M parameters / 66 MB FP32 and declares Apache-2.0, but it is not a clean-room checkpoint: it fine-tunes AllTracker from Kubric plus RoboTrack-15M; the AllTracker initialization was itself trained on Kubric and a mix of other optical-flow/point-tracking data. The official model card reports 63.40 AJ on RoboTrack-Bench and 55–120 FPS only on an H200 at 384×512; its hardware section expects roughly 16 GB GPU memory and says CPU-only inference is untested. The 1B-parameter RoboTracker-Warp checkpoint is CC-BY-NC 4.0 and is excluded outright. A model card's Apache-2.0 weight label does not erase its training-lineage and Responsible Use constraints.

**Disposition:**
- RoboTrack-15M: CONDITIONAL AUXILIARY TRAINING-DATA LEAD for non-human object point tracking only. Do not admit to production training until Ai2 confirms commercial downstream model/app use in writing and the exact dataset revision/shard hashes plus THOR/robot asset attributions are pinned.
- RoboTracker published checkpoint: NOT ADMITTED to NairoClip production; Kubric lineage, Ai2 research/education intent, and no Android/iOS validation.
- RoboTracker-Warp: EXCLUDED (CC-BY-NC 4.0, approximately 1B parameters, CoWTracker non-commercial dependencies).
- Potential clean-room route: if Ai2 confirms commercial downstream use, train a NairoClip-owned smaller point tracker from scratch using RoboTrack-15M only as object/robot auxiliary data, without Kubric, AllTracker checkpoint, or any restricted initialization. It will still require a separately rights-cleared people/deformable-object synthetic dataset, long-occlusion and real-world evaluation, and a compact Android/iOS runtime. The RoboTrack authors report that training on RoboTrack-15M alone scores lower on real video than their 50/50 Kubric mix, so do not assume its standalone performance is sufficient.
- No model or dataset was downloaded; no training, conversion, Android/iOS build, or device test was performed.


### NVIDIA OCR-Synthetic-Multilingual-v1 / Nemotron OCR v2 — source-chain and model-license audit (2026-12-02)

Primary sources:
- NVIDIA OCR-Synthetic-Multilingual-v1 official dataset card: https://huggingface.co/datasets/nvidia/OCR-Synthetic-Multilingual-v1
- NVIDIA Nemotron OCR v2 official model card and LICENSE: https://huggingface.co/nvidia/nemotron-ocr-v2
- NAVER Donut / SynthDoG upstream repository and NOTICE: https://github.com/clovaai/donut

The NVIDIA dataset card declares CC-BY-4.0, explicitly says the dataset is ready for commercial and non-commercial use, and identifies NVIDIA Corporation as owner. It contains 12,258,146 synthetic samples across English, Japanese, Korean, Russian, Simplified Chinese and Traditional Chinese. The relevant NairoClip language subsets are 1,825,089 English and 2,335,343 Simplified Chinese samples (the card also provides Traditional Chinese). It supplies word-, line- and paragraph-level boxes, quadrilaterals and reading-order relations. Published storage is 5.45 TB, so this is a training-source lead, not a phone-distribution asset.

The card says the corpus was produced by a heavily modified SynthDoG pipeline and used to train Nemotron OCR v2, but it does not publish a per-sample source manifest or a full inventory of text corpora, font files, document backgrounds/templates, image assets, generator modifications, or their exact versions/hashes. The upstream Donut repository is MIT and its NOTICE documents Noto fonts under SIL OFL 1.1, but that upstream NOTICE is not proof that NVIDIA's modified generator used only those assets or that every generated sample inherits only those terms. Dataset-level CC-BY-4.0 plus NVIDIA's explicit commercial-use statement is strong positive evidence, but the provenance gap still requires a direct NVIDIA clarification or a sufficiently detailed component manifest before NairoClip admits the data under its strict source-artifact audit policy.

Nemotron OCR v2's binary weights are governed by the NVIDIA Open Model License Agreement, while its source code is Apache-2.0. NVIDIA describes the model as commercially usable and permits derivative models, but the binary license is a custom NVIDIA agreement rather than a standard Apache-2.0/ MIT/ BSD license. It is therefore not automatically accepted as an open-source model artifact under NairoClip's conservative license gate. Do not confuse the dataset's CC-BY-4.0 license with the model weights' separate NVIDIA Open Model License.

**Disposition:**
- OCR-Synthetic-Multilingual-v1: HIGH-PRIORITY CONDITIONAL TRAINING-DATA LEAD. Its dataset license explicitly permits commercial use; retain only after NVIDIA confirms the detailed text/font/template/generator provenance and exact immutable dataset revision/shard hashes. Use only English and Simplified Chinese subsets for the current NairoClip language scope unless product requirements change.
- Nemotron OCR v2 released weights: NOT ADMITTED under the current standard-license-only model-artifact gate because binary weights use NVIDIA Open Model License, not Apache-2.0. Re-evaluate only if the user explicitly accepts that separate custom commercial model license after legal review; do not assume the dataset license applies to weights.
- Donut/SynthDoG upstream source: MIT code and documented OFL font component are useful generator references only; they do not establish the rights of NVIDIA's modified pipeline assets.
- No dataset or model weights were downloaded; no training, conversion, Android/iOS build, or device test was performed.


## OCR dataset follow-up — NVIDIA OCR-Synthetic-Multilingual-v1 (2026-12-02)

The official NVIDIA Hugging Face dataset card identifies OCR-Synthetic-Multilingual-v1 as CC-BY-4.0 and explicitly says it is ready for commercial and non-commercial use. The card reports 12,258,146 synthetic samples across English, Japanese, Korean, Russian, Simplified Chinese, and Traditional Chinese; Simplified Chinese has 2,335,343 samples and English has 1,825,089. Total published storage is 5.45 TB. Its HDF5 records contain JPEG image bytes, text labels, word/line/paragraph boxes, quadrilaterals, and reading-order relations. The dataset is described as produced by a heavily modified SynthDoG pipeline and used to train NVIDIA Nemotron OCR v2.

The dataset card is materially stronger than a bare CC-BY tag: it is published by NVIDIA, names NVIDIA as owner, and expressly states commercial readiness. However, the card does not enumerate the exact font files and versions, source text corpora, all renderer dependencies, or their provenance for this heavily modified pipeline. The upstream Donut NOTICE provides an example of a permissively licensed Noto font component (SIL OFL 1.1), but that upstream notice is not proof that NVIDIA's modified pipeline used only those exact cleared assets. The fact that Nemotron OCR v2 is separately released under NVIDIA Open Model License / Apache-2.0 code is not a substitute for independently checking its full mixed real-world/synthetic training data; its model card says it uses approximately 12M images from multiple real-world and synthetic datasets.

**Disposition:**
- NVIDIA OCR-Synthetic-Multilingual-v1: HIGH-PRIORITY CONDITIONAL OCR TRAINING-DATA LEAD. Its publisher-stated commercial readiness and CC-BY-4.0 declaration are positive. Before admitting it to the final training manifest, pin the exact dataset commit/revision and shard hashes; obtain or locate NVIDIA's full font/text-source/generator provenance and confirm the CC-BY grant covers the actual samples and all embedded assets. If NVIDIA confirms the card's commercial-use statement covers the entire dataset as distributed, use only the English and Simplified Chinese splits required by NairoClip, while retaining attribution and notices.
- Nemotron OCR v2 released weights: NOT ADMITTED by this audit as a final NairoClip dependency merely because the weights have a commercial license; the model card describes a mixed real-world/synthetic training corpus and its full per-source rights ledger and mobile footprint/FP16 graph/runtime fit still need separate validation.
- The dataset is 5.45 TB, so it is a training-time source only and must never be bundled or downloaded to end users. The final OCR model/checkpoint must be independently compressed, measured, and validated against the 1.8 GiB aggregate installed-size ceiling.
- No dataset or model was downloaded; no training, conversion, build, or device test was performed.

Evidence reviewed: NVIDIA dataset card (CC-BY-4.0, commercial-use statement, language counts, SynthDoG provenance); Donut upstream NOTICE (Noto font component under SIL OFL 1.1); Nemotron OCR v2 model card and LICENSE (separate model/code licensing and mixed training-data description).


### Video matting: SynHairMan / SynthHair / VideoMaMa — commercial-rights exclusion pass (2026-12-02)

Primary sources:
- SynHairMan dataset card: https://huggingface.co/datasets/geyongtao/SynHairMan
- Generative Video Matting official repository: https://github.com/aim-uofa/GVM
- SynthHair official repository: https://github.com/mkarmann/synth-hair
- VideoMaMa official repository and license: https://github.com/cvlab-kaist/VideoMaMa

**SynHairMan / Generative Video Matting:** the public dataset card describes approximately 200 synthetic/pseudo-labelled human video clips, each about three seconds, but expressly limits the public BSD-2-Clause grant to academic use and directs commercial users to contact the author. The Hugging Face dataset currently reports no actual dataset files (only a small README/card), so a usable training corpus is not publicly present there. The official GVM repository repeats the academic-only license and commercial-contact requirement. **Disposition: EXCLUDED absent a separate written commercial license covering dataset use, training, derived weights and commercial app distribution.**

**SynthHair:** technically relevant synthetic 4K portrait/hair matting corpus with 16,000 images, alpha mattes, hair-region labels, growth direction and depth. However, the official repository explicitly applies CC-BY-NC-4.0 to the dataset, code and released trained heads; it also notes the DINOv2 backbone is separately Apache-2.0 and points to Epic MetaHuman Creator as the synthetic asset source. The non-commercial dataset license is independently disqualifying for NairoClip. **Disposition: EXCLUDED (CC-BY-NC-4.0); do not use its dataset or trained heads.** The separately Apache-2.0 DINOv2 backbone does not convert the full checkpoint into an unrestricted artifact.

**VideoMaMa / VideoMaMa++:** the official repository states its code is CC-BY-NC-4.0 and its model checkpoints (UNet and DINO projection) are additionally subject to the Stability AI Community License because they build on Stable Video Diffusion. The official repository's inference setup downloads Stable Video Diffusion weights. Its MA-V dataset is still listed as not released in the repository TODO; the project page describes more than 50K real-world videos but does not make the dataset available. **Disposition: EXCLUDED for current NairoClip use (non-commercial code/checkpoint terms and unavailable training dataset); architecture/paper may be studied only as a research reference.**

These results reinforce that synthetic generation does not by itself clear commercial rights: the underlying human/MetaHuman assets, generator license, model prior and downstream checkpoint each need separate review. No matting data or weights were downloaded; no training, conversion, build or device test was performed.


## OCR follow-up — NVIDIA OCR-Synthetic-Multilingual-v2 (2026-12-02)

The newer NVIDIA OCR-Synthetic-Multilingual-v2 dataset is tagged CC-BY-4.0 and contains 7,907,809 image/annotation pairs in 12,686 WebDataset tar shards, totaling approximately 9.8 TB. It covers 28 scripts and 149 language/script entries, with document layout, text, semantic block classes, and bounding-box annotations. The dataset is explicitly used to train Nemotron 3.5 Parse.

The important legal limitation is in NVIDIA's own dataset card: **"Upstream text and asset terms still apply."** Its GENERATION.md says the pages are rendered from sampled corpus text using language/script-appropriate fonts, and explicitly clarifies that “synthetic” refers to rendered pages and annotations; source passages are sampled text. Thus, unlike a wholly synthetic corpus generated from newly authored text, the underlying text corpus and fonts retain their own terms. The public card does not enumerate the complete source-corpus/font inventory or grant a blanket commercial sublicense for those upstream materials. The CC-BY-4.0 dataset tag cannot be treated as overriding those upstream terms.

The public Hugging Face dataset viewer currently fails to generate a Parquet preview due to an Arrow schema issue. The dataset's own streaming reader and SHARDS.jsonl manifest expose per-shard sizes and SHA-256 checksums, which can support a pinned audit if rights are later cleared.

**Disposition:**
- OCR-Synthetic-Multilingual-v2: NOT ADMITTED for NairoClip commercial training at present. Keep on legal hold until NVIDIA supplies a source-text/font inventory and confirms commercial downstream model-training rights for each upstream corpus/asset or provides a clear grant that covers them.
- Do not infer permission from the CC-BY-4.0 metadata tag alone; the dataset card expressly preserves upstream terms.
- No data shards were downloaded; no training, conversion, build, or device test was performed.

Evidence reviewed: NVIDIA v2 dataset card (CC-BY-4.0 tag, size, samples, terms); NVIDIA GENERATION.md (sampled source passages and font use); SHARDS.jsonl description (hash/size manifest).


### OCR follow-up — NayanaOCR Corpus 2025 and Orus-OCR-1.0-alpha (2026-12-02)

Primary sources:
- NayanaOCR Corpus 2025 dataset card: https://huggingface.co/datasets/Cognitive-Lab/NayanaOCR_Corpus_2025
- Orus-OCR source dataset ledger: https://github.com/Orus-Research/Orus-OCR-V1.0/blob/main/docs/DATASETS.md

**NayanaOCR Corpus 2025:** although its README describes approximately 1,006,170 synthetic document-page renderings across 22 languages, the authoritative Hugging Face dataset metadata declares **CC-BY-NC-4.0**. The viewer also exposes source-page text such as Federal Reserve/FOMC transcript content and font identifiers; the dataset is not a clean-room corpus of newly authored text. The non-commercial license alone disqualifies it under NairoClip's commercial-use requirement. **Disposition: EXCLUDED (CC-BY-NC-4.0); do not train on the public release.** A descriptive README's use of "fully synthetic" does not supersede the repository's license metadata or clear underlying text rights.

**Orus-OCR-1.0-alpha:** the maintainers publish an unusually useful per-source training ledger (25 sources: 18 real-data sources and 7 synthetic line types), but the ledger itself confirms multiple non-commercial/research-only sources: BanglaWriting (CC-BY-NC-3.0), IAM (non-commercial research), IMGUR5K (CC-BY-NC-4.0), CROHME (research/competition terms), FUNSD (non-commercial research), and other sources with no stated license. The project consequently releases its weights for non-commercial use. It is also primarily a Bengali/English handwriting OCR effort, not a direct Chinese/English NairoClip solution. **Disposition: EXCLUDED as a model/checkpoint and training recipe under current policy.** Its manifesting approach is a useful process reference only.

No Nayana or Orus data/model files were downloaded; no training, conversion, build or device test was performed.


### New matting/OCR/video-denoise leads — source audit (2026-12-02)

**VRM-10K / VRMDiff:** official project README states that the 10,000-video dataset's foreground clips and alpha mattes originate from VideoMatte240K (Storyblocks footage), backgrounds from DVM, and the release is CC-BY-NC-4.0. The dataset is therefore excluded for commercial training; the upstream Storyblocks-derived source lineage is an additional rights concern. Do not use its public checkpoint/data or derivatives. (Official project: https://github.com/Hansxsourse/VRMDiff)

**αMatte4K / μMatting:** CVPR 2026 presents a technically relevant 4K PBR-generated human video-matting dataset and a two-stage temporally aware refinement model. However, the official implementation's training instructions require Sapiens 0.3B pretrained weights and train using HHM50K, RVM, MatteHuman, and background videos; its FAR training also uses RVM and MatteHuman. The repository acknowledges external components under their respective licenses but supplies no consolidated per-source commercial-rights manifest or clear license for the αMatte4K data/checkpoints in the inspected README. It therefore does not clear NairoClip's strict source/teacher/dependency policy. **Disposition: conditional research lead only; no checkpoint/data approved.** A clean-room retraining route would need a separate, explicitly licensed αMatte4K release, cleared PBR assets, and replacement of the Sapiens/RVM/MatteHuman lineage with independently cleared sources. (Official repo: https://github.com/kadatec/mu-Matting; CVPR 2026 paper: https://openaccess.thecvf.com/content/CVPR2026/html/Chen_alphaMatte4K__muMatting_Dataset_and_Model_for_Ultra-Micro_Precision_Alpha_CVPR_2026_paper.html)

**SimdPaddleOCR / PP-OCRv6:** the SimdPaddleOCR inference implementation declares Apache-2.0 and documents a CPU-only managed C# runtime plus packaged ChineseV6Tiny/Small/Medium detector, recognizer, classifier and dictionary. Its README says the PaddleOCR model resources are marked Apache-2.0 and provides a useful integration/performance reference. But PaddleOCR's own FAQ identifies LSVT street-view images, MJSynth, SynthText and generated LSVT text as training sources, with the large synthetic set not released; the exact PP-OCRv6 checkpoint's complete pinned corpus, per-source commercial rights and derived-weight distribution evidence are not established by the inspected documents. The C# CPU-only implementation is also not itself an Android/iOS native FP16-compute validation. **Disposition: engine/reference only; published PP-OCRv6 model weights remain blocked.** Do not infer checkpoint clearance from the wrapper's Apache-2.0 license. (Sources: https://github.com/sdcb/SimdPaddleOCR; https://github.com/PaddlePaddle/PaddleOCR/blob/main/docs/FAQ.en.md)

**SimdPaddleOCR Synthetic OCR Benchmark v1:** the dataset page describes 102,049 small synthetic samples and Apache-2.0, but only 30 text templates and Windows/system fonts (font binaries not redistributed). This is too narrow to serve as the sole Chinese/English OCR training corpus; it may be useful as a regression fixture only after pinning the exact dataset revision and regenerating images from independently cleared fonts/text. No general model training approval is inferred from the dataset card alone. (Dataset: https://www.modelscope.cn/datasets/sdflysha/simdpaddleocr-dataset-v1)

**SC_burst:** secondary dataset catalogues report MIT and describe only 16 smartphone burst images for burst denoising/demosaicking. No primary-source per-image rights manifest was verified in this pass, and 16 bursts do not provide sufficient temporal diversity for a general video-denoising model. **Disposition: not a standalone training basis; primary rights evidence required before any use.** (Original project is linked as GuoShi28/GCP-Net from the dataset catalogue.)

No model/data binaries downloaded; no training, conversion, mobile build or device test performed. No candidate is promoted to final selection by this audit.


### Further source audit — point tracking, synthetic human video, OCR and video denoise (2026-12-02)

**SynthVerse point-tracking dataset — excluded under current license policy.** The official project reports 5.816M training frames, 59K test frames and 48K sequences, including humans, animals, articulated/deformable objects, hand interaction, navigation, camera poses, depth and point trajectories. This is technically an unusually close match for NairoClip's multi-point tracking and 3D-camera requirements. However, the official Hugging Face dataset card declares **CC-BY-NC-SA-4.0**, which is non-commercial and share-alike; it is not admissible for NairoClip commercial training. The project page's source table also identifies upstream assets/data including GenManip, TCHCDR, Truebones, OmniObject3D, PartNet-M, Infinite-M, Mixamo, Hot3D, InternScenes and Blender/film assets, so even a future license change would require per-source provenance review. **Disposition: EXCLUDED; do not download/train on the public dataset or released derivatives.** The benchmark/paper may be used as a technical evaluation-design reference only. Sources: https://weiguangzhao.github.io/SynthVerse/ ; https://huggingface.co/datasets/InternRobotics/SynthVerse ; https://github.com/weiguangzhao/SynthVerse

**SynHairMan / Generative Video Matting — commercial rights not granted by public release.** The official dataset card describes a synthetic/pseudo-labelled human video matting set of about 200 clips, but says BSD-2-Clause is for academic usage and directs commercial users to contact the authors. **Disposition: EXCLUDED absent a separate written commercial license covering data use, model training, derivative weights and commercial app distribution.** Source: https://huggingface.co/datasets/geyongtao/SynHairMan

**NVIDIA SDG-SynHuman — promising conditional geometry/video source, not an alpha-matting dataset.** The official v1.0.0 card declares OpenMDW-1.1 and says the 236,937 fully synthetic clips are ready for commercial/non-commercial use; it reports 5,841 hours, 1080p/30fps, paired lossless metric depth, per-frame camera intrinsics/extrinsics, and synthetic human/scene metadata. This is directly useful for depth and camera-motion learning/evaluation, and potentially human motion/segmentation only if appropriate labels can be derived. It does **not** document alpha mattes. The card identifies indoor scenes adapted from SceneSmith example scenes and outdoor environments generated with a paid Blender CityGenerator plugin, and refers to asset-level provenance files; OpenMDW's own FAQ expressly leaves third-party-rights clearance to the user. **Disposition: CONDITIONAL lead for depth/camera only** until NVIDIA's asset-level metadata, CityGenerator commercial-use/redistribution terms, SceneSmith asset terms, digital-human and animation asset rights are checked against the exact selected shards. Do not assume OpenMDW's grant clears third-party assets merely because the dataset card says commercial-ready. Sources: https://huggingface.co/datasets/nvidia/PhysicalAI-WorldModel-Synthetic-Digital-Human-Scenes ; https://openmdw.ai/faq/ ; https://openmdw.ai/license/1.1/

**NVIDIA OCR-Synthetic-Multilingual-v1 — strongest OCR data lead so far, still conditional pending component provenance.** The official NVIDIA card explicitly states commercial/non-commercial readiness and CC-BY-4.0; it contains 12,258,146 synthetic samples, including 2,335,343 Simplified Chinese and 1,825,089 English samples, with word/line/paragraph boxes, quadrilaterals and reading-order labels. The dataset is 5.45 TB and is training-only, not an end-user payload. Its card identifies a heavily modified SynthDoG pipeline but does not enumerate the exact fonts, text corpora, document templates, generator modifications or hashes. NVIDIA's explicit dataset-level commercial grant is positive evidence; nevertheless, the strict NairoClip provenance gate requires either NVIDIA's full component manifest/confirmation or a defensible per-component inventory before training. Pin the exact dataset commit and shard SHA-256 values before any ingestion. **Disposition: HIGH-PRIORITY CONDITIONAL DATA LEAD; not an admitted training artifact yet.** Sources: https://huggingface.co/datasets/nvidia/OCR-Synthetic-Multilingual-v1 ; https://github.com/clovaai/donut

**PVDD practical video denoising dataset — rights hold.** The 2025 PVDD paper describes 200 noisy/clean dynamic-video pairs in RAW and sRGB, with realistic sensor-noise synthesis from clean videos, and a 300 GB unpruned dataset. Its official code repository links Google Drive/Baidu downloads but the inspected official README/paper do not provide a clear dataset license or a file-level rights grant for the clean source videos. The paper's inclusion of DAVIS/CRVD for evaluation does not clear those datasets either; CRVD remains CC-BY-NC-SA-4.0 in the existing audit. **Disposition: NOT ADMITTED pending explicit commercial training and derivative-weight rights for every clean source video and the distributed noisy/clean pairs.** Source: https://github.com/Marinyyt/PVDD ; paper: https://journal.hep.com.cn/fcs/EN/10.1007/s11704-025-50966-0

**OpenMDW-1.1 license interpretation note.** OpenMDW-1.1 is a permissive, royalty-free model-materials license and does not impose share-alike; however, its official FAQ states that users remain solely responsible for clearing third-party rights embodied in the materials. It also includes a litigation-termination clause for patent/copyright lawsuits initiated or maintained by the licensee (except defensive response). Treat this as a distinct license risk to review, not as equivalent to Apache-2.0/MIT/BSD or as automatic clearance of embedded third-party assets. Source: https://openmdw.ai/faq/

No model/data binaries were downloaded; no training, conversion, build or device test was performed. No candidate is promoted to final selection by this audit.


### License-policy correction — SDG-SynHuman is not admitted under the current allowlist (2026-12-02)

The prior section recorded NVIDIA SDG-SynHuman as a conditional depth/camera data lead. Apply the repository's stricter license gate: **OpenMDW-1.1 is not in NairoClip's approved SPDX training-data/model-license allowlist and is not an SPDX-listed standard identifier**. Its official FAQ also includes a patent/copyright litigation-termination clause and assigns third-party-rights clearance responsibility to the user. Therefore the dataset cannot be admitted under the current no-restrictive/custom-license policy, regardless of its card's commercial-ready statement. **Disposition corrected to EXCLUDED under current policy.** Do not download or train on SDG-SynHuman for NairoClip unless the user explicitly changes the license policy after legal review and the exact SceneSmith/CityGenerator/digital-human/animation asset chain is cleared. SceneSmith's own card says its generated subsets except NotGenerated are Apache-2.0, while NotGenerated is HSSD CC-BY-NC-4.0; this distinction does not override SDG-SynHuman's top-level OpenMDW-1.1 terms or clear its other asset sources. Sources: https://openmdw.ai/faq/ ; https://huggingface.co/datasets/nepfaff/scenesmith-example-scenes ; https://huggingface.co/datasets/nvidia/PhysicalAI-WorldModel-Synthetic-Digital-Human-Scenes

No dataset or model files were downloaded. No training or production approval is claimed.


### Further audit — point-tracking datasets and denoising rights (2026-12-02)

**MolmoPoint-TrackSyn — excluded pending written Ai2 commercial permission.** The official dataset README says it contains Blender-generated procedural videos, 25,787 unique videos / 76,165 point-track annotations, static and dynamic camera subsets, 6 fps video and 2 fps point labels. There is a material license conflict: Hugging Face frontmatter labels the dataset Apache-2.0, but the README's explicit License section says ODC-BY and that use is intended for research/education under Ai2 Responsible Use Guidelines. Those Guidelines say Ai2 tools/artifacts are intended for research and educational purposes and define Research Use separately from other uses. We cannot resolve that conflict in favor of commercial training based on the frontmatter. It is also a procedural-object tracking dataset, not evidence of human/deformable-object coverage. **Disposition: BLOCKED / do not download or train until Ai2 gives written confirmation covering commercial model training, derived weights and commercial app distribution, and clarifies the applicable license.** Sources: https://huggingface.co/datasets/allenai/MolmoPoint-TrackSyn/blob/main/README.md ; https://allenai.org/responsible-use

**Multi-View Point Odyssey — Human (MV-PO Human) — excluded.** Its Hugging Face card displays CC-BY-4.0 and its rendered outputs include multi-view images, depth, camera matrices and 3D human point/joint tracks. However, the card's own source-assets section says the renderings use 11 AMASS motion datasets and 108 Mixamo humanoid characters. The official AMASS license explicitly limits the dataset to non-commercial research/education/art and prohibits training neural networks for commercial use. This upstream restriction is sufficient to block the composite dataset for NairoClip, regardless of the composite CC-BY label. **Disposition: EXCLUDED unless every AMASS constituent and other asset is replaced with commercially cleared material or the rightsholders issue written commercial training/derivative-weight grants.** Sources: https://huggingface.co/datasets/ai-hhmi/mv-po-human ; https://amass.is.tue.mpg.de/license.html

**Multi-View Kubric (MV-Kubric) — conditional object-tracking data lead only.** The official dataset card declares CC-BY-4.0 and describes 4,959 training scenes, 10 static cameras, 24 frames per scene, 512×512 RGB/depth and 3D point tracks/visibility for moving surface points; training data is part of a 717 GB release with per-shard SHA-256 sums. The card's source inventory identifies Kubric (Apache-2.0), Google Scanned Objects (CC-BY-4.0) and Poly Haven HDRIs (CC0). This is a plausible commercially usable auxiliary corpus for rigid-object point tracking and multi-view geometric supervision, subject to checking the actual LICENSE file, pinned commit and per-scene provenance in metadata.yaml. The card separately says the scene setup and test sequences/evaluation tracks come from MVTracker; therefore do not ingest the test split until those exact source terms are cleared. It is not a human/deformable-object corpus, uses static cameras, and is not a standalone solution for monocular point tracking or moving-camera estimation. **Disposition: CONDITIONAL TRAIN-SPLIT-ONLY LEAD; no download/training approval yet.** Sources: https://huggingface.co/datasets/ai-hhmi/mv-kubric ; https://github.com/ethz-vlg/mvtracker

**Dynamic Replica — excluded pending authoritative dataset grant.** The official DynamicStereo repository says the majority of its project is CC-BY-NC and requires accepting a dataset license agreement before downloading Dynamic Replica. Its content includes humans/animals, depth, camera calibration, segmentation, optical flow and long-range pixel trajectories. A third-party Hugging Face mirror displays Apache-2.0 metadata, but that metadata conflicts with the upstream's non-commercial statement and gated access terms and does not establish a commercial grant from the dataset rightsholder. **Disposition: EXCLUDED / do not rely on the mirror's Apache label; require the original dataset agreement and explicit commercial training/derived-weight rights.** Sources: https://github.com/facebookresearch/dynamic_stereo ; https://huggingface.co/datasets/ZhengGuangze/DynamicReplica

**Darmstadt Noise Dataset (DND) — excluded for denoising training.** The official dataset page explicitly permits use only for non-commercial purposes, despite its useful real-camera RAW/sRGB noisy/ground-truth pairs. **Disposition: EXCLUDED from commercial training and product validation datasets unless a separate written commercial grant is obtained.** Source: https://noise.visinf.tu-darmstadt.de/

No dataset or model binaries were downloaded; no training, conversion, mobile build or device test was performed. MV-Kubric remains a conditional research lead, not an approved training source or final model selection.


### Further audit — video matting training pipelines and weight lineage (2026-12-02)

**MatAnyone / MatAnyone 2 — public weights not admitted.** The official repository now includes training instructions. They state that the high-quality VM800 foreground video set contains 826 videos collected from stock-footage sites (Storyblocks, Envato Elements, Motion Array), cannot be publicly released due to licensing restrictions, and is the authors' principal training set. The alternative VideoMatte240K route still uses footage sourced from Storyblocks; ImageMatte additionally requires Distinctions-646 and Adobe Image Matting, which are not automatically cleared by the training-code license. The official repository also does not establish that the released checkpoint was trained solely on a rights-cleared, commercially redistributable subset. **Disposition: EXCLUDE public checkpoint and any derivative pending a full checkpoint-specific data ledger and written commercial training/derived-weight grant for every source.** Training code availability is not a license for the source footage. Source: https://github.com/pq-yang/MatAnyone/blob/main/doc/TRAIN.md

**VideoMaMa — excluded.** The official repository declares CC-BY-NC-4.0 for code unless otherwise specified; its VideoMaMa UNet and DINO projection checkpoints are subject to the Stability AI Community License. Its method relies on a pretrained Stable Video Diffusion prior. Both the non-commercial code license and the separate model license fail NairoClip's commercial/permissive-only gate. **Disposition: EXCLUDED; do not reuse its code, checkpoint or pretrained generative teacher.** Sources: https://github.com/cvlab-kaist/VideoMaMa ; https://cvlab-kaist.github.io/VideoMaMa/

**V-HIM60 / video instance matting — not admitted.** The surfaced project description says its video training subset is synthesized from VM108, VideoMatte240K and CRGNN, while image training uses HHM50K. The inspected description does not provide a complete per-source commercial training and derived-weight rights ledger. Given VideoMatte240K's stock-footage lineage and unresolved rights, a paper-level CC-BY license is not enough to clear the underlying videos. **Disposition: BLOCKED pending exact subset manifests and source-rightsholder grants.** Source: https://instancing.tech/video-instance-matting-v-him60-dataset-and-difficulty-levels

**Clean-room matting direction remains necessary.** The current public human video-matting datasets found in this pass either carry NC/research restrictions, rely on stock footage without a distributable rights ledger, or have incomplete upstream asset provenance. Do not admit them by inference. A permissible route remains generating NairoClip-owned synthetic clips and true alpha mattes from independently licensed commercial 3D human assets, motion and environments, with per-asset license receipts and render manifests; this is a proposed route, not an existing dataset or trained model.

No matting datasets/checkpoints were downloaded; no training, conversion, mobile build or device test was performed.
