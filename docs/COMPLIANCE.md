# NairoClip 合规文档（合规基线 + 校验清单）

> 依据：《NairoClip 所有模型协议和其它要求》（模型协议终核 + 三端部署规格 +
> 法律法规要求）。本文件是**合规单一事实来源**，随依赖变更同步更新。

---

## 一、编解码器合规（FFmpeg 协议与禁令）

### 1.1 编译参数锁定（强制）

| 参数 | 状态 | 原因 |
|---|---|---|
| `--enable-gpl` | ❌ 禁止 | 启用后整体升级 GPL，强制开源 |
| `--enable-nonfree` | ❌ 禁止 | 编译产物不可分发 |
| 核心库链接 | ✅ 必须动态链接 | LGPL 要求 |
| 版权声明 | ✅ 必须保留 | 「关于-开源软件许可」页面 |

### 1.2 编码器白名单（代码级强制，`core/src/codec_policy.cpp`）

| 类别 | 实现 | 规则 |
|---|---|---|
| **硬件（H.264 唯一路径）** | MediaCodec / VideoToolbox / MF / NVENC / QSV / VAAPI / V4L2M2M / AMF | ✅ **三端统一，且是 H.264 的唯一允许实现**（专利费由设备厂商在 SoC 授权中支付） |
| 宽松软件（**非 H.264**） | libaom-av1 / libsvtav1 / librav1e / libvpx-vp9 / libopus / 内置 AAC / FLAC | ✅ 可用（royalty-free 或专利已到期） |
| **软件 H.264（一律禁用）** | **OpenH264（源码或打包）/ FFmpeg 内置 h264 / libx264 / libx264rgb** | ❌ **禁止**——见下方 §1.2.1 |
| GPL 传染 | libx265 / libxvid / libfdk_aac | ❌ 禁止（`libfdk_aac` 为不可分发许可） |
| HEVC/H.265 | 全部实现 | ❌ 全线禁止（专利池复杂） |

#### 1.2.1 为什么软件 H.264 一律禁用（2026-11-05 决定）

原设计是「硬件优先 + OpenH264 兜底」。放弃 OpenH264 的三个原因：

**① Cisco 的专利覆盖只适用于其分发的二进制，条件苛刻**

`openh264.org/BINARY_LICENSE.txt` 原文要求：

1. 二进制必须**由最终用户设备单独下载**，不能预先打包进 App；
2. 最终用户必须能**开启/关闭**该二进制；
3. 第三方软件在用户可控制的位置必须显示 **"OpenH264 Video Codec provided by Cisco Systems, Inc."**；
4. EULA 必须完整复述上述条款。

本项目把 `.so` 打进 APK，**不满足条件 1**，专利覆盖不适用。

**② iOS 上根本不可行**

OpenH264 FAQ 原文：

> iOS does not allow for applications to fetch and install modules from the Internet once that application has been installed on the device.

iOS 禁止 App 安装后下载可执行模块，该路径不可用。

**③ 自行编译源码 = 自己承担专利费**

FAQ 原文：

> If I use the source code in my product, and then distribute that product on my own, will Cisco cover the MPEG LA licensing fees which I'd otherwise have to pay? **A: No.**

**结论**：软件 H.264 在任何构建里都不可用。无硬件编码器时 **fail-closed 拒绝导出**，无硬件解码器时 **拒绝导入并提示转码**。

#### 1.2.2 **没有任何开发例外**（2026-11-05 定稿）

曾考虑给开发构建留一个「软件 H.264 兜底」，理由是本地沙箱 / CI 没有 GPU，不兜底就导不出、测不了。

**这个想法被否决了。** 理由：

- 产品里到底有没有软件 H.264，不该由「本机能不能跑测试」决定；
- 一旦存在「仅开发可用」的开关，就永远有人能把它打开（误配置、fork、构建脚本改动）；
- 而 APK 里只要含 H.264 编解码实现，就构成 AVC Product，专利费跑不掉 ——
  审计看的是**产物**，不是「我们本意只用开发构建」。

**正确的解法是反过来：让测试不依赖 H.264。**

| 场景 | 做法 |
|---|---|
| 测试素材 | 改用 **VP9** 生成（`tests/fixtures/generate_media.sh`） |
| 测试导出 | 显式指定 `videoCodec = "vp9"`（`libvpx-vp9`，BSD-3） |
| C ABI | 新增 `nc_export_run_ex(..., video_codec, ...)`，保留原 `nc_export_run` |
| H.264 路径验证 | 由**真机**承担（模拟器/CI 都不具备可信的硬件编解码器） |

