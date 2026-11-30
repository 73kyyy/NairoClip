# NairoClip 后续 AI 功能与模型锁定规划（2026-11-30）

> 本文件是后续新增 AI 能力的规划基线。新增功能全部属于 Pro，不进入免费权益。这里的“选定”表示锁定模型家族/实现路线，不代表模型已转换、已下载、已验收或已开放推理。

## 1. 产品边界与硬约束

- Android APK（含内置模型）不超过 500 MiB；安装后全部模型文件不超过 1.3 GiB；APK + 模型总占用不超过 1.8 GB。
- 所有正式模型制品统一交付 FP16 ONNX。FP32/BF16 只作为转换和数值对照输入；不因设备档位自动改成 INT8/FP8/INT4。
- Android 与 iOS 使用完全相同的模型文件、版本、opset、tensor contract 和 SHA-256；Execution Provider 可按平台选择，失败回退 CPU，但不得换模型文件。
- 新增能力均为 Pro。即使功能不使用神经模型（例如 GPU 运动模糊），也必须由 Core 的 Pro 权益门禁拦截，不能只在 UI 隐藏按钮。
- 全软件必须持续联网并通过服务端账号/会员心跳校验。离线时软件整体不可用；本地推理不等于允许离线使用。
- Git 只保存模型元数据、转换脚本、测试、许可证/NOTICE 和签名 manifest，不提交大型权重。
- 任何模型未完成固定 revision、权重许可、FP16 ONNX、精确字节数、SHA-256、输入输出签名、数值/画质回归和 Android/iOS 设备验收前，均保持 unavailable / fail-closed。
- 现有总下载预算 1.3 GiB 是硬上限。新增模型必须纳入全量累计预算；不能通过隐瞒模型、重复计数或擅自降低精度绕过上限。若累计超限，先优化/替换模型组合并重新验收。

## 2. 本次新增功能：全部 Pro

| 功能 | 产品行为 | 会员 | 模型/实现路线 | FP16 / 体积基线 | 状态 |
|---|---|---|---|---|---|
| 老照片修复 | 自动修复划痕、折痕、污点、褪色和画质损坏；人脸细节修复；可选黑白上色；最后复用现有图片超分 | Pro | Microsoft Bringing Old Photos Back to Life（BOPBTL）v1.0 的 Global Restoration + Face Enhancement；DDColor paper_tiny 负责黑白上色；复用现有 Real-ESRGAN x4plus，不重复下载超分模型 | DDColor 源 checkpoint 220 MB，FP16 权重粗估约 110 MB；BOPBTL global/face checkpoint 的准确字节数尚未从上游资产元数据核实，禁止填估算数 | 模型家族已选；移动端导出、依赖裁剪、许可和体积验收未完成 |
| 图片 AI 去模糊 | 修复静态照片失焦/运动模糊；不与图片超分合并 | Pro | NAFNet GoPro width32 deblurring checkpoint；优先使用 OpenCV 发布的 MIT ONNX 参考导出，再按官方权重自行转换 FP16 | 上游公开 checkpoint 约 66 MB FP32，FP16 原始权重粗估约 33 MB；最终 ONNX 大小待实测 | 模型家族已选；训练域泛化、FP16 画质和手机内存待验收 |
| AI 智能调色 | 自动分析照片并预测摄影师可理解的局部参数滤镜；输出可编辑参数/LUT，而非不可逆地重绘每个像素 | Pro | DeepLPF（Deep Local Parametric Filters）；预测 cubic/tone、graduated、elliptical 等局部参数滤镜 | 1.7M 参数；上游约 6.9 MB FP32，FP16 原始权重约 3.45 MB；ONNX 产物待实测 | 模型家族已选；代码/权重声明 MIT，但当前公开 checkpoint 的训练数据来自 Adobe FiveK，必须先完成训练数据商业权利复核；若不能确认可商用，则用商业授权数据重训同一 DeepLPF 架构。FP16 导出和视频时序一致性仍待验证 |
| 运动模糊特效 | 用户主动添加运动拖影；支持线性、径向、变焦、旋转和方向/速度驱动模糊 | Pro | 不下载 AI 模型；GPU shader + 运动矢量/方向场 + 可调快门角度/采样 | 0 MB 模型新增 | GPU 特效管线任务；必须同时接预览与导出 |
| 运动补偿 | 估计连续帧运动，供防抖、时序重建、补帧前处理等使用 | Pro | NeuFlow v2 官方 mixed checkpoint（9M 参数级 edge 模型，固定上游 commit `204b5e3744461d90303b9ff82caa7a1bb56a2ca2`，Apache-2.0）；与陀螺仪/加速度计数据融合。光流模型只负责图像运动估计，不代替传感器同步 | 官方 `neuflow_mixed.pth` 约 34.5 MB FP32；FP16 原始权重约 17.25 MB；ONNX 导出与手机算子/时延验收仍待完成 | 模型家族、Apache-2.0 上游许可和 revision 已选；ONNX 导出、算子和低端机延迟待验收 |
| 果冻效应校正 | 修正 CMOS rolling-shutter 逐行读出导致的斜切、弯曲和摇摆 | Pro | 不新增独立神经模型；优先使用可靠且同步的相机陀螺仪/逐行读出时间做几何校正；缺少陀螺仪时复用 NeuFlow v2 估计逐行运动场 | 0 MB 独立模型；共享 NeuFlow v2 | 自研算法任务；不得复制 Gyroflow GPL-3.0 代码 |

