> **2026-12-02 strategy update:** This historical runtime baseline does not define the current model selection. The project now adopts existing third-party pretrained weights where exact weight/data/redistribution rights and runtime compatibility are cleared. See `docs/AI_PRETRAINED_MODEL_ADOPTION_2026-12-02.md`. Keep all artifacts fail-closed until exact validation passes.

# NairoClip AI 模型锁定与运行时接入基线

- 状态：历史六模型基线，已被 `docs/AI_MODEL_NATIVE_UI_CONTRACT.md` 的扩展能力迁移方案取代；不得作为当前生产 catalog 或下载清单
- 目标分支：`work/ai-model-runtime-lock`
- 平台：Android / iOS / Windows / macOS / Linux
- 统一推理运行时：ONNX Runtime 1.22.0（先沿用仓库现有版本，升级须单独验证）
- 手机端模型文件：Android 与 iOS 必须使用完全相同的 ONNX 文件、模型版本和 SHA-256；不将完整模型放入安装包。
- 桌面端：与手机端使用相同模型文件，随 Windows/macOS/Linux 软件包分发。
- 体积边界（2026-11-30 更新）：APK 与下载模型均不设独立容量上限；应用本体及 APK 内置/下载的全部模型合计占用≤1.8 GiB，这是唯一硬容量上限。
- 精度：FP16 为默认交付精度；模型源为 BF16/FP32 时，转换必须保留转换脚本、工具版本、输入输出签名和 FP32 对照验收记录。
- 编解码：视频、图像、音频编解码使用操作系统能力，不因 AI 模型接入重新引入自带 H.264/H.265 编解码器。

## 1. 历史产品模型范围（已废止，不可用于新打包）

**本节仅用于解释旧分支实现，不代表当前选型。** 当前扩展能力范围、APK/下载区分配、UI 接口和未完成门禁以 `docs/AI_MODEL_NATIVE_UI_CONTRACT.md` 为唯一迁移依据。下表六项不得继续作为新版本的完整模型清单。

| 功能 | 锁定模型 | 上游版本/权重 | 许可基线 | 交付精度与形态 |
|---|---|---|---|---|
| 视频超分 | Real-ESRGAN x4plus | xinntao/Real-ESRGAN 官方 v0.1.0 `RealESRGAN_x4plus.pth` | BSD-3-Clause（保留上游版权与许可文本） | FP16 ONNX；分块推理，统一 4× 主模型；2× 由高质量缩放路径生成，不另设第二模型 |
| 视频补帧 | Practical-RIFE 4.25 | hzwer/Practical-RIFE v4.25 官方权重 | 上游 README 声明训练权重与项目同为 MIT | FP16 ONNX；固定输入/输出签名，支持逐对帧与 timestep；不使用 FILM |
| ASR/自动字幕 | OpenAI Whisper small multilingual | 官方 `small` 多语言权重；仅开放中文/英文识别任务 | 上游代码与权重 MIT | FP16 ONNX encoder/decoder；保留 tokenizer、词表、special-token 配置；不启用语音翻译、不引入强制对齐模型 |
| 人声分离 | Mini-BS-RoFormer V2.5 46.2M | HiDolen/Mini-BS-RoFormer-V2.5-46.2M | 模型卡标注 MIT；分发时附带模型卡、LICENSE 和来源 | BF16 源权重转换 FP16 ONNX；44.1 kHz、8 秒分块，输出 vocals/accompaniment |
| 音频降噪 | DPDFNet8 48 kHz HR | ceva-ip/DPDFNet 的 `dpdfnet8_48khz_hr.onnx`，固定上游提交 `dd6818d00f50c836fed43a6243ebe49116de5964` | Apache-2.0 | 官方 ONNX 流式模型；保持状态张量与分块边界，48 kHz；不以现有谱减 DSP 冒充 AI 模型 |
| OCR | PP-OCRv6 Small | PaddlePaddle 官方 small detector + recognizer | Apache-2.0 | FP16 ONNX detector + recognizer + 官方字典/配置；中英文识别 |

### 选型理由与排除项

- 超分选择 x4plus，不选择体积极小但质量取向不同的 General-x4v3 作为主模型。必须做 FP32/FP16 画质对照和视频连续帧闪烁测试。
- 补帧选择 Practical-RIFE 4.25，不选择 FILM；上游将 4.25 作为多数场景默认推荐版本。模型转换不是官方现成 ONNX 包，必须自行导出并逐层/端到端对照，导出未验收前不得标为已可用。
- ASR 选择 Whisper small multilingual，而不是继续沿用仓库当前 Whisper-tiny 专用实现。small 的 244M 参数级别，FP16 权重理论量约 488 MB，按模型包预留约 490 MB；官方模型可中英识别并产生时间戳 token。应用只开放中文和英文，禁止调用其翻译任务。
- 人声分离锁定 Mini-BS-RoFormer V2.5 46.2M；上游模型卡给出 46.2M 参数、44.1 kHz、8 秒分块和 MIT 标识。转换 BF16→FP16 后必须以原始 BF16/FP32 参考推理验证 SDR 与波形误差。
- 降噪选择 DPDFNet8 48 kHz HR；当前 core 中的谱减法仅作为非 AI 兼容/回退算法，不能显示为已完成 AI 推理。
- OCR 选择 PP-OCRv6 Small，不用 Tiny 降低识别质量；检测与识别模型、字典、配置必须作为一个不可拆分版本包安装。

