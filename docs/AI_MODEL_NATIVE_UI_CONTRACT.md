# NairoClip AI 模型迁移与原生 UI 接口契约

- 状态：迁移实施基线；不是模型文件已下载或端侧推理验收声明
- 分支：`work/ai-model-runtime-lock`
- 容量硬约束（2026-11-30 更新）：APK 和下载模型均不设独立容量上限；唯一硬上限为最终安装应用 + APK 内置模型 + 下载模型的合计占用≤1.8 GiB。最终验收以实际制品/安装占用测量为准。
- 精度硬约束：所有正式交付模型均为 FP16；禁止设备档位自动降为 INT8/FP8/INT4 或桌面自动改为 FP32
- 平台：Android / iOS / Windows / macOS / Linux；Android 与 iOS 必须使用相同模型文件、版本、opset 和 SHA-256
- UI 约束：本次只建立模型能力与交互契约，不迁移 Compose 页面、不更换正式 Activity、不移除 WebView fallback

详细模型许可证、体积、FP16 转换与移动端风险审核见 `docs/AI_MODEL_SELECTION_REVIEW_2026-11-29.md`。

## 1. 目标能力目录

下列模型组合是本轮批准的目标筛选方向。标记为“待产物验收”的模型不得出现在可下载/可推理状态；只有固定上游 revision、权重许可、FP16 ONNX 文件大小、SHA-256、端侧算子覆盖和质量测试全部通过后，才进入签名生产 manifest。

| 能力 ID | 用途 | 目标模型/方案 | 部署分配 | 当前门禁 |
|---|---|---|---|---|
| `image_super_resolution` | 图片高质量超分 | Real-ESRGAN x4plus FP16；HAT-S x4 FP16 作为高质量增强模型 | APK：Real-ESRGAN；下载区：HAT-S | 两个权重的导出与许可分别验收 |
| `video_super_resolution` | 视频时序超分 | NanoVSR-644k（Feature Aggregating Network with Inter-Frame Interaction）FP16 | 下载区 | 已确定具体模型；固定上游 revision、FP16 ONNX 转换、时序质量和 Android/iOS 性能仍需验收 |
| `frame_interpolation` | 视频补帧 | Practical-RIFE 4.26 FP16 | APK | 4.26 导出、时序伪影与场景切换测试 |
| `speech_to_text` | 中英/混合 ASR 自动字幕 | Whisper Small multilingual FP16 | 下载区 | 固定权重版本、tokenizer、WER/CER 和时间戳测试 |
| `stem_separation` | 人声/伴奏分离 | 保留 Mini-BS-RoFormer V2.5 作为质量基线；正式权重必须改用商业训练数据重训或取得明确再分发许可 | 下载区 | 当前 HiDolen checkpoint 使用 MUSDB18-HQ 训练数据，官方数据条款限制商业用途；权利未清除前禁止打包/下载/发布，不得删除分轨功能 |
| `audio_denoise` | 音频降噪 | GTCRN FP16（候选权重） | APK | 代码 MIT；DNS3/VCTK-DEMAND 训练数据的商业训练与衍生权重分发许可未核清，权利通过前不得发布权重；继续保留降噪能力 |
| `ocr` | 中英文文字识别 | PP-OCRv6 Small FP16（det + rec + 字典） | APK | 两个模型、字典、配置作为一个原子版本包 |
| `depth_estimation` | 单帧/视频深度估计 | Depth Anything 3 Small FP16 | 下载区（移动端峰值内存未通过前不内置） | 转换来源、许可、跨帧稳定性和移动端内存测试 |
| `video_object_segmentation` | 视频目标分割/对象遮罩 | EdgeTAM FP16 | 下载区 | Android/iOS CPU 基线与硬件 EP 回退测试 |
| `point_tracking` | 可选择点的物体/人物跟踪 | TAPNext++ 512 FP16 | 下载区 | FP16 转换、遮挡/长序列跟踪测试 |
| `object_detection` | 人体/目标检测 | RF-DETR Nano FP16 | 下载区 | Nano 权重的精确版本、体积与端侧性能尚待验收 |
| `ai_color_grading`（Feature ID 17） | AI 智能调色，输出可编辑局部参数/LUT | DeepLPF FP16 | 下载区 | Pro；代码来源许可不一致、Adobe FiveK checkpoint/数据权利未核清；FP16 ONNX 和端侧验收未完成，保持 Pending |
| `motion_compensation`（Feature ID 18） | AI 运动补偿、光流增强型果冻/滚动快门校正 | NeuFlow v2 架构 + NairoClip 自训 FP16 权重（候选训练数据：TartanAir V2 / Spring，CC BY 4.0） | 下载区 | Pro；官方 mixed checkpoint 因非商业训练数据阻断；自训权重尚未训练，数据资产权利、FP16 ONNX 和端侧验收未完成，保持 Pending |
| `human_matting` | 视频人像 alpha 抠图 | PP-MattingV2 仅作待审候选；RVM 因 GPL-3.0 源码许可证排除 | 暂不打包 | PP-MattingV2 权重再分发许可未获上游明确答复前禁止自动下载/商用；不得用 EdgeTAM 对象遮罩冒充 alpha matting |
| `camera_tracking_3d` | 3D 摄像机跟踪 | COLMAP 几何重建（可选复用 Depth Anything 3 Small 深度输出） | 桌面工具链优先 | COLMAP 是传统 SfM/MVS 软件，不新增神经模型权重；依赖许可证需逐项审查 |

