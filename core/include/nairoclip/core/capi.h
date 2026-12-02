#pragma once
// =============================================================================
// NairoClip C ABI —— 平台绑定层（JNI / Swift / Qt 均经此外接）
// =============================================================================
// 设计原则：
//  1. 纯 C 接口（extern "C"），无 C++ 类型穿越边界，ABI 稳定；
//  2. 不透明句柄（nc_editor* 等），调用方不能触碰内部结构；
//  3. 所有字符串参数 UTF-8；返回的错误码为 int32（0 = 成功）；
//  4. 线程约束：单个 nc_editor 句柄不允许多线程并发调用，
//     由平台层保证串行化（UI 线程或专用工作线程）；
//  5. 内存约束：nc_* 返回的字符串由库分配，调用方必须用 nc_free_string
//     释放；传入指针在调用返回后即可失效（库内部不长期持有）。
//
// ---------------------------------------------------------------------------
// 内存所有权约定（B0-4）
// ---------------------------------------------------------------------------
// 这是跨语言绑定（JNI / Swift / Qt）最容易出错的地方，因此统一约定如下。
//
// **出参（`char**` / `uint8_t**`）**
//   - 标注「需 nc_free_string」→ 库分配，调用方负责用 `nc_free_string` 释放；
//   - 标注「需 nc_free_buffer」→ 库分配，调用方负责用 `nc_free_buffer` 释放
//     （配合 `*_size` 出参使用，见 `nc_export_*`）；
//   - 标注「库持有（勿释放）」→ 指针指向库内部存储，调用方**不得**释放，
//     且在下一次修改同一对象的调用后可能失效；
//   - 标注「可 NULL」→ 允许传 `nullptr` 表示不需要该信息；此时库不分配。
//
// **入参（`const char*` / `const uint8_t*`）**
//   - 库**不接管**所有权，不长期持有；调用返回后调用方可立即释放。
//
// **字符串数组（`char**` + `count`）**
//   - 用 `nc_free_string_array(items, count)` 一次性释放；不要再逐个
//     `nc_free_string`（重复释放 = double-free）。
//
// **失败时**
//   - 若函数返回错误码，所有出参要么未被写入（保持调用方原值），
//     要么已被置为 `NULL`；两种情况下调用方都**不需要**释放。
//
// 例外与遗漏请以各函数自身的 `///` 注释为准。
//
// 版本策略：
//  - NC_ABI_VERSION 随不兼容变更递增；
//  - nc_abi_version() 供平台层启动时校验。

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NC_ABI_VERSION 1

/// 运行库 ABI 版本。
int32_t nc_abi_version(void);

/// 错误码（与 core::ErrorCode 对齐）。
enum NcErrorCode {
    NC_OK = 0,
    NC_ERROR_INVALID_ARGUMENT = 1,
    NC_ERROR_NOT_FOUND = 2,
    NC_ERROR_OVERLAP = 3,
    NC_ERROR_OUT_OF_RANGE = 4,
    NC_ERROR_LOCKED = 5,
    NC_ERROR_UNSUPPORTED = 6,
    NC_ERROR_INTERNAL = 7,
    NC_ERROR_CANCELLED = 8,
    /// expectedRevision 与当前工程 revision 不一致（乐观并发冲突）。
    /// 调用方应刷新快照后重试，而不是盲目覆盖。
    NC_ERROR_REVISION_CONFLICT = 9,
};

/// 不透明编辑器句柄。
typedef struct NcEditor NcEditor;
/// 独立于 NcEditor 生命周期的不可变播放快照句柄。
typedef struct NcPlaybackSnapshot NcPlaybackSnapshot;

// ---- 生命周期 ----

/// 创建编辑器（内含空工程）。
NcEditor* nc_editor_create(void);
/// 销毁编辑器；传入 NULL 安全。
void nc_editor_destroy(NcEditor* editor);

// ---- 契约层统一入口（P1）----

/// 执行一条命令。request_json 为 CommandRequest 的 JSON（07 §4 八字段）。
/// 返回 CommandResult 的 JSON（**需 nc_free_string**）。
/// 解析/校验失败同样返回 JSON（status=rejected + error.code），
/// 只有内存分配失败才返回 NULL —— 调用方永远能拿到结构化原因。
/// 线程：与其它 nc_* 一致，单个句柄不得跨线程并发调用。
char* nc_apply_command(NcEditor* editor, const char* request_json);

/// 当前工程 revision（命令的 expectedRevision 应取此值）。
/// revision 单调递增，任何改变工程内容的操作都会让它变化。
uint64_t nc_contract_revision(const NcEditor* editor);

// ---- 工程序列化 ----

/// 保存工程为 .nclip 文本；返回字符串需 nc_free_string 释放。
char* nc_project_save(const NcEditor* editor);

/// 在调用方串行化编辑器访问时创建不可变播放快照。
/// 快照拥有 Project 深拷贝与从该副本编译的 ExportPlan，不持有 NcEditor 指针；
/// 可在销毁原编辑器后继续读取。调用方必须保证创建期间不并发修改 editor。
/// 返回句柄需 nc_playback_snapshot_destroy 释放；失败返回 NULL。
NcPlaybackSnapshot* nc_playback_snapshot_create(const NcEditor* editor);
/// 销毁播放快照；传入 NULL 安全。
void nc_playback_snapshot_destroy(NcPlaybackSnapshot* snapshot);
/// 快照创建时的编辑 revision；无效句柄返回 0。
uint64_t nc_playback_snapshot_revision(const NcPlaybackSnapshot* snapshot);
/// 快照时长（微秒）；无效句柄返回 0。
int64_t nc_playback_snapshot_duration_us(const NcPlaybackSnapshot* snapshot);
/// 快照画布尺寸；无效句柄或输出指针为空返回 NC_ERROR_INVALID_ARGUMENT。
int32_t nc_playback_snapshot_canvas(const NcPlaybackSnapshot* snapshot,
                                    int32_t* out_width, int32_t* out_height);
/// 快照轨道数；无效句柄返回 0。
int32_t nc_playback_snapshot_track_count(const NcPlaybackSnapshot* snapshot);
/// 指定轨道的片段数；无效句柄或索引越界返回 -1。
int32_t nc_playback_snapshot_clip_count(const NcPlaybackSnapshot* snapshot, int32_t track_index);
/// 从 .nclip 文本载入工程。失败返回错误码，detail 出参（可 NULL）接收错误信息。
/// - detail：出参（可 NULL）失败原因（**需 nc_free_string**）。
int32_t nc_project_load(NcEditor* editor, const char* nclip_text, char** detail);

// ---- 查询 ----

/// 工程当前时长（微秒）。
int64_t nc_project_duration_us(const NcEditor* editor);
/// 轨道数量（主序列）。
int32_t nc_track_count(const NcEditor* editor);
/// 主序列主轨道上的片段数量。
int32_t nc_clip_count(const NcEditor* editor, int32_t track_index);

// ---- 工程信息（文档 Part 5「草稿数据结构」）----

/// 读取工程名称（需 nc_free_string；NULL = 失败）。
char* nc_project_name(const NcEditor* editor);
/// 设置工程名称（草稿重命名；返回错误码）。
int32_t nc_set_project_name(NcEditor* editor, const char* name);

/// 重命名工程（带乐观并发校验）。expected_revision 非 0 时与当前 revision
/// 不一致即返回 NC_ERROR_REVISION_CONFLICT，**不执行任何修改**。
/// 0 = 不校验（等价于旧接口 nc_set_project_name）。
int32_t nc_set_project_name_ex(NcEditor* editor, const char* name, uint64_t expected_revision);

/// 工程画布尺寸（像素；主序列）。
int32_t nc_project_canvas(const NcEditor* editor, int32_t* out_width, int32_t* out_height);
/// 设置工程画布尺寸（文档 Part 3-C「比例」；宽高必须为正且 <= 16384）。
int32_t nc_set_project_canvas(NcEditor* editor, int32_t width, int32_t height);
/// 读取工程帧率（分子/分母；如 30/1）。
int32_t nc_project_frame_rate(const NcEditor* editor, int64_t* out_num, int64_t* out_den);
/// 设置工程帧率（分子/分母均须为正且 <= 1000）。
int32_t nc_set_project_frame_rate(NcEditor* editor, int64_t num, int64_t den);

// ---- 历史（撤销/重做；文档 Part 5(续) 第32节）----

/// 是否可撤销 / 可重做（1/0）。
int32_t nc_can_undo(const NcEditor* editor);
int32_t nc_can_redo(const NcEditor* editor);
/// 可撤销步数 / 可重做步数。
int32_t nc_undo_count(const NcEditor* editor);
int32_t nc_redo_count(const NcEditor* editor);
/// 读取第 index 条历史记录名称（按时间顺序；需 nc_free_string；越界 = NULL）。
/// 供 UI 历史面板展示（如「分割片段」「删除片段」）。
char* nc_undo_history_name(const NcEditor* editor, int32_t index);
/// 清空撤销历史（退出剪辑页重新进入时调用；文档第 32 节「栈清空时机」）。
int32_t nc_clear_undo_history(NcEditor* editor);
/// 设置撤销栈最大深度（文档第 32 节要求 20 步；0 = 不限制；默认 0 不限制）。
/// 说明：超出深度时最早记录被移除（不再可撤销）。
int32_t nc_set_undo_depth_limit(NcEditor* editor, int32_t max_steps);

// ---- 素材管理（文档 Part 5「轨道数据」/ Part 6 素材丢失）----

/// 素材数量。
int32_t nc_asset_count(const NcEditor* editor);
/// 读取第 index 个素材：ID / 名称 / 路径 / 类型 / 时长。
/// - out_name/out_path 需 nc_free_string（可 NULL）；
/// - out_type：0=video 1=audio 2=image 3=unknown；
/// 返回 NC_OK 或错误码。
int32_t nc_asset_get(const NcEditor* editor, int32_t index, uint64_t* out_asset_id,
                     char** out_name, char** out_path, int32_t* out_type,
                     int64_t* out_duration_us);
/// 删除素材（若被片段引用则失败，错误码 NC_ERROR_LOCKED）。
int32_t nc_remove_asset(NcEditor* editor, uint64_t asset_id);
/// 查询素材是否被任意片段引用（1 = 已引用；0 = 未引用；-1 = 参数错误）。
int32_t nc_asset_is_referenced(const NcEditor* editor, uint64_t asset_id);
/// 调整素材在素材区中的顺序（B2-9）。
/// - `to_index` 是**移动后**的目标位置（与 UI「拖到第 N 格」一致）；
/// - 原地移动（from == to）为 no-op，不产生撤销记录；
/// - 越界 / 负索引 / 空素材池一律拒绝并给出中文原因，
///   不静默截断（静默截断会让落点提示与实际结果不一致）；
/// - 可撤销：revert 按素材 id 找回当前位置，不做索引逆运算
///   （中间可能夹了别的重排命令，索引会错位）。
/// 返回 NC_OK 或错误码。
int32_t nc_asset_reorder(NcEditor* editor, int32_t from_index, int32_t to_index);

// ---- 编辑操作（最小集；逐步扩展） ----

/// 添加素材，返回素材 ID（0 = 失败）。
/// type: 0=video 1=audio 2=image。
uint64_t nc_import_asset(NcEditor* editor, const char* name, const char* path, int32_t type,
                         int64_t duration_us);

/// 从已有视频素材中提取音频轨，写成独立音频文件（**流复制，不重编码**）。
///
/// 为什么用流复制：提取音频的目的只是「把视频里的声音拿出来当 BGM/配音用」，
/// 重编码既慢又有损。直接 remux 保留原始音质，几秒素材毫秒级完成。
///
/// - out_path：输出文件路径，容器由**扩展名**决定（.m4a / .mp4 / .aac 配 AAC 源，
///   .mp3 配 MP3 源）。容器装不下源编码时返回 NC_ERROR_UNSUPPORTED，不会产出坏文件。
/// - 素材没有音频轨 → NC_ERROR_NOT_FOUND。
int32_t nc_extract_audio(NcEditor* editor, uint64_t asset_id, const char* out_path,
                         char** out_error);

// ---- AI 剪辑（参考视频驱动）----
//
// **能力边界要说清楚**：这一层只做「结构级复刻 + 参数反推」。
// 它测得出镜头时长、转场物理类型、画面抖动的振幅与频率、色调统计；
// 测不出「对方用了哪个特效、参数是多少」—— 没有那种逆推模型，
// 也不该对外这么宣称。

/// 分析参考视频，返回画像 JSON（需 nc_free_string）。
/// 字段见 RefStyleProfile::toJson：shots / transitions / shake_* / avg_*。
int32_t nc_ref_analyze(NcEditor* editor, uint64_t asset_id, char** out_json, char** out_error);

/// 把方案落到空轨道（**整段一个撤销事务**）。
///
/// 参数全部显式传入而不是塞 JSON：前端已经拿到分析结果、也允许用户逐槽位改，
/// 再让 C++ 解析一遍 JSON 只会多一层出错点。前端算方案、C++ 只负责落盘。
///
/// - asset_ids/start_seconds/durations：每个槽位用哪个素材、素材内起点、时长
/// - transition_kinds：长度为 shot_count-1 的接缝类型（可为 NULL），取值同
///   RefTransitionKind（1 硬切 / 2 溶解 / 3 滑动 / 4 甩镜 / 5 缩放 /
///   6 旋转 / 7 闪光 / 8 故障 / 9 擦除）
/// - contrast/saturation：调色（1.0 = 不变，不产生多余特效）
/// - shake_amplitude/shake_frequency：抖动（来自分析结果；<=0 表示不加）
/// 返回插入的片段数（>=0）；失败返回 **-1**（原因见 out_error）。
/// 不要用 failNc 的错误码当返回值 —— 那是正值，调用方按 n<0 判断会误判成功。
/// - effect_kinds：长度 shot_count 的「AI 特效」数组（可为 NULL）。取值：
///   0 无 / 1 缩放冲击 / 2 RGB 分离 / 3 暗角 / 4 锐化 / 5 闪光。
///   **由 AI 自主决定**，不来自参考视频分析 —— 参考片只给结构与节奏。
/// - effect_amount：特效强度系数（0..1）。
/// - lut_preset：内置 LUT 预设下标（0..19，-1 = 不用）。来自 `nc_lut_preset_count/name`，
///   由 AI 按参考片的色调统计挑一个最接近的（B4-3 色调自动匹配）。
/// - lut_strength：LUT 强度（0..1）。
/// - start_seconds[i] 现在真正作为**源素材入点**使用：AI 把长镜头切成多段时，
///   每段取素材的不同位置，不会出现重复画面。
///
/// - speed_amount：丝滑变速强度（0 = 不变速；建议 0.05..0.3）。
///   曲线是**均值为 1 的对称正弦**（0→+a→0→-a→0），并按 ∫(1/speed)ds 归一化，
///   所以**时间轴总时长不变** —— 这一点很关键：变速一旦改变时长，
///   就会和刚吸附好的节拍切点错位。
int32_t nc_ref_apply(NcEditor* editor, int32_t track_index, const uint64_t* asset_ids,
                     const double* start_seconds, const double* durations, int32_t shot_count,
                     const int32_t* transition_kinds, double contrast, double saturation,
                     double shake_amplitude, double shake_frequency, double speed_amount,
                     const int32_t* effect_kinds, double effect_amount, int32_t lut_preset,
                     double lut_strength, char** out_error);

/// 添加轨道，返回轨道 ID（0 = 失败）。
uint64_t nc_add_track(NcEditor* editor, const char* name, int32_t track_type);

/// 在轨道上插入片段。
/// track_index 为轨道下标，返回片段 ID（0 = 失败）。
uint64_t nc_insert_clip(NcEditor* editor, int32_t track_index, uint64_t asset_id,
                        int64_t start_us, int64_t duration_us);

/// 撤销 / 重做。
int32_t nc_undo(NcEditor* editor);
int32_t nc_redo(NcEditor* editor);

// ---- 轨道管理（文档 Part 2-B 第8节「轨道控制列」+ 第28节「新增轨道」）----

/// 读取轨道信息：ID / 名称 / 类型 / 标志位 / 轨道增益。
/// - out_type：0=video 1=audio 2=subtitle 3=effect；
/// - out_locked/out_muted/out_hidden/out_solo：1/0；
/// - out_name 需 nc_free_string（可 NULL）。
int32_t nc_track_get(const NcEditor* editor, int32_t track_index, uint64_t* out_track_id,
                     char** out_name, int32_t* out_type, int32_t* out_locked,
                     int32_t* out_muted, int32_t* out_hidden, int32_t* out_solo,
                     double* out_gain_db);

/// 读取轨道显示高度与折叠状态（B2-10）。
/// - out_height_px：当前高度像素（默认 48，范围 24~200）；
/// - out_collapsed：1 = 已折叠（仅显示标题栏）；任一输出可为 NULL。
int32_t nc_track_get_view(const NcEditor* editor, int32_t track_index, int32_t* out_height_px,
                          int32_t* out_collapsed);

/// 设置轨道显示高度与折叠状态（B2-10；可撤销）。
/// 折叠态下轨道仍需可被长按搬动，视觉高度由 UI 决定，此处只存状态。
int32_t nc_set_track_view(NcEditor* editor, int32_t track_index, int32_t height_px,
                          int32_t collapsed);

/// 删除轨道（含其中片段；可撤销）。
int32_t nc_remove_track(NcEditor* editor, int32_t track_index);
/// 重命名轨道。
int32_t nc_rename_track(NcEditor* editor, int32_t track_index, const char* new_name);
/// 移动轨道到新位置（可撤销）。
///
/// 整条轨道连同其中全部内容一起移动：片段、片段上的效果/关键帧/速度曲线、
/// 转场、调整图层特效栈、静音/隐藏/锁定/独奏标志与轨道增益。
/// 这些字段都存放在 Track 结构体内部，换序列中的位置即整体搬移。
///
/// new_index 语义为「移动后」的位置（0 在最上方）。
/// 锁定轨道拒绝；越界拒绝并返回 NC_ERROR_OUT_OF_RANGE。
int32_t nc_move_track(NcEditor* editor, int32_t track_index, int32_t new_index);
// ---- 轨道组（B2-7）----
//
// 产品场景：主画面 = 视频轨 + 其分离出的音频轨 + 字幕轨，用户希望
// 「一起隐藏 / 一起静音 / 一起挪」，而不必逐条点。
//
// 约束由 core 保证：一条轨道只能属于一个组；成员必须存在且不能已在别的组里。
// 组操作都走撤销栈，一次撤销还原全部成员。

/// 创建轨道组。track_indices 传轨道下标（0 起，即 nc_track_get 的 track_index）。
/// - name 可为 NULL（内核给默认名「组 N」）；
/// - out_group_id：出参（可空）新组 ID，供后续组操作使用。
/// 成员不存在 / 已在其它组 / 列表为空 → NC_ERROR_INVALID_ARGUMENT。
int32_t nc_create_track_group(NcEditor* editor, const int32_t* track_indices,
                              int32_t count, const char* name,
                              uint64_t* out_group_id);

