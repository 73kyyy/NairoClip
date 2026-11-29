package com.nairoclip.app

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class NativeMediaImportPolicyTest {
    @Test
    fun classifiesSupportedMediaByExtension() {
        assertEquals(NativeImportedMediaType.VIDEO, NativeMediaImportPolicy.classify("clip.MP4", null))
        assertEquals(NativeImportedMediaType.AUDIO, NativeMediaImportPolicy.classify("voice.m4a", null))
        assertEquals(NativeImportedMediaType.IMAGE, NativeMediaImportPolicy.classify("cover.webp", null))
    }

    @Test
    fun usesMimeTypeWhenExtensionIsMissingOrUnrecognized() {
        assertEquals(NativeImportedMediaType.VIDEO, NativeMediaImportPolicy.classify("capture", "video/mp4"))
        assertEquals(NativeImportedMediaType.AUDIO, NativeMediaImportPolicy.classify("recording.bin", "audio/wav"))
        assertEquals(NativeImportedMediaType.IMAGE, NativeMediaImportPolicy.classify("asset", "image/png"))
    }

    @Test
    fun rejectsUnknownOrDocumentTypes() {
        assertNull(NativeMediaImportPolicy.classify("project.nclip", "application/octet-stream"))
        assertNull(NativeMediaImportPolicy.classify("archive.zip", "application/zip"))
    }

    @Test
    fun sanitizesProviderDisplayNameWithoutPathTraversal() {
        val safe = NativeMediaImportPolicy.safeDisplayName("../../unsafe name?.mp4")
        assertTrue(!safe.contains('/'))
        assertTrue(!safe.contains('\\'))
        assertTrue(!safe.contains(' '))
        assertTrue(safe.endsWith(".mp4"))
    }

    @Test
    fun boundsDisplayNameLength() {
        assertTrue(NativeMediaImportPolicy.safeDisplayName("a".repeat(300) + ".mp4").length <= 120)
    }
}
