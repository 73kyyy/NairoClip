#pragma once

#include "nairoclip/core/export_executor.h"
#include "nairoclip/core/export_plan.h"
#include "nairoclip/core/lut.h"
#include "nairoclip/core/media_io.h"
#include "nairoclip/core/render_engine.h"
#include "nairoclip/core/project.h"
#include "nairoclip/core/subtitle.h"

#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace nairoclip {
namespace core {

/// 预览渲染器：给定时间轴时刻，返回该帧应显示的画面 + 字幕文本。
///
/// 职责：
///  - 查找时刻处的活跃片段（视频轨）
///  - 时间映射（timeline → source），读取源帧
///  - 附加动画属性（透明度等，供 UI 层应用）
///  - 附加该时刻的字幕文本列表
///
/// 与导出执行器的区别：预览是「按需单帧」，导出是「顺序全帧」。
struct PreviewFrame {
    Time timelineTime;
    int width = 0;
    int height = 0;
    /// RGBA8 像素（空 = 该时刻无画面，UI 显示黑场）。
    std::vector<std::uint8_t> rgba;
    /// 该帧的活动字幕（按轨道顺序）。
    std::vector<std::string> subtitles;
    /// 片段动画快照（透明度等；-1 = 无片段）。
    double opacity = 1.0;
    double scale = 1.0;
    double posX = 0.0;
    double posY = 0.0;
    double rotation = 0.0;
    /// 片段 ID（无片段时 0）。
    std::uint64_t clipId = 0;
    /// 转场元数据（-1 = 无转场；否则 = TransitionType 枚举值）。
    int transitionType = -1;
    /// 转场进度 0..1（仅转场帧有效）。
    double transitionProgress = 0.0;
};

/// 预览渲染器。
///
/// 缓存设计（为什么这样分层）：
///  1) readers_ 按 assetId 复用解码器 —— 解码器 open 一次可反复 seek，
///     之前的实现把 reader 和渲染器绑在一起，渲染器一重建就要重新 open，
///     这是"每一帧都慢"的主要来源之一。
///  2) frames_ 是最近访问时刻的 RGBA 帧环形缓存 —— 拖动/播放时相邻帧
///     常重复命中（同一片段内 seek 到同一源帧），命中就直接返回，
///     不再走 decode + 尺寸适配 + 特效栈。
///  3) 缓存键是精确的 timelineTime（微秒）。不做"就近取帧"式的模糊合并：
///     那会让用户在静止画面上看到上一帧的画面，属于错误结果。
///     真正的流畅播放依赖帧率对齐，由上层按时间网格请求。
class PreviewRenderer {
public:
    /// 帧缓存**字节预算**（不是固定帧数）。
    ///
    /// 为什么按字节而不是按帧数：上一版固定 12 帧，
    /// 1080p（约 8MB/帧）是 96MB 还能接受，
    /// 但 4K（约 33MB/帧）就是 400MB —— 移动端会被系统直接杀掉。
    /// 用户可以选择任意分辨率与帧率，所以容量必须随画幅自适应。
    /// 帧缓存字节预算的**默认值**（平台层未调用 setFrameCacheBudgetBytes 时）。
    ///
    /// 为什么是 96MB：1080p 单帧 RGBA = 8.3MB，96MB ≈ 11 帧（0.37s @30fps），
    /// 覆盖「来回拖一下」的最低需求。低于此值（如 64MB = 7 帧）缓存
    /// 命中率会明显下降；高于此值在低端机上可能挤压解码器缓冲。
    ///
    /// 实际值由平台层按设备计算后传入（Android: MemoryGuard），
    /// 分档见 android/app/src/main/java/com/nairoclip/app/MemoryGuard.kt：
    ///   物理内存 ≥12GB → 192MB；≥8GB → 160；≥6GB → 128；≥4GB → 96；否则 64
    ///   再受 memoryClass × 40% 约束，下限 48MB
    static constexpr std::size_t kFrameCacheBudgetBytes = 96u * 1024u * 1024u;