### 2.1 老照片修复模型组合说明

1. BOPBTL Global Restoration 负责整体质量恢复和划痕/损伤修复；Face Enhancement 负责脸部区域恢复。
2. DDColor 只负责黑白照片上色，不承担划痕修复或人脸身份重建。
3. 最终高清放大复用已有 `real_esrgan_x4plus_fp16`，不再引入第二个超分模型。
4. 不把 GFPGAN、CodeFormer 再叠加为默认必需模型，避免多套人脸先验重复重绘、增加模型体积和身份漂移风险。若 BOPBTL Face Enhancement 在实测中无法达到质量门槛，再单独比较 GFPGAN v1.4；CodeFormer 不纳入，因其上游模型许可有非商业限制。
5. BOPBTL 上游仓库已归档，README 说明主要用于学术研究，但仓库同时明确代码与预训练模型使用 MIT。商用分发前必须把 MIT LICENSE、README 用途声明、依赖与权重来源一并交法务复核；未完成复核不得发布模型制品。
6. DDColor 使用 `ddcolor_paper_tiny.pth`，不使用 912 MB 的 full `ddcolor_paper.pth`。FP16 ONNX 的精确字节数仍须实际转换后测量。

7. DeepLPF 上游代码/权重声明 MIT，但其公开预训练权重来自 Adobe FiveK 训练流程；在确认训练数据及模型权重可用于商业分发前，不直接打包该 checkpoint。优先使用已获商业授权的数据重训同一 1.7M 参数架构，保留小体积和可解释 LUT 输出；训练数据许可未清楚前不发布权重。
8. NeuFlow v2 官方仓库采用 Apache-2.0，模型 revision 已固定；训练数据源仍需逐项记录，不能把代码/权重许可证替代数据来源审计。

## 3. 模型/算法复用与避免重复

- 图片超分与老照片修复共用现有 Real-ESRGAN x4plus；不再建一个重复的 AI 人像增强模型。人脸增强作为图片超分/老照片修复的处理选项。
- 视频超分继续使用已选定的 NanoVSR-644k；不能把它和运动补偿、运动模糊混成一个功能。
- RIFE 补帧继续独立负责生成中间帧；NeuFlow v2 运动估计可作为底层共享能力，但不能把“运动补偿”直接标记成 RIFE。
- 运动模糊是主动添加的特效，不是去除模糊；它不需要 AI 权重。
- 果冻效应是滚动快门校正，不是普通防抖或超分。优先 IMU + readout-time 几何模型，视觉光流仅作为没有可靠陀螺仪数据时的后备。
- AI 视频增强不新增一个笼统重复入口：现有视频超分、补帧、运动模糊、运动补偿、果冻校正各自有清晰职责。
- AI 人像增强不独立增加一个重复模型；归入现有图片超分的人脸增强路径，以及老照片修复的人脸恢复阶段。

## 4. 后期再评估（不在本轮选模型）

| 功能组 | 决定 | 权益预设 |
|---|---|---|
| AI 背景生成 + AI 智能扩图 | 后期合并成一个“背景生成与扩展”功能组；不拆成两个重复入口，本轮不锁模型 | 若正式加入，Pro |
| AI 视频去模糊 | 与本轮已选的“图片去模糊”分开评估；必须另做视频时序一致性模型测试，本轮不冒充已选 | 若正式加入，Pro |

## 5. Pro / Free 权益最终划分

### Free（维持既有免费权益）

- Whisper Small multilingual：中文、英文和中英混合 ASR 自动字幕。
- GTCRN：音频降噪。
- PP-OCRv6 Small：OCR。
- EdgeTAM：视频对象分割/遮罩传播（不是人像 Alpha 抠像）。
- RF-DETR Nano：通用目标检测。
- NanoVSR-644k：视频时序超分，作为免费旗舰福利。

### Pro（既有 + 本次新增）

