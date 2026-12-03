package com.nairoclip.app

import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.platform.LocalContext
import android.content.Context
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import android.widget.Toast
import kotlinx.coroutines.launch
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.semantics.semantics
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.sin
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog

/**
 * Native non-editor UI route scaffold.
 *
 * Scope deliberately excludes the editing workbench. This host is not installed
 * as the launcher Activity yet: WebView remains the production fallback until
 * route/use-case integration and device acceptance are complete.
 *
 * No bundled/demo media is rendered. Drafts are read from the existing private
 * project directory; editor mutations are handed back through a typed callback.
 */
private data class NcPalette(
    val background: Color, val surface: Color, val surfaceVariant: Color,
    val text: Color, val muted: Color, val stroke: Color
)
private val LocalNcPalette = staticCompositionLocalOf {
    NcPalette(Color(0xFF101112), Color(0xFF1B1D1F), Color(0xFF24272A),
        Color(0xFFF4F5F6), Color(0xFF9A9FA5), Color(0xFF383C40))
}
private val NcBackground: Color
    @Composable get() = LocalNcPalette.current.background
private val NcSurface: Color
    @Composable get() = LocalNcPalette.current.surface
private val NcSurface2: Color
    @Composable get() = LocalNcPalette.current.surfaceVariant
private val NcText: Color
    @Composable get() = LocalNcPalette.current.text
private val NcMuted: Color
    @Composable get() = LocalNcPalette.current.muted
private val NcStroke: Color
    @Composable get() = LocalNcPalette.current.stroke

private enum class NcRoute {
    HOME, SETTINGS, AUTH, PHONE, MEMBERSHIP, TEMPLATES, FILL,
    FAQ, FEEDBACK, LEGAL_INDEX, DIAGNOSTICS, TERMS, PRIVACY,
    MEMBER_TERMS, SDK_LIST, OPEN_SOURCE, COPYRIGHT, AI_NOTICE, AI_MODELS
}