**所以现在代码里没有任何条件分支能让软件 H.264 复活**：
`classifyEncoderLicense()` 把软件 H.264 判为 `SoftwareH264`，
`rankVideoEncoderCandidates()` 与 `encoderAllowed()` 直接丢弃，
解码侧的候选列表里也不含 `"h264"`。三处都不受任何编译开关影响。

### 1.3 运行时策略（fail-closed）

- 编码器选择顺序：**硬件 → 宽松软件 → （仅开发构建）GPL 例外**；
- 无合规实现时**拒绝编码**并返回明确错误（不静默降级到 GPL）；
- 构建开关：`-DNAIROCLIP_DEVELOPMENT_GPL_OK=OFF`（发布构建必须）；
  开发构建（默认 ON）用于沙箱/CI（仅有 libx264 环境）——日志中显著标记
  「开发例外」。

### 1.4 三端部署要求（文档第八章）

- 导出格式选项、可导入素材格式范围三端**完全一致**（不因设备性能增减）；
- 硬件解码不可用（如老旧设备 AV1）→ **软件解码兜底（dav1d）**，不拒绝导入；
- 分辨率档位不因设备性能减少（耗时提示见第四章「预览速度≠功能差异」）。

---

## 二、AI 模型协议（锁定清单）

### 2.1 锁定模型（协议已核对，均为 MIT/BSD/Apache-2.0）

| 功能 | 锁定模型 | 协议 |
|---|---|---|
| 人像/物品抠像 | MediaPipe Selfie Segmentation | Apache-2.0 |
| 光流补帧 | RIFE | MIT |
| 超分辨率 | Real-ESRGAN（+ OpenCV 人脸定向增强） | BSD-3-Clause |
| 人声分离 | UVR-MDX-NET-Voc_FT | MIT |
| 语音转字幕 | whisper.cpp | MIT |
| 字幕翻译 | **m2m100-418M**（`facebook/m2m100_418M`）<br>原定 MADLAD-400 已因"必须本地部署"放弃 | **MIT**<br>（核查记录 `docs/licenses/m2m100_418M.md`） |
| TTS | VITS（官方 LJSpeech/VCTK 权重） | MIT（权重限定） |
| **深度图** | **MiDaS** | MIT |
| 镜头追踪 | OpenCV CSRT/KCF（传统算法） | Apache-2.0 |
| 人脸检测 | OpenCV DNN | Apache-2.0 |
| 智能重构图 | OpenCV Saliency | Apache-2.0 |
| VAD | Silero VAD | MIT |
| 推理引擎 | ONNX Runtime | MIT |
| 渲染引擎 | bgfx（或自建抽象层） | BSD-2-Clause |
| 计算机视觉 | OpenCV | Apache-2.0 |

### 2.2 禁用清单（协议风险）

| 模型 | 原因 |
|---|---|
| RVM | GPL-3.0 强传染 |
| GFPGAN / CodeFormer | 非商用许可 |
| Demucs 官方权重 / Spleeter | 训练数据协议灰色地带 |
| NLLB-200 | CC-BY-NC-4.0 非商用 |
| **Depth-Anything-V2 Base/Large** | DINOv2 骨干 CC-BY-NC-4.0；**深度图锁定 MiDaS，不转正** |
| 未注明来源的社区 TTS 权重 | 训练数据协议不明 |

### 2.3 模型治理（持续核查机制）

- **季度核查**：每季度重新核对锁定模型的上游协议是否变更（责任人：项目负责人）；
- **变更流程**：任何模型选型变更必须提交独立协议核查，**不得通过“沙箱顺带验证”
  默认转正**；
- **上游协议突变预案**：已下载旧版本模型——评估后决定「继续允许已下载用户使用」
  或「推送新版本替换」；新安装一律使用新版本。

---

### 2.4 生产模型清单商用权利强制门禁（Manifest Schema v2）

生产 manifest schema 已提升为 v2。每个模型制品必须同时具备：
- `commercial_use_approved=true`：该精确权重制品已明确获准商业使用；
- `weight_redistribution_approved=true`：该精确权重制品已明确获准随 NairoClip 分发；
- `training_data_rights.status=approved`、`commercial_training_approved=true`、`derived_weights_distribution_approved=true`、`third_party_assets_reviewed=true`；
- 每个训练数据集均记录固定版本、文件清单 SHA-256、来源 URL、许可证标识、HTTPS 许可证证据、必须保留的 attribution/copyright 文本，并明确允许商业训练及衍生权重分发；
- 第三方素材/资产权利链必须单独核查；不得把数据集整体许可证自动套用到其内嵌第三方资产；
- 独立的训练数据权利证据 URL。代码仓库的 MIT/Apache/BSD 许可证不得替代权重或训练数据权利证明。

