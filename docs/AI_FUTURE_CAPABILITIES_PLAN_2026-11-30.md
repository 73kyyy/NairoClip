# NairoClip 后续 AI 功能与模型锁定规划（2026-11-30）

> 本文件是后续新增 AI 能力的规划基线。新增功能中，需要 AI 模型权重的能力纳入 Pro；不需要模型权重、由传统图像处理/GPU shader/传感器几何算法实现的能力纳入 Free。这里的“选定”表示锁定模型家族/实现路线，不代表模型已转换、已下载、已验收或已开放推理。

## 1. 产品边界与硬约束

- Android APK 与安装后下载模型均不设独立容量上限；唯一硬上限是安装后的应用本体 + APK 内置模型 + 下载模型合计不超过 1.8 GiB。
- 所有正式模型制品统一交付 FP16 ONNX。FP32/BF16 只作为转换和数值对照输入；不因设备档位自动改成 INT8/FP8/INT4。
- Android 与 iOS 使用完全相同的模型文件、版本、opset、tensor contract 和 SHA-256；Execution Provider 可按平台选择，失败回退 CPU，但不得换模型文件。
- 新增且依赖模型权重的 AI 能力纳入 Pro；纯算法/Shader/传感器功能不额外收费，纳入 Free。Pro 门禁必须由 Core 实施，不能只在 UI 隐藏按钮。
- 全软件必须持续联网并通过服务端账号/会员心跳校验。离线时软件整体不可用；本地推理不等于允许离线使用。
- Git 只保存模型元数据、转换脚本、测试、许可证/NOTICE 和签名 manifest，不提交大型权重。
- 任何模型未完成固定 revision、权重许可、FP16 ONNX、精确字节数、SHA-256、输入输出签名、数值/画质回归和 Android/iOS 设备验收前，均保持 unavailable / fail-closed。
- 应用本体和所有交付位置的模型共用 1.8 GiB 总容量硬上限。新增模型必须纳入全量累计预算；不能通过隐瞒模型、重复计数或擅自降低精度绕过上限。若累计超限，先优化/替换模型组合并重新验收。

## 2. 本次新增功能：全部 Pro

