# NairoClip 非编辑页面原生 UI：按钮功能与接口对接清单

> 基线：`main` @ `052c2b3d8cdab1b0d71562adf5d1f7fb0f9feef1`。
> 新工作分支：`feature/native-non-editor-ui-v4`。
> 设计依据：用户最后确认的 12 页非编辑页面总览；首页无底部导航；设置整合账号；会员独立页；模板/素材分类保留但默认空白；法律协议每项独立页面。
> 边界：不迁移编辑工作台（`10-editor.html` 及其时间轴/编辑组件）；不改正式 Activity 入口，不移除 WebView 回退。旧非编辑页面仅在对应原生页面和接口通过构建/验收后删除，避免先删后断链。

## 1. 统一实现约束

- 原生 UI 使用 Kotlin + Jetpack Compose；页面状态由 ViewModel/StateFlow 持有；导航由单一 NavHost 管理。
- 所有点击事件必须映射到真实用例/仓库接口；禁止空 onClick、Toast 假成功、硬编码假数据。
- 引擎本地调用沿用 JNI/C ABI 的直接调用契约，不新增 HTTP 中转。复用 `NativeEngineBridge` / C ABI 能力；不能把 JS 的 `NC_API` 包装层误当成原生端已经接通。
- Android 系统能力（Photo Picker、文件选择、剪贴板、设置页、内购）通过平台适配器封装；生命周期/权限/取消/错误均有明确状态。
- 素材分类可显示分类名和筛选状态，但无用户素材时列表必须为空；空状态提供“导入素材”“创建素材”“已制作素材”入口。不得展示仓库样例图、模板缩略图或虚构内容。
- 所有屏幕适配窗口尺寸、系统栏/手势 inset、键盘、字体缩放、横屏、折叠屏；文字不与边框/分隔线交叠，不允许缺字方框。
- 法律文档正文以 `mobile/assets/legal/legal-text.js` 当前 DOCS 为迁移依据；迁移时抽取为单一数据源（建议 JSON/ Kotlin 数据），每份文档独立路由和独立滚动面板。
- 会员商品价格及优惠是产品配置，不可仅写死在 UI。页面可显示已确定方案：月 ¥29（符合条件新用户首月 ¥9）、年 ¥128（按月付一年对比省 63%）、永久 ¥498（按月付两年对比省 28%）；新用户资格必须服务端验证；实际商品 ID、内购校验、续费/退款/恢复购买和 AI 配额需接通后才能上线。

## 2. 页面与控件行为矩阵

### 01 首页（无导航栏）
| 控件 | 用户看到的用途 | 真实行为/接口 |
|---|---|---|
| 左上头像/账号入口 | 查看账号状态与账号管理 | 未登录进入登录；已登录打开设置中的账号与安全分组（不再存在独立“我的”页） |
| 右上设置 | 设置应用与账号 | 导航到设置页 |
| 搜索 | 搜索草稿名称 | 对本机项目清单做不区分大小写过滤；取消清空查询并恢复列表 |
| 开始创作 | 导入照片/视频并创建项目 | Android Photo Picker/SAF 选取用户素材；校验类型/可读 URI；调用项目创建/导入用例，成功后打开编辑工作台 |
| AI 模板剪辑 | 选择分类/模板并用用户素材制作 | 进入模板页；分类可见，素材列表初始为空 |
| 参考仿剪 | 用用户提供的参考视频/素材建立仿剪任务 | 进入对应编辑创建模式；必须确认真实引擎命令存在，否则显示不可用原因，不假装完成 |
| 音乐卡点 | 用用户视频与音频做节拍剪辑 | 进入对应编辑创建模式；复用引擎音频/节拍能力，未实现时显式提示 |
| 智能抠像 | 用用户提供的人像/视频执行抠像 | 进入对应编辑创建模式；AI 模型/能力缺失时提示下载/不可用，不填示例图 |
| 草稿列表项 | 继续编辑草稿 | 从应用私有目录/项目仓库加载真实 .nclip，校验后打开编辑工作台 |
| 管理/完成 | 进入草稿多选管理/退出管理 | 选择、按当前搜索结果全选/取消、删除前确认；仅删除应用私有目录中的工程草稿文件及 AtomicFile 恢复文件，保留素材库原文件以避免误删其他工程可能共享的素材；删除后刷新列表，失败显示错误 |
| 空状态 | 引导创建第一个项目 | 开始创作入口；不显示虚构缩略图 |

### 02 新建项目
| 控件 | 用途 | 真实行为/接口 |
|---|---|---|
| 返回 | 返回首页 | NavController.popBackStack |
| 项目名称 | 设置项目名 | 输入校验、去重/默认命名，传入项目创建用例 |
| 画面比例 9:16/16:9/1:1/4:3 | 选择画布比例 | 转为明确宽高并调用项目画布设置 |
| 分辨率 1080P/2K/4K | 选择目标画布规格 | 结合会员权限和设备能力校验，保存为项目配置；不得仅切换视觉状态 |
| 帧率 24/30/60 | 选择项目帧率 | 转为 rational num/den，调用项目帧率设置；服从时间模型约束 |
| 创建项目 | 创建并进入编辑器 | 项目初始化、持久化、素材关联、失败回滚；成功后导航到编辑工作台 |

### 03 设置（整合账号）
| 控件/分组 | 用途 | 真实行为/接口 |
|---|---|---|
| 账号信息卡 | 登录状态、头像、账号 ID | 读认证仓库状态；点击进入账号与安全 |
| 登录/绑定 | 登录或绑定手机号 | 进入登录/手机号流程；OAuth 回调必须校验并落库 |
| 账号与安全 | 手机号、第三方绑定、密码、注销 | 只开放后端真实支持的操作；注销需二次确认、重新认证并清理会话 |
| 会员与权益 | 查看套餐、状态、恢复购买 | 打开独立会员页；服务端刷新 entitlement；购买/恢复走 Play Billing |
| 通用设置/剪辑偏好 | 预览质量、代理媒体、默认导出等 | DataStore 持久化；改变后通知对应引擎/导出配置 |
| 存储与支持 | 模型/代理/草稿占用 | 读取应用私有目录与模型管理器真实统计；不提供无效“清理全部” |
| 帮助与反馈 | 反馈、FAQ、诊断日志 | 导航到独立页面；日志只在确实存在时展示 |
| 关于与法律 | 版本、引擎版本、协议入口 | 读取 BuildConfig/ABI 版本；每项协议独立页面 |
| 退出登录 | 结束账号会话 | 二次确认；撤销 token/清理凭证但保留本地草稿；刷新首页账号态 |

### 04 登录/注册与手机号登录
| 控件 | 用途 | 真实行为/接口 |
|---|---|---|
| 返回 | 返回来源页面 | 导航栈返回 |
| 说明 | 展示登录方式与账号用途说明 | 使用正式文案面板，不显示“待接入” |
| 手机号登录 | 手机号+验证码认证 | 格式校验、发送验证码、限流倒计时、验证码校验、后端会话签发 |
| 微信登录 | 第三方 OAuth | 复用 NativeAuthBridge；检查 SDK/AppID/回调；后端换取/绑定账号 |
| QQ 登录 | 第三方 OAuth | 复用 NativeAuthBridge；后端校验授权结果 |
| Apple 登录 | 仅 iOS | Android 隐藏；iOS 原生 Sign in with Apple |
| 清空手机号 | 清空输入 | 清空并重置错误/验证码状态 |
| 发送验证码 | 请求短信验证码 | 后端接口、频控、倒计时、错误提示 |
| 同意协议 | 记录同意状态 | 保存协议版本、时间和必要审计记录 |
| 提交/稍后使用 | 完成登录或继续本地模式 | 认证成功才标记登录；本地模式不得伪造账号/会员 |

### 05 NairoClip Pro 会员（独立页面）
| 控件 | 用途 | 真实行为/接口 |
|---|---|---|
| 返回 | 回到设置/来源页 | 导航栈返回 |
| 月卡/年卡/永久卡 | 选择套餐 | 读取商品配置、价格、资格和权益；默认选中状态清晰 |
| 新用户首月优惠 | 符合资格自动显示首月 ¥9 | 服务端验证新用户资格；不满足则只显示 ¥29/月 |
| 开通所选方案 | 购买 | Play Billing 发起购买；服务端验证 purchase token；防重复发货；更新 entitlement |
| 恢复购买 | 恢复已有订单 | Play Billing 查询历史购买并服务端重新校验 |
| 续费/取消/退款说明 | 了解账单 | 显示真实商店续费规则与管理入口 |
| AI 配额/权益 | 查看可用功能与额度 | entitlement + quota API；不得承诺 AI 无限使用 |

### 06 AI 模板选择
| 控件 | 用途 | 真实行为/接口 |
|---|---|---|
| 返回 | 回上页 | 导航栈返回 |
| 搜索 | 搜索模板名称/分类 | 过滤已可用模板元数据；初始无模板素材时显示空状态 |
| 分类标签 | 按用户可用分类筛选 | 分类保留，内容默认空；不显示预置示例模板卡片 |
| 导入素材 | 用户提供模板/参考素材（若该分类允许） | Photo Picker/SAF + 类型校验 + 素材仓库登记 |
| 创建素材 | 创建/编辑用户自己的模板素材 | 进入创建流程；真实保存至用户素材库 |
| 已制作素材 | 选择用户此前创建的内容 | 查询本地素材库；空库显示空状态 |
| 下一步 | 使用选定的用户模板 | 必须有真实模板 ID 和必需素材；创建任务/路由到填充页 |

### 07 素材填充
| 控件 | 用途 | 真实行为/接口 |
|---|---|---|
| 返回 | 回模板页 | 导航栈返回并保留选择 |
| 每个素材槽位 | 给模板提供对应素材 | 打开选择面板：导入、创建、已制作素材；所有初始为空 |
| 清除/替换 | 移除或替换槽位素材 | 更新任务草稿并重新校验必填项 |
| 自动填充 | 从用户素材中按类型/时长匹配 | 仅使用用户素材库；匹配不到则提示，不使用示例素材 |
| 开始生成 | 提交模板生成任务 | 校验所有槽位、会员/AI 配额、模型可用性；创建任务并进入进度页 |
| 关闭选择面板 | 取消选择 | 不改变原槽位状态 |

### 08 生成进度
| 控件 | 用途 | 真实行为/接口 |
|---|---|---|
| 进度环/步骤 | 展示真实任务进度 | 订阅任务状态/进度事件；不伪造百分比和步骤 |
| 取消 | 取消生成任务 | 调用任务取消接口并等待终态确认 |
| 完成 | 打开成片/编辑结果 | 仅任务成功且结果文件存在时启用；失败展示可恢复错误 |