不新增翻译、TTS、forced-alignment 模型。ASR 只开放中文、英文和中英混合识别。系统媒体 API 负责手机编解码，不随模型迁移引入自带 H.264/H.265 编解码器。

## 2. 模型文件与分发规则

1. Git 仓库只保存模型元数据、转换脚本、测试样例索引、许可证/NOTICE 和签名 manifest；大体积权重不直接提交 Git。
2. APK 内置模型仅限表中标记为 APK 的模型；APK 不设独立 500 MB 上限，但 APK、native libs、ORT、资源、内置模型和安装后下载模型必须共同满足 1.8 GiB 总占用上限。
3. 下载模型与 APK 合并计算；应用、模型、tokenizer、字典、配置和运行资源总占用≤1.8 GB。所有模型交付位置共用同一个 1.8 GiB 总上限；最终可用模型空间由应用实际占用决定，不允许将 APK 内置模型重复计入或将下载模型排除。
4. 共享模型只分发一份，例如 Depth Anything 3 Small 同时供深度估计和 3D 摄像机跟踪使用。
5. 生产 manifest 每个 artifact 必须包含 model_id、version、upstream_revision、file/path、exact size_bytes、SHA-256、license、license_url、runtime_version、opset、input/output signature、precision=fp16、platforms 和依赖关系。
6. 未知体积、未知哈希、未知权重许可、未验证 FP16 输出的模型不得写入生产 manifest；估算体积只能用于预算草案。
7. 安装/更新必须验证 manifest 签名、文件精确字节数和 SHA-256，写临时目录后原子切换；失败回滚到上一个有效版本。
8. 模型下载需支持用户一次性同意 Wi-Fi/移动数据、断点续传、暂停/取消、进度、校验失败重试和离线推理。缺失模型不得阻止普通剪辑/导出。


## 2.1 全软件在线授权门禁（强制）

- 应用冷启动必须联网完成服务端账号/会员状态校验，成功后才进入正常工作区。
- 运行期间监测网络；网络断开或授权校验不可用时，进入全局锁定态。恢复网络后重新校验，成功才解锁。
- 免费用户通过在线验证后可使用免费功能；Pro 专属功能必须由服务端确认 Pro 有效。
- APK 内置模型与下载模型一律受同一在线授权门禁约束；本地模型文件存在、已校验或已创建 Session 都不构成授权。
- 会员权益校验必须服务端权威、签名可验证并具有明确有效期；客户端缓存不允许作为离线运行许可。
- 本地剪辑与本地推理不上传媒体素材。全局联网门禁只用于连接与授权校验；媒体上传仍需独立业务授权。
- 原生 UI、WebView fallback、Android JNI、iOS Swift Facade、C ABI 和模型/任务执行入口必须共享同一授权会话，不能只在 UI 层拦截。
- 网络/授权失效时任务安全取消或收尾；恢复连接并重新授权后才允许新任务。