/// 解散轨道组（成员轨道本身保留）。groupId 不存在 → NC_ERROR_NOT_FOUND。
int32_t nc_remove_track_group(NcEditor* editor, uint64_t group_id);

/// 组内联动静音 / 隐藏 / 锁定（1/0）。一次操作作用于全部成员，可整体撤销。
int32_t nc_set_group_muted(NcEditor* editor, uint64_t group_id, int32_t muted);
int32_t nc_set_group_hidden(NcEditor* editor, uint64_t group_id, int32_t hidden);
int32_t nc_set_group_locked(NcEditor* editor, uint64_t group_id, int32_t locked);

/// 组数量 / 按序号读取组信息。
/// - out_track_count：成员工数；
/// - out_name：出参（不可空）组名，需 nc_free_string。
int32_t nc_group_count(const NcEditor* editor);
int32_t nc_group_get(const NcEditor* editor, int32_t index, uint64_t* out_group_id,
                     char** out_name, int32_t* out_track_count);

/// 查询某条轨道所属的组 ID（不在任何组则返回 0）。
uint64_t nc_track_group_of(const NcEditor* editor, int32_t track_index);

/// 设置轨道锁定 / 静音 / 隐藏（1/0）。
int32_t nc_set_track_locked(NcEditor* editor, int32_t track_index, int32_t locked);
int32_t nc_set_track_muted(NcEditor* editor, int32_t track_index, int32_t muted);
int32_t nc_set_track_hidden(NcEditor* editor, int32_t track_index, int32_t hidden);

// ---- 片段编辑（文档 Part 3-A 第12节「剪辑」基础操作）----

/// 删除片段（可撤销；文档「剪辑 → 删除」）。
int32_t nc_remove_clip(NcEditor* editor, int32_t track_index, uint64_t clip_id);
/// 分割片段（以 at_us 为界切割为前后两段；文档「剪辑 → 分割」）。
int32_t nc_split_clip(NcEditor* editor, int32_t track_index, uint64_t clip_id, int64_t at_us);
/// 移动片段到新起点（同轨道；文档「剪辑」拖动）。
int32_t nc_move_clip(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                     int64_t new_start_us);
/// 跨轨移动片段（文档「剪辑」跨轨拖动）。
int32_t nc_move_clip_to_track(NcEditor* editor, int32_t from_track, int32_t to_track,
                              uint64_t clip_id, int64_t new_start_us);
/// 裁剪片段起点 / 终点（文档「剪辑」拖动片段边缘）。
int32_t nc_trim_clip_start(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                           int64_t new_start_us);
int32_t nc_trim_clip_end(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                         int64_t new_end_us);
/// 设置片段速度（分子/分母；文档「剪辑 → 变速 → 常规」0.1x~100x）。
int32_t nc_set_clip_speed(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                          int64_t speed_num, int64_t speed_den);
/// 波纹删除（删除片段并把后续片段前移；文档「剪辑」）。
int32_t nc_ripple_delete(NcEditor* editor, int32_t track_index, const uint64_t* clip_ids,
                         int32_t clip_count);

/// 复制片段（在原片段紧随其后插入副本；返回新片段 ID，0 = 失败）。
/// 文档「剪辑 → 复制」。
uint64_t nc_duplicate_clip(NcEditor* editor, int32_t track_index, uint64_t clip_id);
/// 在播放头位置插入定格帧片段（默认时长 default_duration_us；文档「剪辑 → 定格」）。
/// 说明：从源素材 at_us 处取一帧作为静止画面（duration 由调用方指定，默认 2s）。
uint64_t nc_freeze_frame(NcEditor* editor, int32_t track_index, uint64_t clip_id, int64_t at_us,
                         int64_t duration_us);
/// 倒放片段（画面顺序反转；文档「剪辑 → 倒放」）。
/// 说明：等价于 speed = -1 语义的时长等价实现（保持时间轴时长不变）。
int32_t nc_reverse_clip(NcEditor* editor, int32_t track_index, uint64_t clip_id);

/// 读取片段是否处于倒放（1/0；-1 = 参数错误）。
/// 倒放是工程数据，随 .nclip 持久化；UI 需要它来回显开关状态。
int32_t nc_clip_is_reversed(const NcEditor* editor, int32_t track_index, uint64_t clip_id);

/// 读取片段是否为定格静帧（1/0；-1 = 参数错误）。
int32_t nc_clip_is_frozen(const NcEditor* editor, int32_t track_index, uint64_t clip_id);

/// 读取片段完整信息（时间/素材/速度/启用状态）。
/// - out_speed_num/out_speed_den：播放速度（如 2/1）；
/// 返回 NC_OK 或错误码。
int32_t nc_clip_info(const NcEditor* editor, int32_t track_index, uint32_t clip_index,
                     uint64_t* out_clip_id, int64_t* out_start_us, int64_t* out_duration_us,
                     uint64_t* out_asset_id, int64_t* out_speed_num, int64_t* out_speed_den,
                     int32_t* out_enabled);
/// 读取片段源素材映射元数据。所有输出参数均可为 NULL。
/// source_out_us：无定格/速度曲线时为 sourceIn + duration * base speed；
/// 定格或速度曲线片段返回 source_in_us 作为“区间未知”哨兵，须检查对应标志位。
/// reversed/frozen/has_speed_curve 用于宿主判断是否支持直接线性时间映射。
int32_t nc_clip_source_info(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            int64_t* out_source_in_us, int64_t* out_source_out_us,
                            int32_t* out_reversed, int32_t* out_frozen,
                            int32_t* out_has_speed_curve);
/// 设置片段启用/禁用（1/0；文档「剪辑」片段开关）。
int32_t nc_set_clip_enabled(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            int32_t enabled);
/// 读取片段透明度（0~1；由动画通道 Opacity 的常量值决定；无关键帧 = 静态值）。
int32_t nc_get_clip_opacity(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            double* out_opacity);
/// 设置片段透明度（0~1；文档「剪辑 → 不透明度」）。
int32_t nc_set_clip_opacity(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            double opacity);

// ---- 滤镜（文档 Part 4-B 第 7 节「滤镜」；14 种风格）----

/// 设置片段滤镜（style 见 FilterStyle：0=none 1=movie 2=retro 3=fresh 4=black_white
/// 5=cyber 6=japanese 7=film 8=warm_sun 9=cool_tone 10=hong_kong 11=high_gray
/// 12=cream 13=negative；intensity 0..100）。
/// 返回 NC_OK 或错误码（非法 style/强度）。
int32_t nc_set_clip_filter(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                           int32_t style, double intensity);
/// 读取片段滤镜（out_style/out_intensity 可空）。
/// 返回：1 = 已启用，0 = 未启用，-1 = 参数错误。
int32_t nc_get_clip_filter(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                           int32_t* out_style, double* out_intensity);
/// 滤镜展示名（style 0..13；返回静态字符串，无需释放；非法返回 "无"）。
const char* nc_filter_display_name(int32_t style);

// ---- 字幕 ----

/// 添加/更新单条字幕。返回 >0 成功（返回 SubtitleId），0 失败。
/// start_us/duration_us 为微秒。
uint64_t nc_upsert_subtitle(NcEditor* editor, int64_t start_us, int64_t duration_us,
                            const char* text);
typedef struct NcSubtitleCueInput {
    int64_t start_us;
    int64_t duration_us;
    const char* text;  // UTF-8, borrowed for call duration only
} NcSubtitleCueInput;

/// 批量添加自动字幕：全部成功或全部回滚，整体只产生一条撤销记录。
/// count 范围 1..10000；out_subtitle_ids 至少 count 个 uint64_t。
/// 任一字幕参数非法或核心命令失败时不保留部分结果。
int32_t nc_upsert_subtitles_batch(NcEditor* editor, const NcSubtitleCueInput* cues,
                                  int32_t count, uint64_t* out_subtitle_ids);


/// 删除字幕，返回错误码。
int32_t nc_remove_subtitle(NcEditor* editor, uint64_t subtitle_id);

/// 字幕数量。
int32_t nc_subtitle_count(const NcEditor* editor);

/// 读取第 index 条字幕的时间范围（微秒）与文本。
/// out_text 需 nc_free_string。下标越界返回错误码。
int32_t nc_subtitle_get(const NcEditor* editor, int32_t index, int64_t* start_us,
                        int64_t* duration_us, char** out_text);

/// 读取第 index 条字幕的稳定 ID；越界或参数错误返回错误码。
int32_t nc_subtitle_get_id(const NcEditor* editor, int32_t index, uint64_t* out_subtitle_id);

// ---- 转场 ----

/// 在轨道上添加转场（type 枚举值同 core::TransitionType）。
/// from/to 为片段 ID。返回 >0（TransitionId）或 0。
uint64_t nc_add_transition(NcEditor* editor, int32_t track_index, int32_t transition_type,
                           int64_t duration_us, uint64_t from_clip_id, uint64_t to_clip_id);

/// 删除转场。
int32_t nc_remove_transition(NcEditor* editor, int32_t track_index, uint64_t transition_id);

/// 轨道上的转场数量。
int32_t nc_transition_count(const NcEditor* editor, int32_t track_index);

/// 读取第 index 个转场描述：类型/时长/两端片段。
/// out_name 需 nc_free_string（可为 NULL）。
int32_t nc_transition_get(const NcEditor* editor, int32_t track_index, int32_t index,
                          int32_t* out_type, int64_t* out_duration_us, uint64_t* out_from_clip,
                          uint64_t* out_to_clip, char** out_name);

// ---- 转场库（文档 Part 4-B 第 6 节「转场」9 分类）----

/// 读取第 index 个转场的 ID（删除/加关键帧需要）。
///
/// 为什么单独一个函数而不是扩 `nc_transition_get` 的形参：
/// 后者已有多处调用方，加参数会破坏 ABI 兼容。ID 又是「按序号查」的
/// 场景才需要，独立函数更贴合用途。
int32_t nc_transition_get_id(const NcEditor* editor, int32_t track_index, int32_t index,
                             uint64_t* out_id);

/// 转场类型总数（34 个：既有 8 + 文档新增 26）。
int32_t nc_transition_type_count(void);
/// 转场类型名称（type 0..33；静态字符串；非法返回 "未知转场"）。
const char* nc_transition_type_name(int32_t type);
/// 转场分类名（文档 6.1 九分类："基础"/"叠化"/"运镜"/"扭曲"/"故障"/
/// "光效"/"几何"/"粒子"/"复古"；静态字符串；非法返回空串）。
const char* nc_transition_category(int32_t type);
/// 是否支持方向选择器（文档 6.3：仅推拉/擦除/百叶窗类显示；1/0）。
int32_t nc_transition_supports_direction(int32_t type);

// ---- 片段查询扩展 ----

/// 读取轨道上第 index 个片段的时间信息（微秒）。
int32_t nc_clip_get(const NcEditor* editor, int32_t track_index, int32_t clip_index,
                    int64_t* out_start_us, int64_t* out_duration_us, uint64_t* out_asset_id);

// ---- 预览渲染（文档 Part 2-A「预览区」；UI 逐帧取画面）----
// 说明：预览为「按需单帧」路径（与导出顺序全帧不同）；渲染器内部缓存解码器，
//       反复调用只解码目标帧。缓存随工程结构变化自动失效（载入/编辑后重建）。

/// 渲染指定时间轴时刻的一帧（RGBA8）。
/// - time_us：时间轴时刻（微秒）；
/// - out_width/out_height：画布尺寸（可空）；
/// - out_rgba：出参（库分配；需 nc_free_buffer 释放；容量 = 宽 × 高 × 4）；
/// - out_clip_id：出参（可空）该时刻活动片段 ID（0 = 无片段）；
/// - out_opacity/out_scale/out_pos_x/out_pos_y/out_rotation：出参（可空）动画快照；
/// - out_transition_type/out_transition_progress：出参（可空）转场信息（-1 = 无）；
/// 返回 NC_OK（画面可能为纯背景色 = 无素材时刻）。
int32_t nc_preview_render(NcEditor* editor, int64_t time_us, int32_t* out_width,
                          int32_t* out_height, uint8_t** out_rgba, uint64_t* out_clip_id,
                          double* out_opacity, double* out_scale, double* out_pos_x,
                          double* out_pos_y, double* out_rotation,
                          int32_t* out_transition_type, double* out_transition_progress);

/// 渲染指定时刻的字幕文本列表（扁平序列化：以 '\n' 分隔；需 nc_free_string；
/// 无字幕返回空字符串；NULL 表示参数错误）。
char* nc_preview_subtitles(const NcEditor* editor, int64_t time_us);

/// 使预览缓存失效（工程结构被直接修改后调用；编辑操作/载入会自动失效，
/// 一般不必手动调用）。
void nc_preview_invalidate(NcEditor* editor);

/// 读取预览缓存统计（供 UI 展示真实命中率 / 诊断「为什么还是卡」）。
/// - out_frame_hits/out_frame_misses：帧缓存命中与未命中次数（累计）；
/// - out_reader_opens：真正 open 解码器的次数（同一素材只算一次）；
/// - out_cached_frames：当前缓存中的帧数；
/// - out_capacity：当前画幅下的容量上限（按字节预算自适应，随分辨率变化；
///   前端据此显示「已缓存 X/Y」，不要写死数字）；
/// 出参均可空。返回 NC_OK；句柄为空返回 NC_ERROR_INVALID_ARGUMENT。
int32_t nc_preview_cache_stats(const NcEditor* editor, int64_t* out_frame_hits,
                                int64_t* out_frame_misses, int64_t* out_reader_opens,
                                int32_t* out_cached_frames, int32_t* out_capacity);

/// 设置缓存分辨率缩放（降采样缓存）。
///
/// 问题：1080p 单帧 RGBA = 8.3MB，128MB 预算只够 15 帧（0.5s）。
/// 若缓存按 0.5 存（540p，2.1MB/帧），同样预算可存 60 帧（2s）。
///
/// 机制：渲染时按 `min(quality.scale, cacheScale)` 出图并缓存；
/// 请求分辨率更高时（如暂停回全质量）把缓存图**放大**顶上
/// （放大约 3-5ms，重渲要几十毫秒），下一帧全质量渲染后缓存被替换。
///
/// - scale：(0, 1]；1.0 = 关闭降采样（行为与改动前一致）；
/// - 建议：移动端 0.5，桌面 0.75 或 1.0。
///
/// 改 scale 会清空帧缓存（避免大小图混存）。
/// 返回 NC_OK / 错误码。
int32_t nc_preview_set_cache_scale(NcEditor* editor, double scale);

/// 读取缓存分辨率缩放（句柄为空返回 -1）。
double nc_preview_get_cache_scale(const NcEditor* editor);

/// 降采样缓存的增量统计（不塞进 nc_preview_cache_stats 是因为那是
/// 已发布的 ABI，加参数会破坏二进制兼容）。
///
/// - out_invalidated_by_edit：因内容变化而作废的缓存项数
///   （P2 分层失效的观测量；与 frameMisses 不同，后者是首次渲染）；
/// - out_upscaled_from_cache：命中缓存但放大后返回的次数
///   （降采样缓存的工作量指标；太高说明 cacheScale 偏小）；
/// - out_cache_scale：当前缓存缩放。
///
/// 出参均可空。
int32_t nc_preview_cache_stats_ex(NcEditor* editor, int64_t* out_invalidated_by_edit,
                                  int64_t* out_upscaled_from_cache, double* out_cache_scale);

// ---- 缩略图（文档 Part 2-B「时间轴胶片条」/ 素材库预览）----

/// 为素材生成缩略图序列（真实解码）。
/// - asset_id：素材 ID；
/// - count：目标数量（1..64；<=0 用 8）；
/// - max_width/max_height：单张最大尺寸（<=0 用 160x90）；
/// - out_images：出参（库分配）RGBA8 图像数组指针（每个元素需 nc_free_buffer）；
///   容量 = count；
/// - out_times_us：出参（可空）每张缩略图对应的源时间（微秒；数组长度 = 返回数）；
/// - out_count：出参（可空）实际生成数量；
/// 返回 NC_OK 或错误码（素材不存在/无法解码）。
int32_t nc_thumbnail_generate(NcEditor* editor, uint64_t asset_id, int32_t count,
                              int32_t max_width, int32_t max_height,
                              uint8_t** out_images, int64_t* out_times_us,
                              int32_t* out_count);

/// 查询缩略图尺寸（生成后每张输出尺寸一致；未生成返回 0）。
/// 返回 NC_OK 或错误码。
int32_t nc_thumbnail_size(const NcEditor* editor, int32_t* out_width, int32_t* out_height);

// ---- 音频波形（文档 Part 2-B「音频轨波形」）----

/// 为素材生成音频波形（真实解码 + 桶化 min/max/RMS）。
/// - asset_id：素材 ID；
/// - bucket_count：目标桶数（1..100000；<=0 用 512）；
/// - out_peak：出参（可空）全波形峰值（0..1）；
/// - out_sample_rate/out_channels：出参（可空）源格式；
/// 返回 NC_OK 或错误码；波形数据经 nc_waveform_bucket_get 逐桶读取。
int32_t nc_waveform_generate(NcEditor* editor, uint64_t asset_id, int32_t bucket_count,
                             double* out_peak, int32_t* out_sample_rate,
                             int32_t* out_channels);
/// 读取上次生成的波形桶数（未生成返回 0）。
int32_t nc_waveform_bucket_count(const NcEditor* editor);
/// 读取单个桶数据（min/max/rms；越界返回 NC_ERROR_OUT_OF_RANGE）。
int32_t nc_waveform_bucket_get(const NcEditor* editor, int32_t index, double* out_min,
                               double* out_max, double* out_rms);

// ---- 场景检测（文档「剪辑节奏」/ 章节自动生成的前置分析）----

/// 对工程主序列执行镜头边界检测（真实解码采样）。
/// - step_seconds：采样步长（<=0 = 自适应 0.25~1s）；
/// - max_samples：采样上限（<=0 = 默认 600）；
/// - out_boundary_count：出参（可空）检测到的镜头数；
/// - out_boundaries：出参（可空）边界时间数组（库分配；需 nc_free_buffer；
///   每 2 个 double 一组：[start_s, end_s]）；
/// 返回 NC_OK 或错误码。
int32_t nc_scene_detect(NcEditor* editor, double step_seconds, int32_t max_samples,
                        int32_t* out_boundary_count, double** out_boundaries);

// ---- 节拍检测（文档「音乐卡点」/ 动感特效节拍数据）----

/// 对指定音频轨执行节拍检测（真实解码 + 精细周期扫描）。
/// - track_index：音频轨下标（<0 = 首个音频轨）；
/// - out_bpm：出参（可空）检测到的 BPM；
/// - out_confidence：出参（可空）置信度 0..1；
/// - out_beat_count：出参（可空）节拍数量；
/// - out_beats：出参（可空）节拍时间数组（秒；库分配；需 nc_free_buffer）；
/// 返回 NC_OK 或错误码。
int32_t nc_beat_detect(NcEditor* editor, int32_t track_index, double* out_bpm,
                       double* out_confidence, int32_t* out_beat_count, double** out_beats);

