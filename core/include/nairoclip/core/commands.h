#pragma once

#include "nairoclip/core/command.h"
#include "nairoclip/core/animation.h"
#include "nairoclip/core/transition_types.h"
#include "nairoclip/core/mask.h"
/* 显式包含：SetClipShakeCommand 的成员按值持有 ShakeParams。
   虽然 track.h → clip.h 会间接带进来，但「靠别人捎带」在头文件重排时
   会突然断掉，这里按直接依赖写清楚。 */
#include "nairoclip/core/shake_effect.h"
#include "nairoclip/core/xform.h"
#include "nairoclip/core/canvas.h"
#include "nairoclip/core/track.h"
#include "nairoclip/core/text_content.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace nairoclip {
namespace core {

/// 片段内容类型与轨道类型的相容性判定（B0-7）。
///
/// 为什么必须校验：轨道类型决定**渲染与混音语义**——
///   · 音频片段进视频轨 → 预览取不到画面帧（黑屏），用户以为「素材坏了」；
///   · 图片进音频轨 → 混音器拿到静态图，读不出 PCM（静音/未定义）；
///   · 字幕轨只承载 SubtitleEvent（不走 Clip），任何 Clip 都不合法。
///
/// **为什么把它公开（B2-8）**：UI 需要在**拖动过程中**实时显示「可放/禁止」，
/// 而不是等用户松手才报错。为此必须能在不构造 Clip、不尝试插入的前提下
/// 查询相容性。`validateClipPlacement` 做不到这点——它要求完整 Clip 且会
/// 因重叠/锁定等原因失败，无法区分「类型不兼容」与「位置被占」。
enum class PlacementCompat {
    Allowed,                 ///< 类型相容
    AllowedBecauseUnknown,   ///< 素材类型未知（未 probe）→ 宽容放行
    Rejected,                ///< 类型不兼容
};

/// 判定 `mediaType` 的片段能否放入 `trackType` 的轨道。
///
/// 相容表：
/// | 轨道类型 | 接受 | 拒绝 |
/// |---|---|---|
/// | Video | 视频 / 图片 | 音频（会黑屏）|
/// | Audio | 音频 / **视频**（取声音） | 图片（无声可读）|
/// | Subtitle | 无 | 全部（字幕走 SubtitleEvent）|
/// | Adjustment | 无 | 全部（见 B2-6 渲染限制）|
PlacementCompat trackAcceptsClipType(TrackType trackType, MediaType mediaType);

/// 轨道类型的中文名（用于错误消息与 UI）。未知返回「轨道」。
const char* trackTypeLabel(TrackType t);

/// 素材类型的中文名（用于错误消息与 UI）。未知返回「未知类型」。
const char* mediaTypeLabel(MediaType t);

/// 通用校验：clip 放入 track 是否合法（重叠、锁定、素材范围、参数、轨道类型）。
/// ignoreClipId 用于「修改自身」场景（忽略与自己的重叠检查）。
Result validateClipPlacement(const Project& project, const Track& track, const Clip& clip,
                             ClipId ignoreClipId = ClipId{});

/// 添加轨道（trackId 由调用方预分配，保证 redo 确定性）。
class AddTrackCommand : public Command {
public:
    AddTrackCommand(SequenceId sequenceId, TrackId trackId, TrackType type, std::string trackName);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "添加轨道"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    TrackType type_;
    std::string trackName_;
};

/// 删除轨道（含其中片段；快照保存，可完整还原）。
class RemoveTrackCommand : public Command {
public:
    RemoveTrackCommand(SequenceId sequenceId, TrackId trackId);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "删除轨道"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    std::optional<Track> removedTrack_;
    std::optional<std::size_t> removedIndex_;
};

/// 移动轨道到指定位置（B2-5）。
///
/// 为什么需要：视频轨的上下顺序决定遮挡关系（上层盖下层）。不能重排
/// 意味着用户建错顺序后只能删了重建。
///
/// 校验：newIndex 必须在 [0, tracks.size()-1]；被移动轨道不得锁定。
/// 跨类型重排允许——顺序只影响渲染层级，不改变轨道语义。
///
/// **轨道组联动（B2-7）**：被移动的轨道若属于某个轨道组，则整组一起搬。
/// 组内成员的**相对顺序保持不变**，且组在序列中占据的位置以「被拖动的
/// 那条轨道的新位置」为锚点。这样用户拖组内任意一条，搬的都是整个组，
/// 不会出现「组被打散」的状态。
///
/// 为什么不对组内其他成员做锁定校验：组的语义是「联动」，若因某成员
/// 被锁就整组拒绝，用户会看到「拖不动但不知道哪条锁了」。这里改为
/// 只校验被拖动的那一条（与 UI 的落手点一致），组内其它成员随组移动。
class MoveTrackCommand : public Command {
public:
    MoveTrackCommand(SequenceId sequenceId, TrackId trackId, int newIndex);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "移动轨道"; }