当前实现状态（2026-11-30）：Core 已增加 fail-closed `nc_app_access_status` / `nc_app_access_set_network_state`，新 Editor 默认拒绝；断网会撤销心跳授权，重新联网必须再次通过服务端心跳；会员/心跳锁定只能由新的有效服务端响应解除。`nc_ai_task_begin` / `nc_ai_task_begin_ex`、模型访问/下载开始/进度/续传/完成/安装、命令入口和导出入口已增加 Core 门禁；在真实模型解析器、已验收制品、执行提供程序和 Session 未就绪前，两个 AI task begin API 在通过在线/Pro 检查后仍固定返回 `NC_ERROR_UNSUPPORTED`，不允许 WebView 绕过 Facade 创建假任务。AI Pro 功能 ID 1/2/3/4/8/14/17/18 与模型目录已对齐：RIFE 补帧、Real-ESRGAN/HAT-S 超分、Mini-BS-RoFormer 人声分离、Depth Anything 深度模型、TAPNext++ 点跟踪、DeepLPF 智能调色和 NeuFlow v2 运动补偿均标记 `requiresPro=true`；Whisper Small ASR、GTCRN、PP-OCRv6 Small、EdgeTAM、RF-DETR Nano 与 NanoVSR-644k 按免费功能策略登记。C API 的模型访问、下载、续传、完成和安装入口会再次检查当前有效 Pro 权益。Android 已增加 typed JNI（不向 WebView 暴露会员回填入口）、网络状态监听、全屏锁定遮罩，并在 WebView 引擎桥拦截命令、模型、预览、工程列表等操作；iOS Swift Facade 已增加 native-only 门禁方法，但尚无 iOS App Shell 接入。

**尚未完成、不可宣称已验收**：Android 客户端侧已实现原生 `MembershipVerifier`（HTTPS 心跳请求、RS256 JWS 验签、issuer/audience/nonce/iat/exp 校验、在线状态复核和 Core 心跳回填）、`AuthSessionStore`（Android Keystore AES-GCM 加密保存 session token），以及 WeChat `/auth/wechat`、QQ `/auth/qq` 会话交换客户端调用。Gradle 已提供 `AUTH_BACKEND` 与 `MEMBERSHIP_JWS_PUBLIC_KEY` 配置入口；未配置正式公钥时 fail-closed。**仓库仍没有可确认的后端 `/auth/wechat`、`/auth/qq`、`/v1/app/access/heartbeat` 服务端实现，也没有正式生产 RSA 公钥**，因此 Android 当前不能完成真实线上会员验证，网络在线但收不到有效签名授权时仍保持锁定。`auth.js` 的本地 UID 只能用于本地体验，不得当作服务端账号/会员凭证。iOS 尚未实现等价的 Keychain session store、OAuth 会话交换与 JWS 心跳验证器，且尚无 iOS App Shell 接入。

## 2.2 服务端会员心跳协议（待后端实现；以下为拟定契约，非现有 endpoint）

**拟定请求**：`POST {AUTH_BACKEND}/v1/app/access/heartbeat`，HTTPS only。

请求 JSON 至少包含：`nonce`（客户端随机 192-bit、单次使用）、`device_id`（安装时随机生成的应用内匿名 ID）、`platform`（android/ios）、`app_version`、`client_time_unix`。登录用户另带服务端会话 `Authorization: Bearer <session_token>`。匿名用户可由服务端发放 Guest/Free 会话，不能由客户端自行声明 Free/Pro。Android 已实现 AES-GCM + Android Keystore 的 session token 存储；WeChat `/auth/wechat` 与 QQ `/auth/qq` 登录交换必须返回 `session_token`，令牌仅保存在原生加密存储，不传给 WebView。

**登录会话交换**：WeChat OAuth code 由 `POST /auth/wechat` 在服务端换取 provider token 并核验账号，QQ access token/openid 由 `POST /auth/qq` 向 QQ 服务端核验；两个接口成功时必须返回 `uid` 与不暴露给 WebView 的 `session_token`。Android 将该 token 用 Android Keystore AES-GCM 加密保存，并仅在心跳请求中作为 Bearer token 发送。无 token 时仅允许后端发放 Guest/Free 授权，不得根据客户端 UID 授予 Pro。手机号本地体验模式不能被当成服务端已验证会员登录。