/// 音乐卡点落盘（AI成片 → 音乐卡点 / 🎵音频 → 节拍 → AI自动打点）。
///
/// 一步完成「检测节拍 → 按节拍把素材切分并落盘」，无需前端先拿 beats 再自己算。
/// - target_track：落盘的目标**视频**轨下标（必须是空轨，避免破坏已有剪辑）；
/// - audio_track：节拍来源的音频轨下标（<0 = 首个音频轨）；
/// - asset_ids / usable_seconds / material_count：按顺序循环取用的素材；
/// - min_shot_seconds：卡片段最小长度（秒），过短的节拍间隔会被跳过；
/// - prefer_transitions：1 = 在片段之间加转场。
///
/// 出参：
/// - out_clips：实际插入的片段数；
/// - out_bpm：检测到的 BPM；
/// - out_warning：警告文本（可空；如「素材不足以覆盖全部节拍」），需 nc_free_string；
/// - out_error：失败原因，需 nc_free_string。
///
/// 返回 NC_OK / 错误码。整次落盘在一个撤销事务里，历史面板显示「音乐卡点」。
int32_t nc_beat_sync_apply(NcEditor* editor, int32_t target_track, int32_t audio_track,
                           const uint64_t* asset_ids, const double* usable_seconds,
                           int32_t material_count, double min_shot_seconds,
                           int32_t prefer_transitions, int32_t* out_clips,
                           double* out_bpm, char** out_warning, char** out_error);

// ---- 速度曲线（文档「剪辑 → 变速 → 曲线」）----

/// 设置片段速度曲线的控制点（整组替换；sourceTimes 为片段本地时间秒）。
/// - speeds：对应速度（0.1..10）；
/// - easings：缓动类型（0 线性 / 1 缓入 / 2 缓出 / 3 缓入缓出 / 4 阶梯）；
/// - point_count：控制点数量（0 = 清空曲线恢复恒速）；
/// 返回 NC_OK 或错误码。
int32_t nc_set_clip_speed_curve(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                                const double* source_times, const double* speeds,
                                const int32_t* easings, int32_t point_count);
/// 读取片段速度曲线控制点数量（无曲线返回 0；错误返回 -1）。
int32_t nc_clip_speed_curve_count(const NcEditor* editor, int32_t track_index,
                                  uint64_t clip_id);
/// 读取第 index 个控制点（源时间秒/速度/缓动；越界返回错误码）。
int32_t nc_clip_speed_curve_get(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                                int32_t index, double* out_source_seconds, double* out_speed,
                                int32_t* out_easing);

// ---- 变速曲线预设（文档 Part 4-A 1.1「曲线预设」）----

/// 预设名称（preset 0..6；静态字符串；非法返回 "custom"）。
const char* nc_speed_curve_preset_name(int32_t preset);
/// 预设中文展示名（文档逐字："蒙太奇"/"英雄时刻"/...；非法返回 "自定义"）。
const char* nc_speed_curve_preset_display_name(int32_t preset);

/// 应用速度曲线预设到片段（source_duration_us = 片段源区间长度；<=0 用片段实际）。
/// - preset：0=自定义(清空曲线恢复恒速) 1=蒙太奇 2=英雄时刻 3=子弹时间
///           4=跳跃 5=闪进 6=闪出；
/// 返回 NC_OK 或错误码。
int32_t nc_apply_speed_curve_preset(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                                    int32_t preset, int64_t source_duration_us);

// ---- 镜头追踪（文档 Part 4-A 3.3「镜头追踪」）----
// 语义（文档 3.3 边界）：追踪结果生成**关键帧**并绑定到「文字对象」；
// 本工程文字对象 = 字幕条目（SubtitleCue），其位置由锚点 (anchorX, anchorY)
// 表达。追踪即：把每帧的追踪位置写入目标字幕的位置关键帧序列。
// 实现分层：追踪源数据（帧显著性/轨迹）由 reframe 模块产出（平台层解码后
// 传入采样点）；本组接口负责「采样点 → 字幕位置」的落盘与回读。

/// 设置镜头追踪结果（按时间点序列写入字幕位置变更）。
/// - subtitle_id：目标文字（字幕）ID；
/// - times_us/center_x/center_y：追踪采样点（时间微秒 + 归一化坐标 0..1）；
/// - point_count：采样点数（1..4096）；
/// - apply_mode：0=位置 1=位置+缩放（缩放写为锚点附近的固定值，语义占位）；
/// 实现：把采样点按线性插值写入字幕的 anchorX/anchorY 序列（等价于关键帧），
///       数据经工程序列化持久化；UI 可逐帧读取（nc_tracking_point_get）。
/// 返回 NC_OK 或错误码。
int32_t nc_set_camera_tracking(NcEditor* editor, uint64_t subtitle_id, const double* times_us,
                               const double* center_x, const double* center_y,
                               int32_t point_count, int32_t apply_mode);

/// 设置镜头追踪结果（含缩放；文档 3.3「追踪类型：位置+缩放」）。
/// - scales：每点的缩放倍数（1.0 = 原始；可空 = 全部 1.0）；
/// 其余参数同 nc_set_camera_tracking。apply_mode 为 1 时 scale 才参与渲染。
int32_t nc_set_camera_tracking_scaled(NcEditor* editor, uint64_t subtitle_id,
                                      const double* times_us, const double* center_x,
                                      const double* center_y, const double* scales,
                                      int32_t point_count, int32_t apply_mode);
/// 读取追踪采样点数（未设置返回 0；错误返回 -1）。
int32_t nc_tracking_point_count(const NcEditor* editor, uint64_t subtitle_id);
/// 读取第 index 个追踪采样点（时间微秒/归一化坐标）。
int32_t nc_tracking_point_get(const NcEditor* editor, uint64_t subtitle_id, int32_t index,
                              double* out_time_us, double* out_center_x, double* out_center_y);

/// 读取第 index 个追踪采样点（含缩放）。
int32_t nc_tracking_point_get_scaled(const NcEditor* editor, uint64_t subtitle_id, int32_t index,
                                     double* out_time_us, double* out_center_x,
                                     double* out_center_y, double* out_scale);
/// 清除追踪结果（恢复为无追踪状态；可撤销）。
int32_t nc_clear_camera_tracking(NcEditor* editor, uint64_t subtitle_id);

// ---- 深度图效果（文档 Part 4-C 13.2「深度图」4 种应用效果）----

/// 深度图应用效果模式（文档 13.2）。
enum NcDepthEffect {
    NC_DEPTH_EFFECT_NONE = 0,        ///< 未设置
    NC_DEPTH_EFFECT_BOKEH = 1,       ///< 景深虚化
    NC_DEPTH_EFFECT_FOG = 2,         ///< 雾化
    NC_DEPTH_EFFECT_COLOR_BANDS = 3, ///< 色彩分层
    NC_DEPTH_EFFECT_PARALLAX = 4,    ///< 视差3D
};

/// 设置片段深度图效果（文档 13.2 四 Tab；互斥）。
/// - mode：0=none 1=bokeh 2=fog 3=color_bands 4=parallax；
/// - focus_distance：景深对焦距离 0..1（点击画布赋值；仅 bokeh）；
/// - aperture：光圈 1.0..22.0（仅 bokeh）；
/// - intensity：主强度 0..100（虚化/雾浓度/过渡柔和/视差强度）；
/// - color_rgba：雾颜色/分层近景色（0xRRGGBBAA；仅 fog/color_bands）；
/// 返回 NC_OK 或错误码（深度图生成完成前由平台层拦截——AI 任务状态机）。
int32_t nc_set_depth_effect(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            int32_t mode, double focus_distance, double aperture,
                            double intensity, uint32_t color_rgba);
/// 读取片段深度图效果（出参均可空）。
/// 返回：1 = 已设置，0 = 未设置，-1 = 参数错误。
int32_t nc_get_depth_effect(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            int32_t* out_mode, double* out_focus_distance,
                            double* out_aperture, double* out_intensity,
                            uint32_t* out_color_rgba);

// ---- 自定义关键帧转场（文档附录二）----
// 语义：文档附录二要求用户可在转场区间内对 5 个属性（位置X/位置Y/缩放/旋转/
// 不透明度）打关键帧。本工程的关键帧系统（ClipProperty 0..5）已完整支持，
// 本组接口为「转场区间内关键帧」提供便捷读写（把区间相对时间换算为
// 片段本地时间：转场起点在 from 片段尾部）。

/// 在转场区间内添加关键帧（时间相对转场起点；文档附录二交互）。
/// - transition_id：转场 ID；property：0..5（文档附录二的 5 属性映射：
///   位置X=2 位置Y=3 缩放=1 旋转=4 不透明度=0）；
/// - offset_us：相对转场起点的时间偏移（0..转场时长）；
/// - value：数值；easing：0 线性 / 1 缓入 / 2 缓出 / 3 缓入缓出 / 4 阶梯；
/// 实现：换算为 from 片段的本地时间后写入其关键帧通道（可撤销）。
/// 返回 NC_OK 或错误码。
int32_t nc_add_transition_keyframe(NcEditor* editor, int32_t track_index,
                                   uint64_t transition_id, int32_t property, int64_t offset_us,
                                   double value, int32_t easing);
/// 读取转场区间内的关键帧数量（某属性）。
int32_t nc_transition_keyframe_count(const NcEditor* editor, int32_t track_index,
                                     uint64_t transition_id, int32_t property);
/// 读取第 index 个转场区间关键帧（偏移微秒/数值/缓动）。
int32_t nc_transition_keyframe_get(const NcEditor* editor, int32_t track_index,
                                   uint64_t transition_id, int32_t property, int32_t index,
                                   double* out_offset_us, double* out_value,
                                   int32_t* out_easing);
/// 删除转场区间关键帧（偏移微秒）。
int32_t nc_remove_transition_keyframe(NcEditor* editor, int32_t track_index,
                                      uint64_t transition_id, int32_t property,
                                      int64_t offset_us);
/// 转场总时长（微秒；供 UI 绘制迷你时间轴；越界返回 -1）。
int64_t nc_transition_duration_us(const NcEditor* editor, int32_t track_index,
                                  uint64_t transition_id);

// ---- 关键帧查询（文档「自定义关键帧转场」/ 参数动画面板）----

/// 读取片段某通道的关键帧数量（property 0..5）。
int32_t nc_keyframe_count(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                          int32_t property);
/// 读取第 index 个关键帧（时刻微秒/数值/缓动类型 0..4）。
int32_t nc_keyframe_get(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                        int32_t property, int32_t index, int64_t* out_time_us,
                        double* out_value, int32_t* out_easing);

/// 读取关键帧的完整缓动参数（含贝塞尔控制点）。
/// 曲线编辑器必须拿到控制点，否则打了贝塞尔也画不出那条曲线。
int32_t nc_keyframe_get_ex(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                           int32_t property, int32_t index, int64_t* out_time_us,
                           double* out_value, int32_t* out_easing, double* out_c1x,
                           double* out_c1y, double* out_c2x, double* out_c2y);

// ---- 背景填充（文档 Part 4-C 第 11 节「背景」）----

/// 背景填充模式（文档 11.1 三 Tab：颜色/模糊/画布样式；三 Tab 互斥）。
enum NcBackgroundMode {
    NC_BACKGROUND_NONE = 0,   ///< 无（默认；留白为序列背景色）
    NC_BACKGROUND_COLOR = 1,  ///< 颜色填充（预设色板 + 自定义取色）
    NC_BACKGROUND_BLUR = 2,   ///< 模糊（素材放大模糊铺满空白）
    NC_BACKGROUND_STYLE = 3,  ///< 画布样式（预制纹理）
};

/// 设置片段背景填充（文档 Part 4-C 11.1：单片段级别；三 Tab 互斥）。
/// - mode：0=none 1=color 2=blur 3=style；
/// - rgba：主参数（color 模式 = 填充色 0xRRGGBBAA；其余保留）；
/// - intensity：mode=blur 时为模糊度 0..100；mode=style 时为样式编号（0..15）；
/// 返回 NC_OK 或错误码。
int32_t nc_set_clip_background(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                               int32_t mode, uint32_t rgba, double intensity);
/// 读取片段背景填充（出参均可空）。
/// 返回：1 = 已设置（非 none），0 = 未设置，-1 = 参数错误。
int32_t nc_get_clip_background(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                               int32_t* out_mode, uint32_t* out_rgba, double* out_intensity);

// ---- 标记（文档 Part 3 时间轴标记/批注）----
/// 添加/更新标记（同 ID 替换；返回 MarkerId，0 = 失败）。
/// - time_us：标记时间；name：名称（可空 = 默认）；color：颜色字符串（可空 = 默认）。
uint64_t nc_add_marker(NcEditor* editor, int64_t time_us, const char* name, const char* color);
/// 删除标记。
int32_t nc_remove_marker(NcEditor* editor, uint64_t marker_id);
/// 标记数量。
int32_t nc_marker_count(const NcEditor* editor);
/// 读取第 index 个标记（时间/名称/颜色；字符串需 nc_free_string）。
int32_t nc_marker_get(const NcEditor* editor, int32_t index, uint64_t* out_marker_id,
                      int64_t* out_time_us, char** out_name, char** out_color);

// ---- 音画分离（文档「剪辑」音画分离）----

/// 将视频片段的音频分离到目标音频轨（同素材同时间；返回新音频片段 ID，0 = 失败）。
uint64_t nc_detach_audio(NcEditor* editor, int32_t video_track_index, uint64_t video_clip_id,
                         int32_t audio_track_index);

// ---- AI 任务（文档 Part 4 各 AI 功能的统一任务契约 + 第 30.3 节失败提示）----
// 设计：core 提供**任务簿记状态机**（进度/失败原因/重试标记/结果载荷），
//       真实推理由平台层执行并回填进度；core 不伪造任何进度。
// UI 契约：
//   ① 点击联网 AI 功能图标 → nc_ai_feature_access 检查（登录态由平台层传入）；
//   ② 展开面板 → nc_ai_task_begin 开始 → 平台层执行推理并周期调用
//      nc_ai_task_progress 回填进度（UI 显示进度条 + 置灰其他参数）；
//   ③ 完成 → nc_ai_task_succeed（结果载荷 JSON）；失败 → nc_ai_task_fail
//      （原因非空；UI 弹「✕ 处理失败」+ 重试/取消）；
//   ④ 关闭提示 → nc_ai_task_reset。

/// 查询 AI 功能可用性（登录态门控；文档 Part 6 第 41.3 节"点击图标时检测"）。
/// - feature：功能类型（0..10；见 core::AiFeatureType）；
/// - logged_in：平台层传入的登录态（0/1）；
/// - out_requires_network：出参（可空）该功能是否需联网/登录；
/// - out_requires_pro：出参（可空）该功能是否需 Pro（未登录时仍返回网络要求）；
/// - out_reason：出参（可空）提示文案（需 nc_free_string）；
/// 返回：1 = 可用；0 = 不可用（弹登录/付费引导）；-1 = 参数错误。
int32_t nc_ai_feature_access(const NcEditor* editor, int32_t feature, int32_t logged_in,
                             int32_t* out_requires_network, int32_t* out_requires_pro,
                             char** out_reason);

/// 读取当前 AI 任务状态（供 UI 每帧轮询驱动进度条）。
/// - out_feature/out_state：出参（可空）功能与状态（见 AiFeatureType/AiTaskState）；
/// - out_progress：出参（可空）进度 0..1；
/// - out_stage_note/out_failure_reason/out_result_payload：出参（可空；需
///   nc_free_string；失败原因在 Failed 时非空）；
/// - out_retryable：出参（可空）是否可重试（1/0）；
/// 返回 NC_OK（无任务时 state = 0 = idle）。
int32_t nc_ai_task_status(const NcEditor* editor, int32_t* out_feature, int32_t* out_state,
                          double* out_progress, char** out_stage_note,
                          char** out_failure_reason, int32_t* out_retryable,
                          char** out_result_payload);

/// 开始 AI 任务（要求当前无运行中任务；返回 NC_OK 或错误码）。
/// - feature：功能类型；target_id：关联对象 ID（片段/素材；可 0）。
/// - out_error：出参（可 NULL）失败原因（**需 nc_free_string**）。
int32_t nc_ai_task_begin(NcEditor* editor, int32_t feature, uint64_t target_id,
                         char** out_error);
/// 回填进度（平台层在推理过程中调用；单调不减；stage_note 可空）。
int32_t nc_ai_task_progress(NcEditor* editor, double progress, const char* stage_note);
/// 标记成功（result_payload 为 JSON 字符串；可空）。
int32_t nc_ai_task_succeed(NcEditor* editor, const char* result_payload);
/// 标记失败（reason **必须**非空——空原因回退为通用文案；retryable：0/1）。
int32_t nc_ai_task_fail(NcEditor* editor, const char* reason, int32_t retryable);
/// 用户取消（UI 静默返回）。
int32_t nc_ai_task_cancel(NcEditor* editor);
/// 复位到空闲（UI 关闭提示后调用）。
int32_t nc_ai_task_reset(NcEditor* editor);
/// 失败文案（统一结构；供 UI 直接展示；需 nc_free_string；无失败返回空串）。
char* nc_ai_task_failure_text(const NcEditor* editor);

// ---- 通用任务契约（T2.2）----
// 与 nc_ai_task_* 的关系：**同一本账**。nc_ai_task_* 是 AI 单活动任务的
// 兼容适配层，内部转调本节的 TaskRegistry；本节是通用入口（导入/代理/
// 导出/AI 共用），支持多任务并存。
//
// 超时语义（重要）：
//   · heartbeat_timeout_ms：多久没收到**真实进度**就判卡死，不是定时器心跳；
//   · total_timeout_ms：任务总耗时上限（0 = 不限）；
//   两者独立判定，先触发者生效。时间基准由调用方传入（now_ms），
//   核心层不读系统时钟，也不起后台线程——看门狗由 nc_task_tick 驱动。

/// 创建并启动任务。返回 task_id（需 nc_free_string），失败时 out_error 给出原因。
/// - type：任务类型，如 "ai.matting"/"import"/"proxy"/"export"；
/// - heartbeat_timeout_ms <= 0 时使用默认 60000。
int32_t nc_task_begin(NcEditor* editor, const char* type, uint64_t target_id,
                      int32_t heartbeat_timeout_ms, int64_t total_timeout_ms,
                      int64_t now_ms, char** out_task_id, char** out_error);

/// 上报真实进度（心跳）。progress 单调不减；stage_note 可空。
int32_t nc_task_heartbeat(NcEditor* editor, const char* task_id, double progress,
                          const char* stage_note, int64_t now_ms);

