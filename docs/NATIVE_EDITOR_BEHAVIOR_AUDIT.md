# 原生迁移旧效果与删除对照台账

日期：2026-12-07。状态：源码审计起步；旧运行基线、新原生替代和删除验证均待执行。
关联：`docs/NATIVE_EDITOR_PLAN.md` 的 A15-A18、I16-I18、H01-H08、X22-X26。

## 规则

用户要求先查看旧功能效果，再迁移并删除已替代的旧实现。源码阅读只用于发现入口和契约，
不能充当真实界面、声音、效果、模型推理或导出证据。本文件没有授权立即删除下列文件。

每项依次记录：源码已定位 -> 旧版已实测 -> 替代已实现 -> 对照已通过 -> 删除已回归。
当前各项只有源码线索，不标成“已看过效果”或“可以删除”。原图决定新版视觉，
用户后续规定决定返回顺序；旧效果用于保全能力，不要求照搬旧缺陷。

## 当前环境事实

- 分支 `codex/native-editor`，源码基线 `052c2b3d8cdab1b0d71562adf5d1f7fb0f9feef1` 加工作区。
- 设备工具报告手机操控/无障碍未启用，无屏幕实测或截图/录屏。
- 精确包名 `com.nairoclip.app` 查询返回 `package_not_found_or_hidden`；
  不能由此断言设备一定没有旧 APK，也没有可确认的安装版本。
- 未安装、未启动或改动设备上的工程。旧 APK、样本和隔离工程副本待准备。
- 全仓 Git 搜索因 GitHub DNS 失败且需补取稀疏对象而中断；
  只能确认下表的局部调用线索，不能确认任何项“全仓无消费者”。
- 本轮不删除旧 UI/桥/模型/接口，不改用户已有资源删除，不触发发布。

## 首批源码分类

所有行的旧版实测、新版对照、删除资格均为“待验证”。

| 记录 | 已定位实现与消费者 | 暂定处置 | 必测旧行为/替代证明 |
| --- | --- | --- | --- |
| BA01 | `NativeEngineBridge.kt` 的 `call`/`applyCommand` -> `nc_jni.cpp` 的 `nativeCall`/`nativeApplyCommand` -> `nc_apply_command`；`engine.js`/`nc-api.js` 为 Web 包装 | 命令能力复用，Compose 建立原生调用层；旧字符串分发按消费者和命令覆盖逐项退役，不直接整删 | 每类编辑的真实输入/结果/错误、revision、历史事务、预览及保存重开；失败无假成功；统一入口返回字符串所有权 |
| BA02 | `state()`/`nativeState`/`BuildState`；`editor.js` 消费快照；新 `EditorSnapshot.kt` 尚未接正式 UI | 原生 UI 状态适配；核心/工程模型保留，旧 UI 转换器验证后清理 | 工程/轨道/片段/资源/历史字段、空/失败/非法值、稳定 ID；同一工程新旧读取一致，旧工程往返不丢数据 |
| BA03 | `frameDataUrl`/`thumbDataUrl`/`presetFrame` -> `nativeFrame`/`nativeThumb`/`nativePresetFrame`；`engine.js`/`l3-panel.js` 使用 | data URL 是展示包装候选；真实解码、缩略图、预设渲染保留并原生接入；先查其他消费者 | 同素材同时间真实像素/预设效果、失败态、尺寸和帧时延；预设缩略图不得污染工程/历史 |
| BA04 | `MainActivity.kt` 注册 `NCPreview`；`PreviewBridge.kt` 含 `setPreviewRect`、`isSurfaceEnabled`、`setSurfaceVisible`，以及崩溃日志方法；底层 `PreviewSurfaceView`/Surface JNI | Compose 布局替代 DOM 坐标；按方法拆分退役，不能整删含共享日志的桥或原生 Surface 能力 | 比例/旋转/尺寸变化/面板覆盖、前后台/退出/重建、黑帧/残帧、释放；非剪辑日志页仍可用 |
| BA05 | `setPanelDepth`、Activity 的 `NCL3BACK`/`NCBARBACK`；新 `EditorNavigation.kt` 与测试源码 | 原生返回状态接管后删旧编辑专用回调，先查绑定 | 逐面板记录旧路径；新版按参数 -> 原效果列表 -> 二级 -> 一级，列表位置/参数/选区/播放头不丢 |
| BA06 | `models()` -> `nativeModels` -> `nc_model_catalog/info/status/access_allowed`；`l3-panel.js` 读取目录 | 模型目录能力保留，原生状态层替代旧显示包装 | 模型名称/版本/大小/权限/安装状态和空/失败；目录成功不代表模型可推理；核验 C ABI 数组所有权 |
| BA07 | `installModel(modelId,filePath)` -> `nativeInstallModel` -> `nc_model_install`；Kotlin 读文件并计算 SHA-256 | 复用校验/安装能力，原生管理流程承接；旧专用包装/重复路径仅验证后清理，不自动移除权重 | 文件缺失/空/损坏/权限/空间不足、校验、状态更新、取消/重试/释放；实际推理与重启后可用；核验返回信封和内存峰值 |
| BA08 | `home.js` 调用 `NCEngine.listProjects`；`engine.js`/`nc-api.js` 平台包装；另有 iOS 绑定 | 共享接口与非剪辑调用保留或拆分；其他平台消费者必须查全 | 首页草稿列表/新建/重开/模板回跳/取消不回旧 Editor；跨平台构建和契约不受错误删除影响 |