**拟定响应**：服务端返回 compact JWS（RS256），客户端只接受预置公钥验签成功且 `iss`、`aud`、`iat`、`exp`、`nonce` 均通过校验的 token。签名覆盖的 payload 至少包含：`sub`（账号/guest subject）、`tier`（free/pro）、`lifetime`、`expires_at_unix`、`server_time_unix`、`active_devices`、`device_limit`、`server_locked`、`message`、`nonce`。客户端不能读取一个普通 JSON 的 `signature_valid=true` 就信任权益；只有原生 MembershipVerifier 实际验签成功后，才可把 `signature_valid=1` 传给 Core。

**校验规则**：响应 nonce 必须与请求一致；JWS `exp` 不得超过 30 分钟；系统时间偏差、设备上限、签名、服务端锁定都必须检查；Free 用户正常返回 `tier=free`，不要求购买会员；Pro 用户必须由服务端返回有效 Pro 权益。会员到期、账号注销、服务端封禁或状态不明确时不得发放 Pro。网络请求失败/超时、签名失败、nonce 不匹配一律 fail-closed。

**恢复/周期**：应用启动、从后台恢复、网络恢复、登录/退出账号、Pro 功能启动前进行心跳；在线期间最长每 30 分钟刷新一次。系统网络回调确认断网时立即撤销本地授权，不等 30 分钟超时。心跳失效后所有页面及 C ABI 入口保持锁定，直到新响应验签成功。

**安全与隐私**：设备 ID 仅用于设备计数/风控，不使用广告 ID；服务端不需要、也不得因会员心跳接收视频/音频/图片素材。所有剪辑与本地模型推理仍在设备上执行。OAuth authorization code/token 必须由服务端完成交换和校验，不得把客户端生成的 UID 当成登录凭证。

**当前阻塞**：剩余阻塞位于服务端和生产配置：必须部署并验证 `/auth/wechat`、`/auth/qq`、`/v1/app/access/heartbeat`，配置正式 RSA 公钥及受控密钥轮换，并完成 Free/Pro/设备限制/封禁等真实账号状态测试。当前代码中的 endpoint 是客户端调用契约，不代表服务端已存在；未接入真实后端前，Android 按设计保持 fail-closed。iOS 还需实现同一协议的原生客户端。

## 3. Core 单一事实来源

Core 负责能力 ID、模型版本、模型状态、设备能力、任务状态、错误码与交互状态。平台层不得复制设备分档或模型选择规则。

### 现有可复用 C ABI

- 模型目录/元数据：`nc_model_catalog`、`nc_model_info`、`nc_model_status`、`nc_model_access_allowed`
- 下载状态机：`nc_model_download_begin/progress/pause/resume/cancel/finish/fail/state`
- 续传与安装：`nc_model_resume_plan`、`nc_model_install`、`nc_model_remove`、`nc_model_storage_stats`、`nc_model_decrypt`
- AI 单活动任务状态：`nc_ai_task_begin`、`nc_ai_task_progress`、`nc_ai_task_succeed`、`nc_ai_task_fail`、`nc_ai_task_cancel`、`nc_ai_task_status`、`nc_ai_task_reset`

### Pro 会员功能与模型门控矩阵

Core 的 AI 功能级 Pro 策略（`aiFeatureRequiresPro`）为：功能 ID `1/2/3/4/8/14/17/18`，分别是智能抠像、光流补帧、图片超分、人声分离、深度图、用户选点跟踪、AI 智能调色和运动补偿。模型目录必须同步标记 `requiresPro=true`，不能只在任务开始时拦截。