    /// 连续拖动同一条轨道时合并为一次历史（与 moveClip 的手势语义一致）。
    /// 否则逐像素拖动会塞满撤销栈。
    bool canMergeWith(const Command& other) const override;
    void mergeFrom(const Command& other) override;

    /// 移到当前所在位置不改动顺序，不该产生历史。
    bool isNoOp(const Project& project) const override;

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    int newIndex_;
    /// 首次 apply 前的完整轨道顺序快照（按 id）。
    ///
    /// 为什么存整份顺序而不是「oldIndex + moved」：组联动会同时搬多条，
    /// 逐条记录各自旧索引在 revert 时容易互相干扰（先还原 A 会让 B 的
    /// 旧索引失效）。直接还原整份顺序最稳，且组规模远小于轨道总数。
    std::optional<std::vector<TrackId>> beforeOrder_;
    /// 首次 apply 时记录参与移动的轨道 id（含组内全部成员），供 merge 使用。
    std::vector<TrackId> movingIds_;
};

/// 设置轨道显示高度与折叠状态（B2-10）。
///
/// 视图状态也要可撤销：拖动调高时用户可能想撤回某次调整，
/// 与其它编辑操作保持一致的撤销语义。
class SetTrackHeightCommand : public Command {
public:
    SetTrackHeightCommand(SequenceId sequenceId, TrackId trackId, int heightPx, bool collapsed);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return collapsed_ ? "折叠轨道" : "调整轨道高度"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    int heightPx_;
    bool collapsed_;
    std::optional<int> oldHeight_;
    std::optional<bool> oldCollapsed_;
};

/// 设置调整图层的内容（B2-6）。
///
/// 调整图层没有片段，效果与 LUT 直接挂在轨道上（Track::adjustmentEffects /
/// adjustmentLutPath）。为保持与其它编辑一致，这里走命令栈：
/// 撤销后必须回到改动前的完整状态，所以 apply 时整份快照，
/// 而不是只记「差量」——效果栈是顺序敏感的容器，差量恢复容易出错。
class SetAdjustmentCommand : public Command {
public:
    SetAdjustmentCommand(SequenceId sequenceId, TrackId trackId, EffectStack effects,
                         std::string lutPath, double lutStrength);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "调整图层"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    EffectStack effects_;
    std::string lutPath_;
    double lutStrength_;
    // 快照（首次 apply 时记录）
    std::optional<EffectStack> oldEffects_;
    std::optional<std::string> oldLutPath_;
    std::optional<double> oldLutStrength_;
};

/// 创建轨道组（B2-7）。
///
/// 校验：group 必须非空、成员都存在、且成员不能已属于其它组
/// （一条轨道只能属于一个组，否则静音联动会有两个组抢同一条轨）。
class CreateTrackGroupCommand : public Command {
public:
    CreateTrackGroupCommand(SequenceId sequenceId, TrackGroup group);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "创建轨道组"; }

private:
    SequenceId sequenceId_;
    TrackGroup group_;
};

/// 解散轨道组（B2-7）。快照保存，可撤销还原成组。
class RemoveTrackGroupCommand : public Command {
public:
    RemoveTrackGroupCommand(SequenceId sequenceId, TrackGroupId groupId);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "解散轨道组"; }

private:
    SequenceId sequenceId_;
    TrackGroupId groupId_;
    std::optional<TrackGroup> removed_;
    std::optional<std::size_t> removedIndex_;
};

/// 组内联动静音/隐藏/锁定（B2-7）。
///
/// 为什么是「联动」而不是逐条设置：组的存在意义就是一次操作多条轨。
/// 逐条调用会让撤销栈出现 N 条记录，用户按一次「撤销」只还原一条，
/// 观感是「撤销坏了」。
class SetTrackGroupFlagCommand : public Command {
public:
    /// 可联动的标志位。
    enum class Flag { Muted, Hidden, Locked };
    SetTrackGroupFlagCommand(SequenceId sequenceId, TrackGroupId groupId, Flag flag, bool value);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override;

private:
    SequenceId sequenceId_;
    TrackGroupId groupId_;
    Flag flag_;
    bool value_;
    /// 每个成员的原值（按 group.tracks 顺序），用于精确还原。
    std::optional<std::vector<bool>> oldValues_;
};