| 功能 | 产品行为 | 会员 | 模型/实现路线 | FP16 / 体积基线 | 状态 |
|---|---|---|---|---|---|
| 老照片修复 | 自动修复划痕、折痕、污点、褪色和画质损坏；人脸细节修复；可选黑白上色；最后复用现有图片超分 | Pro | Microsoft Bringing Old Photos Back to Life（BOPBTL）v1.0 的 Global Restoration + Face Enhancement；DDColor paper_tiny 负责黑白上色；复用现有 Real-ESRGAN x4plus，不重复下载超分模型 | DDColor 源 checkpoint 220 MB，FP16 权重粗估约 110 MB；BOPBTL global/face checkpoint 的准确字节数尚未从上游资产元数据核实，禁止填估算数 | 模型家族已选；移动端导出、依赖裁剪、许可和体积验收未完成 |
| 图片 AI 去模糊 | 修复静态照片失焦/运动模糊；不与图片超分合并 | Pro | NAFNet GoPro width32 deblurring checkpoint；优先使用 OpenCV 发布的 MIT ONNX 参考导出，再按官方权重自行转换 FP16 | 上游公开 checkpoint 约 66 MB FP32，FP16 原始权重粗估约 33 MB；最终 ONNX 大小待实测 | 模型家族已选；训练域泛化、FP16 画质和手机内存待验收 |
| AI 智能调色 | 自动分析照片并预测摄影师可理解的局部参数滤镜；输出可编辑参数/LUT，而非不可逆地重绘每个像素 | Pro | DeepLPF（Deep Local Parametric Filters）；预测 cubic/tone、graduated、elliptical 等局部参数滤镜 | 1.7M 参数；上游约 6.9 MB FP32，FP16 原始权重约 3.45 MB；ONNX 产物待实测 | 模型家族已选；代码许可存在来源差异：原始 `parisots/DeepLPF` 文件声明 BSD-0-Clause，作者维护的 `sjmoran/deeplpf-image-enhancement` 仓库声明 MIT 并提供 Adobe-DPE checkpoint。两个仓库的代码许可不能自动证明该 checkpoint 的再分发权；MIT-Adobe FiveK 数据集及衍生权重的商业使用/分发权仍需单独核验。未完成前不得下载、打包或发布；必要时用商业授权数据重训同一架构。FP16 导出和视频时序一致性仍待验证 |
| 运动模糊特效 | 用户主动添加运动拖影；支持线性、径向、变焦、旋转和方向/速度驱动模糊 | **Free** | 不下载 AI 模型；GPU shader + 时间采样/方向控制 + 可调快门角度 | 0 MB 模型新增 | 免费基础效果；必须同时接预览与导出 |
| 运动补偿 | 估计连续帧运动，供防抖、时序重建、补帧前处理等使用 | Pro | NeuFlow v2 约 9M 参数的 Apache-2.0 架构；不采用官方 `neuflow_mixed.pth`，计划从零训练 NairoClip 自有权重，训练数据候选为 TartanAir V2 + Spring（均 CC BY 4.0，需固定版本并保留归属声明）。与 IMU 融合；光流模型只负责图像运动估计，不代替传感器同步 | 同架构 FP32 参考权重约 34.5 MB；自训 FP16 原始参数体积预期约 17.25 MB，最终 ONNX/external data 必须实测 | 官方 mixed checkpoint 因其列出的 FlyingChairs、FlyingThings3D、KITTI、Sintel 等数据的非商业限制而阻断。改走自训路线：TartanAir V2 提供光流模态且 CC BY 4.0（https://tartanair.org/）；Spring 提供光流真值且 CC BY 4.0（https://darus.uni-stuttgart.de/dataset.xhtml?persistentId=doi%3A10.18419%2FDARUS-3376）。仍需锁定具体数据版本/资产来源、确认全部依赖资产权利、训练/验证拆分和归属声明；模型尚未训练，不能视为商用权利或性能已通过 |
| 果冻效应校正（基础） | 使用相机陀螺仪/逐行读出时间修正 CMOS rolling-shutter 造成的斜切、弯曲和摇摆 | **Free** | 纯 IMU + readout-time 几何校正，不依赖神经模型；设备缺少可靠传感器数据时明确提示基础校正受限 | 0 MB 模型新增 | 免费基础版；不得复制 Gyroflow GPL-3.0 代码 |

### 2.1 老照片修复模型组合说明

1. BOPBTL Global Restoration 负责整体质量恢复和划痕/损伤修复；Face Enhancement 负责脸部区域恢复。
2. DDColor 只负责黑白照片上色，不承担划痕修复或人脸身份重建。
3. 最终高清放大复用已有 `real_esrgan_x4plus_fp16`，不再引入第二个超分模型。
4. 不把 GFPGAN、CodeFormer 再叠加为默认必需模型，避免多套人脸先验重复重绘、增加模型体积和身份漂移风险。若 BOPBTL Face Enhancement 在实测中无法达到质量门槛，再单独比较 GFPGAN v1.4；CodeFormer 不纳入，因其上游模型许可有非商业限制。
5. BOPBTL 上游仓库已归档，README 说明主要用于学术研究，但仓库同时明确代码与预训练模型使用 MIT。商用分发前必须把 MIT LICENSE、README 用途声明、依赖与权重来源一并交法务复核；未完成复核不得发布模型制品。
6. DDColor 使用 `ddcolor_paper_tiny.pth`，不使用 912 MB 的 full `ddcolor_paper.pth`。FP16 ONNX 的精确字节数仍须实际转换后测量。