| AI 功能 | Pro 模型 ID | Free 用户 | 有效 Pro 用户 |
|---|---|---|---|
| 光流补帧（2） | `practical_rife_426_fp16` | 禁止访问/下载/安装/启动 | 权益通过后允许（仍需模型产物验收） |
| 图片超分（3） | `real_esrgan_x4plus_fp16`、`hat_s_x4_fp16` | 禁止访问/下载/安装/启动 | 权益通过后允许（仍需模型产物验收） |
| 人声分离（4） | `mini_bs_roformer_v2_5_fp16` | 禁止访问/下载/安装/启动 | 权益通过后允许（仍需模型产物验收） |
| 深度图（8） | `depth_anything_3_small_fp16` | 禁止访问/下载/安装/启动 | 权益通过后允许（仍需模型产物验收） |
| 用户选点跟踪（14） | `tapnextpp_512_fp16` | 禁止访问/下载/安装/启动 | 权益通过后允许（仍需模型产物与 PointOdyssey/Kubric-1024 权利验收） |
| AI 智能调色（17） | `deeplpf_fp16` | 禁止访问/下载/安装/启动 | 权益通过后允许（仍需权重与训练数据权利验收） |
| 运动补偿（18） | `neuflow_v2_fp16` | 禁止访问/下载/安装/启动 | 权益通过后允许（仅 NairoClip 自训且数据权利验收后） |
| 智能抠像（1） | 暂无获批本地模型 | 禁止 Pro 功能 | 仅服务端确认 Pro 后允许 |

当前免费模型目录项：Whisper Small 多语言 ASR、GTCRN 语音增强降噪、PP-OCRv6 Small（detector + recognizer + 字典）、EdgeTAM 视频对象分割与遮罩传播、RF-DETR Nano 通用目标检测、NanoVSR-644k 视频时序超分。TAPNext++ 512 点跟踪是 Pro，不属于免费模型目录。以上模型身份均已确定，不再使用泛化占位 ID；GTCRN、Mini-BS-RoFormer、EdgeTAM、TAPNext++ 与 Depth Anything 3 Small 当前另有训练数据权利阻断，不能因代码/模型卡标注 MIT/Apache-2.0 就视为权重可商用。TAPNext++ 的 Apache-2.0 checkpoint 不等于 PointOdyssey/Kubric-1024 训练素材商用权已清除；DA3-SMALL 的 Apache-2.0 模型卡也不替代完整训练数据权利清单。所有产物仍须通过固定 revision、FP16 转换、SHA-256、张量签名、移动端性能和真实 Session 验收。以上“允许”只表示会员门控通过，不代表模型已下载、产物已验收或推理 Session 可执行。所有模型仍受全软件在线心跳门禁约束。 `nc_ai_feature_access` 的返回值也只代表全局在线授权与登录/Pro 权益门控，不代表模型或推理运行时已就绪。Android/iOS Facade 已分别暴露 `entitlementAllowed`、`canDownload` 与 `runtimeReady`：`entitlementAllowed` 只表示 Core 全局在线授权 + Pro 门控通过；由于应用内签名 manifest verifier 和正式下载传输器尚未接通，`canDownload` 当前必须固定为 `false`，不能仅凭 catalog 的 size/version 字段推断清单已验签；由于 feature→model resolver、真实 Adapter、Execution Provider 与 Session readiness 尚未交付，`runtimeReady` 也必须保持 `false`。UI 不得仅凭 `nc_ai_feature_access == 1` 或 `allowed == 1` 启动 AI 任务；只有运行时真实 Session 验证通过后，才可开放任务执行。

### 统一任务语义

所有 AI 能力必须走同一任务状态机，不允许 UI 自己维护第二份“假进度”：

`idle → queued → preparing → running → succeeded | failed | cancelling → cancelled`

每个任务至少携带：
- task_id、capability_id、target_id（素材/片段/工程对象）
- progress 0..1、stage、started_at、elapsed_ms
- cancel_requested、retryable、error_code、error_message
- result_ref（结果文件/缓冲区/结构化结果的稳定引用）
- model_id、model_version、model_sha256、execution_provider

取消必须等执行器确认停止后才进入最终 cancelled；任务失败不能伪造成功结果。模型缺失、未授权、内存不足、算子不支持必须返回明确错误。

## 4. 推理适配器与接口端口映射