/// 插入片段。
class InsertClipCommand : public Command {
public:
    InsertClipCommand(SequenceId sequenceId, TrackId trackId, Clip clip);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "添加片段"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    Clip clip_;
};

/// 删除片段（快照保存，可完整还原）。
class RemoveClipCommand : public Command {
public:
    RemoveClipCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "删除片段"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    std::optional<Clip> removedClip_;
    std::optional<std::size_t> removedIndex_;
};

/// 修改单个片段（移动 / 裁剪 / 变速等统一走此命令）。
class SetClipCommand : public Command {
public:
    SetClipCommand(SequenceId sequenceId, TrackId trackId, Clip after, std::string actionName);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return actionName_; }

    /// 同片段 + 同操作名 + 当前值等于对方目标值 → 可合并（连续拖动/微调）。
    bool canMergeWith(const Command& other) const override;
    /// 吸收后续命令的目标状态（before_ 保持不变，撤销回到手势起点）。
    void mergeFrom(const Command& other) override;

    /// 供编辑器包装类访问（合并判定需要）。
    ClipId clipId() const { return after_.id; }
    const std::string& actionName() const { return actionName_; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    Clip after_;
    std::string actionName_;
    std::optional<Clip> before_;
};

/// 在指定时刻分割片段：左半保留原 ID，右半使用预分配 ID。
class SplitClipCommand : public Command {
public:
    SplitClipCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId, const Time& at,
                     ClipId rightClipId);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "分割片段"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    Time at_;
    ClipId rightClipId_;
    std::optional<Clip> original_;
};
/// 跨轨移动片段：从 (fromTrack) 删除并插入到 (toTrack) 的指定起点。
/// 校验：目标轨道存在且未锁定、片段类型兼容（视频片段 → 视频/特效轨，
/// 音频片段 → 音频轨由调用方素材类型判断）、目标区间不重叠、
/// 源/目标轨道相同时退化为普通移动。
class MoveClipToTrackCommand : public Command {
public:
    MoveClipToTrackCommand(SequenceId sequenceId, TrackId fromTrack, TrackId toTrack,
                           ClipId clipId, const Time& newStart);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "跨轨移动"; }

private:
    SequenceId sequenceId_;
    TrackId fromTrack_;
    TrackId toTrack_;
    ClipId clipId_;
    Time newStart_;
    std::optional<Clip> movedClip_;  // apply 时的源快照（含原参数）
    std::optional<std::size_t> removedIndex_;
};


/// 添加/更新字幕（新增或替换；撤销时恢复旧值或删除）。
class UpsertSubtitleCommand : public Command {
public:
    UpsertSubtitleCommand(SequenceId sequenceId, SubtitleCue cue);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "添加字幕"; }

private:
    SequenceId sequenceId_;
    SubtitleCue cue_;
    bool isReplace_ = false;
    SubtitleCue previous_;  // 替换时的旧值快照
};

/// 删除字幕。
class RemoveSubtitleCommand : public Command {
public:
    RemoveSubtitleCommand(SequenceId sequenceId, SubtitleId subtitleId);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "删除字幕"; }

private:
    SequenceId sequenceId_;
    SubtitleId subtitleId_;
    std::optional<SubtitleCue> removed_;  // apply 时快照
};


/// 新增转场（校验通过后追加到轨道转场列表）。
class AddTransitionCommand : public Command {
public:
    AddTransitionCommand(SequenceId sequenceId, TrackId trackId, Transition transition);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "添加转场"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    Transition transition_;
};

/// 删除转场。
class RemoveTransitionCommand : public Command {
public:
    RemoveTransitionCommand(SequenceId sequenceId, TrackId trackId, TransitionId transitionId);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "删除转场"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    TransitionId transitionId_;
    std::optional<Transition> removed_;
};

class SetAdjacentTransitionCommand : public Command {
public:
    SetAdjacentTransitionCommand(SequenceId sequenceId, TrackId trackId, Transition transition, bool remove);
    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "设置转场"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    Transition transition_;
    bool remove_;
    std::optional<Transition> before_;
};


/// 插入/更新片段动画关键帧。
class InsertKeyframeCommand : public Command {
public:
    InsertKeyframeCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId,
                          ClipProperty property, Keyframe keyframe);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "添加关键帧"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    ClipProperty property_;
    Keyframe keyframe_;
    bool isReplace_ = false;
    Keyframe previous_;  // 替换时的旧值快照
};

/// 删除片段动画关键帧。
class RemoveKeyframeCommand : public Command {
public:
    RemoveKeyframeCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId,
                          ClipProperty property, Time at);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "删除关键帧"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    ClipProperty property_;
    Time at_;
    std::optional<Keyframe> removed_;
};