`tools/fetch_models.sh` 在任何模型字节下载前，对签名 manifest 中全部模型执行商用权利预检；任一模型缺失、Pending、非商用或证据不完整，整份清单拒绝下载。即使使用单模型下载参数或仅选择 APK/download 分区，也不能绕过清单内其他模型的权利状态。下载后 `tools/verify_model_artifact_set.py` 再次验证全部权利字段、文件集合、精确字节数和 SHA-256。

当前尚未提交生产 manifest，所有 14 个 Core 目录项仍 Pending。DeepLPF 的 Adobe FiveK 公开 checkpoint 与 NeuFlow v2 官方 mixed checkpoint 均不得直接进入生产清单；NeuFlow 仅保留架构候选，计划使用 TartanAir V2 / Spring 的 CC BY 4.0 数据从零训练自有权重，尚未训练或验收。
 
## 三、三端功能对等原则（强制）

- **三端（Android/iOS/桌面）功能集合与最终导出效果质量上限必须完全一致**；
- 唯一允许差异：**模型量化精度**（FP32/FP16/INT8，体积与速度差异）；
- 禁止：因设备性能隐藏功能入口或降低最终产出质量上限；
- 极端低端设备：设定「最低配置要求」+ 提前告知预期耗时，**不隐藏、不降级**；
- **预览速度差异不受约束**（允许降分辨率预览），**导出结果必须等效**；
- 量化分级参考：桌面 FP32 / 高性能移动 FP16 / 低性能移动 INT8；
  音频模型（UVR）低端设备亦可 FP16（无需降到 INT8）；
- TTS 音色数、超分最大倍率（4x）、补帧最大倍率（8x）等规格参数三端数值一致；
- 桌面端如需性能优化：**用户主动选择**的「性能模式」开关，而非自动分级。

### 3.1 分发机制（复用 model_manager）

- 下载请求新增「设备性能分级」字段（高/中/低，由 RAM/CPU 核心/加速单元探测
  + 轻量基准测试确定）；
- 服务端按「功能 ID + 设备分级」返回对应量化版本的签名 URL；
- **加密/校验机制不因量化精度而有差异**（AES-256-CTR + SHA-256 一体适用）。

---

## 四、AI 生成合成内容标识（《标识办法》2025-09-01 施行）

### 4.1 触发范围

| 功能 | 标识类型 |
|---|---|
| TTS 智能配音 | 音频显式标识（提示音）+ 隐式元数据 |
| 人声分离 / 字幕翻译 | 隐式元数据（+ 画面标识如触发） |
| AI 视觉增强（超分/抠像/景深） | 画面显式标识 + 隐式元数据 |
| 自动剪辑（参考风格生成） | 画面显式标识（既有 ai_label）+ 隐式元数据 |

### 4.2 实现（代码位置）

- **显式标识（画面）**：`core/src/ai_label.cpp`（导出帧附加标识渲染项，
  不可关闭；平台层渲染）；
- **显式标识（音频）**：`core/src/ai_marking.cpp`
  （`applyAiAudioMarks`：首尾 880Hz 提示音，含淡入淡出防爆音）；
- **隐式标识（元数据）**：`core/src/ai_marking.cpp`
  （`buildAiMetadata` → `WriterConfig::aiMetadata` → MP4/容器元数据；
  `comment` 含压缩机器可读字段，兼容 MP4 标准 tag 限制）；
- **职责分离**：隐形水印（账号溯源）≠ 隐式标识（AI 属性告知），两者共存。

### 4.3 日志留存（平台层职责）

- 提供「不含显式标识版本」的用户须依法留存不少于 **6 个月**日志；
- 与安全文档的日志审计机制打通（同一日志系统，非两套）。

---

## 五、开源许可与发布合规

### 5.1 NOTICE 页面（「关于-开源软件许可」）

- 每个引用项目需附**协议原文全文**（MIT/BSD 协议较短，必须全文）；
- 参考 Apache 协议的 NOTICE 格式（`docs/THIRD_PARTY_NOTICES.md`）；
- **纳入 CI/CD 自动检测**（依赖审计工具扫描，不靠人工台账）；
- 内容随每次新增/替换依赖自动更新。

### 5.2 加密合规声明（提审必读）

- **iOS**：提交 App Store 必须声明 `ITSAppUsesNonExemptEncryption`；
  使用标准 HTTPS/AES（豁免条件内）需正确声明，避免反复补充材料；
- **国内安卓商店**：部分商店对加密技术有资质审核（算法说明等），提前准备。

### 5.3 服务端灾备（平台层职责）

- 密钥签发 / 支付凭证校验等关键服务：多活部署 + 降级预案；
- 服务短暂不可用：客户端可用「上一次会话凭证」短暂宽限（与心跳机制衔接）。

---

## 六、强制校验清单（对照本文档逐项检查）