### 09 常见问题
| 控件 | 用途 | 真实行为/接口 |
|---|---|---|
| FAQ 问题行/箭头 | 展开/收起答案 | 单项或按设计策略展开；箭头图标使用矢量图标，绝不显示方框×字符 |
| 搜索（如页面保留） | 查找问题 | 本地过滤正式 FAQ 数据 |
| 返回 | 返回来源页 | 导航栈返回 |

### 10 反馈与帮助
| 控件 | 用途 | 真实行为/接口 |
|---|---|---|
| 反馈类型 | 功能异常/建议/界面/其他 | 单选状态 |
| 描述 | 输入反馈内容 | 必填、长度校验 |
| 联系方式 | 可选回访信息 | 格式校验与隐私提示 |
| 提交反馈 | 发送反馈 | 复用 Native feedback endpoint；成功必须收到真实确认；无接口时不得显示成功 |
| 复制反馈 | 复制报告 | Android ClipboardManager |
| 返回 | 返回来源页 | 导航栈返回 |

### 11 法律与协议
每一项必须有独立路由、独立标题、独立滚动容器、独立返回行为：
- 用户协议（terms）
- 隐私政策（privacy）
- 会员服务协议（需核实 legal-text.js 是否已有正式条目；缺失时不能凭空编造）
- 第三方 SDK 清单（由依赖清单/开源合规数据生成）
- 开源许可声明（由实际依赖许可证生成）
- 版权与许可、AI 生成内容标识说明、AI 功能与模型说明（当前 legal-text.js 已有相应条目）

每个文档页面：返回；正文滚动；复制全文（剪贴板）；回到顶部。文档内容必须来自版本化单一事实源。

### 12 崩溃日志/诊断
| 控件 | 用途 | 真实行为/接口 |
|---|---|---|
| 返回 | 返回来源页 | 导航栈返回 |
| 日志正文 | 查看真实崩溃日志 | 读取 app 私有 crash.log；无日志显示空状态 |
| 复制日志 | 复制诊断文本 | ClipboardManager |
| 清除日志 | 清理日志文件 | 二次确认后调用 NativeEngineBridge/文件层；记录操作结果 |
| 导出诊断报告 | 导出报告 | SAF create document；用户主动选择保存位置 |

## 3. 仓库接口现状与禁止假接通项

- `MainActivity.kt` 当前仍是 WebView 宿主；本分支不立即替换正式入口。
- `NativeEngineBridge` 提供 JNI/C ABI 桥；本地引擎操作应复用该桥，禁止引入本地 HTTP 端口。
- `NativeAuthBridge` 已有 Android 微信/QQ 授权调用；登录完成仍需后端身份验证/会话处理。
- `NC_API` 目前是生成的 C ABI JS wrapper（233 声明/228 开放，源头 `core/include/nairoclip/core/capi.h`）；原生 Compose 不能依赖 WebView 的 `window.NC_API`。
- 首页 `home.js` 的草稿管理、删除和搜索可作为业务行为基线；原生端应使用项目仓库层而不是 localStorage 快照。
- 设置 `settings.js` 存在 localStorage 偏好、引擎 state/models、多个“待接入正式内容”提示；原生端需用 DataStore/真实服务替换占位。
- `me.js` 的会员购买入口明确是“待接入平台内购”，不能当作已完成。
- 登录 `auth.js` 有手机号验证码 UI 流程，但真实验证码后端配置/服务需核验；没有服务端就不能报告短信登录已接通。
- 模板/填充/进度 JS 依赖 `NC_API` 和 Engine，必须逐项核验任务、模板、素材槽位、生成状态和取消能力的真实 C ABI/平台方法。
- `legal-text.js` 当前定义 terms/privacy/copyright/aiNotice/aiModels；会员服务协议、第三方 SDK、开源许可不能假称已经在此文件完整存在。
- 反馈 JS 在 Android 侧调用 `NCAndroid.sendFeedback`；需检查 NativeAuthBridge/其他 bridge 是否真实实现，不能只因前端调用存在就算接通。
- 崩溃日志 JS 调用 `NCAndroid.readCrashLog/clearCrashLog`；需核对 MainActivity 实际注入对象的方法签名与实现。

## 4. 删除旧 UI 的安全门槛

只删除被原生页面完整替代、且无编辑工作台/其他页面引用的旧非编辑页面和专属 CSS/JS。删除前必须：
1. 搜索所有静态引用、路由、打包脚本、测试和深链。
2. 确认对应 Compose route + ViewModel + use case + adapter + tests 均存在。
3. 确认功能行为矩阵逐项通过，且不依赖已删除 JS。
4. 保留编辑器 HTML/JS/CSS、C ABI、JNI、共享 icons/tokens/accessibility、模型与媒体接口、legal 文本源、WebView 回退宿主。
5. 删除应在本新分支的单独 commit 中进行，确保可回滚；不能只删 Git 分支，也不能误删共享接口。

## 5. 验收清单

- [ ] 所有 12 个页面 route 可打开/返回；会员/法律子页独立路由。
- [ ] 首页无底部导航；草稿列表纯文本；设置整合账号。
- [ ] 分类存在、素材默认空；导入/创建/已制作素材可用。
- [ ] 所有点击控件均有真实行为；没有空回调/假成功。
- [ ] JNI/C ABI/系统 picker/账号/会员/日志/反馈调用有接口级测试。
- [ ] 字体缩放、窄屏/长屏/横屏/平板/折叠屏、键盘和系统 inset 视觉测试通过。
- [ ] 无字形方框、乱码、文字重叠、线条穿字、控件遮挡或裁切。
- [ ] 旧页面仅在验收通过后删除；WebView fallback 和编辑器不受影响。
- [ ] 构建、单元测试、仪器测试、APK/签名与实际设备验证有真实记录。

## 6. 本分支当前实现状态（2026-12-01）

已落入本分支的实现：
- Compose 非编辑页面路由骨架：主页、新建项目、设置、登录、会员、模板、素材填充、FAQ、反馈、法律文档、诊断。
- 首页从应用私有目录读取真实 `.nclip` 草稿，支持名称搜索；草稿项通过类型化 `NativeEditorLaunchRequest` 交给编辑器宿主。
- 原生素材导入使用 Android 系统文档选择器（视频/图片/音频多选），将用户明确选择的文件复制到应用私有 `filesDir/media_assets`；本机素材库可查看、选择已有导入文件，不申请广泛媒体库权限。导入兼容部分文档提供方返回的通用 MIME，文件名会清理路径分隔符和控制字符；文件先写入隐藏临时文件，完成后原子改名，避免未完成文件出现在素材库。复制按缓冲区分块执行，并在每次读取前检查协程取消状态；取消时关闭流、删除当前未完成临时文件并继续向上传播，已完成导入的文件保留在本机素材库。文件名通过 UUID 防冲突，编辑器交接只传文件名，解析时校验规范化父目录以阻止路径穿越。素材导入 UI 显示导入中状态，并将非取消类异常转为明确错误提示；协程取消仍正常向上传播。
- Android Manifest 已移除 `READ_MEDIA_IMAGES` / `READ_MEDIA_VIDEO` / `READ_MEDIA_AUDIO` 广泛媒体库权限；当前原生导入走系统文档选择器，不需要这些权限，也没有声明相机权限。
- 模板页在无真实用户模板时明确显示空状态，不展示示例内容；素材填充页的空项目入口明确标注为“跳过导入，创建空白项目”，避免把空项目误称为模板生成。
- 新建项目、参考仿剪、音乐卡点、智能抠像入口使用类型化编辑器交接请求，避免把这些入口错误地导向同一个普通创建页。
- Android 微信/QQ OAuth 桥可通过回调供 Compose 调用；OAuth 平台身份返回不等于服务端登录成功，服务端会话换取未接入前不会伪造登录态。
- 反馈使用系统分享面板；崩溃日志读取、清空、分享复用应用私有 `filesDir/crash.log`。清除结果由原生方法真实返回。
- FAQ 内容迁移到原生折叠面板。
- 五份已有法律文本（terms/privacy/copyright/aiNotice/aiModels）从 `legal-text.js` 单一数据源读取，正文由 Compose 展示；本地数据适配 WebView 禁止网络访问。会员协议、SDK 清单、开源许可清单因仓库尚无完整正式文本，页面明确显示未核验状态，不编造条款。
- Compose 页面限制最大内容宽度，使用 Canvas 绘制返回/设置/折叠图标，避免依赖可能缺字的文本符号。
- 原生路由增加 Android 系统返回键处理，按登录、会员、模板填充、设置与法律子页的父子关系逐层返回。
- 通用设置、外观和通知偏好已使用 DataStore 持久化；外观选项可切换深色/浅色/跟随系统；系统权限入口跳转 Android 应用详情设置页。
- 原有 WebView `NCAndroid` 桥已补充反馈与崩溃日志方法；旧反馈页不再使用未经核验的占位邮箱。

尚未完成、不得视为已验收：
- Compose UI 尚未接入正式 MainActivity 页面宿主；MainActivity 仍以原 WebView 页面为正式入口。
- `MainActivity` 当前仍声明 `screenOrientation="portrait"`。该配置会限制全应用方向；为避免在本非编辑 UI 分支里意外改变现有编辑工作台行为，暂不在此处解除。横屏/折叠屏验收必须在正式宿主集成方案中处理，不能宣称已支持横屏。
- 类型化编辑器交接请求已支持草稿文件名和所选素材文件名，但尚未由宿主消费；编辑器创建/打开、导入素材的完整端到端流程仍待接线。
- 手机短信验证码后端、OAuth 服务端会话验证、会员内购/订单校验、会员资格与配额尚未接入。媒体选择/导入和本机素材列表已接入；模板槽位映射、模板套用、生成任务进度/取消尚未接入。
- 语言偏好目前只持久化，尚未贯通全应用本地化；启动页选项暂不显示，避免承诺尚不支持的“恢复上次工程”。新手引导偏好与通知类别虽已持久化，但引导流程和通知实际投递、剪辑偏好持久化、数据导出/清除等仍待实现。
- 法律文本的 Compose 读取链、媒体选择器与私有文件导入、所有页面编译与设备显示尚未经过实际构建/真机验证。
- 旧非编辑 HTML/JS/CSS 尚未删除；在原生页面、引用扫描、构建与验收通过前不得删除。
- 本轮没有运行 Gradle 构建、单元测试、仪器测试或真机测试；GitHub 当前提交没有可用 CI 状态记录。