/// 波纹删除：删除片段，并将轨道上后续片段整体前移（填补空缺）。
/// 支持批量（同一轨道多个片段：按 start 降序依次处理）。
class RippleDeleteCommand : public Command {
public:
    RippleDeleteCommand(SequenceId sequenceId, TrackId trackId, std::vector<ClipId> clipIds);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "波纹删除"; }

private:
    struct RemovedClip {
        Clip clip;
        std::size_t originalIndex = 0;
    };
    SequenceId sequenceId_;
    TrackId trackId_;
    std::vector<ClipId> clipIds_;  // apply 前按 start 降序排序
    std::vector<RemovedClip> removed_;  // 快照（供 revert）
};

/// 插入编辑：在指定时刻插入片段，并将该时刻之后的重叠片段整体后移。
/// 语义：所有 start >= at 的片段后移 insertedDuration；
/// 跨越 at 的片段先分割，右半部分与后续片段一起后移。
class InsertEditCommand : public Command {
public:
    InsertEditCommand(SequenceId sequenceId, TrackId trackId, Clip clip, const Time& at,
                      ClipId rightHalfId);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "插入编辑"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    Clip clip_;
    Time at_;
    ClipId rightHalfId_;  // 跨时刻片段被分割后右半的新 ID
    // revert 快照
    std::vector<Clip> beforeClips_;
};


/// 修改轨道属性（重命名/锁定/静音/隐藏）。
class SetTrackCommand : public Command {
public:
    /// 属性字段选择（单字段修改，可组合扩展）。
    enum class Field { Name, Locked, Muted, Hidden, AutoDuck, Solo, Gain, SeqMasterGain };

    SetTrackCommand(SequenceId sequenceId, TrackId trackId, Field field, std::string nameValue,
                    bool boolValue, std::string actionName);
    /// 自动闪避专用构造（Field::AutoDuck）。
    SetTrackCommand(SequenceId sequenceId, TrackId trackId, const AutoDuckSettings& duckSettings,
                    std::string actionName);
    /// 增益专用构造（Field::Solo / Field::Gain：轨道级混音台控制）。
    SetTrackCommand(SequenceId sequenceId, TrackId trackId, Field field, double gainValue,
                    std::string actionName);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return actionName_; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    Field field_;
    std::string nameValue_;
    bool boolValue_ = false;
    double gainValue_ = 0.0;
    std::string actionName_;
    /// 自动闪避设置（Field::AutoDuck 时有效）。
    AutoDuckSettings duckSettings_;
    // 快照
    std::optional<std::string> beforeName_;
    std::optional<bool> beforeBool_;
    std::optional<double> beforeGain_;
    std::optional<AutoDuckSettings> beforeDuck_;
};


/// 音画分离：在音频轨创建与视频片段同时间的音频片段。
/// 音频片段引用同一素材（真实实现按音频流读取）。
class DetachAudioCommand : public Command {
public:
    DetachAudioCommand(SequenceId sequenceId, TrackId videoTrackId, ClipId videoClipId,
                       TrackId audioTrackId, ClipId newAudioClipId);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "音画分离"; }

private:
    SequenceId sequenceId_;
    TrackId videoTrackId_;
    ClipId videoClipId_;
    TrackId audioTrackId_;
    ClipId newAudioClipId_;
    std::optional<Clip> created_;  // apply 时生成的音频片段快照
};


/// 添加/更新标记。
class UpsertMarkerCommand : public Command {
public:
    UpsertMarkerCommand(SequenceId sequenceId, Marker marker);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "添加标记"; }

private:
    SequenceId sequenceId_;
    Marker marker_;
    bool isReplace_ = false;
    Marker previous_;
};

/// 删除标记。
class RemoveMarkerCommand : public Command {
public:
    RemoveMarkerCommand(SequenceId sequenceId, MarkerId markerId);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "删除标记"; }

private:
    SequenceId sequenceId_;
    MarkerId markerId_;
    std::optional<Marker> removed_;
};


/// 设置片段音频属性（增益 / 淡入 / 淡出）。
class SetClipAudioCommand : public Command {
public:
    SetClipAudioCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId,
                        double gainDb, const Time& fadeIn, const Time& fadeOut,
                        std::string actionName);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return actionName_; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    double gainDb_ = 0.0;
    Time fadeIn_;
    Time fadeOut_;
    std::string actionName_;
    struct Snapshot {
        double gainDb = 0.0;
        Time fadeIn;
        Time fadeOut;
    };
    std::optional<Snapshot> before_;
};

