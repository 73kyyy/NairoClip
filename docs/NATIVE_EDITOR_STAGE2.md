# 第二阶段实施记录

日期：2026-12-08。状态：G2 工作台基础实现，开发验证中；未完成 G2 全部退出条件，未完成原生迁移。

## 本轮实现

- 增加只在 debug manifest 注册的 `NativeEditorActivity`，入口 `nairoclip-dev://editor`。
  正式应用入口保持现状；原生页面使用 Compose，未嵌入 WebView 或参考截图。
- 使用实际快照绘制顶部工程栏、预览、快捷操作、时间刻度、多轨 Canvas、选区、播放头和两级工具栏。
  13 类、61 项按台账登记；目前仅分割和删除工具开放执行，其余未接线功能显式禁用。
- 时间线点击选择/定位，长按拖动在结束时提交一次真实 `clip.move`；锁轨、忙碌、过期 revision 禁止移动。
  单指横移与双指缩放共用微秒坐标，保持缩放焦点；竖向拖动留给轨道列表。
- 独立 JNI 引擎所有者，不调用旧桥的 `bindInstance`、全局 Surface 或全局编辑器。
  引擎创建、快照、工程读写、编辑、历史、渲染和销毁均使用同一会话队列。
- 预览链路为 `EditorViewModel` -> `SerialEditorSession` -> `NativeEditorEngine.nativeRender` ->
  `nc_preview_render` -> 当前 Surface 的 ANativeWindow；匹配释放窗口和 RGBA 缓冲。
  不使用模拟画面替代解码失败。
- Surface 创建、尺寸变化、销毁及 Activity START/STOP 会更新目标有效期；过期目标/快照不能确认新帧。
  连续定位采用 conflated 请求；帧未确认或失败时遮住旧帧，错误独立显示。
- 工程通过系统文件选择器读写 `.nclip` JSON；读取有 16 MiB 限制，IO 离开主线程。
  写入成功后才清除未保存标记；离开/打开其他工程前提示放弃修改，取消选择器不修改工程。
- 撤销/重做经 `nc_undo`/`nc_redo`，先核验工程、序列和 revision，再读回真实快照。
- 预览展开/收起改变布局；竖屏上下布局，宽窗口预览和时间线并排。
  系统返回先关闭展开状态，再逐层消费工具导航，最后处理工程离开确认。

## 验证与证据

- 本地 JVM：35 项测试通过，新增文档写入/dirty、历史读回、预览请求合并、过期结果丢弃、
  渲染与销毁排序、坐标/缩放焦点/溢出边界和工具清单完整性测试。
- CI 编译、NDK 及 Android 运行结果：待本轮分支工作流确认。
- 新增可选 `editor-ui-qa` 模块，`-PeditorUiQa=true` 才启用；直接编译产品 Editor 源码。
  模拟器测试使用仅测试模块存在的会话替身，检查 UI -> 实际 ViewModel 的选择、分割、历史、
  未保存提醒、两级导航、预览展开、字体放大和横竖屏，保存截图和报告。
  这些测试不能证明实际 JNI 链接、媒体渲染、音频或导出可用。

## 明确未完成

- 尚未构建/安装包含本轮 JNI 的完整产品 APK，真实媒体解码和预览链路待设备验证。
- 尚无原生音视频播放时钟/音频输出接线，播放按钮禁用；请求时间不代表已实际播放。
- 导入素材、缩略图、波形、片段真实名称、轨道控制、标记、关键帧、导出和其他工具尚未接线。
  轨道眼睛/锁/扬声器当前展示真实状态，但不提供未实现的切换操作。
- 三级悬浮效果列表与独立参数面板尚未接入；导航状态机已有返回顺序测试，不能据此宣称面板已完成。
  需要后续按各功能真实参数实现，并验证覆盖时不重排及至少留一整轨。
- 尚未逐区域完成参考图 1:1 对照、多尺寸/字体/窗口全覆盖、性能和进程恢复验证。
- 尚未查看旧 APK 实际效果，未删除任何旧 UI、接口、模型、权重或资源；G5 的删除门槛保持。
- 本轮不触发 Android 发布工作流，不改 main；工作区原有 335 项资源删除及 `.trashed-*` 文件不纳入提交。

## 复现

- 状态测试：`python3 android/tools/run-editor-state-tests.py --cache /tmp/editor-jvm`，Java 17+。
- Android 编译：在 `android/` 运行 `gradle :app:compileDebugKotlin :app:testDebugUnitTest`。
- 界面测试：Android SDK/模拟器就绪后，在 `android/` 运行
  `gradle -PeditorUiQa=true :editor-ui-qa:connectedDebugAndroidTest`。
- debug 产品 APK 安装后可用 `adb shell am start -a android.intent.action.VIEW -d nairoclip-dev://editor`；
  APK 仍需正常 FFmpeg 与 core 预构建，界面测试模块不替代产品构建。