@Composable
fun NativeNonEditorUi(
    refreshKey: Int = 0,
    engineBridge: NativeEngineBridge? = null,
    onOpenEditor: (NativeEditorLaunchRequest) -> Unit
) {
    var route by rememberSaveable { mutableStateOf(NcRoute.HOME) }
    var showCreateDialog by rememberSaveable { mutableStateOf(false) }
    var expandedSettingGroup by rememberSaveable { mutableStateOf<String?>(null) }
    var selectedPlan by rememberSaveable { mutableStateOf("monthly") }
    var projectName by rememberSaveable { mutableStateOf("我的项目") }
    var selectedTemplateId by rememberSaveable { mutableStateOf<String?>(null) }
    var selectedTemplateName by rememberSaveable { mutableStateOf<String?>(null) }
    var selectedTemplateSlotCount by rememberSaveable { mutableIntStateOf(0) }
    var projectAspectRatio by rememberSaveable { mutableStateOf("9:16") }
    var projectResolution by rememberSaveable { mutableStateOf("1080P") }
    var projectFrameRate by rememberSaveable { mutableStateOf("30") }
    var feedback by rememberSaveable { mutableStateOf("") }
    var feedbackKind by rememberSaveable { mutableStateOf("功能异常") }
    var faqExpanded by rememberSaveable { mutableStateOf(-1) }
    var faqSearch by rememberSaveable { mutableStateOf("") }
    var drafts by remember { mutableStateOf(emptyList<NativeDraft>()) }
    var draftLoadError by remember { mutableStateOf<String?>(null) }
    var mediaAssets by remember { mutableStateOf(emptyList<NativeMediaAsset>()) }
    var mediaLoadError by remember { mutableStateOf<String?>(null) }
    var libraryRefreshKey by remember { mutableIntStateOf(0) }
    var selectedMediaFiles by rememberSaveable { mutableStateOf(emptyList<String>()) }
    var mediaImportStatus by remember { mutableStateOf("") }
    var draftSearch by rememberSaveable { mutableStateOf("") }
    var diagnosticLog by remember { mutableStateOf<NativeSupportActions.CrashLogReadResult?>(null) }
    var diagnosticBusy by rememberSaveable { mutableStateOf(false) }
    var confirmClearCrashLog by rememberSaveable { mutableStateOf(false) }
    var authStatus by remember { mutableStateOf("尚未登录") }
    val context = LocalContext.current
    val appPreferences by NativePreferencesRepository.observe(context)
        .collectAsState(initial = NativeAppPreferences())
    val darkTheme = when (appPreferences.appearance) {
        "深色" -> true
        "浅色" -> false
        else -> isSystemInDarkTheme()
    }
    val palette = if (darkTheme) {
        NcPalette(Color(0xFF101112), Color(0xFF1B1D1F), Color(0xFF24272A),
            Color(0xFFF4F5F6), Color(0xFF9A9FA5), Color(0xFF383C40))
    } else {
        NcPalette(Color(0xFFF5F6F7), Color(0xFFFFFFFF), Color(0xFFE9EBED),
            Color(0xFF17191B), Color(0xFF666D73), Color(0xFFD5D8DB))
    }
    val hostActivity = remember(context) { NativeSupportActions.findActivity(context) }
    val authBridge = remember(hostActivity) {
        hostActivity?.let { activity ->
            NativeAuthBridge(activity, null) { provider, ok, _, _, _, error ->
                authStatus = if (ok) {
                    "${provider}授权完成；服务端会话验证尚未接入，当前仍未登录"
                } else {
                    error ?: "授权失败"
                }
                NcNotice(authStatus)
            }
        }
    }
    DisposableEffect(authBridge) {
        onDispose { authBridge?.dispose() }
    }
    BackHandler(enabled = route != NcRoute.HOME || showCreateDialog) {
        if (showCreateDialog) {
            showCreateDialog = false
        } else route = when (route) {
            NcRoute.PHONE -> NcRoute.AUTH
            NcRoute.MEMBERSHIP -> NcRoute.SETTINGS
            NcRoute.TEMPLATES -> NcRoute.HOME
            NcRoute.FILL -> NcRoute.TEMPLATES
            NcRoute.FAQ, NcRoute.FEEDBACK, NcRoute.DIAGNOSTICS, NcRoute.LEGAL_INDEX -> NcRoute.SETTINGS
            NcRoute.TERMS, NcRoute.PRIVACY, NcRoute.MEMBER_TERMS, NcRoute.SDK_LIST,
            NcRoute.OPEN_SOURCE, NcRoute.COPYRIGHT, NcRoute.AI_NOTICE, NcRoute.AI_MODELS -> NcRoute.LEGAL_INDEX
            NcRoute.AUTH -> NcRoute.SETTINGS
            else -> NcRoute.HOME
        }
    }
    NcNotifier.initialize(context)
    val mediaImportScope = rememberCoroutineScope()
    val mediaPicker = rememberLauncherForActivityResult(ActivityResultContracts.OpenMultipleDocuments()) { uris ->
        if (uris.isNotEmpty()) {
            mediaImportScope.launch {
                try {
                    mediaImportStatus = "正在导入素材…"
                    val result = withContext(Dispatchers.IO) {
                        NativeMediaRepository.importUris(context, uris)
                    }
                    mediaAssets = withContext(Dispatchers.IO) {
                        NativeMediaRepository.listAssetsStrict(context)
                    }
                    mediaLoadError = null
                    selectedMediaFiles = selectedMediaFiles + result.imported.map { it.fileName }
                    mediaImportStatus = when {
                        result.imported.isNotEmpty() && result.rejected == 0 ->
                            "已导入 ${result.imported.size} 个素材"
                        result.imported.isNotEmpty() ->
                            "成功导入 ${result.imported.size} 个，失败 ${result.rejected} 个"
                        else -> result.errors.firstOrNull() ?: "没有导入素材"
                    }
                    NcNotice(mediaImportStatus)
                } catch (error: kotlinx.coroutines.CancellationException) {
                    throw error
                } catch (error: Exception) {
                    mediaImportStatus = "素材处理失败：${error.message ?: "请重试"}"
                    NcNotice(mediaImportStatus)
                }
            }
        }
    }
    LaunchedEffect(context, refreshKey, libraryRefreshKey) {
        try {
            val loadedDrafts = withContext(Dispatchers.IO) {
                NativeProjectRepository.listDraftsStrict(context)
            }
            drafts = loadedDrafts
            draftLoadError = null
        } catch (cancelled: kotlinx.coroutines.CancellationException) {
            throw cancelled
        } catch (error: Exception) {
            android.util.Log.w("NcHome", "Unable to enumerate native drafts", error)
            draftLoadError = "草稿目录读取失败：${error.message ?: "请稍后重试"}"
        }

        try {
            val loadedMediaAssets = withContext(Dispatchers.IO) {
                NativeMediaRepository.listAssetsStrict(context)
            }
            mediaAssets = loadedMediaAssets
            mediaLoadError = null
            // Drop stale selections only after a successful library scan. A
            // failed scan must not silently erase the user's saved selection.
            val availableMediaFiles = loadedMediaAssets.mapTo(hashSetOf()) { it.fileName }
            selectedMediaFiles = selectedMediaFiles.filter { it in availableMediaFiles }
        } catch (cancelled: kotlinx.coroutines.CancellationException) {
            throw cancelled
        } catch (error: Exception) {
            android.util.Log.w("NcHome", "Unable to enumerate native media library", error)
            mediaLoadError = "素材库读取失败：${error.message ?: "请稍后重试"}"
        }
    }

    CompositionLocalProvider(LocalNcPalette provides palette) {
      MaterialTheme(
        colorScheme = if (darkTheme) darkColorScheme(
            background = palette.background, surface = palette.surface,
            surfaceVariant = palette.surfaceVariant,
            primary = palette.text, onPrimary = palette.background,
            onBackground = palette.text, onSurface = palette.text,
            secondary = palette.muted, onSurfaceVariant = palette.muted,
            outline = palette.stroke
        ) else lightColorScheme(
            background = palette.background, surface = palette.surface,
            surfaceVariant = palette.surfaceVariant,
            primary = palette.text, onPrimary = palette.background,
            onBackground = palette.text, onSurface = palette.text,
            secondary = palette.muted, onSurfaceVariant = palette.muted,
            outline = palette.stroke
        )
      ) {
        Column(Modifier.fillMaxSize().background(NcBackground)) {
            when (route) {
                NcRoute.HOME -> HomeScreen(
                    onSettings = { route = NcRoute.SETTINGS },
                    onAccount = { route = NcRoute.SETTINGS; expandedSettingGroup = "account" },
                    onCreate = { showCreateDialog = true },
                    onTemplates = { route = NcRoute.TEMPLATES },
                    onReference = { NcNotice("参考仿剪工作流尚未接入") },
                    onBeat = { NcNotice("音乐卡点工作流尚未接入") },
                    onCutout = { NcNotice("智能抠像工作流尚未接入") },
                    drafts = drafts,
                    draftLoadError = draftLoadError,
                    onRetryLibrary = { libraryRefreshKey++ },
                    searchText = draftSearch,
                    onSearch = { draftSearch = it },
                    onDraft = { id -> onOpenEditor(NativeEditorLaunchRequest(NativeEditorEntryMode.OPEN_DRAFT, projectFile = id)) },
                    onDraftsDeleted = { deleted -> drafts = drafts.filterNot { it.fileName in deleted } }
                )
                NcRoute.SETTINGS -> SettingsScreen(
                    refreshKey = refreshKey,
                    expandedGroup = expandedSettingGroup,
                    onToggleGroup = { key -> expandedSettingGroup = if (expandedSettingGroup == key) null else key },
                    onLogin = { route = NcRoute.AUTH },
                    onMembership = { route = NcRoute.MEMBERSHIP },
                    onFeedback = { route = NcRoute.FEEDBACK },
                    onFaq = { route = NcRoute.FAQ },
                    onLegal = { route = NcRoute.LEGAL_INDEX },
                    onPrivacy = { route = NcRoute.PRIVACY },
                    onDiagnostics = { route = NcRoute.DIAGNOSTICS },
                    onBack = { route = NcRoute.HOME }
                )
                NcRoute.AUTH -> SimplePage("登录 / 注册", { route = NcRoute.SETTINGS }) {
                    NcAction("手机号登录") { route = NcRoute.PHONE }
                    NcAction("微信登录") {
                        if (authBridge != null) authBridge.authorize("wechat")
                        else NcNotice("无法获取当前 Android Activity，未调起授权")
                    }
                    NcAction("QQ 登录") {
                        if (authBridge != null) authBridge.authorize("qq")
                        else NcNotice("无法获取当前 Android Activity，未调起授权")
                    }
                    NcMutedText(authStatus)
                    NcMutedText("第三方授权仅取得平台身份信息；服务器会话验证完成前不会标记为已登录。")
                    NcAction("用户协议") { route = NcRoute.TERMS }
                    NcAction("隐私政策") { route = NcRoute.PRIVACY }
                }
                NcRoute.PHONE -> SimplePage("手机号登录", { route = NcRoute.AUTH }) {
                    NcMutedText("短信验证码服务尚未接入，当前无法通过手机号登录或创建账号。")
                    NcMutedText("请返回登录方式页面；微信 / QQ 授权也需等待服务器会话验证服务接入后才能完成登录。")
                }
                NcRoute.MEMBERSHIP -> MembershipScreen(selectedPlan, { selectedPlan = it }, { route = NcRoute.SETTINGS })
                NcRoute.TEMPLATES -> TemplatesScreen(
                    engineBridge = engineBridge,
                    refreshKey = refreshKey,
                    onBack = { route = NcRoute.HOME },
                    onFill = {
                        selectedTemplateId = null
                        selectedTemplateName = null
                        selectedTemplateSlotCount = 0
                        route = NcRoute.FILL
                    },
                    onSelectTemplate = { template ->
                        selectedTemplateId = template.id
                        selectedTemplateName = template.name
                        selectedTemplateSlotCount = template.slotCount
                        route = NcRoute.FILL
                    }
                )
                NcRoute.FILL -> FillScreen(
                    templateName = selectedTemplateName,
                    slotCount = selectedTemplateSlotCount,
                    assets = mediaAssets,
                    mediaLoadError = mediaLoadError,
                    onRetryLibrary = { libraryRefreshKey++ },
                    selectedFiles = selectedMediaFiles,
                    importStatus = mediaImportStatus,
                    onToggleAsset = { file ->
                        selectedMediaFiles = if (file in selectedMediaFiles) selectedMediaFiles - file else selectedMediaFiles + file
                    },
                    onSetSelection = { selectedMediaFiles = it.distinct() },
                    onImport = { mediaPicker.launch(arrayOf("video/*", "image/*", "audio/*")) },
                    onContinue = {
                        route = NcRoute.HOME
                        onOpenEditor(NativeEditorLaunchRequest(
                            mode = NativeEditorEntryMode.NEW_PROJECT,
                            projectName = projectName.trim().ifBlank { "我的项目" },
                            materialFiles = selectedMediaFiles.toList(),
                            templateId = selectedTemplateId
                        ))
                    },
                    onCreateEmpty = {
                        route = NcRoute.HOME
                        selectedTemplateId = null
                        selectedTemplateName = null
                        selectedTemplateSlotCount = 0
                        onOpenEditor(NativeEditorLaunchRequest(
                            mode = NativeEditorEntryMode.NEW_PROJECT,
                            projectName = projectName.trim().ifBlank { "我的项目" },
                            materialFiles = emptyList()
                        ))
                    },
                    onBack = { route = NcRoute.TEMPLATES }
                )
                NcRoute.FAQ -> SimplePage("常见问题", { route = NcRoute.SETTINGS }) {
                    val questions = listOf(
                        "导入的视频没有画面 / 提示引擎未连接" to "Android 安装包构建会检查 FFmpeg 动态库是否实际编入；如果仍无法导入，请通过反馈提供设备型号、媒体格式和完整报错。不同媒体编码的兼容性仍以实际设备测试为准。",
                        "预览画面比我导出的成片模糊" to "预览清晰度由当前编辑器预览策略和设备性能决定；本帮助页不承诺固定降采样比例或暂停后恢复策略。成片质量还取决于源素材和实际导出参数。",
                        "为什么拖动时间轴时画面变模糊了" to "拖动期间的预览表现取决于当前编辑器渲染策略；松手后是否恢复清晰度以实际版本为准。预览画面不等同于最终导出结果。",
                        "工程数据会上传吗" to "工程草稿保存在应用私有目录。登录授权、模型获取及其他联网功能可能连接相应服务；数据处理范围以应用内说明和隐私政策为准。不要将本地保存等同于所有功能完全离线。",
                        "AI 功能显示模型未下载" to "模型未安装或模型交付流程尚未接入时，对应 AI 功能不可用。请以应用内实际模型状态提示为准；模型缺失时不得将处理显示为成功。",
                        "删除的素材还能恢复吗" to "是否可恢复取决于当前编辑器版本是否提供回收站或有效工程快照；本帮助页不承诺删除后可恢复。执行删除前请确认素材和工程状态。",
                        "导出中断 / 切到后台导出失败" to "后台持续导出能力取决于当前版本的任务调度实现和 Android 系统限制；当前不承诺切到后台后仍会持续导出。为避免中断，请暂时保持应用在前台。",
                        "素材在相册里有，但应用里找不到" to "素材被移动、重命名或原文件不可访问时，工程可能显示素材离线。请先确认原文件仍存在；重新链接能力以当前编辑器实际提供的入口为准，不保证所有场景均可自动恢复。"
                    )
                    OutlinedTextField(
                        value = faqSearch,
                        onValueChange = { faqSearch = it },
                        modifier = Modifier.fillMaxWidth(),
                        singleLine = true,
                        label = { Text("搜索常见问题") }
                    )
                    val filteredQuestions = questions.filter { (question, answer) ->
                        val query = faqSearch.trim()
                        query.isEmpty() || question.contains(query, ignoreCase = true) ||
                            answer.contains(query, ignoreCase = true)
                    }
                    if (filteredQuestions.isEmpty()) {
                        NcMutedText("没有找到匹配的问题，请尝试其他关键词。")
                    } else {
                        filteredQuestions.forEach { item ->
                            val index = questions.indexOf(item)
                            NcAccordion(
                                item.first,
                                faqExpanded == index,
                                { faqExpanded = if (faqExpanded == index) -1 else index }
                            ) {
                                NcMutedText(item.second)
                            }
                        }
                    }
                }
                NcRoute.FEEDBACK -> SimplePage("反馈与帮助", { route = NcRoute.SETTINGS }) {
                    listOf("功能异常", "体验建议", "崩溃/闪退", "其他问题").forEach {
                        NcChoice(feedbackKind == it, it) { feedbackKind = it }
                    }
                    OutlinedTextField(feedback, { feedback = it }, label = { Text("问题描述") }, modifier = Modifier.fillMaxWidth(), minLines = 4)
                    NcAction("准备反馈内容") {
                        val description = feedback.trim()
                        if (description.length < 5) {
                            NcNotice("请至少填写 5 个字，便于定位问题")
                        } else {
                            val report = buildString {
                                appendLine("=== NairoClip 意见反馈 ===")
                                appendLine("类型：$feedbackKind")
                                appendLine("系统：${android.os.Build.VERSION.RELEASE} / ${android.os.Build.MODEL}")
                                appendLine("应用版本：${BuildConfig.VERSION_NAME}")
                                appendLine("时间戳：${System.currentTimeMillis()}")
                                appendLine()
                                append(description)
                            }
                            if (NativeSupportActions.openFeedback(context, report)) {
                                NcNotice("已打开系统分享面板，请自行选择发送渠道")
                            } else {
                                NcNotice("无法打开系统分享面板，反馈未发送")
                            }
                        }
                    }
                }
                NcRoute.LEGAL_INDEX -> SimplePage("法律与协议", { route = NcRoute.SETTINGS }) {
                    NcAction("用户协议") { route = NcRoute.TERMS }
                    NcAction("隐私政策") { route = NcRoute.PRIVACY }
                    NcAction("会员服务协议") { route = NcRoute.MEMBER_TERMS }
                    NcAction("第三方 SDK 清单") { route = NcRoute.SDK_LIST }
                    NcAction("开源许可声明") { route = NcRoute.OPEN_SOURCE }
                    NcAction("版权与许可") { route = NcRoute.COPYRIGHT }
                    NcAction("AI 生成内容标识说明") { route = NcRoute.AI_NOTICE }
                    NcAction("AI 功能与模型说明") { route = NcRoute.AI_MODELS }
                }
                NcRoute.TERMS, NcRoute.PRIVACY, NcRoute.MEMBER_TERMS, NcRoute.SDK_LIST, NcRoute.OPEN_SOURCE,
                NcRoute.COPYRIGHT, NcRoute.AI_NOTICE, NcRoute.AI_MODELS -> LegalDocumentScreen(
                    docId = when(route) {
                        NcRoute.TERMS -> "terms"
                        NcRoute.PRIVACY -> "privacy"
                        NcRoute.COPYRIGHT -> "copyright"
                        NcRoute.AI_NOTICE -> "aiNotice"
                        NcRoute.AI_MODELS -> "aiModels"
                        NcRoute.MEMBER_TERMS -> "memberTerms"
                        NcRoute.SDK_LIST -> "sdkList"
                        else -> "openSource"
                    },
                    title = when(route) {
                        NcRoute.TERMS -> "用户协议"
                        NcRoute.PRIVACY -> "隐私政策"
                        NcRoute.MEMBER_TERMS -> "会员服务协议"
                        NcRoute.SDK_LIST -> "第三方 SDK 清单"
                        NcRoute.COPYRIGHT -> "版权与许可"
                        NcRoute.AI_NOTICE -> "AI 生成内容标识说明"
                        NcRoute.AI_MODELS -> "AI 功能与模型说明"
                        else -> "开源许可声明"
                    },
                    onBack = { route = NcRoute.LEGAL_INDEX }
                )
                NcRoute.DIAGNOSTICS -> SimplePage("诊断信息", { route = NcRoute.SETTINGS }) {
                    if (diagnosticBusy) NcMutedText("正在处理诊断日志…")
                    NcAction("读取崩溃日志") {
                        if (!diagnosticBusy) {
                            diagnosticBusy = true
                            mediaImportScope.launch {
                                try {
                                    val result = withContext(Dispatchers.IO) {
                                        NativeSupportActions.readCrashLogResult(context)
                                    }
                                    diagnosticLog = result
                                    NcNotice(
                                        when {
                                            !result.available -> result.errorMessage ?: "诊断日志读取失败"
                                            result.content.isBlank() -> "当前没有崩溃日志记录"
                                            else -> "已读取崩溃日志"
                                        }
                                    )
                                } catch (cancelled: kotlinx.coroutines.CancellationException) {
                                    throw cancelled
                                } catch (error: Exception) {
                                    android.util.Log.w("NcDiagnostics", "Unable to read crash log", error)
                                    NcNotice("诊断日志读取失败")
                                } finally {
                                    diagnosticBusy = false
                                }
                            }
                        }
                    }
                    diagnosticLog?.let { result ->
                        NcMutedText(
                            when {
                                !result.available -> result.errorMessage ?: "诊断日志当前不可读取"
                                result.content.isBlank() -> "当前没有崩溃日志记录"
                                else -> result.content.take(6000)
                            }
                        )
                    }
                    NcAction("导出诊断日志") {
                        if (!diagnosticBusy) {
                            diagnosticBusy = true
                            mediaImportScope.launch {
                                try {
                                    val read = withContext(Dispatchers.IO) {
                                        NativeSupportActions.readCrashLogResult(context)
                                    }
                                    val result = NativeSupportActions.shareCrashLogContent(context, read)
                                    NcNotice(
                                        when {
                                            !result.logAvailable -> result.errorMessage ?: "诊断日志读取失败"
                                            !result.hasContent -> "当前没有可导出的崩溃日志记录"
                                            result.chooserOpened -> "已打开系统分享面板；是否发送由你在系统面板中决定"
                                            else -> result.errorMessage ?: "无法打开系统分享面板"
                                        }
                                    )
                                } catch (cancelled: kotlinx.coroutines.CancellationException) {
                                    throw cancelled
                                } catch (error: Exception) {
                                    android.util.Log.w("NcDiagnostics", "Unable to share crash log", error)
                                    NcNotice("导出诊断日志失败")
                                } finally {
                                    diagnosticBusy = false
                                }
                            }
                        }
                    }
                    NcAction("清除崩溃日志") {
                        if (!diagnosticBusy) confirmClearCrashLog = true
                    }
                }
            }
        }
        if (showCreateDialog) {
            CreateProjectScreen(
                name = projectName,
                onName = { projectName = it },
                ratio = projectAspectRatio,
                onRatio = { projectAspectRatio = it },
                resolution = projectResolution,
                onResolution = { projectResolution = it },
                frameRate = projectFrameRate,
                onFrameRate = { projectFrameRate = it },
                onBack = { showCreateDialog = false },
                onCreate = { request ->
                    showCreateDialog = false
                    onOpenEditor(request)
                }
            )
        }
        if (confirmClearCrashLog) {
            AlertDialog(
                onDismissRequest = { confirmClearCrashLog = false },
                title = { Text("清除崩溃日志？") },
                text = {
                    Text("这会清空应用本机保存的崩溃诊断日志，且无法从应用内恢复。此操作不会删除工程或媒体素材。")
                },
                confirmButton = {
                    TextButton(onClick = {
                        confirmClearCrashLog = false
                        if (!diagnosticBusy) {
                            diagnosticBusy = true
                            mediaImportScope.launch {
                                try {
                                    val cleared = withContext(Dispatchers.IO) {
                                        NativeSupportActions.clearCrashLog(context)
                                    }
                                    if (cleared) {
                                        diagnosticLog = NativeSupportActions.CrashLogReadResult(
                                            available = true,
                                            content = ""
                                        )
                                        NcNotice("崩溃日志已清除")
                                    } else {
                                        NcNotice("清除崩溃日志失败")
                                    }
                                } catch (cancelled: kotlinx.coroutines.CancellationException) {
                                    throw cancelled
                                } catch (error: Exception) {
                                    android.util.Log.w("NcDiagnostics", "Unable to clear crash log", error)
                                    NcNotice("清除崩溃日志失败")
                                } finally {
                                    diagnosticBusy = false
                                }
                            }
                        }
                    }) { Text("确认清除") }
                },
                dismissButton = {
                    TextButton(onClick = { confirmClearCrashLog = false }) { Text("取消") }
                }
            )
        }
      }
    }
}