/// 设置片段降噪强度（文档「🎵音频 → 降噪 → 开关/强度(弱中强)」）。
class SetClipDenoiseCommand : public Command {
public:
    SetClipDenoiseCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId,
                          DenoiseStrength strength);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override;

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    DenoiseStrength strength_ = DenoiseStrength::Off;
    std::optional<DenoiseStrength> before_;
};

/// 设置片段启用/禁用（文档「剪辑」片段开关）。
class SetClipEnabledCommand : public Command {
public:
    SetClipEnabledCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId, bool enabled);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return enabled_ ? "启用片段" : "禁用片段"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    bool enabled_ = true;
    std::optional<bool> before_;
};

/// 设置片段倒放（文档「✂️剪辑 → 倒放」）。
class SetClipReversedCommand : public Command {
public:
    SetClipReversedCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId, bool reversed);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return reversed_ ? "倒放片段" : "取消倒放"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    bool reversed_ = false;
    std::optional<bool> before_;
};

/// 设置片段透明度（文档「✂️剪辑 → 不透明度」）。
/// 语义：写入动画通道 Opacity 的整段静态值（清除该通道关键帧）。
class SetClipOpacityCommand : public Command {
public:
    SetClipOpacityCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId, double opacity);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "调整不透明度"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    double opacity_ = 1.0;
    /// 快照：原通道关键帧（nullopt = 原本无曲线）。
    std::optional<KeyframeTrack> beforeCurve_;
};

/// 修改文本片段的内容（§4.6 文本素材化）。
///
/// 快照语义：保存改动前的整个 TextContent（而不只是 text 字段）——
/// 文本的正文与样式是「同一份数据」，分开快照在 revert 时容易漏字段。
class SetClipTextCommand : public Command {
public:
    SetClipTextCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId,
                       TextContent content);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "修改文本"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    TextContent after_;
    std::optional<TextContent> before_;
};

/// 设置片段滤镜（文档 Part 4-B 第 7 节「滤镜」；14 风格 + 强度 0..100）。
/// 设置片段摇晃（B1-5 / B2-3）。整组参数一次写入，可撤销。
///
/// 为什么参数不走 EffectStack：`Effect` 只有单个 `double value`，
/// 装不下「轨迹+振幅+频率+种子+衰减+相位」六维（见 clip.h 的说明）。
class SetClipShakeCommand : public Command {
public:
    SetClipShakeCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId,
                        ShakeParams params);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "调整摇晃"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    ShakeParams params_;
    /// 首次 apply 前的快照；撤销时原样写回，不做逐字段推算。
    ShakeParams before_{};
    bool hasBefore_ = false;
};

/// 设置片段几何变换槽（「转换」8 项）。整槽替换，可撤销。
///
/// 为什么参数不走 EffectStack：与摇晃同理 —— `Effect` 只有单个 `double value`，
/// 装不下「轴/列/行/间隙/锚点/种子/轨迹/周期/边缘」九维。
class SetClipXformCommand : public Command {
public:
    SetClipXformCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId,
                        XformKind kind, XformParams params);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override;

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    XformKind kind_;
    XformParams params_;
    /// 首次 apply 前的快照；撤销时原样写回，不做逐字段推算。
    XformParams before_{};
    bool hasBefore_ = false;
};

class SetClipFilterCommand : public Command {
public:
    SetClipFilterCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId,
                         FilterStyle style, double intensity);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override;

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    FilterStyle style_ = FilterStyle::None;
    double intensity_ = 80.0;
    struct Snapshot {
        FilterStyle style = FilterStyle::None;
        double intensity = 80.0;
    };
    std::optional<Snapshot> before_;
};

/// 设置片段背景填充（文档 Part 4-C 第 11 节「背景」；三 Tab 互斥）。
class SetClipBackgroundCommand : public Command {
public:
    SetClipBackgroundCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId,
                             BackgroundMode mode, std::uint32_t rgba, double intensity);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override;

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    BackgroundMode mode_ = BackgroundMode::None;
    std::uint32_t rgba_ = 0x000000FF;
    double intensity_ = 50.0;
    struct Snapshot {
        BackgroundMode mode = BackgroundMode::None;
        std::uint32_t rgba = 0x000000FF;
        double intensity = 50.0;
    };
    std::optional<Snapshot> before_;
};