| # | 校验项 | 代码/文档位置 | 状态 |
|---|---|---|---|
| 1 | 深度图锁定 MiDaS（禁止 Depth-Anything 转正） | 本文档 2.1/2.2 | ✅ 已记录 |
| 2 | 模型变更走独立协议核查 | 本文档 2.3 | ✅ 机制已定义；m2m100-418M 已核查（`docs/licenses/`） |
| 3 | 三端功能集合/导出质量上限一致 | 本文档 3 | ✅ 已定义（平台层执行） |
| 4 | 量化精度为唯一允许差异 | 本文档 3 | ✅ 已定义 |
| 5 | 低端设备不隐藏/不降级（提示耗时） | 本文档 3 | ✅ 已定义（UI 层执行） |
| 6 | 预览速度差异不受约束 | 本文档 3 | ✅ 已定义 |
| 7 | TTS 音色/超分倍率/补帧倍率三端同值 | 本文档 3 | ✅ 已定义 |
| 8 | 分发机制复用 model_manager + 加密一致 | 本文档 3.1 | ✅ 已定义（服务端待接） |
| 9 | 桌面端性能模式为用户主动开关 | 本文档 3 | ✅ 已定义 |
| 10 | FFmpeg 编译参数锁定（禁 GPL/nonfree） | 本文档 1.1 | ⚠️ 平台层构建时执行 |
| 11 | 禁用 libx264/libx265（代码级） | `core/src/codec_policy.cpp` + 测试 | ✅ 已实现（源码级） |
| 12 | AV1/VP9/Opus 三端可用 | `codec_policy` 白名单 | ✅ 已实现（源码级） |
| 13 | 导出格式/导入范围三端一致 | 本文档 1.4 | ✅ 已定义（平台层执行） |
| 14 | 格式不支持时软解兜底（dav1d） | 本文档 1.4 | ⚠️ 平台层构建时执行 |
| 15 | AI 标识（显式画面 + 显式音频 + 隐式元数据） | `ai_label` / `ai_marking` | ✅ 已实现（源码级）+ 端到端验证 |
| 16 | 日志留存 ≥6 个月 | 本文档 4.3 | ⚠️ 平台层执行 |
| 17 | 开源 NOTICE 页面（协议全文 + CI 审计） | `docs/THIRD_PARTY_NOTICES.md` | ✅ 已产出（CI 待接） |
| 17b | 翻译模型协议核查（m2m100-418M = MIT） | `docs/licenses/m2m100_418M.md` | ✅ 已核查（待负责人签字） |
| 18 | 加密合规声明（ITSAppUsesNonExemptEncryption） | 本文档 5.2 | ⚠️ 提审时执行 |
| 19 | 服务端灾备 | 本文档 5.3 | ⚠️ 平台层执行 |

> 说明：⚠️ 项为平台层/发布流程职责（core 无法执行），已在文档中明确记录，
> 避免上线前遗漏。

## 四、应用联网与会员授权门禁（产品强制）

1. **软件整体必须联网才可使用**。首次启动必须完成服务端账号/会员状态校验；运行期间断网或无法完成必要校验，软件进入统一不可用锁定态。
2. **联网不等于付费**。免费用户通过服务端验证后仍可使用免费功能；Pro 专属功能必须由服务端确认当前 Pro 权益有效。
3. **所有模型一视同仁**。APK 内置模型和安装后下载模型均不能绕过应用联网门禁；模型本地存在、已安装或已完成哈希校验，不代表获得运行授权。
4. **本地处理仍留在设备**。剪辑、预览、导入、导出和本地 AI 推理不因联网门禁而变成云端处理；除非用户明确触发独立云服务，不得上传媒体素材。
5. **双 UI 与底层同时受控**。原生 UI、WebView、JNI/Swift Facade、C ABI 的敏感执行入口必须受同一授权会话约束；仅隐藏按钮或弹窗拦截不构成安全门禁。
6. **失败关闭**。无网络、服务端超时、未登录、签名无效、会员状态不明确或授权过期时，不开放正常软件功能；网络恢复后必须重新验证再解锁。
7. **任务安全收尾**。失去联网授权时，任务按类型安全取消或收尾，不能破坏项目文件或生成损坏导出物；不得借“任务已开始”绕过门禁。
8. **职责分离**。应用级联网门禁与 AI 功能自身的 requiresNetwork、模型下载网络要求、Pro 权益、模型完整性及推理后端 readiness 是独立维度。不得通过修改 aiFeatureRequiresNetwork() 来代替全软件门禁。

服务端授权应采用可验证、短时有效的签名授权上下文；客户端不得将本地会员布尔值作为 Pro 权益的权威来源。授权上下文应绑定账号、权益范围、有效期及必要的防重放信息。