上述方法所在的正式 Android 引擎桥路径为 `mobile/native/android/NativeEngineBridge.kt`，
JNI 为 `mobile/native/android/nc_jni.cpp`。`PreviewBridge.kt` 的实际路径是
`android/app/src/main/java/com/nairoclip/app/PreviewBridge.kt`，不能用不存在的同名路径审计。

## 单项记录模板

将每项 F/P/C/D/Q/S/R/I 关联到具体记录；需要多份效果/边界证据时扩展子项，
不靠首批八行代替全部功能。

| 字段 | 必填内容 |
| --- | --- |
| 标识与范围 | 记录 ID、计划任务 ID、入口、作用对象、原文件/符号、共享消费者 |
| 旧运行条件 | 提交/APK 版本与哈希、设备/密度/字体/窗口、模型/种子、媒体哈希、隔离工程副本 |
| 旧操作步骤 | 进入路径、起始时间/选区、参数默认/范围/单位/步进、动作/手势、取消和返回 |
| 旧实际结果 | 界面截图/录屏、预览/声音/模型输出、状态读回、历史、保存重开、导出及错误表现 |
| 契约链 | Kotlin -> JNI -> C ABI -> C++ 的完整签名、输入/输出、单位、错误、线程和所有权 |
| 原生替代 | 新文件/符号、原生状态/命令/预览接线、资源生命周期、UI/领域/AI 模型分类 |
| 新旧对照 | 同样步骤的期望/实际/证据；有意差异的用户依据；既有缺陷及修复回归 |
| 删除决定 | 复用/适配/替代后删除/保留待核验、逐文件/方法/符号理由、全仓/跨平台消费者证明 |
| 兼容与回归 | ABI/序列化/旧工程/用户模型、单元/集成/设备/导出用例、运行命令和真实结果 |
| 执行状态 | 旧实测/实现/对照/删除分别标记；删除提交、删后验证、证据位置和回滚边界 |

## 下一步

1. 准备可确认版本的旧 APK、授权的设备访问、真实媒体和隔离工程副本，先完成 H01 基线。
2. 逐工具/面板、动态流程、模型、底层接口补记录并实测，源代码线索不替代运行。
3. 按原生实现进度用相同样本对照；验证通过的项进入 X 清理，无法验证的项继续保留。
4. 删除后重跑相同测试并检查正式 APK/引用/共享消费者；所有状态与证据同步回开发计划。