/// 整体替换片段的效果栈（用于「一键预设」这类组合操作）。
///
/// 为什么需要它（而不是循环调 AddEffectCommand）：
/// 一键预设会一次加 3~5 个特效 + 速度曲线 + LUT。逐个提交会让
/// 撤销栈里出现 5 条记录，用户按一次撤销只退掉最后一个特效 ——
/// 「一键组合」必须能一键撤销。整栈替换天然满足这一点。
class SetClipEffectsCommand : public Command {
public:
    SetClipEffectsCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId,
                          EffectStack effects);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "应用预设特效"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    EffectStack after_;
    std::optional<EffectStack> before_;
};

/// 添加/更新片段特效。
class AddEffectCommand : public Command {
public:
    AddEffectCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId, Effect effect);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "添加特效"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    Effect effect_;
    bool isReplace_ = false;
    Effect previous_;
};

/// 删除片段特效。
class RemoveEffectCommand : public Command {
public:
    RemoveEffectCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId, EffectId effectId);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "删除特效"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    EffectId effectId_;
    std::optional<Effect> removed_;
    std::optional<std::size_t> removedIndex_;
};


/// 调整特效在栈中的顺序（顺序影响渲染结果：模糊→锐化 ≠ 锐化→模糊）。
///
/// 为什么用「from/to 下标」而不是「上移/下移」：
///   上移/下移是相对的，撤销时要反着再移一次，嵌套撤销容易错位；
///   记住具体下标，revert 时直接移回原位，语义唯一。
class MoveEffectCommand : public Command {
public:
    MoveEffectCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId, EffectId effectId,
                      std::size_t fromIndex, std::size_t toIndex);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "调整特效顺序"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    EffectId effectId_;
    std::size_t fromIndex_;
    std::size_t toIndex_;
};

/// 导入素材（进入撤销栈）。
class ImportAssetCommand : public Command {
public:
    ImportAssetCommand(AssetId assetId, MediaAsset asset);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "导入素材"; }

private:
    AssetId assetId_;
    MediaAsset asset_;
    bool hadSnapshot_ = false;
};

/// 重排素材顺序（B2-9 素材区拖动排序）。
///
/// 为什么用命令而不是直接改 vector：素材顺序是**持久化**的（assets 数组顺序
/// 即显示顺序，序列化按数组顺序写），用户整理过的顺序属于工程内容，
/// 必须能撤销。拖动排序时误放一格却无法撤销，是很糟的体验。
///
/// 语义：把 fromIndex 处的素材移动到 toIndex（**移动后**的位置）。
/// 负索引/越界一律拒绝，不静默截断 —— 静默截断会让 UI 的落点提示与实际
/// 结果不一致。
class ReorderAssetsCommand : public Command {
public:
    ReorderAssetsCommand(int fromIndex, int toIndex);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "调整素材顺序"; }
    /// 原地移动（from == to）不改动任何数据，不该产生历史。
    bool isNoOp(const Project& project) const override;

private:
    int fromIndex_;
    int toIndex_;
    /// 首次 apply 时记录，供 revert 精确还原（不做逆运算，避免边界推导出错）。
    std::optional<AssetId> movedId_;
};

/// 删除素材（排除被引用？由编辑器层校验；本命令只负责数据结构）。
class RemoveAssetCommand : public Command {
public:
    RemoveAssetCommand(AssetId assetId);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "删除素材"; }

private:
    AssetId assetId_;
    std::optional<MediaAsset> removed_;
    std::optional<std::size_t> removedIndex_;
};

/// ---------------------------------------------------------------------------
/// 重新链接素材（文档第 3 部分「四、媒体离线检测与重新链接」）
/// ---------------------------------------------------------------------------
/// 语义：写入新路径 + 清除离线标记（可选写入新摘要）；
/// 快照保存原素材字段，revert 完整还原（含离线标记与摘要）。
class RelinkAssetCommand : public Command {
public:
    /// - newDigest：空 = 保留原摘要不变（不做摘要覆盖）。
    RelinkAssetCommand(AssetId assetId, std::string newPath, std::string newDigest);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "重新链接素材"; }

private:
    AssetId assetId_;
    std::string newPath_;
    std::string newDigest_;
    std::optional<MediaAsset> previous_;
};

/// ---------------------------------------------------------------------------
/// 设置片段蒙版（文档「✂️剪辑 → 蒙版：线性/镜面/圆形/矩形（羽化/反转）」）
/// ---------------------------------------------------------------------------
class SetClipMaskCommand : public Command {
public:
    SetClipMaskCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId, Mask mask);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "设置蒙版"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    Mask mask_;
    std::optional<Mask> beforeMask_;
    std::optional<bool> beforeHasMask_;
};