## 11. 工程/素材接入审计（2026-12-01 历史基线；状态由第 12 节更新）

### 已确认的真实能力

- C ABI 已声明 `nc_project_save` / `nc_project_load`，用于工程文本序列化和载入。
- C ABI 已声明 `nc_import_asset`，JNI 的 `DispatchEdit` 已开放同名操作，参数包括素材名称、应用可访问的文件路径、媒体类型和时长。
- 现有 Web 编辑器在调用 `nc_import_asset` 前会先探测视频/音频时长；图片默认 5 秒。JNI 只登记素材，不负责复制用户文件或探测时长。
- `NativeMediaRepository` 本身负责系统文件选择后的私有目录复制、类型筛选和安全文件名解析；后续新增的 `NativeEditorSessionAdapter` 才负责探测时长并调用引擎登记素材，二者不能混为一条已完成的端到端链路。

### 当时未接通的链路（后续状态以第 12 节为准，仍禁止把宿主未接入项标记为完成）

- Compose 的 `NativeEditorLaunchRequest` 目前只是数据契约；仓库内尚未发现消费该请求并把它送入现有编辑器宿主的实现。
- `NativeNonEditorUi` 原先给 `onOpenEditor` 提供空默认回调，页面在没有宿主处理器时点击“创建/打开”会静默无动作。现已移除空默认值，要求任何调用方显式提供处理器，避免把未接线误当成功。
- `NativeEngineBridge` 每个实例独立持有一个 `NcEditor` 句柄；当前 `MainActivity` 创建并绑定的是 WebView 使用的实例。不能另建一个 Compose bridge 后假设两个编辑器句柄共享工程状态。
- 当时只确认了 `nc_import_asset` 的 JNI 分发，尚无工程 save/load JNI 包装；该缺口已在第 12 节补上 `nativeProjectSave` / `nativeProjectLoad`，并由 `NativeEngineBridge` 暴露 Kotlin 方法。
- 草稿列表扫描 `filesDir/*.nclip` 只代表文件索引，不代表这些文件已由当前引擎句柄载入、校验或成功恢复。

### 下一步接入必须满足的条件

1. 在不更改正式 Activity 入口和 WebView 回退的前提下，确定唯一的编辑器宿主/引擎句柄所有者。
2. 为 Compose→宿主建立显式、可失败、可测试的请求消费接口；OPEN_DRAFT 必须先安全解析并载入工程，NEW_PROJECT 必须创建并持久化工程。
3. 媒体复制完成后，探测真实时长（图片按产品规则默认 5 秒），逐个调用已验证的 JNI 素材登记入口；任何登记失败都要向用户显示，不得仅因文件复制成功就显示“素材已可编辑”。
4. 在建立 JNI 的保存/载入桥接、生命周期和句柄所有权之前，不得宣称草稿打开/保存链路已完成。
5. 本轮仅完成源码审计和防静默回调修正；未运行 Gradle 编译、自动化测试或真机验收。

## 12. 工程会话适配层（本轮新增）

- JNI 已增加 `nativeProjectSave` / `nativeProjectLoad`，分别调用现有 `nc_project_save` / `nc_project_load`；返回字符串在 JNI 侧按 C ABI 约定释放。
- `NativeEngineBridge` 增加同步的 `saveProjectText()`、`loadProjectText()` 和 `startNewProjectSession()`。新建会话会创建新句柄后再销毁旧句柄，避免先销毁旧工程后新句柄创建失败。
- `NativeProjectRepository.saveDraft()` 使用 Android `AtomicFile` 写入应用私有目录；`readDraftText()` 只读取经过 basename 与 canonical-root 校验的草稿。
- 新增 `NativeEditorSessionAdapter`：可准备打开草稿、创建空白工程、探测视频/音频时长、按图片 5 秒默认时长登记素材，并返回每个失败素材的文件名。素材登记调用既有 `nc_import_asset` JNI 分发，不新增 C ABI。
- 该适配器只负责准备内核会话，不负责启动编辑器页面；Activity/Compose 宿主仍需在成功后导航到编辑器。

### 重要所有权限制

`startNewProjectSession()` 会替换当前 bridge 的 `NcEditor` 句柄。**只能对由原生编辑器会话独占持有的 bridge 调用，严禁传入当前 MainActivity 正在供 WebView 使用的 bridge**，否则会使 WebView 正在使用的编辑器句柄失效。当前正式 Activity 仍由 WebView 持有自己的 bridge；本分支尚未把 Compose 页面安装为正式宿主，因此该适配器目前是已实现的接入层，不是已启用的生产导航链路。

### 仍未完成 / 未验证

- `NativeNonEditorUi` 的 `onOpenEditor` 仍由宿主注入；当前 MainActivity 没有消费该请求的 Compose 宿主，不能声称首页按钮已进入原生编辑器。
- 参考仿剪、音乐卡点、智能抠像入口目前由适配器明确返回“尚未接入对应工作流”，不伪造成功。
- 尚未补充引擎句柄级自动保存生命周期（暂停/退出/崩溃恢复）与保存冲突策略。
- 尚未运行 Gradle/NDK 构建、自动化测试或真机测试。本轮提交仅完成源码接入层，需构建后再进入宿主集成和验收。

### 12.2 JNI 单实例约束（宿主集成阻断项）

- 静态检查发现 `nc_jni.cpp` 的 `nativeCreate()` 会覆盖进程级 `g_currentEditor`，而 `nativeReleaseMemory`、预览缓存预算等无句柄 JNI 回调依赖该全局指针。Kotlin 的 `@Synchronized` 只锁单个 `NativeEngineBridge` 实例，不能为多个 bridge 提供进程级互斥。
- 因此，“不要把 WebView bridge 传给 adapter”还不够：**在当前 JNI 全局句柄设计下，也不得让 WebView bridge 与另一个原生 bridge 并行持有活动引擎实例**。新建第二个 bridge 会覆盖全局回调目标；任一 bridge 销毁时也可能使全局目标变空。
- 正式宿主接入前必须选定单一活动引擎句柄，并设计 WebView fallback 与 Compose 宿主之间的受控所有权移交/恢复；不得以创建第二个 bridge 的方式绕开现有 WebView。也不得在没有进程级锁/句柄注册策略前宣称多 bridge 安全。
- 这是当前原生编辑器宿主集成的明确阻断项；本分支没有修改 JNI 全局所有权或 MainActivity，避免在未设计完成前破坏现有 WebView fallback。

### 12.1 会话准备线程与首次持久化补强（2026-12-01）

- `NativeEditorSessionAdapter.prepare()` 与 `saveCurrentDraft()` 已改为 suspend API，并在 `Dispatchers.IO` 执行文件读取、媒体元数据探测、JNI 引擎调用和草稿写入，避免将同步 JNI/媒体探测放在 Compose 主线程造成卡顿或 ANR。调用方必须从 lifecycle-aware coroutine 调用；取消异常继续向上传播。
- `NEW_PROJECT` 在素材登记后、编辑器宿主接管前立即保存一次 .nclip 草稿，覆盖空白工程和部分素材登记成功的工程。结果增加 `savedDraftFile`，用于宿主导航与提示。
- 部分素材登记失败时，已登记的素材与工程状态仍会保存；结果明确报告成功数、失败文件和草稿文件名，不应把该结果当成完全成功，也不应盲目重试全部素材以免重复登记。
- 若首次草稿保存失败，适配器返回失败并明确指出工程已在当前引擎句柄中创建但尚未持久化；宿主不得退出该会话或报告“已保存”。
- 本补强仍属于未接入正式宿主的接入层。当前没有调用方消费该 suspend API，也没有 Gradle/NDK 编译或运行时验证；不能据此宣称用户可在正式应用中使用原生工程流程。

### 12.3 Engine bridge 生命周期收口（2026-12-01）

- `NativeEngineBridge.release()` 现在是终态、幂等操作：首次释放会停止 watchdog、销毁句柄并解除仍指向该实例的 companion JNI 转发绑定；重复释放不重复销毁。
- `ensure()` 在 bridge 已释放后返回空句柄，不再因迟到的 Java/JS 回调而静默创建一个没有 watchdog、没有宿主绑定的新引擎。新建会话入口也拒绝在已释放实例上运行。
- `unbindInstance(inst)` 采用实例身份比较；旧实例释放不会清除后来绑定的新实例。
- 该修复收敛单个 bridge 的 Activity 生命周期，不解决 JNI 的进程级单活动引擎限制；多个 bridge 仍禁止并行创建/运行。MainActivity 与 WebView 正式入口保持不变。
- 尚待编译确认 Kotlin companion 可见性、所有调用点在 release 后的错误处理，以及 NDK/JNI 生命周期行为；没有声称通过构建或真机验证。

### 12.4 部分导入结果与编辑器交接语义

- 工程已创建且草稿已成功持久化时，即使个别素材登记失败，`NativeEditorSessionResult.success` 仍为 `true`：该字段表示“编辑器会话可安全打开”，而不是“每个素材都成功”。
- `failedMaterials` 与 `hasPartialImportFailure` 单独表达素材级部分失败；宿主应允许进入工程，并显示失败文件清单/重试入口，不得把素材登记失败误判成整个工程不可用。
- 只有引擎工程创建或首次草稿持久化失败时，才阻止宿主进入编辑器。失败时工程句柄可能仍持有未持久化状态，宿主应保留会话并提示恢复/重试保存。
### 12.6 Companion JNI 转发与 bridge 销毁串行化（2026-12-01）

- 源码审计确认，Activity 的 `onDestroy()` 会先显式 detach Surface，再调用 `NativeEngineBridge.release()`；但 SurfaceHolder 回调、MemoryGuard 回调和其他 companion 转发可能与销毁路径并发。此前这些 companion 方法只读取 `instanceForSurface` 后直接调用实例 JNI 方法，没有与 `release()` 共用 bridge monitor。
- 本次修改 `NativeEngineBridge`：`instanceForSurface` 改为 volatile 发布；所有 companion 转发（Surface attach/detach/blit、崩溃处理器、缓存预算、缓存查询、内存释放、Surface 状态和文本栅格化器注册/注销）统一通过 `withBoundInstance()` 在目标 bridge monitor 内执行，并在 JNI 调用前检查终态 `released`。
- `unbindInstance()` 与 `bindInstance()` 对绑定槽位使用独立锁；绑定过程不持有绑定锁再等待 bridge monitor，避免与 `release()` 的“bridge monitor → unbind 锁”顺序形成锁反转。已释放实例不能重新绑定；旧实例释放仍只会解除自身绑定。
- `NativeEngineBridge` 构造时另有进程级 `activeBridge` 独占槽：第二个活动 bridge 会在调用 `nativeCreate()` 前失败关闭；只有旧实例完成 `nativeDestroy()` 后才释放槽位。销毁开始时虽然先设置 `released=true`，独占槽仍保持占用，避免新实例在旧句柄真正销毁前抢占 JNI 全局目标。
- 这收敛了 Kotlin companion 转发与单实例释放之间的竞态窗口，**不等于解决 JNI 层进程级裸指针的并发保护**：`nc_jni.cpp` 的 `g_currentEditor`、`nativeCreate/nativeDestroy` 与无句柄内存回调仍未由统一 native mutex 管理；JNI 层多 bridge 仍然不安全，禁止创建并行活动引擎。
- MainActivity、正式入口、portrait 配置、WebView fallback、SurfaceView 布局及编辑器/时间轴文件均未修改。
- 本次仅完成源码级同步保护；尚未运行 Kotlin/Gradle 编译、NDK 构建、自动化测试或真机并发/销毁测试，不得视为通过验收。

