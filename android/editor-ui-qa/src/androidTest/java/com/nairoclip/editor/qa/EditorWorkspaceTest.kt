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
import org.junit.Assert.*
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File

@RunWith(AndroidJUnit4::class)
class EditorWorkspaceTest {
    @get:Rule val compose = createAndroidComposeRule<EditorUiTestActivity>()

    private fun ready() {
        compose.waitUntil { compose.activity.model.state.value.snapshot != null }
        compose.waitForIdle()
    }

    private fun screenshot(name: String) {
        compose.waitForIdle()
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val output = InstrumentationRegistry.getArguments().getString("additionalTestOutputDir")
        val directory = output?.let { File(it) } ?: instrumentation.targetContext.getExternalFilesDir(null)
        val file = File(directory, "$name.png")
        file.outputStream().use { instrumentation.uiAutomation.takeScreenshot().compress(Bitmap.CompressFormat.PNG, 100, it) }
    }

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
        compose.onNodeWithContentDescription("返回").performClick()
        compose.onNodeWithText("工程尚未保存").assertIsDisplayed()
        compose.onNodeWithText("留在工程").performClick()
        compose.onNodeWithContentDescription("保存工程").performClick()
        compose.runOnIdle { assertFalse(compose.activity.model.state.value.dirty) }
    }

    @Test fun categoryBackExpandAndAdaptiveLayoutsKeepControlsReachable() {
        ready()
        screenshot("editor-portrait")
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
            down(Offset(width * .55f, height * .5f))
            advanceEventTime(700)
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
}