/// 完成并写入结果。结果超过 1MB 时任务判失败（NC-SERVICE-RESULT_TOO_LARGE）。
int32_t nc_task_complete(NcEditor* editor, const char* task_id, const char* result_type,
                         const char* result_json, int64_t now_ms);

/// 标记失败。error 为空时回退为通用文案；retryable：0/1。
int32_t nc_task_fail(NcEditor* editor, const char* task_id, const char* error,
                     int32_t retryable);

/// 登记取消请求（**不**宣告已取消）。
/// 状态迁移到 cancel_requested；执行器轮询 cancel_requested 后自行停止，
/// 再调用 nc_task_cancel_ack 确认。无执行器时任务会在心跳超时后判 Failed
/// （NC-SERVICE-CANCEL_TIMEOUT），而不是假装取消成功。
int32_t nc_task_cancel(NcEditor* editor, const char* task_id);

/// 执行器确认已停止 → 状态才迁移到 cancelled。
/// 只有 cancel_requested 状态可确认；否则返回非 NC_OK。
int32_t nc_task_cancel_ack(NcEditor* editor, const char* task_id);

/// 释放结果载荷（保留任务记录）。结果被消费后应尽早调用。
int32_t nc_task_clear_result(NcEditor* editor, const char* task_id);

/// 查询任务快照（JSON，需 nc_free_string）。不存在返回 NULL。
char* nc_task_query(const NcEditor* editor, const char* task_id);

/// 看门狗：推进时钟，返回本次被判超时的任务数。
int32_t nc_task_tick(NcEditor* editor, int64_t now_ms);

/// AI 任务带超时配置的开始（T2.2）。
/// 平台层按功能传入：快速任务 15s、常规 60s、长耗时分阶段配置。
/// 返回 task_id（需 nc_free_string）。
int32_t nc_ai_task_begin_ex(NcEditor* editor, int32_t feature, uint64_t target_id,
                            int32_t heartbeat_timeout_ms, int64_t total_timeout_ms,
                            int64_t now_ms, char** out_task_id, char** out_error);

/// AI 任务：执行器确认已停止（配合 nc_ai_task_cancel）。
int32_t nc_ai_task_cancel_ack(NcEditor* editor);

/// 查询 AI 引擎与任务框架信息（供「关于」页/诊断）。
/// - out_available：出参（可空）推理引擎是否可用（有 ONNX Runtime；1/0）；
/// - out_version：出参（可空）引擎版本（需 nc_free_string）；
/// - out_note：出参（可空）说明（需 nc_free_string）。
int32_t nc_ai_engine_info(const NcEditor* editor, int32_t* out_available, char** out_version,
                          char** out_note);

// ---- AI 真实推理（深度图 / 人像抠像 / 语音转字幕；文档 Part 4）----
// 设计：core 提供真实推理会话（模型加载/推理/卸载）+ 效果渲染；
//       模型文件路径由平台层提供（经 model_manager 分发）；
//       无模型/无 ORT 时明确失败（不伪造结果）。
// 耗时说明：单帧推理 100ms~3s（CPU）；平台层应在工作线程执行，
//           并经 AI 任务状态机（nc_ai_task_*）驱动进度与取消。

/// 加载深度图模型（Depth-Anything ONNX）。
/// - model_path：模型文件路径；
/// - out_error：出参（可空）失败原因（需 nc_free_string）。
/// 返回 NC_OK 或错误码（引擎不可用/文件缺失/模型解析失败）。
int32_t nc_depth_load(NcEditor* editor, const char* model_path, char** out_error);
/// 卸载深度图模型。
int32_t nc_depth_unload(NcEditor* editor);
/// 深度图模型是否已加载（1/0）。
int32_t nc_depth_loaded(const NcEditor* editor);

/// 生成单帧深度图（真实推理）。
/// - rgba/width/height：输入帧（RGBA8）；
/// - out_depth：出参（库分配；尺寸 = width × height；需 nc_free_buffer；
///   灰度：255 = 最近 / 0 = 最远）；
/// - out_width/out_height：出参（可空）输出尺寸；
/// - out_error：出参（可空）失败原因（需 nc_free_string）。
/// 返回 NC_OK 或错误码（未加载/尺寸非法/推理失败）。
int32_t nc_depth_estimate(NcEditor* editor, const uint8_t* rgba, int32_t width, int32_t height,
                          uint8_t** out_depth, int32_t* out_width, int32_t* out_height,
                          char** out_error);

/// 应用深度效果到帧（真实像素运算；深度图驱动）。
/// - mode：1=景深虚化 2=雾化 3=色彩分层 4=视差3D；
/// - focus_distance：景深对焦距离 0..1（仅 bokeh）；
/// - aperture：光圈 1.0~22.0（仅 bokeh）；
/// - intensity：主强度 0..100；
/// - color_rgba：雾色/近景色调（0xRRGGBBAA）；
/// - rgba/depth：输入帧与深度图（同尺寸）；frame_time：时间秒（视差轨迹动画）；
/// 返回 NC_OK 或错误码。
int32_t nc_depth_apply_effect(uint8_t* rgba, const uint8_t* depth, int32_t width, int32_t height,
                              int32_t mode, double focus_distance, double aperture,
                              double intensity, uint32_t color_rgba, double frame_time);

// =============================================================================
// 超分辨率（真实推理；模型见 docs/COMPLIANCE.md §2.1 锁定清单）
// =============================================================================

/// 加载超分模型（.onnx）。
/// 返回 NC_OK 或错误码（引擎不可用/文件缺失/模型解析失败）。
/// - out_error：出参（可 NULL）失败原因（**需 nc_free_string**）。
int32_t nc_superres_load(NcEditor* editor, const char* model_path, char** out_error);
/// 卸载超分模型。
int32_t nc_superres_unload(NcEditor* editor);
/// 超分模型是否已加载（1/0）。
int32_t nc_superres_loaded(const NcEditor* editor);

/// 放大单帧（真实推理；分块重叠 + 羽化拼接；块内失败回退双线性）。
/// - scale：2 或 4；
/// - out_rgba：出参（库分配；尺寸 = (width*scale) × (height*scale) × 4；
///   需 nc_free_buffer）；
/// - out_width/out_height：出参（可空）输出尺寸；
/// - out_tiles/out_fallbacks：出参（可空）分块总数 / 回退块数（诊断）；
/// - out_error：出参（可空）失败原因（需 nc_free_string）。
// ---- 人声分离（UVR-MDX；§AI 能力对齐）----

/// 加载人声分离模型（UVR-MDX .onnx，51MB）。重复调用会重新加载。
int32_t nc_stem_load(NcEditor* editor, const char* model_path, char** out_error);
/// 卸载模型（释放内存；不影响工程数据）。
int32_t nc_stem_unload(NcEditor* editor);
/// 模型是否已加载（0/1）。
int32_t nc_stem_loaded(const NcEditor* editor);

/// 分离音频为人声 / 伴奏。
///
/// - samples：交错 PCM，取值 [-1,1]，共 frame_count × channels 个 float；
/// - mode：**0=只要人声 1=只要伴奏 2=两者都要**（与 StemMode 枚举一致）；
/// - intensity：0..100，控制掩码软硬（100 = 硬掩码）。
///
/// 输出 out_vocals / out_instrumental 为**新分配的 float 缓冲**，
/// 长度 = out_*_frames × out_channels；不需要时传 NULL 跳过该轨。
/// 必须用 nc_free_buffer 释放。
///
/// 注意：内核**不替调用方决定**分离结果怎么用（替换原音轨 / 新增轨 /
/// 只导出伴奏）—— 那是产品决策，由平台层调 nc_set_clip_audio 等接口完成。
int32_t nc_stem_separate(NcEditor* editor, const float* samples, int64_t frame_count,
                         int32_t channels, int32_t sample_rate, int32_t mode,
                         double intensity, float** out_vocals, int64_t* out_vocal_frames,
                         float** out_instrumental, int64_t* out_instrumental_frames,
                         int32_t* out_sample_rate, int32_t* out_channels, char** out_error);

// ---- 光流补帧（RIFE；§AI 能力对齐）----

/// 加载补帧模型（RIFE .onnx）。重复调用会重新加载。
int32_t nc_interpolation_load(NcEditor* editor, const char* model_path, char** out_error);
/// 卸载模型。
int32_t nc_interpolation_unload(NcEditor* editor);
/// 模型是否已加载（0/1）。
int32_t nc_interpolation_loaded(const NcEditor* editor);

/// 在两帧之间插一帧。
///
/// - frame0 / frame1：RGBA8，尺寸必须相同（建议 32 的倍数）；
/// - timestep：0..1（0.5 = 正中间）；
/// - mode：0=标准（快） 1=高精度（内部放大推理再降采样）；
/// - out_rgba：新分配缓冲（width × height × 4），必须 nc_free_buffer 释放。
///
/// **一次只处理两帧**：真正的「补帧到 60fps」由平台层逐对调用
/// （f0,mid,f1 的顺序输出）。这样设计是为了让调用方控制进度与取消，
/// 且对显存友好（不必缓存整段视频的帧）。
int32_t nc_interpolation_frame(NcEditor* editor, const uint8_t* frame0, const uint8_t* frame1,
                               int32_t width, int32_t height, double timestep, int32_t mode,
                               uint8_t** out_rgba, int32_t* out_width, int32_t* out_height,
                               char** out_error);

int32_t nc_superres_upscale(NcEditor* editor, const uint8_t* rgba, int32_t width, int32_t height,
                            int32_t scale, uint8_t** out_rgba, int32_t* out_width,
                            int32_t* out_height, int32_t* out_tiles, int32_t* out_fallbacks,
                            char** out_error);

// =============================================================================
// 字幕翻译（真实推理）
// =============================================================================

/// 加载翻译模型（分体导出四件产物）。
/// - encoder_path / decoder_path / decoder_with_past_path：三个 .onnx；
/// - tokenizer_json_path：tokenizer.json；
/// - out_error：出参（可 NULL）失败原因（**需 nc_free_string**）。
/// 说明：必须使用**分体导出**（decoder_model + decoder_with_past_model）。
///       merged 导出在 cache 分支下 encoder KV 会收缩，导致译文退化。
int32_t nc_translate_load(NcEditor* editor, const char* encoder_path, const char* decoder_path,
                          const char* decoder_with_past_path, const char* tokenizer_json_path,
                          char** out_error);
/// 卸载翻译模型。
int32_t nc_translate_unload(NcEditor* editor);
/// 翻译模型是否已加载（1/0）。
int32_t nc_translate_loaded(const NcEditor* editor);

/// 单句翻译（中→英）。
/// - text：UTF-8 原文；
/// - out_text：出参（库分配；需 nc_free_string）；
/// - out_error：出参（可空）失败原因（需 nc_free_string）。
int32_t nc_translate_text(NcEditor* editor, const char* text, char** out_text, char** out_error);

/// 批量翻译当前工程字幕（整条轨道）。
/// - out_json：出参（库分配；JSON：{ok,total,translated,failed,lines:[{src,dst,error}]}；
///   需 nc_free_string）；
/// 说明：仅改写字幕文本，不改时间与样式；单句失败保留原文并在 error 中说明。
int32_t nc_translate_subtitles(NcEditor* editor, char** out_json, char** out_error);

/// 加载人像抠像模型（MODNet ONNX）。
/// - out_error：出参（可 NULL）失败原因（**需 nc_free_string**）。
int32_t nc_matting_load(NcEditor* editor, const char* model_path, char** out_error);
/// 卸载人像抠像模型。
int32_t nc_matting_unload(NcEditor* editor);
/// 人像抠像模型是否已加载（1/0）。
int32_t nc_matting_loaded(const NcEditor* editor);

/// 生成单帧人像 Alpha 蒙版（真实推理；文档 1.6）。
/// - quality：0=快速 1=标准 2=高精度（推理分辨率 256/512/768）；
/// - feather：边缘羽化 0..100（文档默认 35）；
/// - out_alpha：出参（库分配；尺寸 = width × height；需 nc_free_buffer；
///   255 = 人像 / 0 = 背景）；
/// 返回 NC_OK 或错误码。
int32_t nc_matting_estimate(NcEditor* editor, const uint8_t* rgba, int32_t width, int32_t height,
                            int32_t quality, double feather, uint8_t** out_alpha,
                            char** out_error);

/// 应用人像特效（消费 Alpha；文档 Part 4-B 5.2「瘦身/发光轮廓」）。
/// - effect：34=瘦身 35=发光轮廓（其余走 nc_add_effect）；
/// - intensity：强度 0..1；alpha：抠像蒙版（尺寸 = width × height；可空——
///   为空时零改动，不伪造人像区域）。
int32_t nc_person_effect_apply(uint8_t* rgba, const uint8_t* alpha, int32_t width, int32_t height,
                               int32_t effect, double intensity);

/// 加载语音识别模型（Whisper encoder + decoder + BPE 词表）。
/// - tokenizer_path：必需的 Whisper tokenizer.json 路径；缺失或加载失败时整个加载失败；
/// - out_error：出参（可 NULL）失败原因（**需 nc_free_string**）。
int32_t nc_speech_load(NcEditor* editor, const char* encoder_path, const char* decoder_path,
                       const char* tokenizer_path, char** out_error);
/// 卸载语音识别模型。
int32_t nc_speech_unload(NcEditor* editor);
/// Whisper encoder、decoder 与必需 BPE tokenizer 均成功加载时返回 1，否则返回 0。
int32_t nc_speech_loaded(const NcEditor* editor);

/// 识别单声道 PCM（真实推理；文档 3.2）。
/// - samples：单声道 float PCM（[-1,1]）；frame_count：帧数；sample_rate：采样率；
/// - language：0=自动 1=中文 2=英语 3=日语 4=韩语；
/// - out_segments_json：出参（库分配；需 nc_free_string）分段 JSON：
///   [{"start":秒,"end":秒,"text":"..."}...]；
/// 返回 NC_OK 或错误码（未加载/音频为空/推理失败）。
int32_t nc_speech_transcribe(NcEditor* editor, const float* samples, int64_t frame_count,
                             int32_t sample_rate, int32_t language, char** out_segments_json,
                             char** out_error);

/// 独立语音识别会话（不依赖 NcEditor；可在专用工作线程调用）。
/// 生命周期约束：destroy 前必须 join 正在执行 transcribe 的工作线程。
typedef struct NcSpeechSession NcSpeechSession;
/// 创建独立会话；失败返回 NULL。
NcSpeechSession* nc_speech_session_create(void);
/// 销毁会话；调用方必须先等待识别线程结束。
void nc_speech_session_destroy(NcSpeechSession* session);
/// 从已解密内存加载 encoder/decoder/tokenizer；三者均为必需，tokenizer 最大 32 MiB；
/// 不写明文文件。输入缓冲仅在调用期间借用，识别器自行管理模型会话生命周期。
int32_t nc_speech_session_load_memory(NcSpeechSession* session,
    const uint8_t* encoder, int64_t encoder_size,
    const uint8_t* decoder, int64_t decoder_size,
    const char* tokenizer_json, int64_t tokenizer_size, char** out_error);
/// 同步执行识别；平台层应放在专用工作线程。progress 可跨线程查询。
/// PCM 为有限值的单声道 float32 [-1,1]；sample_rate 为 8–192 kHz，时长最多 10 分钟。
/// language 0=自动 1=中文 2=英语 3=日语 4=韩语；out_segments_json 必须非空，成功后需 nc_free_string 释放。
int32_t nc_speech_session_transcribe(NcSpeechSession* session,
    const float* samples, int64_t frame_count, int32_t sample_rate, int32_t language,
    char** out_segments_json, char** out_error);
/// 请求取消；不会等待推理线程，也不会误报已完成。
int32_t nc_speech_session_cancel(NcSpeechSession* session);
/// 查询：0=空闲/未加载 1=已加载 2=识别中 3=成功 4=失败 5=已取消。
/// out_progress 为 0..1；out_error 为最近一次失败说明（需 nc_free_string）。
int32_t nc_speech_session_status(const NcSpeechSession* session,
    int32_t* out_state, double* out_progress, char** out_error);

/// 计算 Whisper Mel 频谱（供平台层/诊断；80 × frames）。
/// - out_mel：出参（库分配；需 nc_free_buffer；浮点数组，长度 = 80 × frames）。
int32_t nc_speech_mel(const float* samples, int64_t frame_count, int32_t sample_rate,
                      int32_t frames, float** out_mel);

// ---- 特效 ----

/// 给片段添加特效（type/value 见 core::EffectType / effectSpec 范围）。
///
/// effect_id 语义（为什么这样设计）：
///   · effect_id == 0（默认）→ **新增**一条，分配新 ID 并返回。
///     同一 type 可以加多次（用户可以叠两个「雪花」），这是允许的。
///   · effect_id != 0 → **原地更新**该条目的 type/value，不新增。
///     拖强度滑块必须走这条路径：否则每拖一次都新增一条，
///     一次拖动会留下几十个重复特效（真实 bug）。
///
/// 返回 >0（EffectId）或 0（失败）。
uint64_t nc_add_effect(NcEditor* editor, int32_t track_index, uint64_t clip_id, int32_t type,
                       double value);

/// 更新已有特效的参数（等价于 nc_add_effect 传非 0 effect_id，语义更明确）。
/// 返回 NC_OK；effect_id 不存在返回 NC_ERROR_NOT_FOUND。
int32_t nc_update_effect(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                         uint64_t effect_id, int32_t type, double value);

/// 删除片段特效。
int32_t nc_remove_effect(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                         uint64_t effect_id);

/// 读取片段特效数量（含已隐藏的；无上限）。
/// 特效的语义化规格（UI_BACKLOG P-10）。
///
/// 问题：35+ 个特效共用 0..1 滑块，用户不知道 0.5 意味着什么 ——
/// 「高斯模糊 0.5」和「暗角 0.5」在界面上一样，实际一个 50 像素、一个半强度。
///
/// - type：EffectType 的整数值（0..38，即到 LensFlare 为止；越界返回 OUT_OF_RANGE）；
/// - out_name / out_unit / out_hint：需 nc_free_string（可 NULL）；
/// - out_min / out_max / out_def：取值范围与默认值（可 NULL）。
int32_t nc_effect_spec(int32_t type, char** out_name, char** out_unit, char** out_hint,
                       double* out_min, double* out_max, double* out_def);

// ---- 超燃预设（UI_BACKLOG P-08 / B3-3）----
//
// 一键组合：把一组特效 + 强度总控合成一次操作（一次撤销即可回退整组）。
//
// **强度缩放区分参数类型**：对比度/饱和度的中性值是 1.0，以 1.0 为中心
// 缩放（v' = 1 + (v-1)*k）；闪光/RGB分离等中性值是 0，直接 v' = v*k。
// 混用会让画面变灰（1.4 * 0.2 = 0.28）。