### 12.5 Activity 销毁与预览资源释放审计（2026-12-01）

- MainActivity.onDestroy() 已调整为先注销 MemoryGuard，停止 WebView 加载并移除 NCEngine / NCAndroid / NCPreview JavaScript 接口，再显式调用 NativeEngineBridge.detachSurface() 和 unregisterTextRasterizer()，最后释放 bridge 并销毁 WebView。
- 这补上了此前 Activity 销毁路径没有显式 detach ANativeWindow 的问题。SurfaceHolder 的 surfaceDestroyed 回调仍保留原有 detach 行为；显式销毁清理作为兜底，避免依赖系统回调与 Activity onDestroy 的先后顺序。
- NativeEngineBridge.release() 仍负责终止 watchdog、销毁当前 bridge 句柄和解除 companion forwarding 绑定。移除 JS 接口在前、release 在后，降低销毁阶段新页面调用进入 JNI 的机会。
- 代码审计确认 JNI g_currentEditor 仍是进程级裸指针；nativeCreate / nativeDestroy、无句柄内存回调和 Surface 全局状态没有统一的 native mutex。Kotlin 单实例 @Synchronized 不覆盖 companion 回调、JNI 全局指针或多个 bridge，因此本次没有宣称解决并发释放/Surface blit 竞态，也没有创建第二个 bridge。
- 当前 MainActivity 仍是正式 WebView 宿主；没有改 Activity 入口、屏幕方向或 fallback。Compose 宿主接入仍须先完成单一引擎所有权与 WebView/Compose 受控移交设计。
- 本次为源码级生命周期清理；未运行 Gradle/NDK 构建、自动化测试或真机验证。JNI 全局状态并发保护仍列为接入阻断项。
### 12.6 Companion JNI 转发与 release 串行化（2026-12-01）

- NativeEngineBridge 的 companion 转发入口（Surface attach/detach/blit、内存释放、缓存预算、Surface 状态、崩溃处理器、文本栅格化器注册）现在统一通过同一个 bridge 实例 monitor 执行，并在调用前检查 released 状态。
- instanceForSurface 改为 volatile；bindInstance 在实例 monitor 内完成存活检查、绑定、待处理栅格化器注册和缓存策略设置；unbindInstance 也在同一 monitor 内执行。这样单 bridge 的 companion 回调不会与 release() 或实例同步的 JNI 操作并发销毁同一引擎。
- 该串行化依赖“进程内只有一个活动 NativeEngineBridge”的既有约束；它不是 JNI 层的跨实例互斥，也没有让多个 bridge 变安全。nativeCreate/nativeDestroy 和 g_currentEditor 仍没有独立的 native mutex，因此禁止并行创建第二个 bridge 的限制继续有效。
- 该修改是源码级并发收口，尚未由 Kotlin/NDK 编译器验证；需重点验证 Kotlin inline synchronized 的非局部 return、Compose/Activity 生命周期调用顺序和 JNI 线程行为。没有声称构建或设备验收通过。
### 12.7 新建项目参数真实写入引擎（2026-12-01）

- 检查发现原生“新建项目”页收集了项目名称、画面比例、分辨率和帧率，但 NativeEditorSessionAdapter 之前只使用项目名称生成草稿文件名，没有把画布与帧率写入核心工程；这些选择会停留在 UI 层。
- 现已在创建新会话后依次调用真实引擎操作：rename_project 写入工程名称、canvas 写入像素尺寸、nc_set_project_frame_rate 写入帧率。新增 JNI DispatchEdit 对 nc_set_project_frame_rate 的分发，调用现有 C ABI，不新增或修改公共 C ABI。
- 画布短边按预设映射：1080P=1080 px、2K=1440 px、4K=2160 px，再按 9:16、16:9、1:1、4:3 计算另一边；帧率限定为 24/30/60 fps，非法或缺失值回退到 30 fps。任何名称/画布/帧率写入失败都会阻止后续素材导入和草稿保存，并返回明确错误，不再静默忽略设置。
- 该链路目前只在 NativeEditorSessionAdapter 中实现；由于 Compose 宿主尚未接入 MainActivity，用户正式入口还不能触发此流程。C++/Kotlin 构建和设备实测尚未执行，需确认核心画布验证规则接受全部预设尺寸。


### 12.7 Kotlin bridge 独占所有权门禁（2026-12-01）

- NativeEngineBridge 构造时登记进程内唯一活动 owner；若另一个尚未 release 的 bridge 已存在，构造立即失败，不调用 nativeCreate()，避免覆盖 JNI g_currentEditor。
- release() 销毁并解除绑定后释放 owner；同一 bridge 的 startNewProjectSession() 仍可替换自身句柄，不需要创建第二个 bridge。
- companion 转发检查目标 bridge 的 released 状态及当前 owner；bindInstance() 不允许绑定非 owner 或已释放实例。
- 该门禁只在 Kotlin 层防止误建第二个活动 bridge，不替代 JNI native mutex，也不保护绕过此桥的 native 入口。Compose 与 WebView fallback 必须共用同一个 bridge，并进行串行的请求暂停、JS interface 与 Surface 移交/恢复，不得并行持有各自 bridge。

### 12.8 新工程草稿命名防覆盖（2026-12-01）

- NEW_PROJECT 首次持久化先检查同名 .nclip；存在时自动使用 _2、_3 等后缀，避免新工程覆盖已有草稿。
- saveCurrentDraft(projectName) 保留显式按名称保存/覆盖的既有行为；宿主接入后应以 savedDraftFile 作为当前工程稳定身份，后续保存指向该文件名。
- 同名检查与写入依赖单个 session adapter 串行使用；尚未增加跨进程或多 adapter 文件锁。


### 12.9 项目初始化操作白名单与崩溃处理器注册时序（2026-12-01）

- NativeEngineBridge.call() 原先只接受 nc_ 前缀；但现有 JNI DispatchEdit 中项目重命名与画布设置的实际操作名分别是 rename_project、canvas。现在仅为这两个已核验的项目初始化操作增加显式白名单，其他非 nc_ 操作仍拒绝。
- NativeEditorSessionAdapter 的 prepare() 与 saveCurrentDraft() 使用同一个 Mutex 串行化完整会话事务，避免双击或并发调用在 reset/configure/import/persist 多步之间交错。该锁只约束同一 adapter；宿主仍必须只创建一个 session adapter 并暂停 WebView 引擎请求后再执行会话交接。
- MainActivity 原先在创建 NativeEngineBridge 前调用 companion installCrashHandler()；此时尚无绑定实例，转发函数只能返回 false，导致崩溃处理器实际上没有安装。现在将注册移动到 bindInstance() 之后、WebView 开始加载页面之前，并对返回 false 明确记录警告。
- 上述修改未更改 Activity 正式入口、WebView fallback、屏幕方向或编辑器/时间轴页面。尚未运行 Kotlin/Gradle、NDK 构建、自动化测试或真机验收。


### 12.10 会话变更期间的生命周期取消保护（2026-12-01）

- NativeEditorSessionAdapter 在取得 operationMutex 后，将工程创建/草稿恢复与显式保存放入 IO + NonCancellable 边界。这样 Activity/Compose 生命周期取消不会在引擎句柄已重置、部分素材已登记但首次草稿尚未落盘时中断事务；等待互斥锁期间的取消仍正常传播。
- 该策略不等于进程被系统强杀时仍可保证写入，也不替代 AtomicFile；它只保证协程取消不会主动截断正在进行的会话状态转换与首次持久化。
- 该修改尚未通过 Kotlin 编译和取消竞态测试；后续需覆盖“会话开始后立即取消”“导入中取消”“首次保存失败”等场景。


### 12.11 草稿稳定文件身份贯通

- OPEN_DRAFT 成功结果现在返回原始 savedDraftFile；宿主无需再从显示名称推导文件路径。
- saveCurrentDraft() 参数语义改为现有草稿的 basename 文件名，并直接交给 NativeProjectRepository.saveDraft() 的 basename/canonical-root 校验；不再通过项目显示名称重新生成文件名，避免重名覆盖或保存到另一份草稿。
- NEW_PROJECT 首次创建仍使用唯一名称分配，宿主必须保存返回的 savedDraftFile，并将其作为后续保存的稳定身份。


### 12.12 JNI 全局活动引擎指针并发保护与创建失败回滚（2026-12-01）

- nativeCreate() 只有在 nc_editor_create() 返回非空句柄时才更新 g_currentEditor；分配失败不会把仍然有效的旧工程指针覆盖为空。
- NativeEngineBridge 构造在取得独占 owner 后立即校验 nativeCreate() 返回非零句柄。初始化失败会进入构造 catch，关闭 watchdog 并释放 owner，不留下无法工作的半初始化 bridge。
- nc_jni.cpp 为 g_currentEditor 增加 std::mutex。创建成功后的指针发布、nativeDestroy 的比较/清空/实际销毁、内存释放、预览缓存预算/缩放/查询都在同一互斥锁下完成；销毁期间持锁直到 nc_editor_destroy 返回，避免内存回调先取到旧指针再与释放并发造成 use-after-free。
- 这把锁仅保护 JNI 全局活动句柄及其全局缓存操作，不是整个 NcEditor 的通用并发锁。带显式 handle 的编辑器 API 仍依赖 Kotlin NativeEngineBridge 的实例级串行化；新增 JNI 入口不得绕过对应的同步约束。
- 尚未完成 Android NDK 构建、TSAN/并发压力测试或真机内存压力验收。


### 12.13 WebView fallback 与 Compose 原生页的会话交接协调器