7. DeepLPF 存在不同上游仓库：原始 `parisots/DeepLPF` 文件声明 BSD-0-Clause；作者维护的 `sjmoran/deeplpf-image-enhancement` 仓库声明 MIT，并提供 Adobe-DPE checkpoint。MIT-Adobe FiveK 官方 `LicenseAdobeMIT.txt` 明确限定研究用途，禁止以商业优势或金钱报酬为目的使用（https://data.csail.mit.edu/graphics/fivek/legal/LicenseAdobeMIT.txt；Adobe 对应许可 https://data.csail.mit.edu/graphics/fivek/legal/LicenseAdobe.txt）。必须锁定唯一代码/权重来源并分别审查权重再分发和训练数据衍生权利；不能将两个仓库的许可混为一谈。未取得明确商用权利前不得使用公开 checkpoint，优先以商业授权数据重训同一架构。
8. NeuFlow v2 官方代码架构仓库声明 Apache-2.0，但官方 `neuflow_mixed.pth` 不能用于 NairoClip 商业发布：上游训练/评测列表涉及 FlyingChairs、FlyingThings3D、KITTI、Sintel 等数据，其中 FlyingChairs / SceneFlow 明确禁止商业使用、KITTI 为 CC BY-NC-SA 3.0、Sintel 限非商业科学研究。**不下载、不镜像、不转换该官方 checkpoint。**保留 NeuFlow v2 架构作为候选，改为从零训练 NairoClip 自有权重：优先使用 TartanAir V2（含光流模态，CC BY 4.0，https://tartanair.org/）和 Spring（含光流真值，CC BY 4.0，https://darus.uni-stuttgart.de/dataset.xhtml?persistentId=doi%3A10.18419%2FDARUS-3376）。训练前还需固定数据版本、逐项核验数据包内资产/第三方依赖、保存 attribution、拆分独立验证集并确认数据可用于商业训练及衍生权重分发；未训练、未验收前继续保持 Pending。


**NeuFlow 自训数据接入技术核验（固定上游 commit `204b5e3744461d90303b9ff82caa7a1bb56a2ca2`）**：上游 `data_utils/datasets.py`（blob `16217f70242ac6eb76f74b75fe516051f88a6ad6`）现有 loader 包含 FlyingChairs、FlyingThings3D、Sintel、KITTI、HD1K、VIPER、NeuSim，但没有 TartanAir V2 / Spring；`build_train_dataset()` 也把训练 stage 硬编码到旧数据集。自训不能直接复用原 mixed checkpoint 或原 stage，需要新增独立的 TartanAir/Spring loader 与训练 stage。实施要求：统一 RGB/flow 坐标约定和有效像素/遮挡 mask；处理 TartanAir 与 Spring 的分辨率、帧对、相机运动/flow 格式；按场景序列拆分训练/验证，避免相邻帧泄漏；记录数据版本、文件清单、SHA-256 与 CC BY 4.0 attribution；从随机初始化训练，导出 FP16 ONNX，再做 PyTorch/ONNX 数值对齐和 Android/iOS 设备验收。以上 loader、训练和权重均尚未实现。

## 3. 模型/算法复用与避免重复

- 图片超分与老照片修复共用现有 Real-ESRGAN x4plus；不再建一个重复的 AI 人像增强模型。人脸增强作为图片超分/老照片修复的处理选项。
- 视频超分继续使用已选定的 NanoVSR-644k；不能把它和运动补偿、运动模糊混成一个功能。
- RIFE 补帧继续独立负责生成中间帧；NeuFlow v2 运动估计可作为底层共享能力，但不能把“运动补偿”直接标记成 RIFE。
- 运动模糊是主动添加的特效，不是去除模糊；它不需要 AI 权重。
- 果冻效应基础校正使用 IMU + readout-time 几何模型，纳入 Free；使用 NeuFlow 光流估计的增强校正作为 Pro 增强模式，不把它伪装成无模型功能。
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
- GPU 运动模糊特效：不使用 AI 模型，免费。
- 基础果冻效应/滚动快门校正：IMU + readout-time 几何算法，不使用 AI 模型，免费。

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
- 运动补偿（NeuFlow v2）。
- NeuFlow 光流增强型果冻效应校正（Pro；与基础 IMU 校正分开标识）。