/// 预设数量（当前 3：动漫超燃 / 体育集锦 / 游戏高光）。
int32_t nc_surge_preset_count(void);
/// 预设名称（越界返回空串）。
const char* nc_surge_preset_name(int32_t index);
/// 预设「具体会加什么」的描述（**需 nc_free_string**）。
/// 用途：UI 在应用前展示，做到「透明、不黑箱」（文档要求）。
int32_t nc_surge_preset_describe(int32_t index, char** out_summary, char** out_error);
/// 应用预设。intensity ∈ (0,1]；在现有特效栈上**追加**（不覆盖已有）。
int32_t nc_surge_preset_apply(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                              int32_t preset_index, double intensity, char** out_summary,
                              char** out_error);

int32_t nc_effect_count(const NcEditor* editor, int32_t track_index, uint64_t clip_id);

/// 读取第 index 个特效。
/// - out_effect_id：出参（可空）该条目的 ID（前端做删除/移动/隐藏必须靠它，
///   仅靠 index 在乱序后会指错条目）；
/// - out_type / out_value / out_enabled：出参（可空）。
int32_t nc_effect_get(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                      int32_t index, uint64_t* out_effect_id, int32_t* out_type,
                      double* out_value, int32_t* out_enabled);

/// 启用 / 隐藏特效（小眼睛）。隐藏后条目不删除、不参与渲染。
/// enabled：1 = 显示，0 = 隐藏。
int32_t nc_set_effect_enabled(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                              uint64_t effect_id, int32_t enabled);

/// 调整特效在栈中的顺序（顺序影响结果，如「模糊→锐化」≠「锐化→模糊」）。
/// direction：-1 上移，+1 下移。已到端点返回 NC_OK（幂等，不算错误）。
int32_t nc_move_effect(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                       uint64_t effect_id, int32_t direction);

// ---- 调整图层（B2-6）----
//
// 调整图层没有片段——它作用于「下方所有轨道合成后的整帧」，
// 所以 effect/lut 挂在**轨道**上，而不是某个 clip 上
// （见 track.h 的 adjustmentEffects / adjustmentLutPath 说明）。

/// 给调整图层轨添加一个效果（追加到栈尾）。
/// - track_index：必须是 TrackType::Adjustment 的轨道，否则 NC_ERROR_INVALID_ARGUMENT；
/// - type / value：同 nc_add_effect。
/// 返回 EffectId（>0）或 0（失败）。
uint64_t nc_adjustment_add_effect(NcEditor* editor, int32_t track_index, int32_t type,
                                  double value);

/// 移除调整图层轨上的一个效果。返回 NC_OK；不存在返回 NC_ERROR_NOT_FOUND。
int32_t nc_adjustment_remove_effect(NcEditor* editor, int32_t track_index,
                                    uint64_t effect_id);

/// 设置调整图层的 LUT。
/// - path：.cube 文件路径；nullptr 或空串 = 清除 LUT；
/// - strength：0..1（0 = 不生效，1 = 完整应用）；越界返回 NC_ERROR_INVALID_ARGUMENT。
int32_t nc_adjustment_set_lut(NcEditor* editor, int32_t track_index, const char* path,
                              double strength);

/// 按序号读取调整图层上的一个效果（与 nc_effect_get 对齐，但作用于轨道而非片段）。
/// - index：0 起，越界返回 NC_ERROR_OUT_OF_RANGE；
/// - out_effect_id 用于后续 nc_adjustment_remove_effect。
int32_t nc_adjustment_effect_get(const NcEditor* editor, int32_t track_index, int32_t index,
                                 uint64_t* out_effect_id, int32_t* out_type,
                                 double* out_value, int32_t* out_enabled);

/// 查询调整图层状态（出参均可空）。
/// - out_effect_count：效果栈中的效果数；
/// - out_has_lut：是否设置了 LUT（0/1）；
/// - out_lut_strength：LUT 强度（无 LUT 时为 0）；
/// - out_lut_path：LUT 路径（无则空串；需 nc_free_string）。
/// 返回 NC_OK 或错误码。
int32_t nc_adjustment_get(const NcEditor* editor, int32_t track_index,
                          int32_t* out_effect_count, int32_t* out_has_lut,
                          double* out_lut_strength, char** out_lut_path);

// ---- 关键帧 ----

/// 插入关键帧（property 见 ClipProperty 枚举值：0=Opacity..5=Volume）。
/// value 必须为有限数值，并符合对应 ClipProperty 的 propertySpec 范围；
/// 画面变换通道 Scale 为 0.05..10，PositionX/Y 为 -10..10，Rotation 为 -3600..3600 度。
int32_t nc_insert_keyframe(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                           int32_t property, int64_t time_us, double value);

/// 删除关键帧。
int32_t nc_remove_keyframe(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                           int32_t property, int64_t time_us);

/// 设置关键帧的缓动曲线（含自定义三次贝塞尔）。
///
/// 为什么单独一个函数：`nc_insert_keyframe` 只写值、**没有缓动参数**，
/// 结果是「关键帧能加，但曲线永远只能是线性」—— UI 里想调曲线没有入口。
/// 底层 `KeyframeTrack` 一直支持 Bézier，只是没暴露到 C ABI。
///
/// - easing：0 线性 / 1 缓入 / 2 缓出 / 3 缓入缓出 / 4 阶梯 / 5 贝塞尔
/// - c1x..c2y：仅 easing=5 生效。控制点 x 会被钳到 [0,1] 保证单调求解；
///   y 允许超出 [0,1]，用于过冲回弹（刻意支持）。
/// 关键帧不存在时返回 NC_ERROR_NOT_FOUND（不做静默新建）。
int32_t nc_set_keyframe_easing(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                               int32_t property, int64_t time_us, int32_t easing,
                               double c1x, double c1y, double c2x, double c2y);

// ---- 音频属性 ----

/// 设置片段音频（增益 dB / 淡入微秒 / 淡出微秒）。
int32_t nc_set_clip_audio(NcEditor* editor, int32_t track_index, uint64_t clip_id, double gain_db,
                          int64_t fade_in_us, int64_t fade_out_us);
/// 读取片段音频参数（任一输出可为 NULL）；淡入/淡出返回微秒。
int32_t nc_get_clip_audio(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                          double* out_gain_db, int64_t* out_fade_in_us,
                          int64_t* out_fade_out_us);

/// 设置片段降噪强度（文档「🎵音频 → 降噪 → 开关/强度(弱中强)」）。
/// - strength：0=off 1=weak 2=medium 3=strong（非法返回 NC_ERROR_INVALID_ARGUMENT）；
/// - 启用后导出混音对该片段做真实谱减降噪（Pro 门控由平台层执行）。
int32_t nc_set_clip_denoise(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            int32_t strength);

/// 读取片段降噪强度（0..3；未设置返回 0 = off；参数错误返回 -1）。
int32_t nc_get_clip_denoise(const NcEditor* editor, int32_t track_index, uint64_t clip_id);

// ---- 自动剪辑（参考风格生成）----

/// 在空轨道上执行自动剪辑。
/// - profile_shots：镜头边界数组（4 个 double 一组：[start_s, end_s, motion, brightness]）；
/// - shot_count：边界数量；
/// - avg_r/g/b/saturation/contrast：色调画像参数（0..1）；
/// - asset_ids：用户素材 ID 数组；usable_seconds：对应可用时长（double 秒）；
/// - material_count：素材数量；
/// - apply_color：是否应用参考色调。
/// 返回：成功返回生成的片段数量（>=0 且 *out_error 为 NULL），失败返回 -1 并
/// 通过 out_error（需 nc_free_string）给出原因。
int32_t nc_auto_edit(NcEditor* editor, int32_t track_index, const double* profile_shots,
                     int32_t shot_count, double avg_r, double avg_g, double avg_b,
                     double avg_saturation, double avg_contrast, const uint64_t* asset_ids,
                     const double* usable_seconds, int32_t material_count, int32_t apply_color,
                     char** out_error);

// ---- 片段摇晃（B1-5 / B2-3，「效果 → 转换 → 摆动」等）----
//
// 参数为什么不走 nc_add_effect：Effect 只有单个 double value，
// 装不下「轨迹+振幅+频率+种子+衰减+相位」六维（见 clip.h 的说明）。
//
// 轨迹：0=水平正弦 1=垂直正弦 2=圆周 3=伪随机。
// 振幅占画面短边比例（0..0.2）；频率 Hz（0..20）；衰减秒（0..10）。
// amplitude <= 0 表示关闭摇晃。

/// 写入片段摇晃参数（整组替换，可撤销）。
int32_t nc_set_clip_shake(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                          int32_t trajectory, double amplitude, double frequency,
                          double phase, double decay_seconds, uint32_t seed);

/// 读取片段摇晃参数；任一输出可为 NULL。
int32_t nc_get_clip_shake(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                          int32_t* out_trajectory, double* out_amplitude,
                          double* out_frequency, double* out_phase,
                          double* out_decay_seconds, uint32_t* out_seed);

// ---- 几何变换（「转换」面板 8 项）----
//
// 参数为什么不走 nc_add_effect：与摇晃同理 —— Effect 只有单个 double value，
// 装不下「轴/列/行/间隙/锚点/种子/轨迹/周期/边缘」九维。
//
// kind：0=偏移 1=拉伸轴 2=旋转 3=栅格转换 4=沿路径移动 5=缩放辅助
//       6=脉冲大小 7=随机位移
//
// 用扁平数组传参而不是 10 个标量形参：形参过多极易在调用点错位
// （上一轮 nc_effect_get 少传一个参数就导致 CI 编译失败）。
// 数组顺序固定见 XFORM_ARG_COUNT 与 capi.cpp 的解包代码。

/// 每个 kind 的参数个数（固定 13）：
/// [0]=value [1]=angle(弧度) [2]=freq [3]=phase(弧度) [4]=axis
/// [5]=cols [6]=rows [7]=gap [8]=anchor [9]=edge [10]=period
/// [11]=trajectory [12]=seed
///
/// 为什么是 13 而不是 9：edge/period/trajectory/seed 四个字段此前只在
/// XformParams 里存在、C ABI 不接收 —— 前端发了也被丢弃，「边缘模式/路径周期/
/// 轨迹类型/随机种子」实际不生效。补齐后前端与内核一一对应。
#define NC_XFORM_ARG_COUNT 13

/// 写入某片段的某个几何变换槽（整槽替换，可撤销）。
/// - kind 越界 → NC_ERROR_INVALID_ARGUMENT；
/// - args 为 NULL → NC_ERROR_INVALID_ARGUMENT；
/// - 数值越界一律钳制（不报错），与 Effect.value 处理一致；
/// - 写入后 enabled=1（用户调参数即视为启用）。
int32_t nc_set_clip_xform(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                          int32_t kind, const double* args);

/// 读取某槽参数到 out_args（长度 NC_XFORM_ARG_COUNT，可为 NULL）。
/// 额外输出 out_enabled（可为 NULL）与 out_edge（可为 NULL）。
int32_t nc_get_clip_xform(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                          int32_t kind, double* out_args, int32_t* out_enabled,
                          int32_t* out_edge);

/// 清空某槽（enabled=0，参数保留；可撤销）。
int32_t nc_clear_clip_xform(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            int32_t kind);

// ---- 导出（桌面 FFmpeg 路径；Android MediaCodec 走平台适配层）----

/// 导出主序列到文件。
/// 参数：
///  - out_path：输出路径（UTF-8）；
///  - crf：H.264 质量（0-51；23 默认）；
///  - include_audio：是否包含音频（0/1）；
///  - attach_ai_label：是否附加 AI 内容标识（合规；0/1）；
///  - ai_label_text：标识文案（可空 =「AI 生成」）；
///  - progress_cb：进度回调（0..1，返回 0 取消）；可为 NULL；
///  - out_error：错误信息（需 nc_free_string）；可为 NULL。
/// 返回：成功 = 输出帧数（>=0）；失败 = -1。
///
/// **注意编码格式**：本函数不指定编码格式，使用默认值 h264。
/// 而 H.264 在发布构建里**只走系统硬件编码器**（软件实现因 AVC 专利
/// 全部移除，见 docs/COMPLIANCE.md §1.2.1）。设备无硬件 H.264 编码器时
/// 本函数会失败并返回明确错误 —— 此时应改用 nc_export_run_ex 指定
/// "vp9" 或 "av1"（这两个有 royalty-free 软件实现，任何设备都能编）。
int64_t nc_export_run(NcEditor* editor, const char* out_path, int32_t crf, int32_t include_audio,
                      int32_t attach_ai_label, const char* ai_label_text,
                      int32_t (*progress_cb)(double), char** out_error);

/// 导出（可指定视频编码格式）。
///
/// 与 nc_export_run 的唯一区别是多一个 video_codec 参数：
///  - "h264"：兼容性最好（iOS 全版本、旧安卓、各平台都能放），
///            但需要设备有硬件 H.264 编码器；
///  - "vp9" ：体积比 H.264 小 30~50%，royalty-free；
///            iOS 无法播放，国内平台多数需要转码 —— 适合自己存档；
///  - "av1" ：体积最小，royalty-free；兼容性最差且编码慢。
///  - nullptr / ""：等同 "h264"（默认）。
///
/// 平台层应在「默认格式导出失败（无硬件编码器）」时提示用户改用
/// vp9/av1，而不是让用户以为导出功能坏了。
int64_t nc_export_run_ex(NcEditor* editor, const char* out_path, int32_t crf,
                         int32_t include_audio, int32_t attach_ai_label,
                         const char* ai_label_text, const char* video_codec,
                         int32_t (*progress_cb)(double), char** out_error);

// ---- 文本片段（§4.6 文本素材化）----

/// 新建一个文本片段（自动找或建文本轨）。
///
/// 一次调用建好整条片段，而不是「建轨 → 建片段 → 设样式」三步：
/// 文本的最小可用状态是「有文字」，分步会产生空文本片段的中间态。
///
/// - text：正文，支持 \n 换行（断行由平台层布局引擎处理）；
/// - start_us / duration_us：时间轴区间（微秒）；
/// - font_size：字号（画布坐标系点数）；<=0 用默认 48；
/// - color："#RRGGBB" 或 "#RRGGBBAA"；NULL/空串用默认白色；
/// - alignment：0=左 1=中 2=右；越界按居中；
/// - anchor_x / anchor_y：归一化位置（0..1）；越界用默认 (0.5, 0.9)。
///
/// 返回：成功 = 片段 ID（>0）；失败 = 0（错误信息见 nc_last_error）。
uint64_t nc_add_text_clip(NcEditor* editor, const char* text, int64_t start_us,
                          int64_t duration_us, double font_size,
                          const char* color, int32_t alignment, double anchor_x,
                          double anchor_y);

/// 修改文本片段正文（保留原样式）。clip_id 为 nc_add_text_clip 的返回值。
int32_t nc_set_clip_text(NcEditor* editor, uint64_t clip_id, const char* text);

/// 读取文本片段正文（需 nc_free_string 释放）。
int32_t nc_get_clip_text(NcEditor* editor, uint64_t clip_id, char** out_text);

/// 修改文本样式。**每个参数传「不改」的哨兵值表示该字段保持原值**：
/// font_size<=0 / color 为空 / outline_width<0 / alignment 越界 /
/// anchor 越界 → 对应字段不变（而不是被清零）。
int32_t nc_set_text_style(NcEditor* editor, uint64_t clip_id, double font_size,
                          const char* color, const char* outline_color,
                          double outline_width, int32_t alignment, double anchor_x,
                          double anchor_y);

/// 当前工程里的文本片段数量（含所有轨道；句柄为空返回 -1）。
int32_t nc_text_clip_count(NcEditor* editor);

// ---- 画幅适配（导出预设 9:16 / 16:9 / 1:1、智能重构图横转竖）----

/// 设置主序列的画幅适配模式（0=fit 等比内缩留黑边 1=fill 铺满居中裁切 2=crop 居中1:1裁切）。
/// 非法值返回 NC_ERROR_INVALID_ARGUMENT。影响后续导出与预览。
int32_t nc_set_frame_fit(NcEditor* editor, int32_t mode);

/// 读取主序列的画幅适配模式（返回 0/1/2；句柄为空返回 -1）。
int32_t nc_get_frame_fit(const NcEditor* editor);

/// 设置画幅适配的背景填充色（Fit 模式的信箱/邮筒边颜色；0xRRGGBBAA）。
int32_t nc_set_background_color(NcEditor* editor, uint32_t rgba);
/// 读取主序列画布背景色（0xRRGGBBAA）；out_rgba 不能为空。
int32_t nc_get_background_color(const NcEditor* editor, uint32_t* out_rgba);

/// 设置画布背景色（带乐观并发校验）。0 = 不校验。
int32_t nc_set_background_color_ex(NcEditor* editor, uint32_t rgba, uint64_t expected_revision);

// ---- 画布能力（B1-02）----
// 说明：宽高是唯一权威数据；比例由宽高精确计算，不单独存储。
// 以下接口只做「查询/换算/校验」，不修改工程；写入一律走
// nc_set_project_canvas / nc_canvas_set_ex（内部为统一 Command）。

/// 画布比例预设数量（1:1 / 4:5 / 3:4 / 9:16 / 2:3 / 16:9 / 4:3 / 3:2 / 21:9 / 2.39:1）。
int32_t nc_canvas_preset_count(void);

/// 读取第 index 个预设。出参字符串需 nc_free_string（可 NULL）。
/// 返回 NC_OK / NC_ERROR_OUT_OF_RANGE。
int32_t nc_canvas_preset_get(int32_t index, char** out_id, char** out_label, int32_t* out_width,
                             int32_t* out_height);

/// 校验宽高是否构成合法画布（纯计算，不改工程）。
/// 合法返回 NC_OK；非法返回错误码，out_reason 给出原因（需 nc_free_string）。
int32_t nc_canvas_validate(int32_t width, int32_t height, char** out_reason);

/// 设置画布尺寸并指定素材适配策略。
/// - adapt_mode：0=preserve 1=fit 2=fill（见 core/canvas.h）；
/// - 走统一 Command：可撤销、revision 递增、发布事件。
int32_t nc_canvas_set_ex(NcEditor* editor, int32_t width, int32_t height, int32_t adapt_mode,
                         uint64_t expected_revision);

/// 横竖屏切换（交换宽高），走统一 Command。
int32_t nc_canvas_swap_orientation(NcEditor* editor);

/// 比例锁定：给定宽度，按 (ratio_num/ratio_den) 推算高度。
/// 纯计算；out_exact 表示取整后比例是否严格相等（1/0）。
int32_t nc_canvas_solve_height(int32_t width, int64_t ratio_num, int64_t ratio_den,
                               int32_t* out_height, int32_t* out_exact);

/// 比例锁定：给定高度，按比例推算宽度。
int32_t nc_canvas_solve_width(int32_t height, int64_t ratio_num, int64_t ratio_den,
                              int32_t* out_width, int32_t* out_exact);

/// 读取当前画布宽高比（有理数出参，精确无浮点误差）。
int32_t nc_canvas_aspect_ratio(const NcEditor* editor, int64_t* out_num, int64_t* out_den);

// ---- 音频自动闪避（文档「🎵音频 → 自动闪避」）----

