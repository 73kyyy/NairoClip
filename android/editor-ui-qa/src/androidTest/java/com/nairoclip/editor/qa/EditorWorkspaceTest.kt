package com.nairoclip.editor.qa

import android.content.pm.ActivityInfo
import android.graphics.Bitmap
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.semantics.SemanticsActions
import androidx.compose.ui.test.*
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.nairoclip.app.editor.ClipEdit
import com.nairoclip.app.editor.ClipFilter
import org.junit.Assert.*
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

@RunWith(AndroidJUnit4::class)
class EditorWorkspaceTest {
    @get:Rule val compose = createAndroidComposeRule<EditorUiTestActivity>()

    private fun ready() {
        compose.waitUntil { compose.activity.model.state.value.snapshot != null }
        compose.waitForIdle()
    }

    private fun screenshot(name: String) = captureEditor(compose, name)

    @Test fun selectionSplitHistoryAndUnsavedExitReachTheRealViewModel() {
        ready()
        compose.onNodeWithContentDescription("播放").assertIsNotEnabled()
        compose.onNodeWithContentDescription("分割").assertIsNotEnabled()
        val select = compose.onNodeWithContentDescription("视频轨道，1 个片段")
            .fetchSemanticsNode().config[SemanticsActions.CustomActions].single()
        compose.runOnIdle { assertTrue(select.action()) }
        compose.onNodeWithContentDescription("时间刻度，当前 00:00").performSemanticsAction(SemanticsActions.SetProgress) { it(2_000_000f) }
        compose.onNodeWithContentDescription("分割").assertIsEnabled().performClick()
        compose.runOnIdle { assertEquals(listOf(ClipEdit.Split(2_000_000)), compose.activity.session.edits) }
        compose.onNodeWithContentDescription("撤销").performScrollTo().assertIsDisplayed().assertIsEnabled().performClick()
        compose.waitUntil { compose.activity.model.state.value.snapshot?.canRedo == true }
        compose.onNodeWithContentDescription("重做").performScrollTo().assertIsDisplayed().assertIsEnabled()
        compose.runOnIdle { compose.activity.onBackPressedDispatcher.onBackPressed() }
        compose.onNodeWithText("工程尚未保存").assertIsDisplayed()
        compose.onNodeWithText("留在工程").performClick()
        compose.onNodeWithContentDescription("工程操作").performClick()
        compose.onNodeWithText("保存工程").performClick()
        compose.runOnIdle { assertFalse(compose.activity.model.state.value.dirty) }
    }

    @Test fun categoryBackExpandAndAdaptiveLayoutsKeepControlsReachable() {
        ready()
        screenshot("editor-portrait")
        val expand = compose.onNodeWithContentDescription("展开预览").fetchSemanticsNode().boundsInRoot
        val project = compose.onNodeWithContentDescription("工程操作").fetchSemanticsNode().boundsInRoot
        val grid = compose.onNodeWithContentDescription("显示网格").fetchSemanticsNode().boundsInRoot
        val split = compose.onNodeWithContentDescription("分割").fetchSemanticsNode().boundsInRoot.center.x
        val play = compose.onNodeWithContentDescription("播放").fetchSemanticsNode().boundsInRoot.center.x
        val delete = compose.onNodeWithContentDescription("删除").fetchSemanticsNode().boundsInRoot.center.x
        assertTrue(expand.center.x > project.center.x)
        assertTrue(project.bottom < expand.top && expand.bottom <= grid.top)
        assertTrue(split < play && play < delete)
        assertEquals(play - split, delete - play, 2f)
        compose.onNodeWithText("剪辑").performClick()
        compose.onNodeWithText("变速").assertIsNotEnabled()
        compose.onNodeWithContentDescription("返回主工具栏").performClick()
        compose.onNodeWithText("剪辑").assertIsDisplayed()
        compose.onNodeWithContentDescription("展开预览").performClick()
        compose.onNodeWithContentDescription("收起预览").assertIsDisplayed().performClick()
        compose.runOnIdle { compose.activity.fontScale = 1.6f }
        compose.onNodeWithContentDescription("删除").assertIsDisplayed()
        screenshot("editor-large-font")
        compose.runOnIdle { compose.activity.requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE }
        compose.waitUntil(10_000) { compose.activity.resources.configuration.orientation == android.content.res.Configuration.ORIENTATION_LANDSCAPE }
        compose.onNodeWithContentDescription("展开预览").assertIsDisplayed()
        compose.onNodeWithContentDescription("视频轨道，1 个片段").assertIsDisplayed()
        compose.onNodeWithContentDescription("分割").assertIsDisplayed()
        screenshot("editor-landscape")
    }