- 新增 NativeNonEditorSessionCoordinator，接收由 Activity 持有的现有 NativeEngineBridge；协调器不创建、不释放第二个 bridge。
- prepareForEditor() 先要求宿主 pauseFallback() 成功，再进入 NativeEditorSessionAdapter 的工程会话事务；暂停失败则拒绝修改引擎，避免 WebView 与 Compose 并发操作同一 NcEditor。
- 会话准备失败时 finally 调用 resumeFallback()，避免 WebView fallback 被永久暂停；准备成功时保持 fallback 暂停，由宿主导航到现有 mobile/pages/10-editor.html 后再显示 WebView。
- 调用方必须确保 pauseFallback 实际停止 WebView 页面任务并暂停 WebView timers；成功后必须在导航失败时显式恢复 fallback。该协调器目前是独立接入层，尚未挂载到 MainActivity。
- 原生首页目前尚未复用 WebView 的法律协议版本/同意门禁；在实现并验证等效的协议同意状态迁移前，不得启用原生首页作为正式默认入口。当前正式入口仍是 WebView 页面，fallback 保留。


### 12.14 Android Kotlin/Compose 编译门禁

- 新增 `.github/workflows/android-kotlin-check.yml`，对目标为 main 且改动 Android/平台 Kotlin 源码的 Pull Request 执行 JDK 17 + Gradle 8.7 的 `:app:compileDebugKotlin`，覆盖 `mobile/native/android` 源码集中的 Kotlin 与 Compose 编译。
- 工作流也支持 workflow_dispatch；它不需要签名密钥或第三方登录 secrets，不构建/发布 APK，不触碰 Release 资产。
- 当前分支没有关联 Pull Request，因此该工作流尚未运行；最新提交的 workflow runs/status checks 为空，不能宣称 Kotlin 编译通过。完整 NDK/JNI/FFmpeg/APK 构建仍需单独的 Android APK 构建流程。


### 12.15 可选 Compose 宿主的协议门禁、编辑器往返与草稿持久化

- 新增 NativeConsentHostBridge；它只接收 WebView 通知，不具备同意/拒绝协议的权限。`mobile/pages/01-home.html` 仅在 NCConsent 检测到当前 LEGAL_VERSION 已同意，或用户点击同意后，才通知 Activity。首次同意后延迟 220ms 再通知，确保既有协议弹窗完成移除后才暂停 WebView。
- MainActivity 仍是唯一正式 Activity；WebView 仍先加载原首页并执行原有版本化协议门禁。Compose 原生 UI 仅在显式 Intent extra `MainActivity.EXTRA_ENABLE_NATIVE_NON_EDITOR_UI=true` 时启用，默认关闭；因此没有把未经真机验收的 Compose 页面切为默认入口。
- 启用预览时，协议门禁通过后才隐藏 WebView、显示 Compose。创建/打开工程时由 NativeNonEditorSessionCoordinator 暂停 WebView 页面任务与 timers，再复用同一个 NativeEngineBridge 准备工程；成功后 WebView 加载既有 `mobile/pages/10-editor.html`，Surface 与 JNI bridge 不重建。
- 编辑器返回首页的既有导航 URL 由 MainActivity WebViewClient 截获。Activity 先暂停 WebView，再在 IO 线程调用同一个 bridge 的 project-save 并通过 NativeProjectRepository 原子写回当前 `activeDraftFile`；保存失败则取消离开并让用户留在编辑器。成功后 Compose 首页刷新草稿列表。没有修改 editor.js、编辑器 UI 或时间轴实现。
- Compose 编辑器交接与编辑器退出保存分别增加重入门禁，避免快速双击造成两个会话事务或重复保存。
- 预览模式通过显式 Intent extra 启动，默认发布行为不变。尚未完成 Gradle/Kotlin 编译、NDK/APK 构建、自动化测试和真机验证；只有这些验证完成后才考虑开启默认原生入口。

### 12.16 编辑器文档切换期间的 WebView 旧页面隔离（2026-12-02）

- 审查发现，原交接成功路径在调用 loadUrl(10-editor.html) 之前就重新显示 WebView 并调用 onResume()/resumeTimers()。这会让刚刚暂停的首页旧文档在导航提交前重新执行延迟 JS 回调，存在旧页面对新工程句柄发起请求的竞态窗口。
- 现在成功准备工程后，Compose 页面先隐藏，WebView 保持隐藏、暂停状态并发起编辑器文档导航；只有 WebViewClient.onPageFinished() 确认主文档是既有 10-editor.html 后，才显示 WebView 并恢复页面与计时器。
- 若编辑器主文档加载失败，清除待切换标记、保持 WebView 暂停/隐藏并重新显示 Compose 首页；已经落盘的工程草稿身份保留，用户可以重试，不会让旧首页脚本在新工程句柄上运行。
- 该修复只调整 Activity 内部 WebView 导航时序，不创建第二个引擎，不改变正式入口、法律协议门禁、屏幕方向、WebView fallback 页面或编辑器/时间轴源码。
- 该提交之后需要重新运行 Android Kotlin/Compose 编译和 APK 构建；提交前分支 head 的 Kotlin 编译与 APK 构建成功，不代表本提交已验证。仍需真机验证编辑器页面加载成功/失败、快速返回、后台切换及重试。


### 12.17 编辑器主文档 HTTP 错误回退

原有 handoff 仅依赖 `WebViewClientCompat.onReceivedError` 捕获编辑器主文档加载失败；HTTP 4xx/5xx 响应由 `onReceivedHttpError` 单独回调，不能假设一定会进入网络错误回调。现在两个回调统一进入 `handleEditorDocumentLoadFailure`，并同时校验主框架、AssetLoader 主机、既有 `10-editor.html` 路径和 `pendingEditorPageLoad` 状态。失败时清除 pending 标记、暂停并隐藏 WebView、恢复 Compose 首页，保留已保存草稿供重试。子资源 HTTP 错误不会触发整个编辑器页面回退。此变更不改变正式 Activity 入口、不删除 WebView fallback，也不修改编辑器页面或时间轴代码。


### 12.18 非活跃语言选择器与 CI 失败归因（2026-12-02）

- 设置页此前展示简体中文/繁體中文/English 三种语言选择，但当前 Compose 页面文本仍为硬编码简体中文，DataStore 写入语言偏好并不会切换实际界面语言。为避免提供无效控制，本次将该选择器替换为明确状态说明：“界面语言目前仅支持简体中文；多语言界面尚未接入。”底层偏好存储暂时保留，待完整 strings/locale 资源和页面文案迁移完成后再恢复选择器。
- 通知类别开关仍明确标注为应用内通知偏好；目前没有宣称草稿、导出或会员事件已接入通知投递。系统通知权限入口继续跳转 Android 应用详情设置页。
- 对提交 bc54a718 的 CI 日志复核：Kotlin/Compose 编译、Release APK 构建与 APK smoke checks、ASAN、UBSan 均通过。C++ 全量测试唯一失败仍为 tests/test_audio_denoise.cpp:576 的语音音调保留率断言（1805/1806 用例执行）；本次非编辑器 UI 工作未触碰 DSP 或时间轴代码。
- Valgrind 分片 14 的日志同样显示该测试断言失败，但 XML 报告为 0 个 Memcheck error，definite/indirect/possible lost 均为 0；因此该分片 job failure 是测试断言失败，不是 Valgrind 检出的内存错误。分片 3、4、5 在本次复核时仍处于运行状态，未宣称 Valgrind 全部通过。
- 本节所述语言选择器修改提交后仍需重新运行 Kotlin/Compose 编译与 APK 构建；当前尚无本次新提交的 CI 结果，也未进行真机验收。


### 12.19 移除未接入任务系统的空进度页（2026-12-02）

- 审查发现 NcRoute.PROGRESS 没有任何导航入口，页面仅显示“暂无正在运行的任务”，其“取消任务”按钮也只弹出“没有活动任务”，没有连接真实任务队列或取消 API。
- 已从非编辑器原生 UI 中移除该不可达 route 和伪取消按钮，避免保留看似可操作但无实际任务语义的控件。未来接入真实导出/AI 任务观察器和取消接口后，再按真实任务状态实现进度页。
- 本次未触碰 C++ 音频 DSP、时间轴、编辑器源码、正式 Activity 入口或 WebView fallback。
- 最新 CI 的 C++ 测试失败为 AudioDenoise.MixerAppliesDenoiseToRealMedia（tests/test_audio_denoise.cpp:576）；Valgrind 对应分片 14 的 XML 显示 0 Memcheck errors、0 definite/indirect/possible leaks，失败由同一测试断言导致。该问题不在本非编辑器 UI 范围内。
- 本次代码清理提交后仍需重新运行 Android Kotlin/Compose 编译与 APK 构建，尚未真机验收。


### 12.20 暂停展示尚无引导流程的偏好开关（2026-12-02）

- 复核 NativePreferencesRepository 后确认 showGuide 仅写入 DataStore，没有任何引导流程读取或消费该值。设置页原先显示“显示新手引导”开关，会让用户误以为关闭/开启后能改变实际引导行为。
- 已从设置页移除该未生效开关；底层 DataStore key 和读取/写入方法暂时保留，以兼容已有偏好数据，待真实引导流程设计并接线后再决定恢复或迁移。
- 本次与 12.18、12.19 一样遵循“未接通的功能不伪装成可用控制”的原则。通知类别仍保留为明确说明的偏好开关；没有宣称通知投递已实现。
- 本次修改仍限于非编辑器设置页，不触碰编辑器/时间轴、DSP、JNI 公共 API、正式入口或 WebView fallback。新提交需重新通过 Kotlin/Compose 编译与 APK 构建，真机验收仍未完成。


### 12.21 未接入快捷工作流的入口行为收口（2026-12-02）

- 复核 NativeEditorSessionAdapter.prepare() 后确认，REFERENCE、MUSIC_BEAT、SMART_CUTOUT 三种快捷入口当前会直接返回“尚未接入对应编辑器工作流”，并不会执行真实剪辑功能。
- 原生首页这三个快捷入口此前仍调用编辑器宿主交接回调，导致用户点击后进入一次 WebView 暂停/恢复协调流程，最终才收到未接入提示；这既没有实际功能收益，也增加不必要的宿主切换。
- 现改为在首页点击时直接显示各自“工作流尚未接入”的明确提示，不再触发编辑器会话交接。入口保留，后续对应编辑器工作流完成后再恢复真实回调；没有删除 NativeEditorEntryMode、共享接口、JNI 或引擎能力。
- “智能成片”仍进入模板库空态；模板库不展示虚构模板或样例素材。创建空白工程、选择素材新建工程、打开草稿仍走现有真实会话适配链路。
- 本次只改非编辑器原生首页交互与映射文档，不触碰时间轴/编辑器源码、DSP、正式 Activity 入口或 WebView fallback。新提交需重新通过 Kotlin/Compose 编译、Release APK 构建和相关 CI；尚未完成真机验收。