/// 设置轨道自动闪避（轨道下标；enabled 0/1；sensitivity 0..1；
/// duck_amount_db 0..24；attack/release/hold 单位微秒）。
/// 仅音频轨有效；参数非法或非音频轨返回错误码，失败不入撤销栈。
int32_t nc_set_track_auto_duck(NcEditor* editor, int32_t track_index, int32_t enabled,
                               double sensitivity, double duck_amount_db,
                               int64_t attack_us, int64_t release_us, int64_t hold_us);

/// 读取轨道自动闪避设置（出参可空；返回 NC_OK / 错误码）。
int32_t nc_get_track_auto_duck(const NcEditor* editor, int32_t track_index, int32_t* out_enabled,
                               double* out_sensitivity, double* out_duck_amount_db);

// ---- 复合片段 / 嵌套序列（文档第 3 部分「嵌套序列/复合片段」）----

/// 创建复合片段：把轨道上连续的片段打组为嵌套序列。
/// - track_index：目标轨道（主序列内）；
/// - clip_ids：片段 ID 数组（count 个；必须连续且同一轨道）；
/// - name：复合片段名称（UTF-8；可空 = 默认名）；
/// - out_sequence_id：出参，嵌套序列 ID（可空）；out_clip_id：出参，复合片段 ID（可空）。
/// 返回 NC_OK 或错误码（失败不入撤销栈、无副作用）。
int32_t nc_create_compound_clip(NcEditor* editor, int32_t track_index, const uint64_t* clip_ids,
                                int32_t count, const char* name, uint64_t* out_sequence_id,
                                uint64_t* out_clip_id);

/// 解除复合片段：把嵌套序列内容还原到原位置并删除嵌套序列。
int32_t nc_unwrap_compound_clip(NcEditor* editor, int32_t track_index, uint64_t clip_id);

/// 查询片段是否为复合片段（返回 1/0；-1 = 参数错误）。
int32_t nc_clip_is_compound(const NcEditor* editor, int32_t track_index, uint64_t clip_id);

// ---- 混音台（文档第 3 部分「专业混音台视图」）----

/// 设置轨道独奏（任一轨道 solo 时只有 solo 的音频轨参与混音）。
int32_t nc_set_track_solo(NcEditor* editor, int32_t track_index, int32_t solo);

/// 设置轨道增益（dB；-60..+12；混音台推子/数值输入）。
int32_t nc_set_track_gain(NcEditor* editor, int32_t track_index, double gain_db);

/// 读取轨道混音参数（出参可空）。
int32_t nc_get_track_mixer(const NcEditor* editor, int32_t track_index, int32_t* out_muted,
                           int32_t* out_solo, double* out_gain_db);

/// 设置主输出增益（dB；-60..+12；混音台「主输出」）。
int32_t nc_set_master_gain(NcEditor* editor, double gain_db);

/// 读取主输出增益。
int32_t nc_get_master_gain(const NcEditor* editor, double* out_gain_db);

// ---- 会员权益（本地门控；tier 由平台层在服务端校验后更新）----

/// 设置会员权益（平台层在服务端心跳校验后调用；默认 Free = fail-closed）。
/// - tier：0 = Free，1 = Pro（其他值返回 NC_ERROR_INVALID_ARGUMENT）；
/// - lifetime：是否永久买断（0/1）；
/// - expires_at_unix：到期时间（Unix 秒；0 = 无到期信息）。
int32_t nc_set_entitlement(NcEditor* editor, int32_t tier, int32_t lifetime,
                           int64_t expires_at_unix);

/// 读取当前会员层级（0 = Free，1 = Pro；-1 = 句柄为空）。
int32_t nc_get_entitlement(const NcEditor* editor);

/// 查询能力：当前轨道数下是否还能新增轨道（UI 置灰依据；1/0；-1 = 句柄为空）。
/// 按当前会员层级判定（免费版上限 4 条）。
int32_t nc_can_add_track(const NcEditor* editor);

/// 查询能力：给定输出尺寸在当前权益下是否会被降级（1 = 会降级，0 = 不降级，-1 = 错误）。
/// 供导出页在用户选择分辨率时提前提示（文档 3.3 付费墙触发条件）。
int32_t nc_would_clamp_export(const NcEditor* editor, int32_t width, int32_t height);

// ---- AI 检查（文档第 7 部分 4.5：字幕重叠/音频峰值 → 跳转查看 + 全部自动修复）----

/// 执行 AI 检查（只读；不修改工程）。
/// - 返回问题数量（>= 0）；失败返回 -1 并写入 out_error（需 nc_free_string）；
/// - out_report_json：出参（可空）问题清单 JSON（供 UI 列表渲染；字段：
///   type / severity / time_us / entity_id / track_id / message / auto_fixable /
///   measured_value / summary）；需 nc_free_string 释放。
/// 说明：音频类检查需要真实解码器（此构建含 FFmpeg 时自动使用）。
int32_t nc_ai_check(NcEditor* editor, char** out_report_json, char** out_error);

/// 自动修复全部可修复问题（经编辑器命令，可撤销）。
/// 返回修复成功数量（>= 0）；失败返回 -1 并写入 out_error（需 nc_free_string）。
int32_t nc_ai_check_fix_all(NcEditor* editor, char** out_error);

// ---- 代理剪辑（文档第 3 部分「三、代理剪辑（Proxy Editing）」）----

/// 导入检查：判断素材是否需要生成代理（供导入弹窗与自动生成决策）。
/// - asset_id：素材 ID；
/// - out_proxy_width / out_proxy_height：出参（可空）建议代理尺寸；
/// - out_estimated_seconds / out_estimated_bytes：出参（可空）估算耗时/体积；
/// - out_reason：出参（可空）说明文案（需 nc_free_string）；
/// 返回：1 = 建议生成（自动模式下直接生成），0 = 无需生成，-1 = 错误（见 out_error）。
int32_t nc_proxy_check_import(NcEditor* editor, uint64_t asset_id, int32_t* out_proxy_width,
                              int32_t* out_proxy_height, double* out_estimated_seconds,
                              int64_t* out_estimated_bytes, char** out_reason,
                              char** out_error);

/// 写入/更新代理记录（平台层生成完成或失败后调用；线程约束同其他写接口）。
/// - path：代理文件路径（空 = 清除路径）；status：0=none 1=generating 2=ready 3=failed；
/// - width/height/size_bytes：代理实际参数（0 = 未知）；
/// - note：备注（可空）。
int32_t nc_proxy_set_record(NcEditor* editor, uint64_t asset_id, const char* path,
                            int32_t status, int32_t width, int32_t height,
                            int64_t size_bytes, const char* note);

/// 读取代理记录（多个出参可空）。
/// 返回：1 = 有记录（*out_status 有效），0 = 无记录，-1 = 错误。
/// - out_path / out_note：出参（可 NULL）**需 nc_free_string**。
int32_t nc_proxy_get_record(const NcEditor* editor, uint64_t asset_id, int32_t* out_status,
                            int32_t* out_width, int32_t* out_height, int64_t* out_size_bytes,
                            char** out_path, char** out_note);

/// 代理占用统计（设置页「代理文件占用: 1.2GB [清理已导出项目的代理]」）。
/// - out_ready_count / out_generating_count：出参（可空）就绪/生成中数量；
/// - out_total_bytes：出参（可空）就绪代理占用总量。
int32_t nc_proxy_usage(const NcEditor* editor, int32_t* out_ready_count,
                       int32_t* out_generating_count, int64_t* out_total_bytes);

/// 清除代理记录（供「清理代理」；返回被清除的记录数，-1 = 错误）。
/// 说明：core 不触碰文件系统，平台层据记录列表删除文件。
int32_t nc_proxy_clear_records(NcEditor* editor);

/// 生成代理文件（P2 代理模式的核心动作）。
///
/// `generateProxyFrames()` 早就实现了（读原片 → 双线性缩放 → 写代理），
/// 但没有 C ABI —— 于是平台层只能自己拼 MediaReader/MediaWriter，
/// 而它拿不到 FFmpeg 实现。现在由 core 直接驱动转码。
///
/// - asset_id：视频素材（音频素材无意义，会返回 INVALID_ARGUMENT）；
/// - out_path：代理文件路径（**由平台层决定**，core 不碰文件系统）；
/// - quality：0 = 1/2 分辨率（默认）  1 = 1/4；
/// - crf：编码质量（<=0 用默认 28）；
/// - max_frames：最大帧数（0 = 不限；测试/取消保护用）；
/// - progress_cb：进度 0..1，返回 0 取消（可为 NULL）；
/// - out_frames/out_width/out_height：实际产出（可为 NULL）。
///
/// 成功时自动登记为「已就绪」（nc_proxy_get_record 可查到）。
///
/// **注意编码器**：代理默认用 h264，而发布构建里 H.264 只走系统硬件
/// 编码器。设备无硬件编码器时本函数返回 NC_ERROR_UNSUPPORTED ——
/// 平台层应提示「本设备不支持生成代理」，而不是静默失败。
/// 预热预览开头几帧（P2「工程首次打开预热」）。
///
/// 问题：工程刚打开时帧缓存全空，用户第一件事（拖播放头/按播放）
/// 要连续解码合成前几帧，体感是「刚打开特别卡，过一会儿才顺」。
///
/// 做法：同步预渲染开头 N 帧。代价是打开多花几百毫秒，
/// 换来首屏拖动立刻跟手。
///
/// - frame_count：预渲染帧数（<=0 用默认 6；上限 30）；
/// 返回：实际预渲染的帧数（>=0）；失败返回负错误码。
///
/// 已在 nc_project_load 成功后**自动调用**（6 帧），
/// 一般不需要手动调 —— 这里暴露出来是给「用户切到某个时间点前先预热」用。
/// 设置帧缓存字节预算（P1 内存按设备分级）。
///
/// 原来固定 96MB —— 对旗舰机太保守（8/12GB 机型可以给 128MB），
/// 对低端机又太激进（2–3GB 机型会挤压解码器与 WebView）。
///
/// 建议由平台层按 ActivityManager.getMemoryClass 计算：
///   clamp(memoryClass × 30%, 48MB, 128MB)
/// 与 Kotlin 侧 MemoryGuard.frameCacheBudgetBytes() 保持一致。
///
/// bytes 会被夹在 [24MB, 256MB]。返回 NC_OK / 错误码。
int32_t nc_preview_set_cache_budget(NcEditor* editor, int32_t bytes);

/// 读取当前帧缓存预算（字节；句柄为空返回 -1）。
int64_t nc_preview_get_cache_budget(const NcEditor* editor);

int32_t nc_preview_prewarm(NcEditor* editor, int32_t frame_count);

int32_t nc_proxy_generate(NcEditor* editor, uint64_t asset_id, const char* out_path,
                          int32_t quality, int32_t crf, int32_t max_frames,
                          int32_t (*progress_cb)(double), int32_t* out_frames,
                          int32_t* out_width, int32_t* out_height, char** out_error);

// ---- 导出预设 / 资源预估（文档 6.1「导出页 & 快速导出预设库」）----

/// 列举内置预设（供 UI 快速预设列表）。
/// - out_ids：出参（可空）预设 ID 数组；capacity：数组容量；
/// - out_count：出参（可空）实际数量（可大于 capacity，用于查询总数）。
/// 返回 NC_OK。
int32_t nc_export_presets(int32_t* out_ids, int32_t capacity, int32_t* out_count);

/// 读取预设参数（供 UI 展示标签/尺寸）。
/// - preset_id：预设 ID（0..5；非法返回 NC_ERROR_INVALID_ARGUMENT）；
/// - 出参均可空：out_width/out_height/out_fps/out_requires_pro/out_label（需 nc_free_string）。
int32_t nc_export_preset_info(int32_t preset_id, int32_t* out_width, int32_t* out_height,
                              int32_t* out_fps, int32_t* out_requires_pro, char** out_label);

/// 资源预估（文档「📊 资源预估：生成文件大小 / 本地渲染耗时」）。
/// - width/height/fps/duration_us：输出规格与时长；
/// - video_bitrate_mbps：视频码率（<= 0 = 按分辨率推导）；
/// - include_audio：是否含音频（0/1）；
/// - 出参均可空：out_file_size_bytes / out_render_seconds / out_size_text / out_time_text
///   （两个文本出参需 nc_free_string）。
int32_t nc_export_estimate(int32_t width, int32_t height, int32_t fps, int64_t duration_us,
                           double video_bitrate_mbps, int32_t include_audio,
                           int64_t* out_file_size_bytes, double* out_render_seconds,
                           char** out_size_text, char** out_time_text);

/// 组装预设导出配置（含 4K 权益门控）。
/// - preset_id：预设 ID；
/// - 出参均可空：out_width/out_height/out_fps/out_downgraded/out_crf/out_threads/
///   out_preset_name（编码预置名，需 nc_free_string）；
/// - out_warning：出参（可空）降级提示（需 nc_free_string；无降级时为空串）。
int32_t nc_export_setup_preset(NcEditor* editor, int32_t preset_id,
                               int32_t crf, int32_t* out_width,
                               int32_t* out_height, int32_t* out_fps, int32_t* out_downgraded,
                               char** out_preset_name, char** out_warning);

// ---- 口播精剪（文档 7.2「AI成片 → 口播精剪」）----

/// 分析素材语音活动（真实解码 + VAD；供精剪预览与统计展示）。
/// - asset_id：音频/视频素材 ID；
/// - out_speech_us / out_silence_us：出参（可空）有效语音/静音总时长；
/// - out_keep_ratio：出参（可空）保留比（0..1）；
/// - out_segment_count：出参（可空）保留区间数量；
/// - out_note：出参（可空）诊断说明（需 nc_free_string；失败原因为空时给出提示）。
/// 返回：>=0 = 保留区间数量；-1 = 错误（见 out_error）。
int32_t nc_speech_analyze(NcEditor* editor, uint64_t asset_id, int64_t* out_speech_us,
                          int64_t* out_silence_us, double* out_keep_ratio,
                          int32_t* out_segment_count, char** out_note, char** out_error);

/// 落盘口播精剪（真实删静音；一次调用整体可撤销）。
/// - track_index：目标轨道（主序列内）；track_index < 0 时使用首个音频轨；
/// - 返回：>=0 = 插入的片段数；-1 = 错误（见 out_error）；
/// - out_error：出参（可 NULL）错误说明（**需 nc_free_string**）。
int32_t nc_speech_cut_apply(NcEditor* editor, int32_t track_index, char** out_error);

// ---- 蒙版（文档「✂️剪辑 → 蒙版：线性/镜面/圆形/矩形（羽化/反转）」）----

/// 设置片段蒙版。
/// - shape：0=none 1=linear 2=mirror 3=circle 4=rectangle（非法返回错误码）；
/// - center_x/center_y：归一化中心（0..1）；
/// - rotation_degrees：旋转角；width/height/feather/corner_radius：归一化尺寸参数；
/// - invert：是否反转（0/1）。
int32_t nc_set_clip_mask(NcEditor* editor, int32_t track_index, uint64_t clip_id, int32_t shape,
                         double center_x, double center_y, double rotation_degrees,
                         double width, double height, double feather, double corner_radius,
                         int32_t invert);

/// 读取片段蒙版（多个出参可空）。
/// 返回：1 = 已启用蒙版（出参有效），0 = 未启用，-1 = 参数错误。
int32_t nc_get_clip_mask(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                         int32_t* out_shape, double* out_center_x, double* out_center_y,
                         double* out_rotation_degrees, double* out_width, double* out_height,
                         double* out_feather, double* out_corner_radius, int32_t* out_invert);

// ---- 智能抠像 / 色度抠像（文档第 2 部分「🤖AI实验室 → 智能抠像 → 色度抠像(绿幕)」
//      + 权益矩阵「AI智能抠像：基础版 / 高精度版+物品/色度抠像（Pro）」）----

/// 查询色度抠像功能可用性（Pro 门控；fail-closed）。
/// - quality：0 = 基础版 / 1 = 高精度版；
/// - out_quality：出参（可空）生效档位；
/// - out_reason：出参（可空）展示文案（需 nc_free_string；含 🔒 语义）。
/// 返回：1 = 可用；0 = 不可用（弹付费墙）；-1 = 参数错误。
int32_t nc_matting_access(const NcEditor* editor, int32_t quality, int32_t* out_quality,
                          char** out_reason);

/// 设置片段色度抠像（绿幕）。
/// - key_color：键控色字符串（"green"/"blue"/"magenta"/"#RRGGBB"，可空 = 纯绿）；
/// - inner_threshold/outer_threshold：双阈值（0..1；outer > inner；<=0 用默认）；
/// - spill_suppression：溢色抑制强度 0..1（< 0 用默认）；
/// - quality：0 = 基础版 / 1 = 高精度版（档位参数会调整处理强度）；
/// - enabled：0 = 清除抠像，1 = 启用（启用前会做 Pro 门控，不可用返回 NC_ERROR_UNSUPPORTED）。
/// 返回 NC_OK 或错误码。
int32_t nc_set_clip_chroma_key(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                               const char* key_color, double inner_threshold,
                               double outer_threshold, double spill_suppression,
                               int32_t quality, int32_t enabled);

/// 读取片段色度抠像（多个出参可空）。
/// - out_key_color_rgb：出参（可空）键控色；
/// - out_inner/out_outer/out_spill：出参（可空）参数；
/// 返回：1 = 已启用抠像（出参有效），0 = 未启用，-1 = 参数错误。
int32_t nc_get_clip_chroma_key(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                               uint32_t* out_key_color_rgb, double* out_inner,
                               double* out_outer, double* out_spill);

/// 估计片段某帧的抠像前景覆盖率（采样；供 UI 预览「前景约 X%」）。
/// - rgba/width/height：帧数据（平台层从预览管线取）；
/// - key 参数同 nc_set_clip_chroma_key（quality 参与）；
/// 返回覆盖率 0..1；参数错误返回 -1。
double nc_chroma_key_estimate(const uint8_t* rgba, int32_t width, int32_t height,
                              const char* key_color, double inner_threshold,
                              double outer_threshold, double spill_suppression,
                              int32_t quality);

// ---- 画中画混合模式（文档第二段 5.9）----

/// 设置片段的画中画混合模式（多层合成时与下层的混合公式）。
/// - mode：0..15（见 blend_modes.h 的 BlendMode / kBlendModeCount）；
///   0 normal / 1 screen / 2 overlay / 3 darken / 4 hard_light /
///   5 multiply / 6 lighten / 7 color_dodge / 8 color_burn / 9 linear_burn /
///   10 linear_dodge / 11 soft_light / 12 linear_light / 13 pin_light /
///   14 difference / 15 exclusion；
/// - 返回 NC_OK 或错误码（非法 mode → NC_ERROR_INVALID_ARGUMENT）。
/// 说明：混合模式属于工程数据（随 .nclip 持久化；默认 normal 不写文件）。
int32_t nc_set_clip_blend_mode(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                               int32_t mode);

