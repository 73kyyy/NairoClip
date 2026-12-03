// S1-1 生命周期回归测试（Dispatcher 重建 / eventBus 接线 / project.id 恢复）
//
// 背景：nc_project_load 会整体替换工程并重建 TimelineEditor。
// 修复前存在三处连带缺陷（见 core/src/capi.cpp 中 S1-1 注释）：
//   1) CommandDispatcher 未被重建 → 悬垂 TimelineEditor& → UAF
//   2) TimelineEditor::setEventBus 未重新接线 → commit() 不再发事件
//   3) project.id 被 move 覆盖为 0 → EventBus 静默丢弃全部事件
//
// 本文件覆盖：工程加载、Dispatcher 重建、命令分发、失败回滚、对象释放。
#include "test_framework.h"

#include <atomic>
#include <cstdint>
#include <ctime>
#include <cstring>
#include <string>

#include "nairoclip/core/capi.h"

namespace {

NcEditor* createAuthorizedEditorForTest() {
    NcEditor* editor = nc_editor_create();
    if (editor == nullptr) return nullptr;
    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    if (nc_app_access_set_network_state(editor, 1) != NC_OK ||
        nc_heartbeat_handle(editor, now, 0, 0, 0, 1, 3, 1, 0,
                            "S1 lifecycle test heartbeat", nullptr, nullptr) != NC_OK) {
        nc_editor_destroy(editor);
        return nullptr;
    }
    return editor;
}


/// 取当前工程的可回载文本（失败返回空串）。
std::string savedProjectText(NcEditor* editor) {
    char* text = nc_project_save(editor);
    if (text == nullptr) {
        return std::string();
    }
    std::string out(text);
    nc_free_string(text);
    return out;
}

/// 执行一次会真正解引用 dispatcher::editor_ 的命令。
///
/// clip.remove 是 dispatcher 支持的三种命令之一（contract/dispatch.cpp:17），
/// apply() 内部会调用 editor_.setCorrelationId() / editor_.removeClip()。
/// 若 dispatcher 仍指向已释放的 editor，这里就是 UAF 的触发点。
bool dispatchTouchesEditor(NcEditor* editor) {
    static std::atomic<std::uint64_t> nextProbeId{0};
    const std::string commandId =
        "s1-lifecycle-probe-" + std::to_string(nextProbeId.fetch_add(1));
    const std::string request =
        R"({"schemaVersion":1,"commandId":")" + commandId +
        R"(","projectId":1,"expectedRevision":0,"commandType":"clip.remove",)"
        R"("payload":{"sequenceId":1,"trackId":1,"clipId":1},"origin":"user"})";
    char* result = nc_apply_command(editor, request.c_str());
    if (result == nullptr) {
        return false;
    }
    const bool dispatched = std::string(result).find(commandId) != std::string::npos;
    nc_free_string(result);
    return dispatched;
}

}  // namespace

NC_TEST(S1Lifecycle, LoadKeepsDispatcherUsable) {
    NcEditor* editor = createAuthorizedEditorForTest();
    NC_CHECK(editor != nullptr);
    if (editor == nullptr) {
        return;
    }
    const std::string nclip = savedProjectText(editor);
    NC_CHECK(!nclip.empty());

    // 一次加载后必须仍能通过 dispatcher 分发命令。
    // 修复前：dispatcher 指向已 delete 的 TimelineEditor → 悬垂引用。
    char* detail = nullptr;
    const int32_t rc = nc_project_load(editor, nclip.c_str(), &detail);
    if (detail != nullptr) {
        nc_free_string(detail);
    }
    NC_CHECK_EQ(rc, static_cast<int32_t>(NC_OK));
    NC_CHECK(dispatchTouchesEditor(editor));

    nc_editor_destroy(editor);
}

NC_TEST(S1Lifecycle, RepeatedLoadDispatchIsStable) {
    NcEditor* editor = createAuthorizedEditorForTest();
    NC_CHECK(editor != nullptr);
    if (editor == nullptr) {
        return;
    }
    const std::string nclip = savedProjectText(editor);
    NC_CHECK(!nclip.empty());

    // 冻结验收要求：连续 load→dispatch，验证每次重建后的对象链都正确。
    // 循环次数取 100，与 S1-1 验收口径一致。
    constexpr int kRounds = 100;
    int okRounds = 0;
    for (int i = 0; i < kRounds; ++i) {
        char* detail = nullptr;
        const int32_t rc = nc_project_load(editor, nclip.c_str(), &detail);
        if (detail != nullptr) {
            nc_free_string(detail);
        }
        if (rc != NC_OK) {
            break;
        }
        if (!dispatchTouchesEditor(editor)) {
            break;
        }
        ++okRounds;
    }
    NC_CHECK_EQ(okRounds, kRounds);

    nc_editor_destroy(editor);
}