### 12.22 原生设置页本地占用统计（2026-12-02）

- “存储与支持”此前仅说明草稿与崩溃日志位于应用私有目录，没有显示真实占用。
- 现从应用私有目录读取 `.nclip` 草稿文件、`media_assets` 已导入素材文件和 `crash.log` 的实际文件数量/字节数，并在 IO dispatcher 统计后展示。
- 统计明确排除模型、缓存和 Android 系统数据；不扫描设备其他目录、不检查剩余存储空间，也不提供清理/删除操作。
- 本次只修改非编辑器设置页与功能映射文档，不触碰编辑器/时间轴、DSP、JNI 公共 API、正式 Activity 入口或 WebView fallback。需要等待新提交的 Kotlin/Compose 编译和 APK 构建结果；尚未完成真机验收。


### 手机号登录当前边界

手机号登录路由保留，页面只说明短信验证码服务尚未接入，并提供返回登录方式入口；不显示手机号/验证码输入框，也不提供无效的“发送验证码”或“登录”按钮。短信发送、验证码校验、账号创建及服务端会话建立均未接入，不得将本地提示视为登录成功。微信 / QQ 授权同样必须经过服务端会话验证后才能建立已登录状态。


### 通知设置当前边界

草稿提醒、导出完成提醒、会员与活动通知的投递服务/调度器尚未接入，因此设置页不再展示会造成“开关已生效”误解的偏好开关，也不再将普通应用详情设置入口伪装成通知配置。旧 DataStore 偏好键与读写接口暂时保留兼容，但当前页面明确说明通知投递尚未接入。


### 常见问题文案真实性修订

常见问题中涉及预览清晰度、时间轴拖动降采样、离线模型、素材删除恢复、后台导出和素材重新链接的说明，已改为明确区分已验证能力与版本依赖行为，不再承诺未经当前实现/设备验收证明的性能策略、后台持续执行或恢复能力。隐私说明也改为区分本地工程存储与登录授权、模型获取等联网功能。FAQ 仅调整说明文案，不修改编辑器、时间轴、导出或 DSP 实现。


### 素材导入 MIME / 扩展名一致性修复

素材导入会优先依据文件提供器返回的受支持 MIME 类型验证媒体类型；素材库重扫则通过落盘文件扩展名重建 MIME 类型。此前两者可能因提供器返回的 MIME 与原文件扩展名不一致而产生分类漂移。现在在 MIME 可映射出标准扩展名时，导入文件名同步规范化为该扩展名，保证导入校验与后续素材库扫描一致。原始文件仍保存在应用私有目录，不新增媒体库权限。需要 CI 编译与真实设备文件提供器测试确认。


### 设置页隐私政策入口修正

“隐私与安全”分组中的“隐私政策”现在直接进入隐私政策正文，不再错误地先打开法律目录；“关于与法律”仍进入独立法律目录。法律正文继续由 `mobile/assets/legal/legal-text.js` 的版本化单一来源提供，未增加虚构条款。


### 法律文本与当前产品能力对齐（2026-12-02）

- 复核 mobile/assets/legal/legal-text.js 后发现，旧文案将尚未接入的会员购买/订单验真、账号设备限制、设备 UUID/Keystore 处理、模型自动分发、跨平台功能一致性、AI 显式/隐式标识落地，以及特定翻译模型和编解码依赖许可描述为既成事实。
- 已将这些内容改为按实际发布版本、真实数据处理活动和逐项许可核验为准的条件性披露；移除尚未最终选型模型的 m2m100-418M 既定使用声明，不再预先宣称全部模型均已完成商业许可审查。
- AI 标识说明改为区分法规要求、规划功能与当前实现，不再宣称当前所有导出均已写入元数据、音频起始处均有提示音或所有 AI 功能均已附加标识。
- 法律文本版本更新为 2026-12。该修改仅减少未经代码/发布包证据支持的事实性承诺，不构成律师审阅或正式法律意见；正式发布前仍须由法律顾问结合最终功能、实际数据流、SDK 与发布二进制复核。
- 原生法律页面允许加载的文档 ID 仍为 terms/privacy/copyright/aiNotice/aiModels。会员服务协议、第三方 SDK 清单和完整开源许可清单尚无经核验的正式文本，页面继续显示“暂无正式文本”，不得伪造。


### 微信 OAuth state 防护补强

微信授权发起时使用随机 UUID 作为一次性 `state`，并与进程内待处理授权回调绑定；`WXEntryActivity` 收到授权回调后，先比对回传 state 与本次请求状态，不匹配或缺失即拒绝继续换取登录信息，并在回调结束/调起失败时清理状态。该客户端校验是纵深防护，服务端仍必须独立校验 state、使用 appsecret 换取微信令牌并验证用户身份；服务端会话验证尚未接入前，客户端不会将第三方授权视为 NairoClip 已登录。


QQ 授权回调完成后同步释放静态 SDK listener 引用，避免进程级静态字段继续持有捕获 Activity 的监听对象。该清理不代表账号已登录；服务端会话验证仍未接入。


### WebView 备用登录流程与原生登录边界统一

- 复核发现，旧 WebView 登录脚本仍保留本地模拟短信验证码，并会在第三方 OAuth 回调返回 ok=true 时直接写入 localStorage 的 loggedIn=true；这与原生登录页“服务端会话验证未接入，当前仍未登录”的状态不一致。
- 已移除 WebView 手机号页的手机号/验证码输入、模拟发送、随机本地验证码和本地登录逻辑，保留页面路由与返回行为，改为明确说明短信服务尚未接入。
- WebView 的 NC_AUTH_DONE 现在要求 payload.sessionValidated === true 才允许写入本地登录状态。现有原生 OAuth 回调没有提供该可信验证标记，因此微信/QQ 即使完成第三方授权，也只显示授权状态，不会被误记为 NairoClip 已登录。服务端会话校验和安全会话存储接入前，登录态不会建立。
- 保留 WebView fallback、OAuth SDK、授权回调接口及登录页面路由；没有删除登录桥或服务端接口预留。需要在服务端接入后再补齐会话验证、令牌安全存储、过期/撤销处理和端到端测试。

- 同步收紧 WebView 首页的登录态读取：仅认可明确标记为服务端会话已验证的状态；旧版本只含本地 OAuth 资料或模拟短信结果的 loggedIn 标记会被清除，不再影响首页账户入口判断。

- 同步更新旧 WebView 首页、个人资料页和设置页的账户状态读取：只把服务端会话验证标记为真的用户视为已登录；缺少该标记的历史本地状态会被清理。当前没有任何客户端本地模拟流程能够创建已登录状态。


### 12.23 WebView 暂停取消时的恢复保证（2026-12-02）

- 会话协调器此前通过 `runCatching` 包裹挂起的 `pauseFallback()`，会把 `CancellationException` 当成普通暂停失败处理；若暂停操作在取消前已产生部分副作用，原实现可能不会调用恢复回调。
- 现将暂停异常中的协程取消重新抛出，并在暂停尝试后只要编辑器交接未成功，就在 `NonCancellable` 清理区执行 `resumeFallback()`。因此即使暂停或工程准备阶段被生命周期取消，也会尝试恢复 WebView fallback；恢复失败会记录错误日志，不会伪报恢复成功。
- 同步修正 `NativeEditorSessionAdapter` 的过时类注释：当前设计借用 MainActivity 持有且 WebView 共用的单一 `NativeEngineBridge`，仅在协调器已暂停 WebView 页面任务和计时器后修改，不创建第二个 bridge。
- 本修复仅涉及非编辑器宿主交接协调与说明文档，不修改正式 Activity 入口、WebView fallback、编辑器/时间轴页面或 DSP。需要最新 Kotlin/Compose 编译、APK 构建及生命周期取消测试验证；尚未完成真机验收。

- 同步修订 WebView fallback 的 FAQ 数据源 mobile/assets/faq.js，使其与 Compose 常见问题一致：不再声称固定代理预览策略、全离线处理、模型首次使用必定自动下载、每 30 秒快照、后台导出或已提供重新链接功能。

- 进一步核对 AndroidManifest.xml 发现 android:allowBackup=true 且未配置备份排除规则。法律文本已如实说明 Android 系统云备份/换机迁移可能按系统策略包含应用私有数据；本轮没有擅自关闭系统备份，以免改变用户换机恢复行为。正式发布前需由产品明确是否保留系统备份，并对云备份与设备迁移规则分别验证。


### 12.24 法律文档 WebView 生命周期与 AI 本地处理表述（2026-12-02）

- `NativeLegalDocumentLoader.load()` 现在返回幂等释放函数；Compose 法律文档页面通过 `DisposableEffect` 在离开组合时停止加载、替换 WebViewClient 并销毁临时 WebView。异步 JS 回调检查释放状态和重复交付标记，避免页面退出后更新已离开的 UI。
- 法律文本中的“AI 功能默认本地推理、素材不出设备”过于绝对，与模型分发、登录及其他联网功能的实际边界不一致；现改为按具体功能、部署方式和实际网络请求判断，不对所有 AI 功能作素材绝不离开设备的保证。
- 同步删除“预览流畅度可能因设备而异，但导出结果不受影响”的无依据保证，改为说明预览和导出均受设备、媒体编码、模型和实际实现影响。
- 本轮仍未完成法律文本的外部律师审阅，也未验证每个法律页面在设备上完整呈现；不得将文案修订视为法律合规认证。


### WebView fallback 设置页无效控件收口（2026-12-02）

- 复核发现旧 WebView 设置页仍展示只写入 localStorage、没有实际消费者的语言/外观/启动入口/新手引导/通知/网络上传开关；清理缓存、权限管理、账户数据导出、一键清除和检查更新按钮也只有提示，没有执行对应动作。
- 已将未接入的选择器与开关改为状态说明，移除无效操作按钮；将 FAQ、反馈和诊断日志入口连接到仓库内已有的真实页面；“AI 引擎在线”改为准确显示本地模型清单状态。
- 存储区明确显示当前工程而非全部草稿，代理视频标注尚未接入；隐私区披露 Android 系统备份/换机迁移可能包含应用私有数据。保留 WebView fallback 页面和导航，不改正式 Activity 入口。


### WebView 反馈与诊断日志披露校准（2026-12-02）