既有 Pro：
- 智能抠像（模型仍待商业许可通过）。
- Practical-RIFE 4.26 视频补帧。
- Real-ESRGAN x4plus / HAT-S 图片超分。
- Mini-BS-RoFormer V2.5 人声/伴奏分离。
- Depth Anything 3 Small 深度图。
- TAPNext++ 512 用户选点跟踪（本次正式从 Free 调整为 Pro）。

本次新增 Pro：
- 老照片修复（BOPBTL + DDColor；共享 Real-ESRGAN）。
- 图片 AI 去模糊（NAFNet GoPro width32）。
- AI 智能调色（DeepLPF）。
- 运动模糊特效（GPU shader，无模型）。
- 运动补偿（NeuFlow v2）。
- 果冻效应/滚动快门校正（IMU + NeuFlow 共享运动场，无独立模型）。

后期若加入，背景生成与智能扩图作为一个 Pro 功能组。

**权益原则：** 本文件中新增的功能没有任何一个纳入 Free。模型开源许可证与 NairoClip 的免费/Pro 商业权益是两回事；开源许可允许商业使用，不代表 NairoClip 必须免费提供。

## 6. FP16 与模型验收标准

- FP16 是统一运行时交付精度，不是“效果一定比 FP32 更好”的等级。每个模型都必须以 FP32/BF16 原模型作为数值与视觉参考。
- 关键画质验收包括：人脸身份保持、细节过锐/蜡像感、色彩偏移、划痕残留/错误补绘、运动边缘鬼影、快速镜头运动稳定性、滚动快门残余弯曲。
- FP16 转换若无法达到画质门槛，不能偷偷转 INT8 或把某一平台改为 FP32；应更换模型/转换方案并重新验收。
- 模型组按原子组安装：BOPBTL global + face 两组 checkpoint 必须版本匹配；DDColor 单独版本；OCR 等现有多文件组规则不变。
- 每个模型最终记录 immutable upstream revision、权重 URL、代码/权重许可证、精确 size_bytes、SHA-256、FP16 ONNX、opset、tensor signature、Android/iOS 相同 hash、低中高设备峰值 RAM/延迟/温升。
- 所有新增模型都计入 1.3 GiB 下载模型总预算。上表中的 FP16 MB 数字仅为源 checkpoint 参数量换算的预算估计，不是最终 ONNX 文件大小；BOPBTL 的大小未查明，不能伪造。

## 7. 开发顺序

1. 先完成现有 PR #33 的 AI 模型目录、Pro gate、在线授权和 CI fail-closed 收尾；不合并 PR #32/#33，不切换正式 Activity，不删除 WebView fallback。
2. 完成当前 TAPNext++ Pro 变更的 Core/C API/model catalog/单测一致性验证。
3. 固定新模型的完整上游 revision 和单独权重许可证；先做 BOPBTL / NAFNet / DeepLPF / NeuFlow / DDColor 转换样本，不生成生产 manifest。
4. 先交付模型无关的运动模糊 GPU 效果与滚动快门几何校正设计；预览与导出必须一致。
5. 再做 NeuFlow 运动估计 adapter，供运动补偿与无 IMU 的果冻校正共享。
6. 再接图片去模糊、智能调色、老照片修复；所有功能必须有真实图片集质量测试、取消/失败/内存压力测试和撤销回写。
7. 只有 Android arm64 + iOS arm64 + 桌面三端同一 FP16 artifact 全部通过，才更新生产 manifest 和 UI 的可用状态。

## 8. 上游证据

- BOPBTL: https://github.com/microsoft/Bringing-Old-Photos-Back-to-Life （v1.0；MIT；仓库归档；README 有 research-purpose 提示）
- DDColor: https://github.com/piddnad/DDColor ; tiny checkpoint: https://huggingface.co/piddnad/DDColor-models/blob/main/ddcolor_paper_tiny.pth （Apache-2.0；220 MB）
- NAFNet: https://github.com/megvii-research/NAFNet ; mobile-friendly MIT ONNX reference: https://huggingface.co/opencv/deblurring_nafnet （GoPro width32 参考源 checkpoint约 66 MB）
- DeepLPF: https://github.com/sjmoran/deeplpf-image-enhancement （MIT；1.7M 参数；约 6.9 MB FP32）
- NeuFlow v2: https://github.com/neufieldrobotics/NeuFlow_v2 （Apache-2.0；官方 mixed checkpoint 约 34.5 MB；上游 revision `204b5e3744461d90303b9ff82caa7a1bb56a2ca2`）
- Gyroflow 只作滚动快门/陀螺仪算法研究参考：https://github.com/gyroflow/gyroflow （GPL-3.0，不复制其代码或链接其 GPL core）