    /// 设置帧缓存字节预算（平台层按设备内存分级调用）。
    ///
    /// 建议取值由平台层按设备计算（Android 见 MemoryGuard）：
    ///   物理内存 ≥12GB → 192MB；≥8GB → 160；≥6GB → 128；≥4GB → 96；否则 64
    ///   再受 memoryClass × 40% 约束，下限 48MB
    ///
    /// 为什么用「物理内存分档」而不是只看 memoryClass：
    /// 帧缓存是 native heap（std::vector<uint8_t>），不受 Java 堆限制。
    /// 24GB 手机的 memoryClass 仍是 512MB，只看它会让 24GB 与 8GB
    /// 设备拿到同一个预算，毫无区分度。
    /// 但也不能只看物理内存：native 与 Java 堆共享进程预算，
    /// 所以还要 memoryClass × 40% 作为上界。
    ///
    /// 这里夹在 [24MB, 256MB] 只是**防御性保护**（防误传），
    /// 真正的分档策略在平台层 —— core 不该知道设备型号。
    void setFrameCacheBudgetBytes(std::size_t bytes);
    std::size_t frameCacheBudgetBytes() const { return frameCacheBudget_; }

    /// 设置**缓存分辨率缩放**（0.05..1.0；1.0 = 按渲染尺寸原样缓存）。
    ///
    /// 为什么要单独一个开关（而不是沿用 quality_.scale）：
    /// `quality_.scale` 是「这一次渲染用多大画布」，随拖动/暂停实时变化；
    /// 而缓存分辨率是**存储策略**，应该稳定 —— 否则每次 quality 变档
    /// 都会让新旧缓存尺寸不一致，命中率归零。
    ///
    /// 建议值：
    ///   · 移动端 0.5（1080p → 540p 缓存，单帧 8.3MB → 2.1MB，容量 ×4）
    ///   · 桌面 / 大屏 0.75 或 1.0
    ///
    /// 与 §8.3.1 的 720p 下限配合：渲染短边已不低于 720px，
    /// 再按 0.5 缓存 = 360px 短边。对预览窗口（物理约 660px 宽）来说
    /// 放大 1.8 倍，肉眼可辨但拖动时完全可接受 —— 暂停后会被全质量帧替换。
    ///
    /// 设 1.0 即关闭降采样缓存（行为与改动前一致）。
    void setCacheScale(double scale);
    double cacheScale() const { return cacheScale_; }
    /// 帧数下限（保证小画幅下也有基本的来回拖动命中）
    static constexpr std::size_t kFrameCacheMinFrames = 4;
    /// 帧数上限（避免 240p 之类极小画幅把缓存堆成几万帧）
    static constexpr std::size_t kFrameCacheMaxFrames = 48;

    /// 预览渲染的**短边下限**（像素）。用户 2026-11-04 定案。
    ///
    /// 依据：预览区物理像素约 660px（393×852 @3x，9:16 画布），
    /// 渲染 720p 已是「往下缩」，视觉无损。
    /// 低于这个值用户能看出糊 —— 那不是「流畅」，是「降质」。
    ///
    /// 注意：这条只约束**预览**。导出永远按工程分辨率渲染，
    /// 不受此常量影响。
    static constexpr int kMinRenderShortSide = 720;

    PreviewRenderer(const Project& project, MediaReaderFactory& readerFactory);
    ~PreviewRenderer();

    PreviewRenderer(const PreviewRenderer&) = delete;
    PreviewRenderer& operator=(const PreviewRenderer&) = delete;