- 反馈页原先称会附带“设备型号与系统版本”，但实际反馈文本采集的是 User-Agent、屏幕尺寸、语言和时间，并未独立读取设备型号字段；现将说明改为准确列出实际附带的运行环境字段，并明确不会自动附带素材或工程内容。
- 崩溃日志页此前将原生桥缺失/读取异常与“没有崩溃记录”都显示为同一空态，可能把接口不可用误报为近期没有异常退出。现区分桥接不可用与桥接可用但日志为空两种状态。
- 本轮仅修订 WebView fallback 的信息披露和错误状态，不改正式 Activity 入口、原生 UI、编辑器/时间轴、DSP 或 JNI 接口。需要最新 CI 与 Android WebView 实际运行验证；尚未完成真机验收。

- WebView 反馈页按钮同步改为“准备反馈内容”，并明确在线反馈服务未接入；系统分享面板/复制内容仅是用户自行发送的准备步骤，不代表服务端已收到反馈。


### 原生诊断页日志状态准确性修复（2026-12-02）

- 原生 Compose 诊断页此前把“日志文件不存在/内容为空”与“读取日志发生异常”显示成同一个“没有崩溃记录”状态，可能误导用户认为已成功检查且没有异常记录。
- NativeSupportActions.readCrashLogResult() 现在明确返回读取是否可用、日志内容和错误说明；旧 readCrashLog() 字符串方法继续保留，避免破坏现有 WebView fallback 调用契约。
- 原生诊断页面分别显示“当前没有崩溃日志记录”和“诊断日志读取失败”；只有读取成功且内容为空时才显示空日志状态。
- 本轮只修改 Android 原生支持适配器、Compose 诊断页和本映射文档；不切换正式 Activity 入口、不删除 WebView fallback、不修改编辑器/时间轴、DSP 或 JNI 公共 API。需要最新 Kotlin/Compose 编译、APK 构建和设备文件读取测试验证。


### 原生诊断日志导出状态修复（2026-12-02）

- 原生诊断页导出日志此前使用布尔值，无法区分日志读取失败、日志为空、系统分享面板打开失败和分享面板成功打开。
- NativeSupportActions.shareCrashLogResult() 现在返回日志可读性、是否有内容、分享面板是否打开及错误说明；旧 shareCrashLog() 保留布尔兼容契约，供 WebView bridge 继续使用。
- Compose 诊断页分别反馈上述结果；“已打开系统分享面板”明确不等于用户已经发送日志。
- 该修复只涉及 Android 原生支持逻辑、Compose 诊断页面及本映射文档，不改正式 Activity 入口、WebView fallback、编辑器/时间轴、DSP 或 JNI 公共 API。需要由本次提交触发的 Kotlin/Compose 编译、APK 构建及设备分享面板测试验证。

### Compose 原生反馈入口文案校准（2026-12-02）
- 原生反馈页使用 Android `ACTION_SEND` 系统分享面板准备文本报告；这不是服务端反馈提交，也不能保证用户已发送。
- 按钮文案统一为“准备反馈内容”，避免将打开分享面板误称为“提交反馈”。
- 分享面板无法打开时，错误文案改为“无法打开系统分享面板，反馈未发送”，不再错误地限定为邮件应用不可用。
- 本次仅校准 Compose 原生反馈页的状态披露，不新增网络提交接口，不修改 WebView fallback、正式 Activity 入口或编辑器功能。


### 12.24 原生素材复制的协作式取消（2026-12-02）

- `NativeMediaRepository.importUris` 改为挂起函数，在处理每个 URI 前及文件复制循环的每次分块读取前检查协程取消状态，避免大文件复制期间只能等整个 `copyTo()` 完成后才观察到取消。
- 文件仍先写入隐藏 `.part` 临时文件；捕获 `CancellationException` 时删除当前临时文件并重新抛出。已经完成并原子改名的先前素材保留，不会因后续文件取消而误删。
- 此改动仅涉及非编辑器素材导入实现与功能映射文档；不修改正式 Activity 入口、WebView fallback、编辑器/时间轴或 DSP。必须等待新提交 Kotlin 编译和 APK 构建，并补充设备端大文件取消验收；本次提交本身不等于已通过这些验证。

### 本机素材 MIME 类型持久化（2026-12-02）
- 新导入素材将经校验的系统提供器 MIME 类型编码进应用私有素材文件名的元数据段，素材重新扫描时优先恢复该类型，不再仅依赖扩展名推断。
- 对没有有效 MIME 元数据段的旧格式 `UUID__文件名` 保持兼容，继续按扩展名推断；旧文件名中包含 `__` 时不会误判为元数据。
- 导入端拒绝格式异常或非 video/image/audio 的 MIME 值；对系统提供器 MIME 类型不可用的情况，仍尝试使用可识别的扩展名类型。
- 本次不改变素材文件内容、不授予额外媒体权限、不改变 C++ 引擎媒体登记接口。

### 原生工程交接失败回滚保护（2026-12-02）

- NativeEditorSessionAdapter.prepare() 在执行打开草稿或创建工程前，先通过当前唯一 NativeEngineBridge 序列化现有工程快照；若快照不可用，则在不修改引擎的情况下取消交接。
- 新工程配置、草稿载入或首次保存失败时，适配器会创建新的引擎句柄并尝试载回交接前快照，避免只恢复 WebView 页面却遗留被替换的引擎工程状态。
- 回滚成功时，协调器按原流程恢复 WebView；若回滚失败，结果显式标记 fallbackSafe=false，协调器记录严重错误并保持 WebView 暂停，避免旧页面继续操作状态不确定的引擎。
- 该保护不创建第二个并行 NativeEngineBridge，只在同一 bridge 内替换引擎句柄；不修改正式 Activity 入口、WebView fallback 页面、编辑器/时间轴 UI 或 DSP。
- 最新 Kotlin 编译、APK 和 CI 工作流仍需针对新提交完成；回滚路径还需补充自动化故障注入与真机生命周期验收，不将代码路径存在视为测试通过。

### 草稿重开时的离线素材检测（2026-12-02）

- NCLIP 序列化会持久化素材的文件系统 path；C++ `nc_project_load()` 负责恢复工程结构，但不验证每个素材路径在设备上是否仍存在。
- NativeEditorSessionAdapter 在加载前读取 NCLIP assets 列表并检查对应本地文件；缺失素材不阻止工程打开，作为 missingMaterials 返回，并由 MainActivity 显示明确警告，指出相关片段可能无法预览或导出。
- 检测只读取工程 JSON 与文件存在状态，不自动删除素材记录、不改写草稿、不静默替换路径，也不授予额外文件权限。
- 当前引擎已具备 `nc_media_relink` C ABI 与 JNI `nc_media_relink` 命令；此前只是非编辑器宿主没有把能力接到用户流程，本轮已补齐入口。
- 草稿打开后，适配器返回缺失素材的稳定 asset ID、名称和预期媒体类型。编辑器文档加载完成后，Activity 逐项提示用户通过 Android `OpenDocument` 选择文件；所选文件先复制到应用私有 `media_assets`，校验 MIME 类型后调用既有 `nc_media_relink`（`verify_digest=1`），不删除/重导入原素材记录。
- 引擎重链成功后立即保存原草稿；失败时删除本次临时导入副本，保留原素材路径和时间轴引用。摘要存在时由 C++ 层校验内容摘要；摘要不存在时，平台层至少确认文件已复制且 MIME 类型一致。用户可跳过单项稍后处理。
- 重新链接的 C++ 命令、撤销事务和摘要校验已有独立实现；本轮新增的是 Android 宿主接线。仍需验证 Kotlin/Compose 编译、APK 构建、设备文件提供器兼容性、摘要不匹配拒绝、草稿保存失败及多素材逐项处理。

### 新建草稿的无覆盖创建保护（2026-12-02）

- 新增 `NativeProjectRepository.createDraftIfAbsent()`，在进程级同步锁内检查目标 `.nclip`、`.bak`、`.new` 文件后才创建，防止并发创建同名项目时覆盖已有草稿或 AtomicFile 恢复文件。
- 新建工程保存改为调用无覆盖创建接口；遇到名称冲突按 `_2`、`_3` 顺序寻找可用名称，若目标不存在但写入仍失败则返回失败，不无限重试。
- 已有工程的常规保存仍使用 `AtomicFile` 原子替换目标草稿；新建与更新语义分开，避免将“保存现有工程”误当作“创建新工程”。
- 当前仓库没有对应的 Android Repository 自动化测试目录；此保护尚待编译、APK 工作流和设备端并发/故障测试验证。

### 草稿离线素材的原生重新链接流程（2026-12-02）

- 已核实 NCLIP `assets[]` 中的素材实体包含 `id/path/name/type`；片段通过 `asset` 字段引用素材 ID。C++ `nc_media_relink()` 更新既有素材路径并沿用 `TimelineEditor::relinkAsset()`，不会重新导入素材实体或更改片段引用。
- Android JNI `DispatchEdit` 已有 `nc_media_relink` 映射，沿用现有 C ABI，不新增/修改公共 C ABI 签名。原生宿主用系统 `OpenDocument` 选择单个文件，沿用 `NativeMediaRepository` 复制到应用私有素材目录，再由 `NativeEditorSessionAdapter` 按原 asset ID 调用重链。
- 重链请求启用摘要校验：若工程已记录 SHA-256，C++ 必须匹配，否则拒绝；若旧工程没有摘要，只能校验文件存在性，不能声称完成内容一致性验证。原始文件选择后先复制到私有目录，失败会清理未引用副本。
- 重链前读取工程快照并核对目标 asset ID；所选文件 MIME 必须与原素材类型一致。重链成功后立即原子保存原草稿；保存失败时尝试载回重链前工程快照。若回滚也失败，则保留新素材副本、保持 WebView 隐藏/暂停，并显示不可取消的退出提示；退出应用后重新启动，避免继续操作状态不确定的引擎。
- Activity 在编辑器文档加载完成后才弹出逐项重新链接提示；重链期间暂停 WebView 页面计时器。用户取消文件选择或选择“稍后处理”后，素材仍保持离线，可重新打开草稿处理。
- 原生提示按缺失素材逐项引导选择文件，支持稍后处理；不授予广泛媒体权限。当前尚待 Kotlin/NDK CI、JNI 实际运行、摘要不匹配/写盘失败故障注入及真机文件提供器验收。

