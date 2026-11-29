# NairoClip AI 模型候选许可与署名

本文件只列出当前模型审核中的候选模型及许可义务，不表示权重已被下载、集成或正式发布。正式分发必须以 `docs/AI_MODEL_SELECTION_REVIEW_2026-11-29.md` 中的固定 revision、权重许可、FP16 产物和 SHA-256 验收记录为准。

| 模型候选 | 上游 | 当前许可结论 | 署名/分发要求 |
|---|---|---|---|
| Real-ESRGAN x4plus | https://github.com/xinntao/Real-ESRGAN | BSD-3-Clause | 随分发保留版权、许可和免责声明；权重来源与转换产物需单独固定 |
| HAT-S x4 | https://github.com/XPixelGroup/HAT | Apache-2.0 | 保留 Apache-2.0 与上游 NOTICE；固定具体 checkpoint |
| Practical-RIFE 4.26 | https://github.com/hzwer/Practical-RIFE | MIT | 保留版权与 MIT 许可文本 |
| Whisper Small multilingual | https://github.com/openai/whisper | MIT | 保留 OpenAI 版权与 MIT 许可；保留 tokenizer/词表来源信息 |
| Mini-BS-RoFormer V2.5 | https://huggingface.co/HiDolen/Mini-BS-RoFormer-V2.5 | 模型卡声明 MIT | 固定模型卡 revision；保留作者署名及 MIT 文本；BF16→FP16 转换需记录 |
| GTCRN | https://github.com/Xiaobin-Rong/gtcrn | MIT | 保留版权与 MIT 许可 |
| PP-OCRv6 Small | https://github.com/PaddlePaddle/PaddleOCR | Apache-2.0 | detector、recognizer、字典与配置作为同一版本包；逐项保留许可 |
| EdgeTAM | https://github.com/facebookresearch/EdgeTAM | Apache-2.0 | 保留 Meta/上游版权与 Apache-2.0；权重及 ONNX 转换来源固定 |
| TAPNext++ | https://huggingface.co/google/tapnet | Apache-2.0 | 固定 checkpoint revision，保留 Apache-2.0 |
| Depth Anything 3 Small | https://github.com/ByteDance-Seed/Depth-Anything-3 | Small/Base 为 Apache-2.0 候选 | 只考虑 Small；Large/Giant 等 CC-BY-NC 变体不得用于商业版本 |
| RF-DETR Nano | https://rfdetr.roboflow.com/ | Apache-2.0 候选 | 固定 Nano 权重 revision；禁止混入 XL/2XL 或未核验权重 |
| COLMAP（3D 相机跟踪工具链） | https://github.com/colmap/colmap | BSD-3-Clause | COLMAP 本体与第三方依赖分开审计、保留各自许可 |

## 明确排除 / 暂停

- RVM：上游代码按 GPL-3.0 重新发布；当前商业闭源分发不采用。
- PP-MattingV2：代码仓库许可证不能替代预训练权重许可证；上游权重商业再分发条款未明确，暂不自动下载或打包。
- M2M100、OPUS-MT、VITS、MODNet、MiDaS、UVR-MDX、旧 Whisper tiny、旧超分/补帧 ID：已不属于当前候选生产目录，不得再由下载器或 APK 资产引入。
- 所有候选权重在 FP16 导出、张量签名、数值/质量对照、精确体积和 SHA-256 完成前，均不得进入签名生产 manifest。

本文件不构成法律意见。遇到权重许可、训练数据、再分发权或上游授权不明确的模型，按“不准入”处理。