    @Test fun timelinePanPinchAndLongPressMoveUseDifferentGesturePaths() {
        ready()
        val row = compose.onNodeWithContentDescription("视频轨道，1 个片段")
        row.performTouchInput {
            down(Offset(width * .40f, height * .5f))
        }
        compose.waitUntil(5_000) { compose.activity.model.state.value.selection?.clipId == 20L }
        row.performTouchInput {
            moveBy(Offset(70f, 0f), delayMillis = 100)
            up()
        }
        compose.runOnIdle {
            assertEquals(1, compose.activity.session.edits.size)
            assertTrue((compose.activity.session.edits.single() as ClipEdit.Move).startUs > 0)
        }
        row.performTouchInput { swipeLeft() }
        compose.runOnIdle { assertTrue(compose.activity.model.state.value.timelineScrollPx > 0) }
        val previousScale = compose.activity.model.state.value.pixelsPerSecond
        row.performTouchInput {
            pinch(Offset(width * .4f, height * .5f), Offset(width * .6f, height * .5f),
                Offset(width * .15f, height * .5f), Offset(width * .85f, height * .5f), durationMillis = 500)
        }
        compose.runOnIdle {
            assertTrue(compose.activity.model.state.value.pixelsPerSecond > previousScale)
            assertEquals(1, compose.activity.session.edits.size)
        }
    }

    @Test fun filterPanelReturnsToSameListWithoutReflowingTimeline() {
        ready()
        val row = compose.onNodeWithContentDescription("视频轨道，1 个片段")
        val select = row.fetchSemanticsNode().config[SemanticsActions.CustomActions].single()
        compose.runOnIdle { assertTrue(select.action()) }
        val bounds = row.fetchSemanticsNode().boundsInRoot
        compose.onNodeWithText("滤镜").performScrollTo().performClick()
        compose.onNodeWithText("滤镜库").assertIsEnabled().performClick()
        compose.onNodeWithText("负片").performScrollTo().assertIsDisplayed().performClick()
        compose.onNodeWithText("强度 100%").assertIsDisplayed()
        assertEquals(bounds, row.fetchSemanticsNode().boundsInRoot)
        screenshot("editor-filter-panel")
        compose.onNodeWithText("应用滤镜").performScrollTo().performClick()
        compose.waitUntil {
            compose.activity.model.state.value.snapshot?.tracks?.first()?.clips?.first()?.filter == ClipFilter(13, 100.0)
        }
        compose.onNodeWithContentDescription("返回原滤镜列表").performClick()
        compose.onNodeWithText("负片").assertIsDisplayed()
        compose.runOnIdle { compose.activity.onBackPressedDispatcher.onBackPressed() }
        compose.onNodeWithText("滤镜库").assertIsDisplayed()
        compose.onNodeWithContentDescription("返回主工具栏").performClick()
        compose.onNodeWithText("滤镜").assertIsDisplayed()
        assertEquals(bounds, row.fetchSemanticsNode().boundsInRoot)
        compose.runOnIdle { assertEquals(listOf(ClipEdit.SetFilter(13, 100.0)), compose.activity.session.edits) }
    }
}

@RunWith(AndroidJUnit4::class)
class EditorReferenceTest {
    @get:Rule val compose = createAndroidComposeRule<EditorReferenceTestActivity>()

    @Test fun capturesReferenceTimelineAndEditsItsTransition() {
        compose.waitUntil { compose.activity.model.state.value.snapshot != null }
        val marker = compose.onNodeWithContentDescription("片段间转场")
        marker.assertIsDisplayed()
        captureEditor(compose, "editor-reference-portrait")
        marker.performClick()
        compose.onNodeWithText("淡入黑场").performScrollTo().performClick()
        compose.onNodeWithText("应用转场").performScrollTo().performClick()
        compose.waitUntil {
            compose.activity.model.state.value.snapshot?.tracks?.first()?.transitions?.singleOrNull()?.type == 1
        }
        compose.onNodeWithContentDescription("返回原转场列表").performClick()
        compose.onNodeWithText("移除转场").performScrollTo().performClick()
        compose.waitUntil {
            compose.activity.model.state.value.snapshot?.tracks?.first()?.transitions?.isEmpty() == true
        }
    }
}

private fun captureEditor(
    compose: androidx.compose.ui.test.junit4.AndroidComposeTestRule<*, out EditorUiTestActivity>, name: String
) {
    compose.waitForIdle()
    val presented = CountDownLatch(1)
    compose.runOnIdle {
        val root = compose.activity.window.decorView
        root.postOnAnimation { root.postOnAnimation { presented.countDown() } }
    }
    assertTrue("Screenshot frame was not presented", presented.await(3, TimeUnit.SECONDS))
    val instrumentation = InstrumentationRegistry.getInstrumentation()
    val output = InstrumentationRegistry.getArguments().getString("additionalTestOutputDir")
    val directory = output?.let { File(it) } ?: instrumentation.targetContext.getExternalFilesDir(null)
    val file = File(directory, "$name.png")
    file.outputStream().use { instrumentation.uiAutomation.takeScreenshot().compress(Bitmap.CompressFormat.PNG, 100, it) }
}