| 能力 | Core 适配器目标 | 现有状态 | 需要接线 |
|---|---|---|---|
| 图片超分 | SuperResolutionAdapter | 有旧超分入口 | x4 输入/输出签名、分块 halo、色彩空间、2x/4x 结果语义 |
| 视频超分 | VideoSuperResolutionAdapter | 未完成 | NanoVSR 固定 T=15 帧窗口、时序缓存、首尾边界帧补齐/裁剪、4× 输出、取消和内存卸载 |
| 补帧 | FrameInterpolationAdapter | 有旧 RIFE 入口 | RIFE 4.26 输入签名、timestep、padding、色彩空间 |
| ASR | Whisper Small Adapter | 当前 Whisper-tiny 专用 | 新模型 tokenizer、动态维度、KV cache、分段、语言限制和时间戳 |
| 人声分离 | RoFormerAdapter | 当前 UVR-MDX 形状 | STFT/复数谱、归一化、overlap-add、声道和 44.1kHz 适配 |
| 降噪 | GTCRNAdapter | 当前 DSP 谱减法 | 流式状态、采样率转换、分块/尾块、延迟和人声保真 |
| OCR | OcrPipeline | 无完整闭环 | detector→旋转/裁切→recognizer→字典解码→坐标映射 |
| 深度 | DepthAdapter | 有旧模型入口 | DA3 输入签名、归一化、输出尺度和时序一致性 |
| 视频分割 | ObjectSegmentationAdapter | 旧 matting 入口不等价 | 对象提示、mask传播、遮挡恢复、alpha/mask 输出定义 |
| 点跟踪 | PointTrackingAdapter | 有旧相机跟踪接口但不等价 | 多点输入、逐帧坐标、遮挡状态、置信度与重置 |
| 目标检测 | ObjectDetectionAdapter | 未完成 | box/class/score、NMS、坐标映射与置信度 |
| 3D 相机跟踪 | CameraTracking3D pipeline | 仅有旧 2D tracking 相关接口 | 特征匹配、相机位姿、稀疏点云、深度先验、失败诊断 |

每个 Adapter 只接受 core 定义的统一请求结构，统一输出结构化结果；不得让 JNI/Swift/Compose 直接处理模型张量。模型运行时统一 ONNX Runtime；硬件 EP 只在模型/算子验收通过后启用，失败回退 CPU。

## 5. Android / iOS / Desktop / UI 连接关系

```
Compose UI / 现有 WebView UI / iOS SwiftUI / Desktop UI
                  │
                  ▼
       Platform AI Facade（类型化请求/状态流）
                  │
        Android Kotlin ↔ JNI
        iOS Swift ↔ C ABI
        Desktop C++ ↔ C ABI
                  │
                  ▼
           Stable C ABI（capi.h）
                  │
                  ▼
       Core AI Task + Model Manager
                  │
                  ▼
     AI Adapters → ONNX Runtime → EP/CPU
                  │
                  ▼
       Result Store / Project Commands
```

原生 UI 未来只需调用 Platform AI Facade，不直接链接 ONNX Runtime、不解析模型文件、不重复实现下载/权限/设备分档/任务状态机。现有 WebView fallback 保持不变；这次不切换 Activity，也不改正式入口。

### UI 交互事件契约

- `model_catalog_changed`：模型列表、内置/下载标签、版本和容量。
- `model_download_progress`：已下载/总字节、速度、阶段、可暂停/取消状态。
- `model_ready` / `model_unavailable`：能力可用性变化及原因。
- `ai_task_started` / `ai_task_progress` / `ai_task_succeeded` / `ai_task_failed` / `ai_task_cancelled`：统一任务生命周期。
- `ai_result_ready`：结果引用、可预览状态、可应用状态。
- `ai_apply_result`：用户明确确认后，将结果通过项目命令写入工程；模型推理本身不得直接改写工程数据。

UI 必须提供：下载同意/拒绝、下载进度/暂停/继续/取消、模型缺失提示、任务进度、取消确认、失败原因/重试、结果预览、应用/撤销。所有按钮都必须绑定真实动作和状态，不得只做视觉交互。

## 6. 当前已提交的实施项与未完成项

已在本分支完成：
- Core 设备量化建议已改为所有平台/档位统一 FP16，不再自动给低档设备切 INT8、给桌面切 FP32。
- 对应单元测试已更新为验证所有档位均返回 FP16。
- 旧 `tools/fetch_models.sh` 的浮动旧模型下载 URL 已移除，改为只接受签名 manifest、HTTPS、精确字节数和 SHA-256 的下载器。