    /// 渲染指定时刻的一帧。
    /// - 视频：**所有**未隐藏视频轨在 t 时刻的片段，自底向上逐层合成
    ///   （修复：此前只取第一条可见视频轨，导致画中画/混合模式在预览里
    ///    完全看不到 —— 导出支持多层而预览不支持，属于功能不成立）
    /// - 字幕：取序列字幕轨中所有可见字幕
    /// - 动画：应用片段动画通道（透明度/缩放/位移/旋转）
    /// 命中帧缓存时直接返回缓存副本（不重新解码）。
    /// 设置渲染质量（P2 代理渲染 + 丢帧）。
    ///
    /// 默认 = 全质量（scale=1），与改动前行为完全一致。
    /// 平台层按实测单帧耗时调用 setQuality(RenderQuality::previewQuality(0.5)) 降级。
    ///
    /// **导出路径不走这里** —— 导出有自己的 ExportQuality，恒为 1.0。
    /// 若这里被设成 scale<1，只影响预览帧的尺寸，不影响导出。
    void setQuality(const RenderQuality& quality);
    const RenderQuality& quality() const;
    /// 丢帧统计（播放时上一帧未完成则跳过本帧）。
    std::uint64_t droppedFrames() const;

    /// 按实测单帧耗时自动选档（P2 的「自动档」）。
    ///
    /// 规则（与文档一致）：
    ///   单帧 > 40ms  → scale = 0.5
    ///   单帧 > 25ms  → scale = 0.75
    ///   否则         → scale = 1.0
    ///
    /// 为什么让调用方传入耗时而不是内部计时：耗时统计需要**跨调用**
    /// 平滑（每 30 帧评估一次），放在调用方（播放循环/平台层）更自然，
    /// 也避免 PreviewRenderer 变成有状态的自适应黑盒。
    /// 返回是否改变了档位。
    bool autoAdjustQuality(double avgFrameMs);

    /// 降采样下限：渲染画面**短边不低于 720px**（用户 2026-11-04 定案）。
    ///
    /// 为什么是 720p 而不是 1080p / 4K：
    ///   · 预览区物理像素约 660px（393×852 @3x 屏，9:16 画布），
    ///     渲染 720p 已是「往下缩」，视觉无损；
    ///   · 1080p 下限会让 1080p 工程的 scale 永远不能 < 1.0，
    ///     代理渲染完全失效；
    ///   · 4K 下限是浪费 —— 屏幕根本显示不了那么多像素。
    ///
    /// 返回值：允许的最小 scale（0 < x ≤ 1）。
    /// 平台层在 autoAdjustQuality 之后调用它做钳制。
    double minAllowedScale() const;

    /// 暂停/单帧刷新时回到全质量（§8.3.1）。
    ///
    /// 为什么这条比「调低降级阈值」更重要：
    ///   用户不会抱怨拖动时糊，但一定会抱怨「暂停后画面还是模糊的」。
    /// 返回是否发生了改变（改变时缓存已清）。
    bool resetToFullQuality();

    /// 当前是否为降级状态（供 UI 显示「流畅预览」角标）。
    bool isDegraded() const;

    PreviewFrame renderAt(const Time& timelineTime);

    /// 启用/关闭严格顺序播放解码优化。
    /// 只允许在时间轴帧严格递增时启用；暂停、拖动、seek 或倒放前必须关闭。
    /// 只有同素材、恒速 1x、正向且恰好连续的源帧才跳过底层解码器 seek；
    /// 不满足条件时自动回退随机 seek，不改变帧正确性。
    void setSequentialPlayback(bool enabled);
    bool sequentialPlayback() const { return sequentialPlayback_; }

    /// 便捷：只取字幕。
    std::vector<std::string> subtitlesAt(const Time& timelineTime) const;