/// ---------------------------------------------------------------------------
/// 设置片段色度抠像（文档「🤖AI实验室 → 智能抠像 → 色度抠像(绿幕)」）
/// ---------------------------------------------------------------------------
class SetClipChromaKeyCommand : public Command {
public:
    SetClipChromaKeyCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId,
                            ChromaKey chromaKey);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "应用智能抠像"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    ChromaKey chromaKey_;
    std::optional<ChromaKey> beforeChromaKey_;
    std::optional<bool> beforeHasChromaKey_;
};

/// ---------------------------------------------------------------------------
/// 清除片段色度抠像（关闭开关；与蒙版 shape=None 的清除语义对称）
/// ---------------------------------------------------------------------------
class ClearClipChromaKeyCommand : public Command {
public:
    ClearClipChromaKeyCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "清除智能抠像"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    std::optional<bool> beforeHasChromaKey_;
};

/// ---------------------------------------------------------------------------
/// 设置片段画中画混合模式（文档第二段 5.9）
/// ---------------------------------------------------------------------------
class SetClipBlendModeCommand : public Command {
public:
    SetClipBlendModeCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId,
                            BlendMode mode);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "设置画中画混合模式"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    BlendMode mode_;
    std::optional<BlendMode> beforeMode_;
};

/// ---------------------------------------------------------------------------
/// 设置片段画面变换（PIP_GESTURE_PLAN.md G2）
/// ---------------------------------------------------------------------------
/// 语义：把片段的 transform（缩放/位移/旋转/锚点）整体替换。
/// **整槽替换**（不是逐字段），与 SetClipXformCommand 一致 ——
/// 一次「应用」= 一个命令 = 一次撤销步。
class SetClipTransformCommand : public Command {
public:
    SetClipTransformCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId,
                            ClipTransform after);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "调整画面大小/位置"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    ClipTransform after_;
    std::optional<ClipTransform> before_;
};

/// ---------------------------------------------------------------------------
/// 设置片段 3D LUT（文档 Part 4-B 第 7 节「LUT 调色」）
/// ---------------------------------------------------------------------------
/// 语义：把片段的 lutPath / lutStrength 写入工程数据。
///  - lutPath 为空 = 清除 LUT；
///  - strength 必须 0..1（C ABI 先校验，命令层再兜一次）；
///  - 撤销时同时恢复路径与强度：两者是同一个逻辑操作，
///    分开恢复会让用户看到「路径回来了但强度还是新的」的错乱中间态。
class SetClipLutCommand : public Command {
public:
    SetClipLutCommand(SequenceId sequenceId, TrackId trackId, ClipId clipId,
                      std::string path, double strength);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "设置 LUT 调色"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId clipId_;
    std::string path_;
    double strength_;
    std::optional<std::string> beforePath_;
    std::optional<double> beforeStrength_;
};

/// ---------------------------------------------------------------------------
/// 创建复合片段（嵌套序列）—— 文档第 3 部分「嵌套序列/复合片段」
/// ---------------------------------------------------------------------------
/// 语义：把选中片段从原轨道摘除，放入新建的嵌套序列（保留相对时间），
///       并在摘除位置的空档处插入一个「复合片段」引用该嵌套序列。
/// 约束：
///  - 所有选中片段必须位于同一轨道（UI 侧约束）；
///  - 片段区间不连续时，嵌套序列内保留间隙（不挤压时间）；
///  - 创建后复合片段时长 = 选中片段覆盖的总区间长度（含内部间隙）；
///  - 原轨道上被摘除区间必须连续（首个起点到末个终点之间无未选片段）。
class CreateCompoundClipCommand : public Command {
public:
    /// selectedClipIds：待打包的片段（升序或无序均可）。
    /// ID 全部由调用方预分配（保证 redo 确定性，与 AddTrackCommand 同一约定）：
    ///  - newSequenceId：嵌套序列 ID；
    ///  - newTrackId：嵌套序列内轨道 ID（选中片段来自同一轨道，内部仅 1 条轨道）；
    ///  - compoundClipId：复合片段 ID。
    CreateCompoundClipCommand(SequenceId sourceSequenceId, TrackId trackId,
                              std::vector<ClipId> selectedClipIds, SequenceId newSequenceId,
                              TrackId newTrackId, ClipId compoundClipId, std::string compoundName);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "创建复合片段"; }

    /// 复合片段 ID（apply 后可用；供 UI 选中新片段）。
    ClipId compoundClipId() const { return compoundClipId_; }

private:
    SequenceId sourceSequenceId_;
    TrackId trackId_;
    std::vector<ClipId> selectedClipIds_;
    SequenceId newSequenceId_;
    TrackId newTrackId_;
    ClipId compoundClipId_;
    std::string compoundName_;
    // apply 时记录（供 revert 精确还原）
    std::optional<Sequence> createdSequence_;
    std::optional<Clip> compoundClip_;
    std::vector<Clip> removedClips_;
    std::vector<std::size_t> removedIndexes_;  // 升序删除索引
};