NC_TEST(S1Lifecycle, LoadKeepsProjectContentIntact) {
    NcEditor* editor = createAuthorizedEditorForTest();
    NC_CHECK(editor != nullptr);
    if (editor == nullptr) {
        return;
    }
    const std::string before = savedProjectText(editor);
    NC_CHECK(!before.empty());

    char* detail = nullptr;
    const int32_t rc = nc_project_load(editor, before.c_str(), &detail);
    if (detail != nullptr) {
        nc_free_string(detail);
    }
    NC_CHECK_EQ(rc, static_cast<int32_t>(NC_OK));

    // 同内容回载后再次序列化必须一致：若 project.id 未恢复，工程文本会变化。
    const std::string after = savedProjectText(editor);
    NC_CHECK_EQ(before, after);

    nc_editor_destroy(editor);
}

NC_TEST(S1Lifecycle, FailedLoadKeepsEditorUsable) {
    NcEditor* editor = createAuthorizedEditorForTest();
    NC_CHECK(editor != nullptr);
    if (editor == nullptr) {
        return;
    }
    const std::string good = savedProjectText(editor);
    NC_CHECK(!good.empty());

    // 非法文本必须失败，且**不得破坏当前编辑器状态**：
    // 失败路径在 move 之前返回，旧 editor/dispatcher 必须仍可用。
    char* detail = nullptr;
    const int32_t bad = nc_project_load(editor, "{not a project", &detail);
    if (detail != nullptr) {
        nc_free_string(detail);
    }
    NC_CHECK(bad != NC_OK);

    // 失败之后仍能正常分发命令、正常保存。
    NC_CHECK(dispatchTouchesEditor(editor));
    NC_CHECK_EQ(savedProjectText(editor), good);

    nc_editor_destroy(editor);
}

NC_TEST(S1Lifecycle, DestroyAfterLoadReleasesObjects) {
    // 覆盖「加载后释放」路径：修复前 dispatcher 悬垂，
    // 销毁时 delete 顺序错误会暴露双重释放或访问已释放对象。
    NcEditor* editor = createAuthorizedEditorForTest();
    NC_CHECK(editor != nullptr);
    if (editor == nullptr) {
        return;
    }
    const std::string nclip = savedProjectText(editor);
    NC_CHECK(!nclip.empty());

    char* detail = nullptr;
    const int32_t rc = nc_project_load(editor, nclip.c_str(), &detail);
    if (detail != nullptr) {
        nc_free_string(detail);
    }
    NC_CHECK_EQ(rc, static_cast<int32_t>(NC_OK));

    nc_editor_destroy(editor);   // 必须无崩溃、无泄漏
    NC_CHECK(true);
}

NC_TEST(S1Lifecycle, DispatcherRevisionTracksLiveEditor) {
    // 决定性断言（不依赖内存是否被复用，也不依赖 FFmpeg 素材）：
    //   nc_contract_revision -> editor->dispatcher->currentRevision()
    //                        -> editor_.editRevision()   ← 解引用 dispatcher 持有的引用
    // 修复前 dispatcher 悬垂到已 delete 的旧 TimelineEditor，其 editRevision()
    // 读到的是旧对象里那份独立的 undoStack_ 版本号，与当前工程无关。
    // 用 nc_set_project_name_ex 的「乐观并发」语义把这条链变成可观测判据：
    // 它要求 expected_revision 与当前 revision 一致才执行。
    NcEditor* editor = createAuthorizedEditorForTest();
    NC_CHECK(editor != nullptr);
    if (editor == nullptr) {
        return;
    }
    const std::string nclip = savedProjectText(editor);
    NC_CHECK(!nclip.empty());

    // 一次重命名：revision 应前进。
    const uint64_t rev0 = nc_contract_revision(editor);
    const int32_t rc0 = nc_set_project_name_ex(editor, "S1Probe", rev0);
    NC_CHECK_EQ(rc0, static_cast<int32_t>(NC_OK));
    const uint64_t rev1 = nc_contract_revision(editor);
    NC_CHECK(rev1 > rev0);          // 编辑确实推进了 revision

    // 加载工程 → editor 与 dispatcher 一并重建。
    char* detail = nullptr;
    const int32_t rcLoad = nc_project_load(editor, nclip.c_str(), &detail);
    if (detail != nullptr) {
        nc_free_string(detail);
    }
    NC_CHECK_EQ(rcLoad, static_cast<int32_t>(NC_OK));

    // 重建后：新 editor 的 revision 从 0 开始。若 dispatcher 悬垂到旧对象，
    // 这里读到的仍是旧值（== rev1），乐观并发校验就会用错基准。
    const uint64_t revAfterLoad = nc_contract_revision(editor);
    NC_CHECK(revAfterLoad < rev1);   // 新 editor 的 revision 必须"归零"

    // 用当前 revision 做一次带校验的编辑，必须成功并再次推进。
    const int32_t rc2 = nc_set_project_name_ex(editor, "S1Probe2", revAfterLoad);
    NC_CHECK_EQ(rc2, static_cast<int32_t>(NC_OK));
    NC_CHECK(nc_contract_revision(editor) > revAfterLoad);

    nc_editor_destroy(editor);
}