    /// 缓存统计（供诊断与测试断言；不影响渲染结果）。
    struct CacheStats {
        std::size_t frameHits = 0;      ///< 命中帧缓存的次数
        std::size_t frameMisses = 0;    ///< 未命中（走完整渲染）的次数
        std::size_t readerOpens = 0;    ///< 真正 open 解码器的次数
        std::size_t cachedFrames = 0;   ///< 当前缓存中的帧数
        /// 因「内容变了」而作废的缓存项数（P2 分层失效的观测量）。
        /// 与 frameMisses 分开统计：miss 是「没这个时间点」，
        /// invalidated 是「有这个时间点但内容过期了」——
        /// 前者是正常的首次渲染，后者才反映编辑的代价。
        std::size_t invalidatedByEdit = 0;
        /// 命中缓存但**放大**后返回的次数（降采样缓存的工作量指标）。
        /// 与 frameHits 分开记：它反映「缓存分辨率低于请求」的频率，
        /// 是调 cacheScale 的依据（太高说明 cacheScale 偏小）。
        std::size_t upscaledFromCache = 0;
    };
    CacheStats cacheStats() const;

    /// 清空帧缓存（保留已打开的解码器）。
    /// 用于「解码器仍在、但画面变了」的场景（如仅叠加层变化）。
    void clearFrameCache();

    /// 当前画幅下的有效帧缓存容量（由字节预算 ÷ 单帧字节算出）。
    /// 画幅未知（还没渲染过）时返回上限值，首次渲染后自动收敛。
    std::size_t cacheCapacity() const;

private:
    /// 不做缓存查询的实际渲染（renderAt 命中缓存时不会走到这里）。
    /// 完整渲染（不走缓存）。
    /// @param scale 渲染缩放（1.0 = 全尺寸）。调用方传
    ///              min(quality_.scale, cacheScale_) —— 见 renderAt 的说明。
    PreviewFrame renderUncached(const Time& timelineTime, double scale);
    /// 渲染**单层**（一个片段）到画布尺寸，含该层自己的变换/特效/滤镜/蒙版。
    /// 返回 false 表示该层无可用像素（解码失败/无素材），调用方跳过即可。
    bool renderClipLayer(const Clip& clip, const Time& timelineTime,
                         int canvasW, int canvasH, bool hasLowerLayer,
                         PreviewFrame& out);
    /// 收集 t 时刻所有活动视频层。**下标 0 = 最底层**（与 seq->tracks 同序）。
    struct ActiveLayer {
        const Clip* clip = nullptr;
    };
    std::vector<ActiveLayer> collectActiveLayers(const Time& timelineTime) const;
    /// 把一层按 alpha 合成到已经累积的画布上（base 是累积结果）。
    void compositeLayer(PreviewFrame& base, const PreviewFrame& layer, BlendMode mode,
                        double topAlpha);
    /// 读取片段在时间轴时刻对应的源帧（自动打开并缓存 reader）。
    bool readClipSourceFrame(const Clip& clip, const Time& timelineTime, VideoFrame& out);
    /// 文本片段栅格化（§4.6）。平台层未注册 rasterizer 时返回 false。
    bool rasterizeTextClip(const Clip& clip, VideoFrame& out);
    /// 转场混合：读取两路源帧，混合写回 frame（含尺寸初始化）。
    void blendTransitionFrame(PreviewFrame& frame, const Clip& from, const Clip& to,
                              const Time& timelineTime, double progress);
    /// 取（必要时创建）某素材的解码器。
    MediaReader* readerFor(AssetId asset);
    /// 应用调整图层（B2-6）：对已合成的整帧依次应用 effects 与 LUT。
    void applyAdjustmentLayers(PreviewFrame& frame, const Time& timelineTime);

    RenderQuality quality_{RenderQuality::exportQuality()};
    std::uint64_t droppedFrames_ = 0;
    /// 帧缓存字节预算（默认 96MB；平台层可按设备分级覆盖）。
    std::size_t frameCacheBudget_ = kFrameCacheBudgetBytes;
    /// 缓存分辨率缩放（**默认 1.0 = 关闭降采样**）。
    ///
    /// 为什么默认关闭：这是**行为变更**，不该由 core 静默决定。
    /// 若默认 0.5，任何调用方（含已有测试、导出路径的独立 PreviewRenderer）
    /// 都会意外拿到半尺寸帧 —— 实测一改默认值就有 9 个用例失败。
    ///
    /// 由平台层显式开启：Android 在 bindInstance 里设 0.5。
    double cacheScale_ = 1.0;