## 2. 统一运行时

- 统一 ONNX Runtime 1.22.0，Android/iOS/桌面统一模型文件与 opset；平台仅选择执行提供程序，不允许因平台不同换一套模型权重。
- Android：优先 XNNPACK；设备/算子适配通过能力探测后尝试 NNAPI；任何 EP 创建失败、算子不支持或运行失败，安全回退 CPU。
- iOS：优先 XNNPACK；探测可用后尝试 CoreML；失败回退 CPU。
- Windows：DirectML（可用时）→ CPU；macOS：CoreML（可用时）→ CPU；Linux：CUDA（可用时）→ CPU。桌面执行提供程序不可用不得阻止 CPU 推理。
- 设备档位、量化选择由 core 的 DeviceProfile/Quantization 推荐规则作为唯一事实来源；Android/iOS 不重复实现设备分档。
- 只有已通过该模型的执行提供程序算子覆盖、精度与性能验收，才允许把它标为可用。不得仅根据编译宏或平台宏宣称 NNAPI/CoreML 已经启用。

## 3. 下载、校验、安装与生命周期

1. 应用启动后，模型清单通过 HTTPS 获取；清单必须有签名、版本、模型 ID、文件名、精确字节数、SHA-256、来源许可、运行时版本、opset、输入输出签名和分片信息。
2. 安装后在应用图标可用时启动模型准备流程；首次网络下载前展示一次明确同意，允许 Wi-Fi/移动数据；拒绝后不反复弹窗、不阻止非 AI 功能，用户可从系统设置重新授权。
3. 下载使用可恢复分段传输；校验 HTTPS、签名、精确文件大小和 SHA-256。任何不匹配均删除临时文件并报告失败。
4. 解压/解密/安装写入 app-private 模型目录；先写临时目录，完成校验后原子切换；模型目录不可执行任意下载脚本。
5. 推理前检查模型版本、SHA-256、ONNX opset、输入输出名称/类型/维度；失败时模型状态为不可用，不能回退成伪造推理结果。
6. 推理按功能加载，使用完释放 Session/临时张量；支持任务取消、进度、暂停/恢复、内存压力卸载与重新加载。
7. 用户拒绝下载或模型缺失时，剪辑、导入、普通导出等非 AI 能力仍可用；调用 AI 功能时明确提示该模型未准备好。
8. 模型更新使用版本目录 + 原子指针切换；失败保留最后一个校验通过的版本。卸载只删除模型资产，不删除用户工程、素材或输出文件。

## 4. 六项功能的文件与接口接线要求

| 功能 | 现有 core 基础 | 必须完成的适配工作 |
|---|---|---|
| 超分 | `super_res_ai.h/.cpp`、`nc_superres_*` | 替换模型 ID/预处理元数据；验证 x4plus 输出倍率与通道；分块 halo/拼接；2×/4×语义与导出一致 |
| 补帧 | `interpolation_ai.h/.cpp`、`nc_interpolation_*` | 将 RIFE 旧模型签名与 v4.25 导出签名对齐；校验 timestep、padding、色彩空间和帧尺寸；运动遮挡与场景切换测试 |
| ASR | `speech_ai.h/.cpp`、`nc_speech_*` | Whisper small 的动态模型维度、tokenizer、KV cache、语言 token、时间戳 token、分段/取消/解码长度限制；只允许 zh/en |
| 人声分离 | `stem_ai.h/.cpp`、`nc_stem_*` | 替换旧 UVR-MDX 张量形状和 STFT 参数；适配 BS-RoFormer 的复数谱、窗口/归一化、分块 overlap-add 与输出声道 |
| 降噪 | `audio_denoise.h/.cpp`、`nc_set_clip_denoise` | 新增 DPDFNet streaming session；输入重采样至 48 kHz；管理模型状态张量、流起止、声道、延迟与尾块；谱减法只作为明确标注的 DSP 路径 |
| OCR | 目前没有完整 OCR 模型闭环 | 新增 OCR adapter、图像预处理、det→box/rotate/crop→rec、字典解码、坐标回映射、语言/置信度、任务状态与 C ABI；输出可编辑文本/字幕草稿，不直接覆盖工程内容 |

平台层还必须提供：模型清单签名验证、下载器、SHA-256、原子安装、模型目录路径解析、密钥生命周期、设备档位桥接、ORT EP 探测、模型 Session 生命周期、AI task 进度/取消与错误回传。模型管理器只负责状态与元数据，不直接访问网络或平台文件系统。

## 5. 版本固定与 SHA-256 策略