/// 混合模式总数（16，含 normal）。
int32_t nc_blend_mode_count(void);

/// 混合模式名称（mode 0..15；静态字符串，非法返回空串）。
/// 与 nc_set_clip_blend_mode 接受的编号一一对应，UI 列表直接取自这里。
const char* nc_blend_mode_name(int32_t mode);

/// 读取片段的画中画混合模式（0..15；未设置返回 0 = normal）。
/// 返回：0..15 = 模式；-1 = 参数错误。
int32_t nc_get_clip_blend_mode(const NcEditor* editor, int32_t track_index, uint64_t clip_id);

// ---- 画面变换（画中画的位置/大小/旋转；PIP_GESTURE_PLAN.md G2）----
//
// 为什么单独一组而不是扩 nc_insert_keyframe：
// 关键帧表达「随时间变化」，但画中画的静态基准值（如「固定 60% 大小」）
// 必须有地方存 —— ClipAnimation 无曲线时只返回默认值。
// 取值优先级：关键帧 > 静态值 > 默认（见 resolveClipXformValue）。

/// 设置片段画面变换。
/// - enabled：0 = 关闭（完全不影响渲染）；1 = 启用
/// - scale：0.05..10（1.0 = 既有行为）
/// - pos_x/pos_y：归一化 -10..10（0 = 居中；1 = 右移一个画布宽）
/// - rotation_degrees：-3600..3600（正值顺时针）
/// - anchor：0..8 九宫格（4 = 中心）
/// 有限数值越界时钳制到合法范围；非有限值恢复为中性值。
/// 与原值完全相同时不产生撤销步（幂等）。
int32_t nc_set_clip_transform(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                              int32_t enabled, double scale,
                              double pos_x, double pos_y,
                              double rotation_degrees, int32_t anchor);

/// 读取片段画面变换（出参均可空）。
/// 未设置时返回 enabled=0 与默认值（scale=1 / pos=0 / rotation=0 / anchor=4）。
/// 返回 NC_OK；句柄为空或片段不存在返回对应错误码。
int32_t nc_get_clip_transform(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                              int32_t* out_enabled, double* out_scale,
                              double* out_pos_x, double* out_pos_y,
                              double* out_rotation_degrees, int32_t* out_anchor);

/// 清除画面变换（等价于 enabled=0）。独立撤销步 ——
/// 让 UI 的「重置」在撤销栈里显示为重置，而不是「设置画面变换」。
int32_t nc_clear_clip_transform(NcEditor* editor, int32_t track_index, uint64_t clip_id);

// ---- LUT 调色（文档 Part 4-B 第 7 节；UI_BACKLOG P-01）----
//
// 背景：core 层早就有 `lut.h`（.cube 解析 + 三线性插值 + 强度混合）
// 与 `Clip::lutPath/lutStrength`，工程文件也一直在序列化这两个字段，
// 但此前**没有任何渲染路径读它**——也就是说「设置 LUT 不生效」。
// 本组接口补齐 ABI，并让预览/导出真正应用 LUT（见 export_plan/export_executor）。
//
// 约定：
//  - LUT 存**文件路径**不存数据：33³ 表是 107,811 个 double，
//    塞进每个片段会让 .nclip 膨胀到几十 MB 且无法人工编辑；
//  - 路径不存在**不在这里报错**：允许先设路径后放文件（跨机器打开工程也常见）。
//    真正加载失败会在导出统计的 warnings 里出现，不静默吞掉；
//  - 支持 .cube 3D LUT（LUT_3D_SIZE 2..64）；1D LUT 明确拒绝。

/// 设置片段 LUT。
/// - path：.cube 文件路径；传 NULL 或空串 = 清除该片段的 LUT；
/// - strength：0.0 = 原图，1.0 = 完整 LUT（中间线性混合）；
/// - 越界（<0 或 >1）、NaN 一律 NC_ERROR_INVALID_ARGUMENT，且不写入工程；
/// - 轨道锁定时 NC_ERROR_LOCKED；片段不存在 NC_ERROR_NOT_FOUND；
/// - 可撤销（一次操作同时记录路径与强度）。
/// 返回 NC_OK 或错误码。
int32_t nc_set_clip_lut(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                        const char* path, double strength);

/// 读取片段 LUT 设置。
/// - out_path：出参（可空）路径字符串，调用方 nc_free_string 释放；
///   未设置时返回空串（不是 NULL）；
/// - out_strength：出参（可空）强度 0..1；未设置时为 1.0。
/// 返回 NC_OK 或错误码（参数错误 / 片段不存在）。
int32_t nc_get_clip_lut(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                        char** out_path, double* out_strength);

/// 设置片段 RGB 主曲线。每个通道使用扁平 [x0,y0,x1,y1,...] 数组，点数 2..32。
/// 输入/输出均为 [0,1]；输入严格递增，端点必须为 (0,0)/(1,1)。
/// 一次调用对应一条撤销记录。
int32_t nc_set_clip_color_grade(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                                const double* master_xy, int32_t master_count,
                                const double* red_xy, int32_t red_count,
                                const double* green_xy, int32_t green_count,
                                const double* blue_xy, int32_t blue_count);
/// 读取片段 RGB 曲线。每个输出数组容量至少 64 个 double；count 出参返回控制点数。
int32_t nc_get_clip_color_grade(const NcEditor* editor, int32_t track_index, uint64_t clip_id,
                                double* master_xy, int32_t capacity, int32_t* master_count,
                                double* red_xy, int32_t red_capacity, int32_t* red_count,
                                double* green_xy, int32_t green_capacity, int32_t* green_count,
                                double* blue_xy, int32_t blue_capacity, int32_t* blue_count);

/// 校验一个 .cube 文件能否被本库使用（供 UI 导入时即时反馈）。
/// - 成功：*out_size 写 LUT 边长（2..64），*out_title 写文件里的 TITLE（无则空串，
///   需 nc_free_string）；*out_message 写简短说明（可空，需 nc_free_string）。
/// - 失败：返回 NC_ERROR_INVALID_ARGUMENT（文件不存在/格式错误/1D LUT），
///   *out_message 给出具体原因（**不会**只给「调用失败」这种无信息的话）。
/// 说明：只读文件、不改任何工程状态，可在 UI 里逐次调用。
int32_t nc_lut_validate_file(const char* path, int32_t* out_size, char** out_title,
                             char** out_message);

/// 内置 LUT 预设数量（0 = 本版本不内置预设，UI 应直接走「导入 .cube」）。
/// 刻意返回 0 而不是造几个假预设：本库不附带任何 LUT 文件，
/// 假预设会让用户点了没反应。
int32_t nc_lut_preset_count(void);

/// 内置 LUT 预设名称（index 越界返回空串）。
/// 与 nc_lut_preset_count 一致，当前恒为空。
const char* nc_lut_preset_name(int32_t index);

/// 应用内置 LUT 预设到片段。
///
/// - preset_index：0 ~ nc_lut_preset_count()-1（越界返回 OUT_OF_RANGE）；
/// - strength：0..1（0 = 关闭，只是持有一个不生效的 LUT）。
///
/// 实现方式：把 "preset:N" 写入 clip.lutPath，渲染时由
/// `loadCubeLutFile` 识别前缀并生成内存表 —— 这样预览与导出走同一入口，
/// 天然保证「预览 = 导出」。
///
/// 预设是**程序化生成的真实颜色变换**（33³ 查找表），不是 .cube 文件，
/// 因此不需要下载、不占应用体积（懒生成，用户用到哪个才建哪个）。
int32_t nc_lut_preset_apply(NcEditor* editor, int32_t track_index, uint64_t clip_id,
                            int32_t preset_index, double strength, char** out_error);

// ---- AI 模型管理（文档第 5 部分「二、AI模型管理」+ 第 8 部分「模型分发架构」）----

/// 列举内置模型（供 UI「AI 模型管理」页列表）。
/// - out_ids：出参（可空）模型 ID 字符串数组（需逐个 nc_free_string 并释放数组本身）；
///   capacity：数组容量；out_count：出参（可空）实际数量（可大于 capacity 用于查询总数）。
/// - out_ids 为 char** 数组，由库分配；调用方用 nc_free_string_array 释放。
/// 返回 NC_OK。
int32_t nc_model_catalog(char*** out_ids, int32_t capacity, int32_t* out_count);

/// 读取模型目录信息（名称/体积/版本/能力/是否 Pro）。
/// - model_id：模型标识（如 "matting_hq"）；
/// - 出参均可空：out_name/out_description/out_version（需 nc_free_string）、
///   out_size_bytes/out_requires_pro/out_capability（枚举值）。
/// 返回 NC_OK 或 NC_ERROR_NOT_FOUND。
int32_t nc_model_info(const char* model_id, char** out_name, char** out_description,
                      int32_t* out_size_bytes, char** out_version, int32_t* out_requires_pro,
                      int32_t* out_capability);

/// 查询模型状态（0=未下载 1=下载中 2=已安装 3=损坏 4=可更新 5=校验中；-1=参数错误）。
int32_t nc_model_status(const NcEditor* editor, const char* model_id);

/// 查询模型在当前权益下是否可用（1/0；-1 = 参数错误）。
/// 高精度抠像/光流补帧为 Pro 专属；其余能力本地放行（配额由服务端裁决）。
int32_t nc_model_access_allowed(const NcEditor* editor, const char* model_id);

/// 开始下载模型（平台层获取签名 URL 后调用；total_bytes 来自 Content-Length）。
/// 返回 NC_OK 或错误码（状态非法 / 参数非法时不产生副作用）。
int32_t nc_model_download_begin(NcEditor* editor, const char* model_id, int64_t total_bytes,
                                int64_t now_unix);

/// 更新下载进度（单调不减；超出总量钳制）。
int32_t nc_model_download_progress(NcEditor* editor, const char* model_id,
                                   int64_t downloaded_bytes, int64_t now_unix);

/// 暂停下载（断点保留）。
int32_t nc_model_download_pause(NcEditor* editor, const char* model_id, int64_t now_unix);

/// 继续下载（断点保留；平台层用 nc_model_resume_plan 取续传坐标）。
int32_t nc_model_download_resume(NcEditor* editor, const char* model_id, int64_t now_unix);

/// 取消下载（断点保留，支持「[继续下载]」）。
int32_t nc_model_download_cancel(NcEditor* editor, const char* model_id, int64_t now_unix);

/// 下载完成 → 进入校验阶段。
int32_t nc_model_download_finish(NcEditor* editor, const char* model_id, int64_t now_unix);

/// 下载失败（记录原因；断点保留可重试）。
int32_t nc_model_download_fail(NcEditor* editor, const char* model_id, const char* reason,
                               int64_t now_unix);

/// 读取下载状态（供 UI 进度条）。
/// - 出参均可空：out_phase（0..6 枚举）、out_total_bytes、out_downloaded_bytes、
///   out_message（需 nc_free_string）。
/// 返回：1 = 有任务记录，0 = 无记录，-1 = 参数错误。
int32_t nc_model_download_state(const NcEditor* editor, const char* model_id, int32_t* out_phase,
                                int64_t* out_total_bytes, int64_t* out_downloaded_bytes,
                                char** out_message);

/// 获取断点续传坐标（HTTP Range 起点 + AES-CTR 计数器 + 块内丢弃字节数）。
/// - 出参均可空：out_offset_bytes、out_counter（16 字节缓冲）、out_intra_block_skip。
/// 返回 NC_OK；参数非法返回错误码。
int32_t nc_model_resume_plan(const NcEditor* editor, const char* model_id, int64_t downloaded_bytes,
                             int64_t* out_offset_bytes, uint8_t* out_counter,
                             int32_t* out_intra_block_skip);

/// 校验并安装模型（平台层下载完成后调用；真实 SHA-256 校验，失败记入损坏状态）。
/// - ciphertext/size：下载到的密文载荷副本（平台层从文件读入）；
/// - expected_sha256_hex：服务器清单摘要；
/// - out_installed：出参（可空）1 = 校验通过并记录安装，0 = 校验失败；
/// - out_message：出参（可空）结论文案（需 nc_free_string）。
/// 返回：NC_OK = 校验流程正常完成（无论通过与否，见 out_installed）；
///       错误码 = 参数/状态非法。
int32_t nc_model_install(NcEditor* editor, const char* model_id, const uint8_t* ciphertext,
                         int64_t size, const char* path, const char* expected_sha256_hex,
                         int64_t now_unix, int32_t* out_installed, char** out_message);

/// 删除模型记录（供「🗑️」；返回 NC_OK；core 不触碰文件系统，
/// 平台层据 nc_model_info 的路径删除文件）。
int32_t nc_model_remove(NcEditor* editor, const char* model_id);

/// 模型存储统计（文档 5.2「存储：可用45GB/总计128GB」）。
/// - device_total_bytes / device_free_bytes：平台层探测的设备容量；
/// - 出参均可空：out_model_bytes/out_installed_count/out_corrupt_count、
///   out_usage_text/out_model_text（需 nc_free_string）。
int32_t nc_model_storage_stats(const NcEditor* editor, int64_t device_total_bytes,
                               int64_t device_free_bytes, int64_t* out_model_bytes,
                               int32_t* out_installed_count, int32_t* out_corrupt_count,
                               char** out_usage_text, char** out_model_text);

/// 从偏移解密模型载荷（推理前内存解密；支持续传后的部分数据）。
/// - key：32 字节密钥（服务器下发；由平台层内存持有，禁止落盘）；
/// - out_plaintext/out_size：出参（可空）明文缓冲（需 nc_free_buffer 释放）。
/// 返回 NC_OK 或错误码。
int32_t nc_model_decrypt(const char* model_id, const char* version, const uint8_t* key,
                         const uint8_t* ciphertext, int64_t size, int64_t offset,
                         uint8_t** out_plaintext, int64_t* out_size);

/// 释放库分配的内存缓冲（模型解密输出等）。
void nc_free_buffer(uint8_t* buffer);

// ---- 章节自动生成（文档第 7 部分「🧪AI工具 → 章节自动生成：自动检测/手动编辑标题」）----

/// 自动检测章节（真实解码采样 → 场景/静音边界 → 时长约束）。
/// - 参数为 0 表示使用默认值（最短 20s / 最长 300s / 静音 1.5s）；
///   use_scene_detect / use_silence_detect 传 -1 表示默认（都启用）；
///   max_chapters 传 0 表示不限制；
/// - 检测结果缓存在 editor 内，供 nc_chapter_apply 落盘（可先预览再决定）；
/// - out_summary：出参（可空）结论（如「检测到 5 个章节（场景 3 / 静音 1 / 硬切 1…）」），
///   **需 nc_free_string**；
/// - out_note：出参（可空）无结果时的原因说明，**需 nc_free_string**；
/// - out_error：出参（可空）错误说明，**需 nc_free_string**。
/// 返回：检测到的章节数（>= 0；0 = 未检测到）；-1 = 参数错误。
int32_t nc_chapter_detect(NcEditor* editor, double min_chapter_seconds,
                          double max_chapter_seconds, double silence_boundary_seconds,
                          int32_t use_scene_detect, int32_t use_silence_detect,
                          int32_t max_chapters, char** out_summary, char** out_note,
                          char** out_error);

/// 落盘缓存的检测结果（一条撤销事务；重复调用按幂等语义更新既有标记）。
/// 返回：写入的标记数（新增 + 更新）；-1 = 无缓存结果/失败。
/// - out_error：出参（可 NULL）失败原因（**需 nc_free_string**）。
int32_t nc_chapter_apply(NcEditor* editor, char** out_error);

/// 已落盘章节数（由序列章节标记重建）。
int32_t nc_chapter_count(const NcEditor* editor);

/// 读取已落盘章节（out_title 需 nc_free_string）。
int32_t nc_chapter_get(const NcEditor* editor, int32_t index, int64_t* out_start_us,
                       int64_t* out_end_us, char** out_title);

/// 手动编辑章节标题（更新既有章节标记；可撤销）。
/// - out_error：出参（可 NULL）失败原因（**需 nc_free_string**）。
int32_t nc_chapter_rename(NcEditor* editor, int32_t index, const char* new_title,
                          char** out_error);

// ---- 智能成片（多版本）+ 重新生成影响分析（文档第 7 部分 4.1 / 4.4 / 六 / 七）----

/// 参考风格权益门控（Free 不可用 → 弹付费墙；fail-closed）。
/// - out_reason：出参（可空）提示文案（需 nc_free_string）。
/// 返回：1 = 可用；0 = 不可用（付费墙）；-1 = 参数错误。
int32_t nc_reference_style_access(const NcEditor* editor, char** out_reason);

/// 生成版本数门控（Free 固定 1；Pro 1-5）。
/// - requested：用户请求数（<= 0 按 1）；
/// - out_allowed_count：出参（可空）允许的版本数；
/// - out_reason：出参（可空）提示文案（需 nc_free_string）。
/// 返回：1 = 请求可用；0 = 被降级/拒绝（见 out_allowed_count 与 note）；-1 = 参数错误。
int32_t nc_movie_version_access(const NcEditor* editor, int32_t requested,
                                int32_t* out_allowed_count, char** out_reason);

/// 生成多版本成片计划（真实素材剪辑建议；缓存供 apply 消费）。
/// - version_count：生成版本数（1-5；由 nc_movie_version_access 门控）；
/// - pace_factor：剪辑节奏滑块（0..1；0.5 = 忠实参考）；
/// - target_seconds：目标成片时长（秒；<= 0 = 按参考节奏自然长度）；
/// - style_json：参考风格 JSON（{"rhythm":{...},"color":{...}}；见下）；
/// - material_ids/material_seconds：素材 ID 数组与对应可用秒数（真实素材）；
/// - material_count：素材数量；
/// - out_summary：出参（可空）计划摘要（需 nc_free_string）。
/// 返回：可落盘版本数（>= 0）；-1 = 参数错误。
/// 说明：style_json 为简单扁平 JSON（避免引入复杂嵌套解析），字段：
///   {"shotCount":3,"totalSeconds":6,"median":2,"p25":1.5,"p75":3,
///    "average":2,"avgR":0.5,"avgG":0.5,"avgB":0.5,"saturation":0.5,"contrast":0.5}
int32_t nc_smart_movie_plan(NcEditor* editor, int32_t version_count, double pace_factor,
                            double target_seconds, const char* style_json,
                            const uint64_t* material_ids, const double* material_seconds,
                            int32_t material_count, char** out_summary);

/// 落盘已计划的版本（逐版本；某版本失败不影响其它；文档 4.1 失败态）。
/// - track_indexes：目标轨道下标数组（每版本一条空轨道）；
/// - track_count：轨道数量；
/// - out_applied：出参（可空）成功落盘的版本数；
/// - out_failed_json：出参（可空）失败明细 JSON（需 nc_free_string）。
int32_t nc_smart_movie_apply(NcEditor* editor, const int32_t* track_indexes, int32_t track_count,
                             int32_t* out_applied, char** out_failed_json, char** out_error);