### 重新链接素材导入的取消清理（2026-12-02）
- 重新链接只选择一个文件，但素材复制完成后，协程可能在导入函数返回前被取消；此前调用方可能拿不到已完成文件名，导致新副本未被工程引用却残留在私有素材目录。
- `NativeMediaRepository.importUris` 新增默认关闭的 `cleanupCompletedOnCancellation` 选项；通用多素材导入仍保留已完成项，维持既有行为。
- `NativeEditorSessionAdapter.relinkAsset` 对单文件重链接启用该选项。取消时同时删除当前临时文件和本次调用已完成的导入副本，再传播协程取消；不会删除此前已存在或其他操作导入的素材。适配器还捕获 `withContext(Dispatchers.IO)` 在返回调度阶段因父协程取消而丢弃已完成结果的情况，使用本次调用独立记录的文件名执行非取消清理。
- 素材复制写入临时文件后，执行 `flush()` 和 `FileDescriptor.sync()`，再通过 rename 发布最终路径，避免工程草稿已持久化引用素材路径、但素材内容仍停留在写缓存阶段。
- 本修复只处理重链接导入的取消清理与素材文件持久化，不改变工程 JSON、asset ID、片段引用、C ABI/JNI 或正式 Activity/WebView fallback。需要新提交 Kotlin 编译、APK 工作流及设备端取消/断电恢复测试验证。

### 会员价格展示与未接入支付边界（2026-12-02）

- 会员页保留月卡首月 9 元的规划展示；明确标记为规划方案，不暗示已上架或可购买。
- 移除尚无正式商品目录/服务端价格依据的月卡原价、年卡和永久会员固定价格及折扣比例，后两项显示“价格待配置”。
- 页面明确说明商品目录、支付和订单验证尚未接入；“开通所选方案”只显示未发起扣款的提示，不创建订单或伪造购买成功。
- 正式上线前必须以应用商店/服务端真实商品配置替换规划价格，并核验优惠资格、续费周期、税费和 AI 配额。

### 非编辑器原生页面自适应布局基线（2026-12-02）

本窗口负责的所有非编辑器 Compose 页面与组件均按正式产品自适应标准检查，不以单一手机截图尺寸作为布局约束。每轮页面开发/修改至少考虑：

- **宽度与断点**：小屏窄宽度、常规手机宽度和大屏/平板宽度；使用约束布局、FlowRow 或自适应列数，避免固定宽度导致横向溢出。
- **高度与滚动**：短屏、横屏和弹出式键盘场景；页面主体可滚动，输入焦点与主要操作不被键盘遮挡，避免固定高度容器截断内容。
- **字体缩放**：系统字体放大后标题、选项、按钮和说明允许换行并扩展高度；不得通过固定高度裁切文字。
- **安全区**：页面内容与系统状态栏、导航栏、显示挖孔/圆角区域保持安全距离；底部主要操作不能落入系统手势区域。
- **触控与可访问性**：主要交互目标原则上不小于 48dp；可点击图标和自定义控件提供明确语义角色，选中状态有可读表达。
- **组件一致性**：按钮、卡片、选项标签、折叠面板、表单、列表和弹窗均需检查长文案、窄屏、字体缩放与触控区域，不只检查页面外框。
- **状态完整性**：空态、加载态、错误态、长列表和长法律文本同样纳入滚动与布局检查。

本轮代码调整：
- 首页快捷入口在可用宽度低于 360dp 时改为单列，常规宽度保持双列；卡片改为最小高度而非固定高度，长文案/字体缩放可撑开。
- 通用页面标题获得返回按钮以外的剩余宽度，允许标题按实际可用空间换行。
- 设置折叠面板标题行最小触控高度提升到 48dp，并声明 Button 语义。
- 上述属于代码级布局改进，仍需在窄屏设备、系统大字体、横屏/短屏、键盘弹出和大屏窗口下执行实际 Compose 预览/仪器测试；未完成的设备验证不得标记为通过。

### 非编辑器页面组件自适应补强（2026-12-02）

- 首页草稿卡片设置可增长的最小触控高度，并补充按钮语义；卡片内容允许随系统字体缩放自然增高，不再依赖固定卡片高度。
- 创建项目名称输入框明确为单行输入，宽度随父容器收缩；画幅、分辨率、帧率继续使用可换行选项布局。
- 会员方案卡片改为可增长高度，标题与选择状态采用弹性布局，长标题和放大字体不会争抢固定宽度；整张卡片提供按钮语义。
- 模板空状态容器从固定高度改为最小高度并允许内容自然撑开，适配字体放大和窄窗口。
- 页面返回与设置图标触控区域提升到至少 48dp，避免高密度屏幕或触控操作下目标过小。
- 这些代码改动尚待最新 Kotlin/Compose 编译、APK 构建以及窄屏、横屏、分屏/自由窗口和系统字体放大设备验收；不能仅凭静态代码变更宣称全尺寸适配通过。

- Android Activity 的软键盘窗口策略显式设为 `adjustResize`，使创建项目名称、反馈描述等输入场景在键盘出现时优先缩小可用窗口，配合页面滚动避免输入区被键盘遮挡。此项不改变竖屏产品策略；横屏/折叠设备仍需由产品层解除方向限制后单独验收，本窗口不擅自修改全局方向。


### 自适应布局规则复核与触控边界修正（2026-12-02）

按此前确定的全软件适配方案复核：692×1536 仅为设计参考截图，不是固定画布；布局尺寸使用 dp，文字使用 sp，页面按可用窗口约束排布。验收覆盖 360dp、393dp、432dp 手机宽度，以及平板/折叠屏、横竖屏、短屏、分屏/自由窗口、系统字体缩放、显示安全区和软键盘。

本轮复核并修正：
- 首页与通用页面的宽度断点统一按实际 dp 可用宽度判断，不再把系统 fontScale 乘入 dp 断点。字体放大应由 sp 文本自然增高、FlowRow 换行和页面滚动承接，不应错误地改变设备物理布局断点。
- 素材行、快捷入口卡片、模板选项标签和会员方案卡片的 Modifier 顺序已调整，使背景卡片/标签的可见主体区域完整落在点击命中区域内，避免视觉上可点击但边缘 padding 实际无法触发的情况。
- 通用操作按钮保持整行宽度和至少 48dp 高度，文字使用内部 padding，不通过按钮外侧 padding 缩小点击区域。
- 继续保持页面主体可滚动、系统安全区与 IME inset 适配；不使用固定屏幕坐标或固定页面高度。

当前仅完成源代码级修正。必须等待对应提交的 Kotlin/Compose CI 与 APK 工作流结果，并在 360/393/432dp、平板/折叠窗口、横屏短屏、字体放大、键盘弹出等环境进行设备/仪器验收；未执行的环境不得标记为通过。

### 原生设置页权限跳转失败反馈（2026-12-03）

- “应用权限管理”和“查看应用权限”原先直接调用 Android 应用详情设置页跳转，但忽略了系统设置 Activity 不可解析或启动失败的返回值，用户点击后可能没有任何反馈。
- 两个入口现在检查 `NativeSupportActions.openAppSettings()` 的结果；只有启动失败时才显示“无法打开 Android 应用权限设置”，不把失败误报为已打开，也不改变系统权限本身。
- 本次仅修改非编辑器 Compose 设置页及功能映射文档，不切换正式 Activity 入口、不删除 WebView fallback、不修改剪辑工作台、JNI/C ABI 或引擎接口。仍需最新 Kotlin 编译、APK 构建和设备端设置跳转验证。


### 模板页素材创作入口与未接入状态校准（2026-12-03）

- 复核发现原生模板页的分类标签只更新本地选中状态，没有模板数据源；页面也没有触发传入的素材填充回调，导致已有的本机素材选择页无法从模板入口到达。
- 移除无数据源支撑的可交互分类筛选，明确说明模板服务尚未接入；新增“使用本机素材创作”入口，实际进入已有素材库页面，允许用户导入/选择本机视频、图片或音频并继续交给编辑器宿主创建工程。
- 不展示虚构模板、不伪造模板任务进度；不修改编辑器 UI、正式 Activity 入口或 WebView fallback。仍需最新 Kotlin/Compose 编译、APK 构建及设备端素材选择/工程交接验证。


### 项目名称输入与 Android APK 构建前置步骤校准（2026-12-03）

- 新建项目名称输入现在与草稿文件名生成规则一致：最多 80 个字符，仅接受中英文/Unicode 字母数字、空格、下划线和连字符，避免输入框显示的名称与最终落盘名称不一致。
- APK 工作流当前只构建 `arm64-v8a`；FFmpeg 构建脚本也只调用 arm64 ABI。移除与当前目标 ABI 无关的 NASM 安装步骤，避免 runner 的 apt 包源缺少 NASM 时，在 FFmpeg 编译前直接阻断 APK 构建。若以后恢复 x86_64，需同步恢复 ABI 构建并重新加入 NASM 前置依赖。
- 本次不改变 APK ABI 范围、媒体编解码策略、正式 Activity 入口或 WebView fallback；新工作流结果仍需验证。


### 原生首页草稿管理与安全删除（2026-12-03）

- 首页草稿列表新增管理模式，支持逐项选择、全选当前搜索结果、取消全选、退出管理和删除前二次确认。
- 全选范围严格限定为当前可见搜索结果；此前在其他搜索结果中已选择的草稿仍保留选择状态，不会因搜索条件变化而被错误覆盖。
- 删除操作通过 NativeProjectRepository 在应用私有 filesDir 内按 basename 和 canonical parent 校验，仅允许删除 .nclip 工程文件及 AtomicFile 恢复文件；拒绝路径穿越和非工程文件名。
- 删除后检查目标文件及恢复文件是否均已消失，UI 只从列表移除实际删除成功的条目，并给出结果提示。
- 素材库中的原始导入文件不会随工程删除而自动删除。多个工程可能引用同一素材，当前没有完整引用计数/孤儿回收机制，因此保留素材比冒险误删更安全。

### 原生素材库搜索、分类筛选与批量选择（2026-12-03）

- 素材填充页增加本机素材名称搜索和视频/图片/音频分类筛选，筛选依据为素材仓库持久化的 MIME 类型；搜索对大小写不敏感。
- 页面显示筛选结果数与素材总数；无匹配结果时显示明确空态，不伪造素材。
- 增加“全选当前结果/取消选中当前结果”，只改变当前筛选结果对应的文件选择状态，不清除筛选范围之外已经选中的素材。
- 搜索和分类状态使用 rememberSaveable；筛选仅影响列表显示，不会隐式清空用户已选素材。继续创作时仍只将选中的应用私有素材文件名交给现有类型化编辑器请求。
- 这些改动尚待最新 Kotlin/Compose 编译、APK 构建和设备端筛选/多选交互验证；不得将源代码修改视为真机验收完成。