@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable private fun HomeScreen(
    onSettings: () -> Unit, onAccount: () -> Unit, onCreate: () -> Unit,
    onTemplates: () -> Unit, onReference: () -> Unit, onBeat: () -> Unit,
    onCutout: () -> Unit, drafts: List<NativeDraft>, draftLoadError: String?,
    onRetryLibrary: () -> Unit, searchText: String,
    onSearch: (String) -> Unit, onDraft: (String) -> Unit,
    onDraftsDeleted: (List<String>) -> Unit
) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var manageDrafts by rememberSaveable { mutableStateOf(false) }
    var selectedDraftFiles by rememberSaveable { mutableStateOf(emptyList<String>()) }
    var confirmDeleteDrafts by rememberSaveable { mutableStateOf(false) }
    var deletingDrafts by remember { mutableStateOf(false) }
    BoxWithConstraints(
        Modifier.fillMaxSize().windowInsetsPadding(WindowInsets.safeDrawing).imePadding(),
        contentAlignment = Alignment.TopCenter
    ) {
        val compactWidth = 360.dp
        val mediumWidth = 600.dp
        val expandedWidth = 900.dp
        val horizontalPadding = when {
            maxWidth < compactWidth -> 12.dp
            maxWidth < mediumWidth -> 16.dp
            else -> 24.dp
        }
        val columns = when {
            maxWidth < compactWidth -> 1
            maxWidth < mediumWidth -> 2
            maxWidth < expandedWidth -> 3
            else -> 4
        }
        val layoutWidth = maxWidth.coerceAtMost(960.dp)
        val contentWidth = (layoutWidth - horizontalPadding * 2).coerceAtLeast(1.dp)
        val tileGap = 10.dp
        val tileWidthFraction = (
            (contentWidth - tileGap * (columns - 1)) / columns / contentWidth
        ).coerceIn(0f, 1f)
        Column(
            Modifier.widthIn(max = 960.dp).fillMaxWidth()
                .verticalScroll(rememberScrollState())
                .padding(horizontal = horizontalPadding, vertical = 12.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp)
        ) {
            Row(
                Modifier.fillMaxWidth().padding(bottom = 8.dp),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Box(
                    Modifier.sizeIn(minWidth = 48.dp, minHeight = 48.dp)
                        .background(NcSurface, CircleShape)
                        .clickable(role = Role.Button, onClick = onAccount)
                        .semantics { contentDescription = "账号与安全" },
                    contentAlignment = Alignment.Center
                ) {
                    Text("N", color = NcText, fontSize = 18.sp, fontWeight = FontWeight.Bold)
                }
                NcGearButton(onClick = onSettings)
            }
            Text("开始创作", fontSize = 28.sp, fontWeight = FontWeight.Bold)
            NcAction("开始创作", onCreate)
            Text("快捷创作", color = NcMuted, fontSize = 13.sp)
            FlowRow(
                modifier = Modifier.fillMaxWidth(),
                maxItemsInEachRow = columns,
                horizontalArrangement = Arrangement.spacedBy(10.dp),
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                NcTile("智能成片", Modifier.fillMaxWidth(tileWidthFraction), onTemplates)
                NcTile("参考仿剪", Modifier.fillMaxWidth(tileWidthFraction), onReference)
                NcTile("音乐卡点", Modifier.fillMaxWidth(tileWidthFraction), onBeat)
                NcTile("智能抠像", Modifier.fillMaxWidth(tileWidthFraction), onCutout)
            }
            Spacer(Modifier.height(8.dp))
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically) {
                Text("我的草稿", fontWeight = FontWeight.SemiBold, fontSize = 18.sp)
                TextButton(onClick = {
                    manageDrafts = !manageDrafts
                    selectedDraftFiles = emptyList()
                }) { Text(if (manageDrafts) "完成" else "管理", color = NcText) }
            }
            val filteredDrafts = drafts.filter { draft ->
                searchText.isBlank() || draft.name.contains(searchText.trim(), ignoreCase = true)
            }
            if (manageDrafts) {
                val visibleDraftFiles = filteredDrafts.map { it.fileName }
                val allVisibleSelected = visibleDraftFiles.isNotEmpty() &&
                    visibleDraftFiles.all { it in selectedDraftFiles }
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically) {
                    TextButton(
                        enabled = visibleDraftFiles.isNotEmpty() && !deletingDrafts,
                        onClick = {
                            selectedDraftFiles = if (allVisibleSelected) {
                                selectedDraftFiles - visibleDraftFiles.toSet()
                            } else {
                                (selectedDraftFiles + visibleDraftFiles).distinct()
                            }
                        }
                    ) { Text(if (allVisibleSelected) "取消全选" else "全选当前结果", color = NcMuted) }
                    TextButton(enabled = selectedDraftFiles.isNotEmpty() && !deletingDrafts,
                        onClick = { confirmDeleteDrafts = true }) {
                        Text("删除所选（${selectedDraftFiles.size}）", color = NcText)
                    }
                }
            }
            OutlinedTextField(
                value = searchText, onValueChange = onSearch,
                modifier = Modifier.fillMaxWidth(), singleLine = true,
                label = { Text("搜索草稿名称") }
            )
            draftLoadError?.let {
                NcMutedText(it)
                NcAction("重试读取草稿", onRetryLibrary)
            }
            if (filteredDrafts.isEmpty()) {
                if (draftLoadError == null) {
                    NcMutedText(
                        if (drafts.isEmpty()) "暂无草稿。创建项目后会显示在这里。"
                        else "没有匹配的草稿，请更换关键词。"
                    )
                }
            } else {
                filteredDrafts.forEach { draft ->
                    val selected = draft.fileName in selectedDraftFiles
                    Row(
                        Modifier.fillMaxWidth().defaultMinSize(minHeight = 56.dp)
                            .background(if (manageDrafts && selected) NcSurface2 else NcSurface, RoundedCornerShape(10.dp))
                            .then(
                                if (manageDrafts) {
                                    Modifier.toggleable(
                                        value = selected,
                                        role = Role.Checkbox,
                                        onValueChange = { checked ->
                                            selectedDraftFiles = if (checked) {
                                                (selectedDraftFiles + draft.fileName).distinct()
                                            } else {
                                                selectedDraftFiles - draft.fileName
                                            }
                                        }
                                    )
                                } else {
                                    Modifier.clickable(role = Role.Button) { onDraft(draft.fileName) }
                                }
                            )
                            .semantics {
                                contentDescription = "草稿：${draft.name}"
                                stateDescription = if (manageDrafts) {
                                    if (selected) "已选择" else "未选择"
                                } else {
                                    "打开草稿"
                                }
                            }
                            .padding(horizontal = 14.dp, vertical = 12.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        if (manageDrafts) {
                            Checkbox(checked = selected, onCheckedChange = {
                                selectedDraftFiles = if (it) selectedDraftFiles + draft.fileName
                                else selectedDraftFiles - draft.fileName
                            })
                            Spacer(Modifier.width(8.dp))
                        }
                        Column(Modifier.weight(1f)) {
                            Text(draft.name, color = NcText, fontWeight = FontWeight.Medium)
                            Text(
                                "${NativeProjectRepository.formatModified(draft.modifiedAt)} · ${NativeProjectRepository.formatBytes(draft.bytes)}",
                                color = NcMuted, fontSize = 11.sp, modifier = Modifier.padding(top = 4.dp)
                            )
                        }
                    }
                }
            }
            if (confirmDeleteDrafts) {
                AlertDialog(
                    onDismissRequest = { if (!deletingDrafts) confirmDeleteDrafts = false },
                    title = { Text("删除所选草稿？") },
                    text = { Text("将删除选中的工程草稿文件。素材库中的原始导入文件会保留，不会因删除草稿而被误删。此操作无法撤销。") },
                    confirmButton = {
                        TextButton(enabled = !deletingDrafts, onClick = {
                            deletingDrafts = true
                            scope.launch {
                                val requestedFiles = selectedDraftFiles.distinct()
                                try {
                                    val deleted = withContext(Dispatchers.IO) {
                                        NativeProjectRepository.deleteDrafts(context, requestedFiles)
                                    }
                                    val failedFiles = requestedFiles.filterNot { it in deleted }
                                    deletingDrafts = false
                                    confirmDeleteDrafts = false
                                    selectedDraftFiles = failedFiles
                                    onDraftsDeleted(deleted)
                                    when {
                                        failedFiles.isEmpty() -> {
                                            NcNotice("已删除 ${deleted.size} 个草稿")
                                            manageDrafts = false
                                        }
                                        deleted.isNotEmpty() -> {
                                            NcNotice("已删除 ${deleted.size} 个草稿，另有 ${failedFiles.size} 个失败；失败项仍保持选中")
                                        }
                                        else -> {
                                            NcNotice("草稿删除失败，文件未发生变化；所选项目已保留")
                                        }
                                    }
                                } catch (cancelled: kotlinx.coroutines.CancellationException) {
                                    throw cancelled
                                } catch (error: Exception) {
                                    android.util.Log.e("NcHome", "Unable to delete selected drafts", error)
                                    deletingDrafts = false
                                    confirmDeleteDrafts = false
                                    NcNotice("删除草稿时发生错误，所选项目已保留")
                                }
                            }
                        }) { Text(if (deletingDrafts) "正在删除…" else "确认删除") }
                    },
                    dismissButton = {
                        TextButton(enabled = !deletingDrafts, onClick = { confirmDeleteDrafts = false }) {
                            Text("取消")
                        }
                    }
                )
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable private fun FillScreen(
    templateName: String?,
    slotCount: Int,
    assets: List<NativeMediaAsset>,
    mediaLoadError: String?,
    onRetryLibrary: () -> Unit,
    selectedFiles: List<String>,
    importStatus: String,
    onToggleAsset: (String) -> Unit,
    onSetSelection: (List<String>) -> Unit,
    onImport: () -> Unit,
    onContinue: () -> Unit,
    onCreateEmpty: () -> Unit,
    onBack: () -> Unit
) = SimplePage("素材库 / 填充素材", onBack) {
    var searchText by rememberSaveable { mutableStateOf("") }
    var mediaType by rememberSaveable { mutableStateOf("全部") }
    if (templateName != null) {
        Text("当前模板：$templateName", color = NcText, fontWeight = FontWeight.SemiBold)
        NcMutedText("模板包含 $slotCount 个镜头槽位。选择的视频和图片将作为项目素材交给编辑器宿主。")
        if (slotCount > 0) {
            Text("模板镜头槽位", color = NcText, fontWeight = FontWeight.SemiBold)
            FlowRow(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                (0 until slotCount).forEach { index ->
                    Column(
                        Modifier.widthIn(min = 112.dp).weight(1f, fill = false)
                            .background(NcSurface, RoundedCornerShape(12.dp))
                            .padding(12.dp),
                        verticalArrangement = Arrangement.spacedBy(6.dp)
                    ) {
                        Text("参考镜头 ${(index + 1).toString().padStart(2, '0')}",
                            color = NcText, fontWeight = FontWeight.Medium, fontSize = 12.sp)
                        Box(
                            Modifier.fillMaxWidth().aspectRatio(16f / 9f)
                                .background(NcSurface2, RoundedCornerShape(8.dp)),
                            contentAlignment = Alignment.Center
                        ) {
                            NcMutedText("自动匹配")
                        }
                    }
                }
            }
            NcMutedText("本机引擎会按模板规则自动匹配镜头槽位；当前页面不显示逐槽位预览或手动替换结果。")
        }
    }
    NcMutedText("没有预置或样例素材。导入的文件仅保存在本机应用私有目录。")
    NcAction("从设备导入视频、图片或音频", onImport)
    if (importStatus.isNotBlank()) NcMutedText(importStatus)
    Text("本机素材库（${assets.size}）", color = NcText, fontWeight = FontWeight.SemiBold)
    if (mediaLoadError != null) {
        NcMutedText(mediaLoadError)
        NcAction("重试读取素材库", onRetryLibrary)
    }
    if (assets.isEmpty()) {
        if (mediaLoadError == null) NcMutedText("素材库为空。导入素材后会显示在这里。")
    } else {
        OutlinedTextField(
            value = searchText,
            onValueChange = { searchText = it.take(100) },
            modifier = Modifier.fillMaxWidth(),
            singleLine = true,
            label = { Text("搜索素材名称") },
            placeholder = { Text("输入文件名或关键词") }
        )
        NcOptionRow("素材类型", listOf("全部", "视频", "图片", "音频"), mediaType) { mediaType = it }
        val filteredAssets = assets.filter { asset ->
            val matchesType = when (mediaType) {
                "视频" -> asset.mimeType.startsWith("video/")
                "图片" -> asset.mimeType.startsWith("image/")
                "音频" -> asset.mimeType.startsWith("audio/")
                else -> true
            }
            matchesType && (searchText.isBlank() || asset.displayName.contains(searchText.trim(), ignoreCase = true))
        }
        val visibleFiles = filteredAssets.map { it.fileName }
        val allVisibleSelected = visibleFiles.isNotEmpty() && visibleFiles.all { it in selectedFiles }
        Row(
            Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text("显示 ${filteredAssets.size} / ${assets.size} 个素材", color = NcMuted, fontSize = 12.sp)
            if (filteredAssets.isNotEmpty()) {
                TextButton(onClick = {
                    onSetSelection(
                        if (allVisibleSelected) selectedFiles - visibleFiles.toSet()
                        else (selectedFiles + visibleFiles).distinct()
                    )
                }) {
                    Text(if (allVisibleSelected) "取消选中当前结果" else "全选当前结果", color = NcText)
                }
            }
        }
        if (filteredAssets.isEmpty()) {
            NcMutedText("没有符合当前搜索和类型筛选条件的素材。")
        } else {
            filteredAssets.forEach { asset ->
                val selected = asset.fileName in selectedFiles
                Row(
                    Modifier.fillMaxWidth()
                        .defaultMinSize(minHeight = 64.dp)
                        .background(if (selected) NcSurface2 else NcSurface, RoundedCornerShape(10.dp))
                        .toggleable(
                            value = selected,
                            role = Role.Checkbox,
                            onValueChange = { onToggleAsset(asset.fileName) }
                        )
                        .padding(horizontal = 12.dp, vertical = 10.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Checkbox(checked = selected, onCheckedChange = null)
                    Column(Modifier.weight(1f)) {
                        Text(asset.displayName, color = NcText, fontSize = 13.sp)
                        Text(
                            "${asset.mimeType} · ${NativeProjectRepository.formatBytes(asset.bytes)}",
                            color = NcMuted, fontSize = 11.sp
                        )
                    }
                }
            }
        }
    }
    NcMutedText("已选择 ${selectedFiles.size} 个素材。筛选不会清除已选项；选择的文件会随新建项目请求交给编辑器宿主。")
    if (selectedFiles.isNotEmpty()) {
        NcAction(
            if (templateName != null) "套用模板并进入编辑器（${selectedFiles.size}）"
            else "使用所选素材继续创作（${selectedFiles.size}）",
            onContinue
        )
    } else {
        NcMutedText("选择至少一个素材后，可将素材交给编辑器宿主继续创作。")
    }
    NcAction("跳过导入，创建空白项目", onCreateEmpty)
}

@Composable private fun CreateProjectScreen(
    name: String,
    onName: (String) -> Unit,
    ratio: String,
    onRatio: (String) -> Unit,
    resolution: String,
    onResolution: (String) -> Unit,
    frameRate: String,
    onFrameRate: (String) -> Unit,
    onBack: () -> Unit,
    onCreate: (NativeEditorLaunchRequest) -> Unit
) {
    Dialog(onDismissRequest = onBack) {
        Surface(
            modifier = Modifier.widthIn(max = 560.dp).fillMaxWidth(),
            shape = RoundedCornerShape(22.dp),
            color = NcSurface,
            tonalElevation = 6.dp
        ) {
            Column(
                Modifier.fillMaxWidth().verticalScroll(rememberScrollState()).padding(20.dp),
                verticalArrangement = Arrangement.spacedBy(14.dp)
            ) {
                Text("新建项目", color = NcText, fontSize = 21.sp, fontWeight = FontWeight.SemiBold)
                OutlinedTextField(
                    value = name,
                    onValueChange = { value ->
                        onName(value.filter { it.isLetterOrDigit() || it == ' ' || it == '_' || it == '-' }.take(80))
                    },
                    label = { Text("项目名称") },
                    supportingText = {
                        Text("最多 80 个字符；支持中英文、数字、空格、下划线和连字符。")
                    },
                    modifier = Modifier.fillMaxWidth(),
                    singleLine = true
                )
                NcOptionRow("画面比例", listOf("9:16","16:9","1:1","4:3"), ratio, onRatio)
                NcOptionRow("分辨率", listOf("1080P","2K","4K"), resolution, onResolution)
                NcOptionRow("帧率", listOf("24","30","60"), frameRate, onFrameRate)
                Row(
                    Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(10.dp, Alignment.End),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    TextButton(onClick = onBack, modifier = Modifier.heightIn(min = 48.dp)) {
                        Text("取消", color = NcMuted)
                    }
                    Button(
                        onClick = {
                            onCreate(NativeEditorLaunchRequest(
                                mode = NativeEditorEntryMode.NEW_PROJECT,
                                projectName = name.trim().ifBlank { "我的项目" },
                                aspectRatio = ratio,
                                resolution = resolution,
                                frameRate = frameRate
                            ))
                        },
                        modifier = Modifier.heightIn(min = 48.dp)
                    ) {
                        Text("创建项目")
                    }
                }
            }
        }
    }
}

private data class NativeStorageSummary(
    val draftCount: Int,
    val draftBytes: Long,
    val mediaCount: Int,
    val mediaBytes: Long,
    val crashLogBytes: Long
) {
    companion object {
        private fun listReadableFiles(directory: java.io.File, optional: Boolean = false): List<java.io.File> {
            if (!directory.exists() && optional) return emptyList()
            check(directory.isDirectory && directory.canRead()) {
                "无法读取目录：${directory.name}"
            }
            return requireNotNull(directory.listFiles()) {
                "无法枚举目录：${directory.name}"
            }.filter { it.isFile }
        }

        fun read(context: Context): NativeStorageSummary {
            val draftFiles = listReadableFiles(context.filesDir)
                .filter { it.extension.equals("nclip", ignoreCase = true) }
            val mediaDirectory = java.io.File(context.filesDir, "media_assets")
            val mediaFiles = listReadableFiles(mediaDirectory, optional = true)
                .filter { !it.name.startsWith(".") && !it.name.endsWith(".part") }
            val crashLog = java.io.File(context.filesDir, "crash.log")
            check(!crashLog.exists() || (crashLog.isFile && crashLog.canRead())) {
                "无法读取崩溃日志文件"
            }
            return NativeStorageSummary(
                draftCount = draftFiles.size,
                draftBytes = draftFiles.sumOf { it.length() },
                mediaCount = mediaFiles.size,
                mediaBytes = mediaFiles.sumOf { it.length() },
                crashLogBytes = if (crashLog.isFile) crashLog.length() else 0L
            )
        }
    }
}

@Composable private fun SettingsScreen(
    refreshKey: Int,
    expandedGroup: String?, onToggleGroup: (String) -> Unit, onLogin: () -> Unit,
    onMembership: () -> Unit, onFeedback: () -> Unit, onFaq: () -> Unit,
    onLegal: () -> Unit, onPrivacy: () -> Unit,
    onDiagnostics: () -> Unit, onBack: () -> Unit
) {
    val context = LocalContext.current
    val preferences by NativePreferencesRepository.observe(context)
        .collectAsState(initial = NativeAppPreferences())
    val scope = rememberCoroutineScope()
    var storageSummary by remember { mutableStateOf<NativeStorageSummary?>(null) }
    var storageError by remember { mutableStateOf<String?>(null) }
    var storageRefreshKey by remember { mutableIntStateOf(0) }
    LaunchedEffect(context, refreshKey, storageRefreshKey) {
        storageSummary = null
        storageError = null
        try {
            storageSummary = withContext(Dispatchers.IO) { NativeStorageSummary.read(context) }
        } catch (cancelled: kotlinx.coroutines.CancellationException) {
            throw cancelled
        } catch (error: Exception) {
            android.util.Log.w("NcSettings", "Unable to read local storage usage", error)
            storageError = "本机占用统计失败：${error.message ?: "无法读取本地文件"}"
        }
    }

    SimplePage("设置", onBack) {
        Column(
            Modifier.fillMaxWidth().background(NcSurface, RoundedCornerShape(16.dp)).padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Row(
                Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(12.dp)
            ) {
                Box(
                    Modifier.size(52.dp).background(NcSurface2, CircleShape),
                    contentAlignment = Alignment.Center
                ) {
                    Text("N", color = NcText, fontSize = 20.sp, fontWeight = FontWeight.Bold)
                }
                Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(3.dp)) {
                    Text("未登录", color = NcText, fontWeight = FontWeight.SemiBold)
                    Text("ID：—", color = NcMuted, fontSize = 12.sp)
                }
            }
            NcMutedText("登录后可查看账号与会员权益；本机草稿仍保存在当前设备。")
            NcAction("登录 / 账号管理", onLogin)
        }
        NcAccordion("账号与安全", expandedGroup == "account", { onToggleGroup("account") }) {
            NcMutedText("当前未建立经服务端验证的登录会话；手机号绑定、账号资料和安全操作将在认证服务接入后显示。")
        }
        NcAccordion("会员与权益", expandedGroup == "membership", { onToggleGroup("membership") }) {
            NcAction("查看会员方案", onMembership)
        }
        NcAccordion("通用设置", expandedGroup == "general", { onToggleGroup("general") }) {
            NcMutedText("界面语言目前仅支持简体中文；多语言界面尚未接入。")
            NcOptionRow("外观", listOf("跟随系统", "深色", "浅色"), preferences.appearance) {
                val requestedAppearance = it
                scope.launch {
                    try {
                        NativePreferencesRepository.setAppearance(context, requestedAppearance)
                    } catch (cancelled: kotlinx.coroutines.CancellationException) {
                        throw cancelled
                    } catch (error: Exception) {
                        android.util.Log.e("NcSettings", "Unable to persist appearance preference", error)
                        NcNotice("外观设置保存失败，请重试")
                    }
                }
            }
        }
        NcAccordion("通知", expandedGroup == "notifications", { onToggleGroup("notifications") }) {
            NcMutedText("草稿、导出完成及会员活动的通知投递服务尚未接入，当前没有可生效的通知开关。")
        }
        NcAccordion("剪辑偏好", expandedGroup == "editing", { onToggleGroup("editing") }) {
            NcMutedText("默认画幅、帧率与导出偏好将在编辑器配置接口接通后生效；当前不修改编辑工作台。")
        }
        NcAccordion("存储与支持", expandedGroup == "storage", { onToggleGroup("storage") }) {
            val usage = storageSummary
            if (usage == null) {
                NcMutedText(storageError ?: "正在统计本机草稿、素材与崩溃日志…")
            } else {
                NcMutedText("草稿：${usage.draftCount} 个 · ${NativeProjectRepository.formatBytes(usage.draftBytes)}")
                NcMutedText("素材：${usage.mediaCount} 个 · ${NativeProjectRepository.formatBytes(usage.mediaBytes)}")
                NcMutedText("崩溃日志：${NativeProjectRepository.formatBytes(usage.crashLogBytes)}")
                NcMutedText("模型占用：—（模型目录统计接口尚未接入）")
                NcMutedText("代理素材：—（代理目录统计接口尚未接入）")
                NcMutedText("以上仅统计 NairoClip 原生页面管理的本地文件；未接入的数据明确显示为未知，不估算占用。")
            }
            NcAction("重新统计本机占用") { storageRefreshKey++ }
            NcAction("诊断信息", onDiagnostics)
            NcAction("应用权限管理") {
                if (!NativeSupportActions.openAppSettings(context)) NcNotice("无法打开 Android 应用权限设置")
            }
        }
        NcAccordion("隐私与安全", expandedGroup == "privacy", { onToggleGroup("privacy") }) {
            NcMutedText("剪辑工程与素材默认保存在应用私有目录。应用权限由 Android 系统控制。")
            NcAction("查看应用权限") {
                if (!NativeSupportActions.openAppSettings(context)) NcNotice("无法打开 Android 应用权限设置")
            }
            NcAction("隐私政策", onPrivacy)
        }
        NcAccordion("帮助与反馈", expandedGroup == "help", { onToggleGroup("help") }) {
            NcAction("常见问题", onFaq)
            NcAction("反馈与帮助", onFeedback)
        }
        NcAccordion("关于与法律", expandedGroup == "legal", { onToggleGroup("legal") }) {
            NcMutedText("NairoClip 版本：${BuildConfig.VERSION_NAME}")
            NcAction("法律与协议", onLegal)
        }
    }
}

@Composable private fun MembershipScreen(selected: String, onSelect: (String) -> Unit, onBack: () -> Unit) =
    SimplePage("NairoClip Pro", onBack) {
        PlanCard(
            "月卡", "新用户首月 ¥9（规划）",
            "首月优惠资格与后续续费价格待服务端及应用商店商品配置确认",
            selected == "monthly", { onSelect("monthly") }
        )
        PlanCard(
            "年卡", "价格待配置",
            "正式价格、订阅周期与优惠信息将在商品目录接入后显示",
            selected == "annual", { onSelect("annual") }
        )
        PlanCard(
            "永久会员", "价格待配置",
            "是否提供一次性购买及其权益范围，需以正式商品配置为准",
            selected == "lifetime", { onSelect("lifetime") }
        )
        NcMutedText("当前价格仅展示新用户首月 ¥9 的规划概念，不代表已上架商品或可购买报价。应用内商品目录、支付与订单验证尚未接入；本页不会创建订单或发起扣款。正式价格、优惠资格、续费周期、税费及 AI 配额均以服务端和应用商店校验结果为准。")
        NcAction("开通所选方案") { NcNotice("应用内购买与订单验证尚未接入，未发起扣款") }
    }

@Composable private fun PlanCard(title: String, price: String, detail: String, selected: Boolean, onClick: () -> Unit) {
    Column(
        Modifier.fillMaxWidth()
            .padding(vertical = 6.dp)
            .background(if (selected) NcSurface2 else NcSurface, RoundedCornerShape(14.dp))
            .selectable(selected = selected, role = Role.RadioButton, onClick = onClick)
            .defaultMinSize(minHeight = 112.dp)
            .padding(16.dp)
    ) {
        Row(
            Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(title, modifier = Modifier.weight(1f), fontWeight = FontWeight.SemiBold)
            if (selected) Text("已选择", color = NcText, fontSize = 12.sp)
        }
        Text(price, fontSize = 25.sp, fontWeight = FontWeight.Bold, modifier = Modifier.padding(top = 8.dp))
        Text(detail, color = NcMuted, fontSize = 12.sp, modifier = Modifier.padding(top = 6.dp))
        Text(
            "包含 Pro 专业功能；AI 功能按实际服务额度与模型可用性使用。",
            color = NcMuted, fontSize = 12.sp, modifier = Modifier.padding(top = 12.dp)
        )
    }
}

private data class NativeTemplateSummary(
    val id: String,
    val name: String,
    val category: String,
    val slotCount: Int,
    val totalDurationUs: Long,
    val musicHint: String
)

@OptIn(ExperimentalLayoutApi::class)
@Composable private fun TemplatesScreen(
    engineBridge: NativeEngineBridge?,
    refreshKey: Int,
    onBack: () -> Unit,
    onFill: () -> Unit,
    onSelectTemplate: (NativeTemplateSummary) -> Unit
) {
    var templates by remember { mutableStateOf(emptyList<NativeTemplateSummary>()) }
    var loading by remember { mutableStateOf(true) }
    var loadError by remember { mutableStateOf<String?>(null) }
    var query by rememberSaveable { mutableStateOf("") }
    var category by rememberSaveable { mutableStateOf("全部") }
    var selectedTemplateId by rememberSaveable { mutableStateOf<String?>(null) }
    var retryKey by remember { mutableIntStateOf(0) }

    LaunchedEffect(engineBridge, refreshKey, retryKey) {
        loading = true
        loadError = null
        templates = emptyList()
        selectedTemplateId = null
        if (engineBridge == null) {
            loadError = "原生引擎不可用，无法读取模板目录。"
            loading = false
        } else {
            try {
                val loaded = withContext(Dispatchers.IO) {
                    val response = org.json.JSONObject(engineBridge.call("nc_template_list", "{}"))
                    check(response.optBoolean("ok")) {
                        response.optString("message").ifBlank { "引擎未能读取模板目录" }
                    }
                    val raw = response.opt("result")
                    val array = when (raw) {
                        is org.json.JSONArray -> raw
                        is String -> org.json.JSONArray(raw)
                        else -> org.json.JSONArray()
                    }
                    buildList {
                        for (index in 0 until array.length()) {
                            val item = array.optJSONObject(index) ?: continue
                            val id = item.optString("id").trim()
                            if (id.isEmpty()) continue
                            add(
                                NativeTemplateSummary(
                                    id = id,
                                    name = item.optString("name").ifBlank { id },
                                    category = item.optString("category").ifBlank { "未分类" },
                                    slotCount = item.optInt("slotCount").coerceAtLeast(0),
                                    totalDurationUs = item.optLong("totalDurationUs").coerceAtLeast(0L),
                                    musicHint = item.optString("musicHint")
                                )
                            )
                        }
                    }
                }
                templates = loaded
            } catch (cancelled: kotlinx.coroutines.CancellationException) {
                throw cancelled
            } catch (error: Exception) {
                loadError = "读取模板失败：${error.message ?: "未知错误"}"
                android.util.Log.w("NcTemplates", "Unable to load native template catalog", error)
            } finally {
                loading = false
            }
        }
    }

    val categories = listOf("全部") + templates.map { it.category }.distinct()
    val filtered = templates.filter { item ->
        (category == "全部" || item.category == category) &&
            (query.isBlank() || listOf(item.name, item.category, item.musicHint)
                .any { it.contains(query.trim(), ignoreCase = true) })
    }
    val selectedTemplate = filtered.firstOrNull { it.id == selectedTemplateId }

    SimplePage("AI 模板剪辑", onBack) {
        NcMutedText("模板信息来自本机引擎目录；不会展示虚构封面或样例模板。")
        NcAction("使用本机素材创作", onFill)
        OutlinedTextField(
            value = query,
            onValueChange = { query = it.take(80) },
            modifier = Modifier.fillMaxWidth(),
            singleLine = true,
            label = { Text("搜索模板") },
            placeholder = { Text("名称、分类或音乐提示") }
        )
        FlowRow(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            categories.forEach { item ->
                NcChoice(category == item, item) {
                    category = item
                    selectedTemplateId = null
                }
            }
        }
        when {
            loading -> NcMutedText("正在读取本机模板目录…")
            loadError != null -> {
                NcMutedText(loadError!!)
                NcAction("重试读取模板目录") { retryKey++ }
            }
            templates.isEmpty() -> NcMutedText("本机模板目录为空，当前没有可用模板。")
            filtered.isEmpty() -> NcMutedText("没有匹配的模板，请调整搜索词或分类。")
            else -> {
                Text("显示 ${filtered.size} / ${templates.size} 个模板", color = NcMuted, fontSize = 12.sp)
                filtered.forEach { item ->
                    val selected = selectedTemplateId == item.id
                    Column(
                        Modifier.fillMaxWidth()
                            .background(if (selected) NcSurface2 else NcSurface, RoundedCornerShape(14.dp))
                            .selectable(
                                selected = selected,
                                role = Role.RadioButton,
                                onClick = { selectedTemplateId = item.id }
                            )
                            .padding(14.dp),
                        verticalArrangement = Arrangement.spacedBy(8.dp)
                    ) {
                        Box(
                            Modifier.fillMaxWidth().aspectRatio(16f / 7f)
                                .background(NcSurface2, RoundedCornerShape(10.dp)),
                            contentAlignment = Alignment.Center
                        ) {
                            NcMutedText("暂无封面")
                        }
                        Row(
                            Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween,
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Text(item.category, color = NcMuted, fontSize = 12.sp)
                            if (selected) Text("已选择", color = NcText, fontSize = 12.sp)
                        }
                        Text(item.name, color = NcText, fontWeight = FontWeight.SemiBold)
                        Text(
                            "${item.slotCount} 个镜头 · 需 ${item.slotCount} 段素材 · ${if (item.totalDurationUs > 0) "%.1f 秒".format(item.totalDurationUs / 1_000_000.0) else "时长未知"}",
                            color = NcMuted, fontSize = 12.sp
                        )
                        if (item.musicHint.isNotBlank()) NcMutedText("音乐提示：${item.musicHint}")
                    }
                }
            }
        }
        if (selectedTemplate != null) {
            NcAction("用「${selectedTemplate.name}」开始", onClick = { onSelectTemplate(selectedTemplate) })
        } else if (templates.isNotEmpty()) {
            NcMutedText("选择一个模板后继续。")
        }
    }
}

@Composable private fun LegalDocumentScreen(docId: String, title: String, onBack: () -> Unit) {
    val context = LocalContext.current
    var document by remember(docId) { mutableStateOf<NativeLegalDocument?>(null) }
    var loaded by remember(docId) { mutableStateOf(false) }
    DisposableEffect(context, docId) {
        val dispose = NativeLegalDocumentLoader.load(context, docId) {
            document = it
            loaded = true
        }
        onDispose { dispose() }
    }
    SimplePage(title, onBack) {
        val doc = document
        if (doc == null) {
            NcMutedText(
                if (!loaded) "正在读取版本化法律文本…" else
                    "该文档尚无已核验的正式文本。当前不展示虚构条款。"
            )
        } else {
            NcMutedText("更新日期：${doc.updated} · 法律文本版本")
            doc.sections.forEach { section ->
                Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Text(section.heading, color = NcText, fontWeight = FontWeight.SemiBold)
                    section.paragraphs.forEach { paragraph ->
                        Text(paragraph, color = NcMuted, fontSize = 13.sp, lineHeight = 21.sp)
                    }
                }
            }
            NcAction("复制全文") {
                val plain = buildString {
                    appendLine(doc.title)
                    appendLine("更新日期：${doc.updated}")
                    doc.sections.forEach { section ->
                        appendLine()
                        appendLine(section.heading)
                        section.paragraphs.forEach { appendLine(it) }
                    }
                }
                NcNotice(if (NativeSupportActions.copyText(context, plain)) "全文已复制" else "复制失败")
            }
        }
    }
}

@Composable private fun SimplePage(title: String, onBack: () -> Unit, content: @Composable ColumnScope.() -> Unit) {
    BoxWithConstraints(
        Modifier.fillMaxSize().windowInsetsPadding(WindowInsets.safeDrawing).imePadding(),
        contentAlignment = Alignment.TopCenter
    ) {
        val horizontalPadding = when {
            maxWidth < 360.dp -> 12.dp
            maxWidth < 600.dp -> 16.dp
            else -> 24.dp
        }
        Column(
            Modifier.widthIn(max = 720.dp).fillMaxWidth()
                .verticalScroll(rememberScrollState())
                .padding(horizontal = horizontalPadding, vertical = 12.dp),
            verticalArrangement = Arrangement.spacedBy(14.dp)
        ) {
            Row(
                Modifier.fillMaxWidth().defaultMinSize(minHeight = 48.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                NcBackButton(onClick = onBack)
                Text(
                    title,
                    modifier = Modifier.weight(1f),
                    fontSize = 21.sp,
                    fontWeight = FontWeight.SemiBold
                )
            }
            content()
        }
    }
}

@Composable private fun NcBackButton(onClick: () -> Unit) {
    val muted = NcMuted
    Box(Modifier.sizeIn(minWidth = 48.dp, minHeight = 48.dp)
        .clickable(role = Role.Button, onClick = onClick)
        .semantics { contentDescription = "返回" }, contentAlignment = Alignment.Center) {
        Canvas(Modifier.size(22.dp)) {
            val x = size.width
            val y = size.height
            drawLine(muted, Offset(x * 0.78f, y * 0.5f), Offset(x * 0.22f, y * 0.5f), 2.dp.toPx(), StrokeCap.Round)
            drawLine(muted, Offset(x * 0.48f, y * 0.22f), Offset(x * 0.20f, y * 0.5f), 2.dp.toPx(), StrokeCap.Round)
            drawLine(muted, Offset(x * 0.20f, y * 0.5f), Offset(x * 0.48f, y * 0.78f), 2.dp.toPx(), StrokeCap.Round)
        }
    }
}

@Composable private fun NcGearButton(onClick: () -> Unit) {
    val muted = NcMuted
    Box(Modifier.sizeIn(minWidth = 48.dp, minHeight = 48.dp)
        .clickable(role = Role.Button, onClick = onClick)
        .semantics { contentDescription = "设置" }, contentAlignment = Alignment.Center) {
        Canvas(Modifier.size(22.dp)) {
            val c = Offset(size.width / 2f, size.height / 2f)
            val inner = 5.dp.toPx()
            val outer = 9.dp.toPx()
            for (i in 0 until 8) {
                val angle = i * PI / 4.0
                val x = cos(angle).toFloat()
                val y = sin(angle).toFloat()
                drawLine(muted, Offset(c.x + x * inner, c.y + y * inner),
                    Offset(c.x + x * outer, c.y + y * outer), 2.dp.toPx(), StrokeCap.Round)
            }
            drawCircle(muted, 5.dp.toPx(), c, style = Stroke(2.dp.toPx()))
        }
    }
}

@Composable private fun NcAction(label: String, onClick: () -> Unit) {
    TextButton(
        onClick = onClick,
        modifier = Modifier.fillMaxWidth().heightIn(min = 48.dp)
            .background(NcSurface, RoundedCornerShape(10.dp))
    ) {
        Text(label, modifier = Modifier.padding(horizontal = 12.dp, vertical = 10.dp), color = NcText)
    }
}
@Composable private fun NcTile(label: String, modifier: Modifier, onClick: () -> Unit) {
    Box(
        modifier.defaultMinSize(minHeight = 82.dp)
            .background(NcSurface, RoundedCornerShape(12.dp))
            .clickable(role = Role.Button, onClick = onClick)
            .padding(12.dp),
        contentAlignment = Alignment.CenterStart
    ) {
        Text(label, color = NcText, fontWeight = FontWeight.Medium)
    }
}
@Composable private fun NcMutedText(text: String) { Text(text, color = NcMuted, fontSize = 13.sp) }
@Composable private fun NcChoice(selected: Boolean, label: String, onClick: () -> Unit) {
    Box(
        Modifier.defaultMinSize(minWidth = 48.dp, minHeight = 48.dp)
            .background(if (selected) NcSurface2 else NcSurface, RoundedCornerShape(18.dp))
            .selectable(
                selected = selected,
                role = Role.RadioButton,
                onClick = onClick
            )
            .padding(horizontal = 12.dp, vertical = 8.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(label, color = if (selected) NcText else NcMuted, fontSize = 12.sp)
    }
}
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable private fun NcOptionRow(title: String, options: List<String>, value: String, onSelect: (String) -> Unit) {
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Text(title, color = NcMuted, fontSize = 12.sp)
        FlowRow(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            options.forEach { NcChoice(value == it, it) { onSelect(it) } }
        }
    }
}
@Composable private fun NcAccordion(title: String, expanded: Boolean, onClick: () -> Unit, content: @Composable ColumnScope.() -> Unit) {
    val muted = NcMuted
    Column(Modifier.fillMaxWidth().background(NcSurface, RoundedCornerShape(12.dp)).padding(14.dp)) {
        Row(
            Modifier.fillMaxWidth().defaultMinSize(minHeight = 48.dp)
                .clickable(role = Role.Button, onClick = onClick)
                .semantics {
                    contentDescription = title
                    stateDescription = if (expanded) "已展开" else "已折叠"
                },
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(title, modifier = Modifier.weight(1f), fontWeight = FontWeight.Medium)
            Canvas(Modifier.size(18.dp)) {
                val cx = size.width / 2f
                val cy = size.height / 2f
                val dx = 4.dp.toPx()
                val dy = 2.5.dp.toPx()
                if (expanded) {
                    drawLine(muted, Offset(cx - dx, cy + dy), Offset(cx, cy - dy), 2.dp.toPx(), StrokeCap.Round)
                    drawLine(muted, Offset(cx, cy - dy), Offset(cx + dx, cy + dy), 2.dp.toPx(), StrokeCap.Round)
                } else {
                    drawLine(muted, Offset(cx - dx, cy - dy), Offset(cx, cy + dy), 2.dp.toPx(), StrokeCap.Round)
                    drawLine(muted, Offset(cx, cy + dy), Offset(cx + dx, cy - dy), 2.dp.toPx(), StrokeCap.Round)
                }
            }
        }
        if(expanded) Column(Modifier.padding(top = 12.dp), content = content)
    }
}
private object NcNotifier {
    @Volatile private var appContext: Context? = null
    fun initialize(context: Context) { appContext = context.applicationContext }
    fun show(message: String) {
        val context = appContext
        if (context != null) Toast.makeText(context, message, Toast.LENGTH_SHORT).show()
        else android.util.Log.i("NairoClipNativeUI", message)
    }
}

private fun NcNotice(message: String) = NcNotifier.show(message)