已在本分支补齐的接口接线：
- Core 生产 catalog 已替换旧模型 ID，登记 14 个明确的模型家族/模型 ID（含 NanoVSR-644k 视频时序超分、DeepLPF 智能调色和 NeuFlow v2 运动补偿）；全部保持 size=0 / pending-artifact-validation，禁止未验收模型下载或安装。
- Android JNI 已增加模型下载 begin/progress/pause/resume/cancel/finish/fail/state、resume-plan、storage-stats，以及 AI task begin/progress/succeed/fail/cancel/reset/status 操作，统一转调现有 C ABI。
- Android ModelRuntimeFacade.kt 已提供 UI 框架无关的 Kotlin 类型化模型管理与 AI task 接口、模型目录路径和安全删除；后续 Compose 可直接复用。
- iOS NativeEngineBridge.swift 已增加相同模型目录、下载生命周期、续传、存储统计、文件安装/删除和 AI task 生命周期调用；ModelRuntimeFacade.swift 提供 SwiftUI/原生 UI 类型化接口。
- mobile/assets/engine.js 已增加模型目录路径、下载生命周期、断点坐标、存储统计、安装/删除及 AI task 生命周期包装；安装和删除调用参数已与 Android/iOS 桥签名统一。
- 模型下载脚本已增加断点续传、FP16 元数据与许可证字段检查，并兼容 Bash 3 的 SHA-256 比较。

尚未完成（不得宣称已接通）：
- 生产模型权重、固定 revision、FP16 ONNX、许可核验、真实文件字节数和哈希。
- 所有 Adapter 的新模型张量实现和端到端推理。
- OCR、视频超分、目标检测、点跟踪、3D 相机跟踪的完整实现。
- Desktop C++ Facade 与 Desktop 原生 UI 状态流。
- 下载同意 UI、真实 HTTP 断点续传传输器、签名公钥正式配置、安装回滚和模型空间预算集成。
- CI 全量结果仍在运行；Kotlin/Swift Facade 尚未完成平台编译验收；Android arm64 真机、iOS 和桌面 CPU/EP 验收未执行。

## 7. 清理与兼容性要求

- 旧模型 ID 已从 Core 生产 catalog 和下载脚本移除；模型二进制目录 `/models/` 被 `.gitignore` 忽略，不属于 Git 跟踪内容，需在可访问的实际构建工作区盘点并清理旧权重。
- 保留历史 C ABI/枚举/工程序列化编号，旧 ID 只允许映射为 deprecated/unavailable，不得继续触发旧模型下载。
- 不删除 FFmpeg 容器/码流处理、系统 MediaCodec/AVFoundation 包装、预览与导出所需的非 AI 代码。
- 删除仓库模型二进制前必须先列出 tracked 文件、LFS 对象、APK assets/jniLibs 打包来源和运行时引用；禁止按目录名粗暴删除。
- 完成后运行 C++ tests、Android build、manifest 校验测试、模型签名/哈希负向测试和 JNI/C ABI 符号核对；未执行的测试明确标记未执行。

## 2026-11-30 entitlement and future-feature addendum

This addendum supersedes the earlier point-tracking Free-tier statements above.

- Feature ID 14 (`PointTracking`) and model `tapnextpp_512_fp16` require Pro. The Core feature gate, catalog metadata and C API model-access tests have been updated together.
- The Free local model set is Whisper Small, GTCRN, PP-OCRv6 Small, EdgeTAM, RF-DETR Nano and NanoVSR-644k. EdgeTAM and NanoVSR remain the two free flagship benefits.
- The newly planned features are all Pro: old-photo restoration (BOPBTL + DDColor, sharing Real-ESRGAN), image deblur (NAFNet GoPro width32), smart color grading (DeepLPF), user-applied motion blur (GPU shader, no model), motion compensation (NeuFlow v2), and rolling-shutter/jelly correction (IMU geometry plus NeuFlow optical-flow fallback).
- Background generation and intelligent expansion are one later Pro feature group; model selection is deferred.
- The complete selection, size estimates, license blockers, precision policy and sequencing are in `docs/AI_FUTURE_CAPABILITIES_PLAN_2026-11-30.md`. New model artifacts remain unavailable until all production-lock criteria are met.