本次新增 Free：GPU 运动模糊特效；IMU/逐行读出时间驱动的基础果冻效应校正。

本次新增 Pro：NeuFlow v2 运动补偿，以及基于 NeuFlow 光流的增强型果冻效应校正。

后期若加入，背景生成与智能扩图作为一个 Pro 功能组。

**权益原则：** 需要新增神经模型权重的功能纳入 Pro；纯 GPU/传统算法功能纳入 Free。模型开源许可证与 NairoClip 的免费/Pro 商业权益是两回事；开源许可允许商业使用，不代表 NairoClip 必须免费提供。

## 6. FP16 与模型验收标准

- FP16 是统一运行时交付精度，不是“效果一定比 FP32 更好”的等级。每个模型都必须以 FP32/BF16 原模型作为数值与视觉参考。
- 关键画质验收包括：人脸身份保持、细节过锐/蜡像感、色彩偏移、划痕残留/错误补绘、运动边缘鬼影、快速镜头运动稳定性、滚动快门残余弯曲。
- FP16 转换若无法达到画质门槛，不能偷偷转 INT8 或把某一平台改为 FP32；应更换模型/转换方案并重新验收。
- 模型组按原子组安装：BOPBTL global + face 两组 checkpoint 必须版本匹配；DDColor 单独版本；OCR 等现有多文件组规则不变。
- 每个模型最终记录 immutable upstream revision、权重 URL、代码/权重许可证、精确 size_bytes、SHA-256、FP16 ONNX、opset、tensor signature、Android/iOS 相同 hash、低中高设备峰值 RAM/延迟/温升。
- 所有新增模型都计入 1.8 GiB 安装后总占用预算，不区分 APK 内置或安装后下载。上表中的 FP16 MB 数字仅为源 checkpoint 参数量换算的预算估计，不是最终 ONNX 文件大小；BOPBTL 的大小未查明，不能伪造。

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

## 9. 2026-11-30 全模型体积预估（非生产 manifest）

按目前已选模型与本规划新增候选模型的公开参数/权重尺寸，先做一次保守容量盘点。单位统一按十进制 MB 估算，最终以转换后的 FP16 ONNX 文件精确字节数为准。**本估算包含 DeepLPF 与 NeuFlow v2 等尚未取得商业权利批准的候选模型，仅用于预算压力测试，不表示它们可进入生产 manifest 或可商用发布。

### 9.1 现有模型集合

> 本表是研发阶段的粗略预算草表，不是制品测量结果。TAPNext++ 512 与 DA3-SMALL 的旧体积数值已撤销，改为 TBD；任何 TBD、估算值、源权重值都不能填入生产 manifest。只有全部最终 FP16 ONNX、tokenizer/dictionary/config、external-data shard 等真实文件落盘并逐项计算 SHA-256 后，才可给出准确总字节数。