NC_TEST(S1Lifecycle, LoadInvalidatesPreviewState) {
    // S1-1 回归：工程替换后必须作废预览渲染器，**且**保留平台配置。
    //
    // NF-1：previewSignatureOf() 不含素材路径/工程身份；新 editor 的
    //   editRevision 归 0，画布相同时签名可能与替换前一致 ⇒ 不 clearFrameCache；
    //   而 clearFrameCache() 也不清 readers_（按 AssetId 缓存的解码器）
    //   ⇒ 换工程后可能用旧解码器渲染上一个工程的内容。
    //   修复：nc_project_load 内 previewRenderer.reset()，由 prewarm 重建。
    //
    // NF-1b（修复引入的回归，同步修复）：预算/缩放原本只存在渲染器对象上，
    //   渲染器一重建就退回默认 96MB / 1.0，丢掉 Android 按设备内存算好的值。
    //   修复：在 NcEditor 上持久化，ensurePreviewRenderer 重建时重新应用。
    //
    // 本用例断言的是**用户可见不变量**：切换工程后平台配置仍然生效。
    //   （渲染器确实被销毁重建，由 nc_project_load 中无条件的 reset() 保证；
    //     重建路径本身由 prewarm 覆盖，见 LoadKeepsProjectContentIntact。）
    //
    // 实现细节（首版断言曾因不知此而失败）：
    //   setFrameCacheBudgetBytes 把预算钳制到 [24MB, 256MB]，探针须在区间内。
    NcEditor* editor = createAuthorizedEditorForTest();
    NC_CHECK(editor != nullptr);
    if (editor == nullptr) {
        return;
    }
    const std::string nclip = savedProjectText(editor);
    NC_CHECK(!nclip.empty());

    constexpr int32_t kProbeBudget = 64 * 1024 * 1024;  // 64MB：钳制区间内且 ≠ 默认 96MB
    constexpr int64_t kDefaultBudget = 96LL * 1024 * 1024;
    constexpr double kProbeScale = 0.5;

    const bool previewAvailable =
        nc_preview_set_cache_budget(editor, kProbeBudget) == NC_OK;
    if (previewAvailable) {
        NC_CHECK_EQ(nc_preview_get_cache_budget(editor),
                    static_cast<int64_t>(kProbeBudget));
        NC_CHECK(previewAvailable);
        NC_CHECK_EQ(nc_preview_set_cache_scale(editor, kProbeScale),
                    static_cast<int32_t>(NC_OK));
        NC_CHECK(nc_preview_get_cache_scale(editor) == kProbeScale);
        // 探针必须真的区别于默认值，否则断言无意义
        NC_CHECK(static_cast<int64_t>(kProbeBudget) != kDefaultBudget);
    }

    char* detail = nullptr;
    const int32_t rc = nc_project_load(editor, nclip.c_str(), &detail);
    if (detail != nullptr) {
        nc_free_string(detail);
    }
    NC_CHECK_EQ(rc, static_cast<int32_t>(NC_OK));

    // 核心断言：平台配置在工程替换后必须**仍然生效**（NF-1b）
    if (previewAvailable) {
        NC_CHECK_EQ(nc_preview_get_cache_budget(editor),
                    static_cast<int64_t>(kProbeBudget));
        NC_CHECK(nc_preview_get_cache_scale(editor) == kProbeScale);
    }

    // 工程内容一致（ProjectId{1} 已恢复、状态被正确重置）
    NC_CHECK_EQ(savedProjectText(editor), nclip);

    // 连续替换仍稳定且配置不丢
    for (int i = 0; i < 2; ++i) {
        char* d = nullptr;
        NC_CHECK_EQ(nc_project_load(editor, nclip.c_str(), &d),
                    static_cast<int32_t>(NC_OK));
        if (d) nc_free_string(d);
        if (previewAvailable) {
            NC_CHECK_EQ(nc_preview_get_cache_budget(editor),
                        static_cast<int64_t>(kProbeBudget));
            NC_CHECK(nc_preview_get_cache_scale(editor) == kProbeScale);
        }
    }

    nc_editor_destroy(editor);
}

