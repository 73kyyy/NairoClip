package com.nairoclip.app.editor

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.*
import androidx.lifecycle.ViewModelProvider
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.ByteArrayOutputStream

/** Registered only in the debug manifest until the complete migration is accepted. */
class NativeEditorActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val model = ViewModelProvider(this, EditorViewModel.Factory {
            nativeEditorSession(applicationContext)
        })[EditorViewModel::class.java]
        setContent {
            val state by model.state.collectAsStateWithLifecycle()
            val openProject = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
                if (uri != null) model.open {
                    withContext(Dispatchers.IO) {
                        contentResolver.openInputStream(uri)?.use { input ->
                            val bytes = ByteArrayOutputStream()
                            val block = ByteArray(8192)
                            while (true) {
                                val count = input.read(block)
                                if (count < 0) break
                                check(bytes.size() + count <= 16 * 1024 * 1024) { "工程文件超过 16 MB" }
                                bytes.write(block, 0, count)
                            }
                            bytes.toString("UTF-8")
                        } ?: error("无法读取工程文件")
                    }
                }
            }
            val saveProject = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("application/json")) { uri ->
                if (uri != null) model.save { text ->
                    withContext(Dispatchers.IO) {
                        contentResolver.openOutputStream(uri, "wt")?.use {
                            it.write(text.toByteArray(Charsets.UTF_8))
                        } ?: error("无法写入工程文件")
                    }
                }
            }
            EditorWorkspace(model, state,
                onOpen = { openProject.launch(arrayOf("application/json", "application/octet-stream", "text/plain", "*/*")) },
                onSave = { saveProject.launch("${state.snapshot?.name ?: "NairoClip"}.nclip") },
                onExit = { finish() })
        }
    }
}
