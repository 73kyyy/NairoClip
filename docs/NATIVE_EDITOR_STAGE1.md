# 第一阶段实施记录

日期：2026-12-08。阶段：G1 基础实现与分支验证已通过，未完成界面迁移或设备验收。

## 已实现

- JNI 快照增加真实 `project.id`、`project.sequence_id`、`revision`；修复片段效果与变换数组闭合位置。
- C ABI 增量提供 `nc_project_id`、`nc_main_sequence_id`，不修改现有 ABI 版本、已有签名或数据布局。
- 统一命令分发器核对目标工程，拒绝以其他工程 ID 操作相同片段 ID。
- 修复载入工程后分发器引用已释放编辑器的问题；先准备替换对象，成功后整体更换，并恢复事件总线。
- 旧 `.nclip` 不持久化 ProjectId，故每次成功载入分配新的运行期工程作用域；不是跨进程持久工程标识。
- 快照严格验证信封、整数类型/范围、重复稳定 ID、失败槽位、速度及时间溢出，不使用错误快照充当空工程。
- `SerialEditorSession` 在一个工作线程创建、读取、提交、读回和销毁专属引擎；关闭后排队操作禁止访问句柄。
- `NativeEngineBridge` 释放为终态，避免旧调用在释放后重新创建句柄。
- `EditorViewModel` 提供 StateFlow、加载/失败/刷新状态、选区、工具导航和时间轴视口状态。
- 移动、分割、删除使用已核实的 `applyCommand`，显式微秒时间基准；比对作用域、revision 和命令响应 ID。
- 提交结果不明或读回失败时阻止后续编辑，要求刷新；不自动重放可能已执行的命令。
- 返回遵循参数面板 -> 原效果列表 -> 二级工具栏 -> 一级工具栏，保留相同工程的选区与视口。
- 加入兼容 Kotlin 1.9.24 的 Compose compiler 1.5.14 配置及 ViewModel、协程、测试依赖。
- 新增无 Release 写权限的分支验证工作流；独立 JVM 测试脚本复用实际生产状态代码。

## 验证记录

- 独立 JVM：23 项测试通过，覆盖解析、命令序列化、错误返回、串行线程、释放与排队竞态、ViewModel 状态和逐层返回。
- C++：57 项契约测试通过，包括重开后通过真实引擎删除片段并撤销恢复的回归。
- 本地 C++ 验证不含 FFmpeg/ONNX，运行器提示缺少 FFmpeg 测试素材；所选契约用例不依赖媒体素材。
- 分支提交 `83d7bec57caf3db2f997dcbab548f9cf9f0cfe7e` 的 `Native Editor Validation` 工作流运行 `48056465899`：`state-and-contract` 与 `android-compile` 均通过。
- CI 实际通过 Android 模块 `:app:compileDebugKotlin`、`:app:testDebugUnitTest`、Android NDK r27d JNI 语法检查，以及独立 Kotlin 状态测试和 C++ 契约测试。
- 本轮未构建或安装完整 APK，未验证 JNI 动态链接、真实媒体播放/预览、模型推理或设备交互；编译和单测通过不代表原生剪辑页已完成。

## 本阶段边界与后续

- 正式入口仍是现有页面。新状态层尚未绑定 Compose 工作台、原生 Surface 或播放时钟；视口时间不是实际 seek 成功。
- 新会话独占新建引擎，不借用 WebView 所持句柄，也不注册全局 Surface 单例；后续迁移入口须显式处理工程载入和 Surface 所有权。
- 老桥的独立看门狗仍通过对象锁串行调用；全局 Surface/内存回调尚未迁入新会话队列，A04/A11 仍待后续接线验证。
- 当前只实现三个已支持的统一命令类型。参数实时预览、历史事务合并、事件订阅、导出、AI、进程恢复尚未完成。
- 尚未查看旧 APK 的实际效果，未删除旧 UI、有效接口、模型或资源。
- A01-A18 保留全量任务勾选门槛，局部实现与测试记录在此，不据此勾选整个迁移任务完成。

复现状态测试：`python3 android/tools/run-editor-state-tests.py --cache /tmp/nairoclip-editor-jvm`，需要 Java 17+。