| 模型 | FP16 预算估算（MB） | 依据/不确定性 |
|---|---:|---|
| Whisper Small multilingual | 488 | 244M 参数 × 2 bytes；不含 tokenizer/图优化开销 |
| GTCRN | 0.1 | 48.2K 参数量级，预留值 |
| PP-OCRv6 Small detector + recognizer | 16 | 上游两模型约 32 MB FP32，按半精度估算；字典/配置另计少量 |
| EdgeTAM encoder + memory encoder + decoder | 30.65 | Qualcomm 公布 FP32 合计 61.3 MB，按 FP16 折半 |
| TAPNext++ 512 | TBD — 不计入精确小计 | 官方 checkpoint 的 512×512 文件字节数与 SHA-256 尚未从权威源核实；PointOdyssey/Kubric-1024 训练数据权利未清除，禁止进入生产包 |
| RF-DETR Nano | 61 | 官方检测模型约 30.5M 参数，按 FP16 原始权重估算 |
| NanoVSR-644k | 1.5 | 源权重 3,001,663 bytes，FP16 参数权重估算 |
| Practical-RIFE 4.26 | 22.7 | 当前文档记录的社区 ONNX 参考大小；精度/来源尚待核验，按完整文件计入 |
| Real-ESRGAN x4plus | 32.19 | 已公开可复现 FP16 ONNX 样本；生产转换需独立验证 |
| HAT-S x4 | 40.5 | 81.1 MB FP32 checkpoint 折半 |
| Mini-BS-RoFormer V2.5 | 92.4 | 46.2M 参数 × 2 bytes |
| Depth Anything 3 Small | TBD — 不计入精确小计 | 官方 model zoo 只确认 0.08B 参数和 Apache-2.0 模型身份；先前约 131 MB FP32 数值未核实，训练数据权利与 FP16 ONNX 体积未通过 |
| **现有模型粗估小计（不含 TAPNext++ / DA3-Small）** | **785.04** | 仍含其他模型的估算/未核实数据；不能作为最终实际体积或证明 1.8 GiB 已满足；不含尚未批准的 Matting 模型 |

### 9.2 本次新增模型集合

| 新模型 | FP16 预算估算（MB） | 依据/不确定性 |
|---|---:|---|
| DDColor Tiny | 110 | 220 MB 源 checkpoint 折半 |
| NAFNet GoPro width32 | 33 | 约 66 MB FP32 源 checkpoint 折半 |
| DeepLPF | 3.45 | 1.7M 参数 × 2 bytes；须先解决训练数据商业权利，现有公开权重暂不直接打包 |
| NeuFlow v2 | 17.25 | 约 34.5 MB FP32 mixed checkpoint 折半；仅预算估算，训练数据商业权利未清，禁止生产分发 |
| **新增模型已知小计** | **163.70** | 不含 BOPBTL Global / Face 两组 checkpoint |

### 9.3 当前可计算总量与预算判断

- 现有模型估算：912.54 MB。
- 本次新增且可估算模型：163.70 MB。
- **目前已知模型合计：1,076.24 MB，约 1.05 GiB。**
- 旧的 1.3 GiB 下载分区上限已取消，不再用它计算可用余量。唯一硬限制为安装应用与所有模型的合计 1.8 GiB。
- 因此：**目前可估算部分尚不能证明完整模型集合满足 1.8 GiB 总容量。** 该上限还必须容纳 APK、native libraries、ONNX Runtime、应用资源、全部模型、tokenizer/字典及 sidecar；BOPBTL 和模型转换后的真实体积尚未全部实测。
- BOPBTL 上游 README 只说明要分别下载 `global_checkpoints.zip` 与 `face_checkpoints.zip`，未在可核验页面提供资产字节数；在取得 release asset 的真实 Content-Length 和解压清单前，不得给它填估算数字。
- 目前预算还没有计入任何获批的 Matting 模型；若后续选定抠像权重，必须重新做总量核算。
- 不再设置 APK 或下载模型的独立容量上限。计算安装后总占用时，按设备上实际存在的文件计数；APK 包含的模型与解压/复制出的同一模型不得重复计数，独立下载的模型必须计入。
- 当前盘点属于权重参数级预算，不等于最终磁盘占用。ONNX external data、tokenizer、字典、模型元数据、运行时共享库、解压临时文件及版本更新双份空间均需另留空间。
- 生产发布前必须实测所有最终 FP16 ONNX 的 `size_bytes`，汇总唯一 artifact hash；多功能复用同一权重只计一次，不能按功能重复累加。

**容量结论：** 目前已知模型约 1.05 GiB（估算，不是实测），但还需与应用本体、native libraries、运行时和全部 sidecar 一起核对 1.8 GiB 上限；BOPBTL 是当前容量风险最大的未知项。不能把“目前已知部分没超”误说成“全部模型肯定没超”。若完整应用与模型的实际安装占用超过 1.8 GiB，必须优化/替换超大制品或重新设计交付位置，不能突破用户设定的容量上限。