/// 重新生成影响分析（文档 4.4「将会丢失 / 将会保留」）。
/// - scope：0 = 整个项目；1 = 当前序列；
/// - out_report_json：出参（可空）报告 JSON（需 nc_free_string）。
int32_t nc_regeneration_impact(const NcEditor* editor, int32_t scope, char** out_report_json);

/// 执行重新生成的清理阶段（保留锁定轨道；一条事务可回退）。
/// - out_cleared_json：出参（可空）结果 JSON（需 nc_free_string）。
int32_t nc_regeneration_clear(NcEditor* editor, int32_t scope, char** out_cleared_json,
                              char** out_error);

/// 清除全部章节标记（一条撤销事务）。
/// - out_error：出参（可 NULL）失败原因（**需 nc_free_string**）。
int32_t nc_chapter_clear(NcEditor* editor, char** out_error);

// ---- 导出队列（文档第 6 部分「二、导出队列管理」+ 第 4 部分「后台导出」）----

/// 入队一个导出任务。参数同 nc_export_run，另加名称/预设。
/// - name：任务展示名（如「春游Vlog」）；
/// - preset_id：导出预设（0 = 自定义，其余见 nc_export_presets）；
/// - include_audio / attach_ai_label / ai_label_text：同 nc_export_run；
/// - out_job_id：出参（可空）任务 ID；
/// - out_error：出参（可空）失败原因（如队列已满，需 nc_free_string）。
/// 返回：NC_OK 或错误码（Unsupported = 队列已满，弹付费墙）。
int32_t nc_export_enqueue(NcEditor* editor, const char* name, const char* out_path,
                          int32_t preset_id, int32_t include_audio,
                          int32_t attach_ai_label, const char* ai_label_text,
                          uint64_t* out_job_id, char** out_error);

/// 查询下一个应执行的任务（调度决策；无 = 返回 0）。
/// - out_job_id：出参（可空）任务 ID；
/// - out_out_path：出参（可空）输出路径（需 nc_free_string）；
/// - out_preset：出参（可空）预设；
/// - out_include_audio/out_attach_ai_label：出参（可空）；
/// - out_ai_label_text：出参（可空）标识文案（需 nc_free_string）。
/// 返回：1 = 有任务；0 = 无；负数 = 参数错误。
int32_t nc_export_poll_next(NcEditor* editor, uint64_t* out_job_id, char** out_out_path,
                            int32_t* out_preset,
                            int32_t* out_include_audio, int32_t* out_attach_ai_label,
                            char** out_ai_label_text);

/// 查询任务状态（out_state 见 ExportJobState 枚举；out_note 需 nc_free_string）。
/// 返回：1 = 找到；0 = 未找到；负数 = 参数错误。
int32_t nc_export_job_state(const NcEditor* editor, uint64_t job_id, int32_t* out_state,
                            double* out_progress, int64_t* out_frames_written, char** out_note);

/// 回填任务进度（仅运行中任务；单调不减）。
int32_t nc_export_job_progress(NcEditor* editor, uint64_t job_id, double progress);

/// 任务状态操作：action 0=开始 / 1=完成 / 2=失败 / 3=暂停 / 4=继续 / 5=移除。
/// - frames_written：action=1 时的输出帧数；
/// - reason：action=2 时的失败原因（可空）；
/// - now_unix：当前时间（Unix 秒）；
/// - out_error：出参（可空）失败原因（需 nc_free_string）。
int32_t nc_export_job_update(NcEditor* editor, uint64_t job_id, int32_t action,
                             int64_t frames_written, const char* reason, int64_t now_unix,
                             char** out_error);

/// 队列摘要（out_queued = 等待中，out_running = 运行中，out_active = 活动总数）。
int32_t nc_export_queue_summary(const NcEditor* editor, int32_t* out_queued,
                                int32_t* out_running, int32_t* out_active);

/// 停止所有活动任务（应用退出时调用）。
void nc_export_queue_cancel_all(NcEditor* editor, int64_t now_unix);

// ---- 媒体离线检测与重新链接（文档第 3 部分「四、媒体离线检测与重新链接」）----

/// 扫描工程素材在线状态（路径存在性 + 摘要校验）。
/// - probe_kind：探测器类型（0 = 无探测器，全部未验证；1 = 用 FFmpeg 探测器，
///   需构建包含 FFmpeg；未来可扩展系统 API 实现）；
/// - out_report_json：出参（可空）报告 JSON（需 nc_free_string）。
///   格式：{"offline":N,"online":M,"items":[{"id":..,"name":..,"path":..,
///          "status":"missing|digest_mismatch|online|unverified","message":..}]}
/// 返回：NC_OK 或错误码。
int32_t nc_media_scan_offline(NcEditor* editor, int32_t probe_kind, char** out_report_json,
                              char** out_error);

/// 把最近一次扫描结果写回工程（设置素材离线标记；不阻塞项目打开）。
/// 返回：被更新的素材数；负数 = 错误。
int32_t nc_media_apply_offline_flags(NcEditor* editor);

/// 重新链接单个素材（手动选择路径）。
/// - new_path：新文件路径；verify_digest：1 = 校验内容摘要（要求素材已记录摘要）；
/// - out_warning：出参（可空）提示（需 nc_free_string）。
int32_t nc_media_relink(NcEditor* editor, uint64_t asset_id, const char* new_path,
                        int32_t verify_digest, char** out_warning, char** out_error);

/// 自动扫描查找离线素材的新位置（按文件名匹配候选目录）。
/// - search_dirs_json：候选目录 JSON 数组（如 ["/a","/b"]）；
/// - out_candidates_json：出参（可空）候选列表 JSON（需 nc_free_string）。
///   格式：[{"asset":..,"fileName":..,"path":..,"digestMatches":true/false}]
int32_t nc_media_find_relink_candidates(NcEditor* editor, const char* search_dirs_json,
                                        char** out_candidates_json, char** out_error);

/// 批量重新链接（mappings_json：[{"asset":..,"path":".."},...]）。
/// - out_relinked：出参（可空）成功数；
/// - out_report_json：出参（可空）明细（需 nc_free_string）。
int32_t nc_media_relink_batch(NcEditor* editor, const char* mappings_json,
                              int32_t* out_relinked, char** out_report_json, char** out_error);

/// 记录素材内容摘要（平台层在导入后计算写入；hex 为 64 位十六进制或空）。
/// - out_error：出参（可 NULL）失败原因（**需 nc_free_string**）。
int32_t nc_media_set_digest(NcEditor* editor, uint64_t asset_id, const char* sha256_hex,
                            char** out_error);

// ---- 隐形水印（文档第 8 部分 3.1「隐形水印（事后追溯）」）----

/// 从账号 ID 计算含水印载荷的账号哈希（SHA-256 前 32 位）。
/// 返回哈希值（0 = 空账号）。
uint32_t nc_watermark_account_hash(const char* account_id);

/// 在导出管线启用隐形水印（Pro 内容溯源；对后续 nc_export_run / 队列任务生效）。
/// - enabled：0 = 关闭；1 = 启用；
/// - account_id：账号标识（可为空 = 匿名）；核心只存哈希，不存原文；
/// - export_sequence：导出序号（每次导出唯一，用于定位批次）；
/// - 说明：容量不足时导出会记警告并跳过（不中断）。
/// 返回 NC_OK 或错误码。
int32_t nc_watermark_set_export(NcEditor* editor, int32_t enabled, const char* account_id,
                                int32_t export_sequence);

/// 检测画面中的隐形水印（平台层把解码帧传入；用于溯源验证）。
/// - rgba/width/height：交错 RGBA8 帧；
/// - out_account_hash/out_export_sequence：出参（可空）恢复的载荷；
/// - out_agreement：出参（可空）比特一致率（0..1）；
/// - out_note：出参（可空）结论（需 nc_free_string）。
/// 返回：1 = 检出有效水印；0 = 未检出；-1 = 参数错误。
int32_t nc_watermark_detect(const uint8_t* rgba, int32_t width, int32_t height,
                            uint32_t* out_account_hash, int32_t* out_export_sequence,
                            double* out_agreement, char** out_note);

// ---- 会员心跳校验（文档第 8 部分「五、会员心跳校验具体流程」）----

/// 心跳处理：把服务端校验结果映射为本地权益状态与分级提示。
/// - server_time_unix / tier / lifetime / expires_at_unix：服务端权威值；
/// - active_devices / device_limit：设备数校验（limit <= 0 = 不判定）；
/// - signature_valid：签名校验（加固 SDK / App Attest 判定结果）；
/// - server_locked：服务端是否下发功能锁定；
/// - message：服务端说明（可空）；
/// - out_verdict：出参（可空）判定（0 正常 / 1 警告 / 2 锁定 / 3 网络错误）；
/// - out_message：出参（可空）展示文案（需 nc_free_string）。
/// 返回 NC_OK 或错误码。
int32_t nc_heartbeat_handle(NcEditor* editor, int64_t server_time_unix, int32_t tier,
                            int32_t lifetime, int64_t expires_at_unix, int32_t active_devices,
                            int32_t device_limit, int32_t signature_valid, int32_t server_locked,
                            const char* message, int32_t* out_verdict, char** out_message);

/// 网络失败时的心跳处理（保持权益不变、不累计异常）。
/// - out_message：出参（可 NULL）提示信息（**需 nc_free_string**）。
int32_t nc_heartbeat_network_error(NcEditor* editor, char** out_message);

/// 查询心跳状态：锁定标志 / 连续异常计数 / 上次校验时间。
int32_t nc_heartbeat_status(const NcEditor* editor, int32_t* out_locked,
                            int32_t* out_warning_count, int64_t* out_last_checked_unix);

/// 周期触发是否到期（文档「每 30 分钟」）。
/// - now_unix：当前时间；interval_seconds：间隔（<= 0 用默认 1800）。
/// 返回：1 = 到期；0 = 未到期；-1 = 参数错误。
int32_t nc_heartbeat_periodic_due(const NcEditor* editor, int64_t now_unix,
                                  int64_t interval_seconds);

/// 解除功能锁定（用户完成账号验证后由平台层调用）。
int32_t nc_heartbeat_clear_lock(NcEditor* editor);

/// 释放字符串数组（nc_model_catalog 的输出）。
void nc_free_string_array(char** items, int32_t count);

// ---- 内存 ----

/// 释放库返回的字符串。
void nc_free_string(char* text);

/// 取上一次调用失败的原因（UTF-8，可能为空字符串）。
///
/// 约定：
///  - **无需释放**，指针在下次失败调用或线程结束前有效；
///  - 返回 NULL 仅当从未失败过；
///  - 成功调用**不清空**该值——只有失败时才覆写，因此读到的总是
///    「最近一次失败」的原因，不会因中途插入成功调用而丢失；
///  - 线程局部：每个线程有独立槽位（与「单 editor 不并发」的约定一致，
///    同时保证多线程调用不同 editor 时互不串扰）。
///
/// 用法：`int32_t rc = nc_set_project_name(e, name);`
///       `if (rc != NC_OK) { const char* why = nc_last_error(); ... }`
const char* nc_last_error(void);

// ---- 剪辑模板（B2-1 ~ B2-4）----
//
// 典型调用顺序：
//   1. nc_template_list(&json, &err)               → UI 显示模板列表
//   2. nc_template_slot_count(tmpl_id)             → 提示"需要几段素材"
//   3. nc_template_apply(editor, tmpl_id, ids, n, &summary, &err)
//
// 素材分配由内核按 B2-2 的打分算法自动决定；若想手工指定，用
// nc_template_apply_slots（slot_index 与 material_id 一一对应）。

/// 列出所有内置模板（JSON 数组）。
/// - out_json：出参（**需 nc_free_string**）每个元素含 id/name/category/
///   slotCount/totalDurationUs/musicHint/coverPath；
/// - out_error：出参（可 NULL）失败原因（**需 nc_free_string**）。
/// 返回 NC_OK 或错误码。
int32_t nc_template_list(char** out_json, char** out_error);

/// 查询模板的槽位数量（用于 UI 提示"此模板需要 5 段素材"）。
/// 返回槽位数；模板不存在返回 -1。
int32_t nc_template_slot_count(const char* template_id);

// ---- 拖放相容性查询（B2-8）----
//
// 用途：UI 在**拖动过程中**实时显示「可放 / 禁止」。不能等用户松手才报错——
// 那时用户已经把素材拖到了错误位置，体验是「操作失败」而不是「不可放」。
//
// 与「尝试插入再回滚」的区别：插入会因重叠/锁定等**与类型无关**的原因失败，
// 无法区分「类型不兼容」和「位置被占」。本查询只看类型。

/// 判定某类素材能否放入某类轨道。
/// - track_type：0=Video / 1=Audio / 2=Subtitle / 3=Adjustment（同 nc_add_track）；
/// - media_type：0=Video / 1=Audio / 2=Image / 3=Unknown（同 nc_import_asset）；
/// 返回：1 = 可放；0 = 类型不兼容；-1 = 参数非法（未知枚举值）。
int32_t nc_track_accepts_media(int32_t track_type, int32_t media_type);

/// 取不相容时的中文原因（供 UI tooltip 显示）。
/// - out_reason：出参（可 NULL）原因文本（**需 nc_free_string**）；
/// - out_error：出参（可 NULL）参数错误原因（**需 nc_free_string**）。
/// 返回：1 = 可放；0 = 不兼容（out_reason 有值）；-1 = 参数非法。
int32_t nc_track_placement_reason(int32_t track_type, int32_t media_type, char** out_reason,
                                  char** out_error);

/// 套用模板（自动填充）。
/// - material_ids / count：候选素材（至少 1 个；内核按打分算法分配到槽位）；
/// - out_summary：出参（可 NULL）结果摘要（**需 nc_free_string**），
///   形如「插入 5 段，添加 2 个转场、3 个特效（使用 2 条轨道）」；
/// - out_error：出参（可 NULL）失败原因（**需 nc_free_string**）。
/// 返回 NC_OK 或错误码。**整次调用可一次撤销。**
int32_t nc_template_apply(NcEditor* editor, const char* template_id,
                          const uint64_t* material_ids, int32_t count, char** out_summary,
                          char** out_error);

/// 套用模板（手工指定槽位 → 素材）。
/// - slot_indices / material_ids / count：三者等长且一一对应；
/// - 未指定的槽位会被跳过（结果摘要里说明）；
/// - out_summary / out_error：同上（**需 nc_free_string**）。
int32_t nc_template_apply_slots(NcEditor* editor, const char* template_id,
                                const int32_t* slot_indices, const uint64_t* material_ids,
                                int32_t count, char** out_summary, char** out_error);

/* ══════════════════════════════════════════════════════════════════════════
   性能埋点（P0）
   ══════════════════════════════════════════════════════════════════════════
   五段计时：0=decode 1=fit 2=effect 3=composite 4=transfer。
   默认关闭，`nc_perf_probe_enable(1)` 或环境变量 `NC_PERF=1` 启用。

   为什么要暴露到 ABI：UI 层需要在设置页/调试面板显示「当前瓶颈在哪一段」，
   否则每次排查都要重新编译带日志的包。 */

/// 启用/关闭埋点。关闭时埋点开销 = 一次 bool 判断。
void nc_perf_probe_enable(int32_t on);
/// 当前是否启用。
int32_t nc_perf_probe_enabled(void);
/// 清空统计。
void nc_perf_probe_reset(void);

/// 取某阶段的统计（毫秒）。
/// - stage：0..4，越界返回 NC_ERROR_OUT_OF_RANGE
/// - 任一 out 指针可为 NULL
/// - out_count：累计样本数（不是环形缓冲里的数量）
int32_t nc_perf_probe_get(int32_t stage, double* out_avg_ms, double* out_p99_ms,
                          double* out_max_ms, uint64_t* out_count);

/// 阶段名（"decode" / "fit" / ...）。返回静态字符串，**不需要** nc_free_string。
const char* nc_perf_stage_name(int32_t stage);

/* ══════════════════════════════════════════════════════════════════════════
   崩溃捕获（§8.1 第 3 条）
   ══════════════════════════════════════════════════════════════════════════ */

/// 安装崩溃处理器（SIGSEGV/SIGABRT/SIGFPE/SIGBUS/SIGILL）。
/// - crash_dir：日志目录（必须已存在且可写）；NULL = 当前工作目录
/// - 返回 1 = 成功，0 = 失败
/// 幂等：重复调用只安装一次。
int32_t nc_install_crash_handler(const char* crash_dir);

/// 崩溃日志路径（静态字符串，**不需要** nc_free_string）。
/// 未安装时返回空串。
const char* nc_crash_log_path(void);

/* ══════════════════════════════════════════════════════════════════════════
   内存压力响应（§8.2 第 11 条）
   ══════════════════════════════════════════════════════════════════════════
   触发时机：Android `onTrimMemory(TRIM_MEMORY_RUNNING_LOW)` 等回调。

   为什么这很重要：那是系统在**杀进程之前**给的最后一次机会。
   不响应就是「闪退」；响应了最多是「重算一帧」，用户几乎无感。 */

/// 按内存压力等级释放缓存。
/// - level 0 = 轻微压力：只清帧缓存（可重算）
/// - level 1 = 中等：额外释放解码器（下次要重新 open，代价较高）
/// - level 2 = 严重：额外清空 LUT / 缩略图等所有可重建缓存
///
/// 返回释放的估算字节数（仅供日志，不保证精确）。
/// **不会**释放用户数据 —— 工程内容、编辑历史全部保留。
uint64_t nc_release_memory(NcEditor* editor, int32_t level);

/* ══════════════════════════════════════════════════════════════════════════
   预览质量（§8.3.1）
   ══════════════════════════════════════════════════════════════════════════ */

/// 暂停/单帧刷新时回到全质量。返回 1 = 发生了改变，0 = 本来就是全质量。
///
/// **平台层必须在一帧渲染完成后调用** —— 播放循环里不能调，
/// 否则会每帧都清缓存。
int32_t nc_preview_reset_full_quality(NcEditor* editor);

/// 当前是否处于降级预览（1 = 是）。供 UI 显示「流畅预览」角标。
int32_t nc_preview_is_degraded(NcEditor* editor);

/// 允许的最小 scale（短边 720px 对应的值）。返回 0.0 表示无法计算。
double nc_preview_min_scale(NcEditor* editor);

/* ══════════════════════════════════════════════════════════════════════════
   HDR 检测（§8.7）
   ══════════════════════════════════════════════════════════════════════════ */

/// 查询素材是否为 HDR（PQ / HLG / BT.2020）。
/// 返回 1 = HDR，0 = SDR，-1 = 参数错误 / 素材未探测。
///
/// **为什么单独一个接口而不是改 nc_asset_get**：
/// 给 nc_asset_get 加参数会破坏既有 ABI（所有调用方签名都要改），
/// 而 HDR 只是提示信息，不是核心路径。新增函数零风险。
int32_t nc_asset_is_hdr(const NcEditor* editor, uint64_t asset_id);

#ifdef __cplusplus
}  // extern "C"
#endif