以下为上游来源固定依据；**转换后的 NairoClip ONNX 产物必须重新计算 SHA-256 并提交到正式 manifest**，不得把源权重哈希误用为转换产物哈希。

- Whisper small 官方源权重：OpenAI Whisper 官方模型映射中的 small checkpoint SHA-256：`9ecf779972d90ba49c06d968637d720dd632c55bbf19d441fb42bf17a411e794`。
- DPDFNet8 48 kHz HR ONNX：上游提交 `dd6818d00f50c836fed43a6243ebe49116de5964`；文件 SHA-256：`7b3afbb260a08fe9af3d16e3bda992971be1e7e951d1dee7c2d235f5c43f5631`；字节数 14,857,107。
- PP-OCRv6 Small detector：SHA-256 `d73e0058b7a8086bbd57f3d10b8bcd4ff95363f67e06e2762b5e814fe9c9410e`；recognizer：`5435fd747c9e0efe15a96d0b378d5bd157e9492ed8fd80edf08f30d02fa24634`。两者还需固定官方字典和配置文件哈希。
- Mini-BS-RoFormer V2.5：固定上游模型仓库 `HiDolen/Mini-BS-RoFormer-V2.5-46.2M` 的已审查 revision；FP16 ONNX 产物哈希在转换验收后登记。
- Practical-RIFE 4.25：固定官方 v4.25 权重发布资产；转换 ONNX 产物哈希在验收后登记。
- Real-ESRGAN x4plus：固定官方 v0.1.0 `RealESRGAN_x4plus.pth`；转换 ONNX 产物哈希在验收后登记。

未写入正式 manifest 的哈希不得作为生产下载校验值。禁止使用浮动的 `main/latest` 下载 URL 作为生产模型版本。

## 6. 验收门槛

每个模型必须全部通过以下项目才可在产品目录标记为“可用”：

- 来源、模型卡、代码许可、权重许可、第三方转换代码许可、NOTICE/版权声明齐全。
- 源权重和转换产物固定 revision、字节数与 SHA-256。
- ONNX checker、opset、输入/输出签名、动态/固定维度和算子覆盖检查通过。
- FP16 与 FP32/BF16 基准集对照：图像 PSNR/SSIM/LPIPS（超分）、帧插值 PSNR/SSIM/运动区域伪影（补帧）、WER/CER 和时间戳单调性（ASR）、SDR/波形误差（分离）、SI-SDR/语音保真与噪声抑制（降噪）、检测 Hmean/识别准确率（OCR）。
- Android arm64-v8a、iOS arm64、Windows x64、macOS arm64/x64、Linux x64 至少完成 CPU 正确性测试；各硬件 EP 单独测试并记录回退路径。
- 4GB/6GB/8GB/12GB 设备内存峰值、连续任务稳定性、取消/重试、低内存卸载和离线推理通过。
- 安装/升级/断点续传/校验失败/空间不足/网络中断/原子回滚/删除恢复测试通过。
- Android/iOS 模型包 SHA-256 完全一致；桌面同样使用相同权重，不允许平台特供权重分叉。

## 7. 重要现状（本文件创建时的仓库核验）

- core 已有模型管理状态机、设备档位/量化推荐、AI task 状态、若干 AI adapter 和 C ABI。
- 当前模型目录仍包含旧的 `whisper_zh`、`flow_interp`、`super_res_2x4x`、`stem_sep`，并残留翻译/深度等非本次保留模型；必须按本文件收敛目录，但保留历史枚举/序列化兼容。
- 当前 ASR adapter 是 Whisper-tiny 专用形状/参数，不能直接装载 Whisper small。
- 当前人声分离 adapter 仍是 UVR-MDX 输入形状，不兼容 Mini-BS-RoFormer。
- 当前降噪实现是经典谱减 DSP，不是 DPDFNet AI。
- 当前没有完整 OCR 模型 adapter/端到端功能链。
- 当前 Android 构建曾显式使用 `-DNAIROCLIP_ORT_ROOT=OFF`；在引入 Android ONNX Runtime 依赖与实际 EP 之前，Android AI 推理不可用。
- 本文件不把模型选型冻结误报为模型已经转换、下载、安装或真机推理成功。

## 8. 上游来源

- Real-ESRGAN：`https://github.com/xinntao/Real-ESRGAN`
- Practical-RIFE：`https://github.com/hzwer/Practical-RIFE`
- Whisper：`https://github.com/openai/whisper`
- Mini-BS-RoFormer V2.5：`https://huggingface.co/HiDolen/Mini-BS-RoFormer-V2.5-46.2M`
- DPDFNet：`https://github.com/ceva-ip/DPDFNet`
- PP-OCRv6 Small detector：`https://huggingface.co/PaddlePaddle/PP-OCRv6_small_det_onnx`
- PP-OCRv6 Small recognizer：`https://huggingface.co/PaddlePaddle/PP-OCRv6_small_rec_onnx`
- ONNX Runtime mobile deployment：`https://onnxruntime.ai/docs/tutorials/mobile/`
- ONNX Runtime execution providers：`https://onnxruntime.ai/docs/execution-providers/`
