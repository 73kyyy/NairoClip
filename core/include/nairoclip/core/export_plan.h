#pragma once

#include "nairoclip/core/effects.h"
#include "nairoclip/core/color_grade.h"
#include "nairoclip/core/shake_effect.h"
#include "nairoclip/core/frame_fit.h"
#include "nairoclip/core/xform.h"
#include "nairoclip/core/reframe.h"
#include "nairoclip/core/speed_curve.h"
#include "nairoclip/core/project.h"
#include "nairoclip/core/transition_types.h"
#include "nairoclip/core/sequence.h"

#include <cstdint>
#include <string>
#include <vector>

namespace nairoclip {
namespace core {

/// 导出计划中的一个片段渲染描述（由时间轴编译而来）。
/// 这是「时间轴 → 导出器/预览器」的中间表示（IR），
/// 渲染器（FFmpeg/GPU）只消费该结构，不直接读取工程数据。
struct RenderClip {
    ClipId clipId;
    AssetId asset;
    /// 素材文件路径（编译时从工程素材表复制，导出器用）。
    std::string assetPath;
    /// 复合片段展开来源：非空表示本片段来自复合片段的嵌套序列
    /// （值为外层复合片段的 ID）。用于导出诊断与 UI 提示。
    ClipId fromCompound;
    /// 时间轴区间 [timelineStart, timelineEnd)。
    Time timelineStart;
    Time timelineEnd;
    /// 源素材区间 [sourceIn, sourceOut)。
    Time sourceIn;
    Time sourceOut;
    Rational speed = Rational::make(1);
    /// 倒放（文档「✂️剪辑 → 倒放」）：true 时源时间映射反转
    /// （sourceIn + (duration − local) × speed）。与速度曲线互斥。
    bool reversed = false;
    /// 定格（B3-2）：整段复用 sourceIn 处的同一帧。
    bool freeze = false;
    /// 摇晃快照（B1-5）：`shake.amplitude > 0` 时导出逐帧应用。
    /// 需要 shake_effect.h（已在 clip.h 中引入）。
    ShakeParams shake;
    /// 导出用：该片段的动画采样（关键属性，逐帧渲染时重采样）。
    /// 这里仅携带标记；具体采样由渲染器在每帧调用 animation 完成。
    bool hasAnimation = false;
    /// 片段调色快照（导出单帧、转场两侧及多层混合均消费）。
    ColorGrade colorGrade;
    /// 特效栈快照（颜色变换在导出时逐帧应用）。
    EffectStack effects;
    /// 蒙版快照（hasMask 时导出逐帧裁剪可见区域）。
    bool hasMask = false;
    Mask mask;
    /// 色度抠像快照（hasChromaKey 时导出逐像素分离键控色背景）。
    bool hasChromaKey = false;
    ChromaKey chromaKey;
    /// 画中画混合模式（文档第二段 5.9；多层合成时与下层的混合公式）。
    BlendMode blendMode = BlendMode::Normal;
    /// 画面变换快照（画中画位置/大小/旋转；G2/G3）。
    /// 与 Clip::transform 一致；enabled=false 时导出完全不受影响。
    ClipTransform transform;
    /// 滤镜快照（文档 Part 4-B 第 7 节；None = 不应用）。
    FilterStyle filterStyle = FilterStyle::None;
    double filterIntensity = 80.0;
    /// 3D LUT 快照（B1-2；空 = 不应用）。
    ///
    /// 存路径不存数据：33³ 的 LUT 是 107,811 个 double，
    /// 每个片段复制一份会让计划变成几十 MB。渲染器按路径加载并缓存。
    std::string lutPath;
    /// LUT 强度 0..1（0 = 原图，1 = 完整 LUT）。
    double lutStrength = 1.0;
    /// 背景填充快照（文档 Part 4-C 第 11 节；None = 留白用序列背景色）。
    BackgroundMode backgroundMode = BackgroundMode::None;
    std::uint32_t backgroundColorRgba = 0x000000FF;
    double backgroundIntensity = 50.0;
    /// 动画快照（透明度等逐帧采样）。
    ClipAnimation animation;
    /// 速度曲线快照（非空时变速映射按曲线积分）。
    SpeedCurve speedCurve;
    /// 几何变换快照（「转换」8 项）。导出逐帧按 timeSeconds 求矩阵后
    /// 与画幅适配合并成单次重采样（见 applyXformStack）。
    /// 默认全 disabled —— 与 Clip::xforms 语义一致。
    XformStack xforms;
    /// 是否启用任一几何变换（避免导出端每帧重复判空）。
    bool hasXform() const { return xforms.anyEnabled(); }
};

/// 导出计划中的转场（含计算好的时间区间）。
struct RenderTransition {
    TransitionId transitionId;
    TransitionType type = TransitionType::CrossDissolve;
    Time start;      // 转场区间起点（= fromClip.end()）
    Time end;        // 转场区间终点（= start + duration）
    ClipId fromClip;
    ClipId toClip;
};

/// 单个轨道在导出计划中的快照。
struct RenderTrack {
    TrackId trackId;
    TrackType type = TrackType::Video;
    bool muted = false;    // 音频轨：静音则跳过
    bool hidden = false;   // 视频轨：隐藏则跳过
    std::vector<RenderClip> clips;
    /// 转场列表（视频轨有效；已按 start 升序）。
    std::vector<RenderTransition> transitions;
    /// 调整图层特效（B2-6）：仅 type == Adjustment 且非空时生效。
    /// 语义：把下方已合成的画面作为输入应用这些特效。
    EffectStack adjustmentEffects;
    /// 调整图层 LUT（B2-6；空 = 不应用）。
    std::string adjustmentLutPath;
    double adjustmentLutStrength = 1.0;
};

/// 完整导出计划。
struct ExportPlan {
    SequenceId sequenceId;
    FrameRate frameRate;
    int width = 0;
    int height = 0;
    Time duration;   // 全片时长
    std::vector<RenderTrack> tracks;
    /// 校验错误（为空 = 计划可用）。
    std::vector<std::string> warnings;
    /// 画幅适配模式：源素材比例与序列画布不一致时的处理策略
    /// （导出预设 9:16 / 16:9 / 1:1、智能重构图横转竖依赖此设置）。
    FrameFit frameFit = FrameFit::Fit;
    /// 背景填充色（0xRRGGBBAA；Fit 模式的信箱/邮筒边颜色）。
    std::uint32_t backgroundRgba = 0x000000FF;
    /// 智能重构图轨迹（非空时优先于画幅适配：按主体跟踪裁剪 + 缩放，
    /// 对应文档「AI工具 → 智能重构图：横转竖/竖转横/跟踪灵敏度」）。
    /// 由 planReframe 生成；为空则走 frameFit 路径。
    ReframeTrack reframe;
};

/// 独立播放快照：拥有工程深拷贝与对应的渲染计划。
/// 创建时调用方必须在保护源工程的同一把锁内执行；返回后快照可由播放线程
/// 独立读取，不再依赖 UI 正在修改的 Project / TimelineEditor。
/// sourceRevision 用于播放会话识别快照对应的编辑版本。
struct PlaybackSnapshot {
    Project project;
    ExportPlan plan;
    std::uint64_t sourceRevision = 0;
};

/// 从指定序列创建独立播放快照。
/// 返回 false 表示参数无效或序列不存在；失败时不修改 out。
bool compilePlaybackSnapshot(const Project& source, SequenceId sequenceId,
                             std::uint64_t sourceRevision, PlaybackSnapshot* out);

/// 将序列编译为导出计划。
/// - 跳过 muted/hidden 轨道
/// - 跳过 disabled 片段
/// - 按轨道顺序排列（视频在下、音频在上由平台层决定，这里保留原顺序）
/// - 收集警告（如素材离线）
ExportPlan compileExportPlan(const Project& project, const Sequence& sequence);

/// 导出计划的基本校验：时长一致、区间合法、无负数。
bool exportPlanValid(const ExportPlan& plan);

}  // namespace core
}  // namespace nairoclip