    const Project& project_;
    MediaReaderFactory& readerFactory_;
    std::map<std::uint64_t, std::unique_ptr<MediaReader>> readers_;
    /// 最近一次成功解码的源帧时间戳；用于验证下一次请求是否真正连续。
    std::map<std::uint64_t, Time> sequentialLastFrameTimes_;
    bool sequentialPlayback_ = false;

    /// 帧缓存：键 = 时间轴微秒。用 list 维护 LRU 顺序，
    /// map 做 O(log n) 查找。容量固定，满时淘汰最久未用的。
    struct CacheEntry {
        PreviewFrame frame;
        std::list<std::int64_t>::iterator lruIt;
        /// 生成这一帧时的「层内容指纹」。见 contentFingerprint()。
        std::uint64_t fingerprint = 0;
        /// 生成这一帧时用的渲染缩放（1.0 = 全尺寸）。
        ///
        /// 用途：命中时判断「缓存图够不够大」。
        ///   · 缓存 scale >= 当前请求 scale → 直接用（缓存比要的更清晰）；
        ///   · 缓存 scale <  当前请求 scale → 放大后返回（宁可轻微模糊，
        ///     也不要重新解码 —— 解码是几十毫秒量级，放大是亚毫秒）。
        ///
        /// 这就是「降采样缓存」的核心：拖动时按 0.5 渲染并缓存，
        /// 暂停回全质量时直接把缓存图放大顶上，同时**后台不需要重渲**。
        /// 代价是暂停瞬间画面略糊；下一帧真正全质量渲染后缓存被替换。
        double cacheScale = 1.0;
    };
    std::map<std::int64_t, CacheEntry> frames_;
    std::list<std::int64_t> lru_;   ///< front = 最近使用
    mutable CacheStats stats_;

    /// 计算「当前时刻参与合成的所有层」的内容指纹。
    ///
    /// **为什么需要它（P2 分层失效的核心）**：
    /// 原来缓存键只有时间戳，于是一旦改动任何属性（哪怕只改第 3 层的
    /// 一点不透明度），整个缓存对同一个时间点都失效 —— 因为旧的缓存项
    /// 还在 map 里但内容已经错了，只能整体 clear。用户拖一下滑块，
    /// 整条时间轴的缓存全部作废，下一帧要重新解码所有层。
    ///
    /// 现在把「层内容」也算进键里：
    ///   · 改第 3 层 → 只有含第 3 层的时间点的指纹变了；
    ///   · 改第 1 层 → 同理；
    ///   · 什么都不改 → 指纹不变 → 缓存继续命中。
    ///
    /// 指纹只覆盖**影响像素的字段**（不含 clipId 之类纯标识），
    /// 否则拖动选择框也会让缓存全失效。
    std::uint64_t contentFingerprint(const Time& timelineTime) const;

    /// 调整图层 LUT 缓存（键 = 路径）。
    ///
    /// 为什么必须缓存：预览每帧都会走 renderUncached，一个 33³ .cube 文件
    /// 是几十万行的文本，每帧重读会让拖动直接卡死。这里按路径保留解析结果，
    /// 路径不变就永远只读一次盘（与导出端「LUT 只加载一次」的取舍一致）。
    struct LutCacheEntry {
        bool loaded = false;
        Lut3D lut;
    };
    std::map<std::string, LutCacheEntry> adjustmentLuts_;
    /// 取（必要时加载）调整图层 LUT；失败返回 nullptr（调用方跳过该图层）。
    const Lut3D* adjustmentLutFor(const std::string& path);
};

}  // namespace core
}  // namespace nairoclip