/// ---------------------------------------------------------------------------
/// 解除复合片段（还原为独立片段/轨道）—— 文档「右键菜单：解除复合片段」
/// ---------------------------------------------------------------------------
/// 语义：把复合片段引用的嵌套序列内容还原到原轨道（时间偏移对齐），
///       删除复合片段与嵌套序列。还原后的片段保留各自素材与特效。
class UnwrapCompoundClipCommand : public Command {
public:
    UnwrapCompoundClipCommand(SequenceId sequenceId, TrackId trackId, ClipId compoundClipId);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    std::string nameImpl() const override { return "解除复合片段"; }

private:
    SequenceId sequenceId_;
    TrackId trackId_;
    ClipId compoundClipId_;
    // 快照
    std::optional<Clip> removedCompound_;
    std::optional<Sequence> removedSequence_;
    std::vector<Clip> restoredClips_;
    std::vector<std::size_t> restoredIndexes_;
};


// ===========================================================================
// B1：三个「直接写字段」绕过项的整改命令
// ---------------------------------------------------------------------------
// 背景：审计发现这三个操作直接写 `editor->project.name` / `Sequence::width`
// 等字段，绕过 Command 体系——导致撤销无效、revision 不变、无事件。
// 这三个命令把它们纳入统一执行路径。
//
// 共同约定：
//   · apply 内做完整校验，失败**不产生任何副作用**；
//   · revert 精确还原快照，不做"反向计算"（避免舍入漂移）；
//   · isNoOp 如实报告「无实际变化」，让 UndoStack 不入栈、不递增 revision。
// ===========================================================================

/// 重命名工程（B1-01）。
///
/// 只改**显示名称**，不触碰磁盘文件名/路径——任务书 §4.3 明确要求两者区分。
class RenameProjectCommand : public Command {
public:
    explicit RenameProjectCommand(std::string newName);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    bool isNoOp(const Project& project) const override;
    std::string nameImpl() const override { return "重命名工程"; }

    /// 名称校验（供门面与命令共用，避免两处规则不一致）。
    /// 成功返回空串；失败返回用户可读原因。
    static std::string validateName(const std::string& name);

private:
    std::string newName_;
    std::optional<std::string> oldName_;
};

/// 设置画布尺寸（B1-02）。
///
/// 这是 B1 最完整的一项：尺寸校验、比例锁定由调用方完成，
/// 命令本身负责「原子地改宽高 + 按策略适配片段 + 可撤销」。
///
/// 适配策略作用于**本序列所有视频/图片片段**的 ClipTransform::scale：
///   · Preserve：不动任何片段（默认）；
///   · Fit / Fill：按 `canvasAdaptScale` 算出倍数，与片段现有 scale 相乘。
/// 不修改源素材、不改变时长、不动关键帧。
class SetCanvasCommand : public Command {
public:
    SetCanvasCommand(SequenceId sequenceId, int width, int height, CanvasAdaptMode mode);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    bool isNoOp(const Project& project) const override;
    std::string nameImpl() const override { return "修改画布尺寸"; }

private:
    SequenceId sequenceId_;
    int width_;
    int height_;
    CanvasAdaptMode mode_;
    // 快照：旧尺寸 + 每个被改片段 (轨道下标, 片段 ID, 旧 scale)
    struct ScaleSnapshot {
        std::size_t trackIndex = 0;
        ClipId clipId;
        double oldScale = 1.0;
        bool oldEnabled = false;
    };
    std::optional<int> oldWidth_;
    std::optional<int> oldHeight_;
    std::vector<ScaleSnapshot> scaleSnapshots_;
};

/// 设置画布背景色（B1-03）。
///
/// 背景色参与真实合成（frame_fit / xform 的信箱边），因此这里只负责
/// 权威数据的原子修改与撤销；渲染侧已按 0xRRGGBBAA + straight alpha 消费。
class SetCanvasBackgroundCommand : public Command {
public:
    SetCanvasBackgroundCommand(SequenceId sequenceId, CanvasBackground background);

    Result apply(Project& project) override;
    Result revert(Project& project) override;
    bool isNoOp(const Project& project) const override;
    std::string nameImpl() const override { return "修改画布背景色"; }

private:
    SequenceId sequenceId_;
    CanvasBackground background_;
    std::optional<std::uint32_t> oldRgba_;
};

}  // namespace core
}  // namespace nairoclip
