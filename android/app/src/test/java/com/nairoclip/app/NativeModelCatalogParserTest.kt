package com.nairoclip.app

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class NativeModelCatalogParserTest {
    @Test
    fun parsesCoreCatalogFieldsAndWireStatus() {
        val result = NativeModelCatalogParser.parse(
            """{"models":[{"id":"speech_zh","name":"中文语音识别","version":"1.2","size_bytes":123456,"requires_pro":0,"capability":3,"status":2,"allowed":1}]}"""
        )

        assertNull(result.errorMessage)
        assertEquals(1, result.models.size)
        val model = result.models.single()
        assertEquals("speech_zh", model.id)
        assertEquals("中文语音识别", model.name)
        assertEquals(123456L, model.sizeBytes)
        assertEquals(NativeModelInstallStatus.INSTALLED, model.status)
        assertTrue(model.allowed)
        assertFalse(model.requiresPro)
    }

    @Test
    fun skipsMalformedAndDuplicateEntriesWithoutInventingModels() {
        val result = NativeModelCatalogParser.parse(
            """{"models":[null,{"id":"","name":"bad","size_bytes":12},{"id":"x","name":"X","size_bytes":10},{"id":"x","name":"duplicate","size_bytes":11}]}"""
        )

        assertNull(result.errorMessage)
        assertEquals(1, result.models.size)
        assertEquals("X", result.models.single().name)
    }

    @Test
    fun preservesUnknownFutureStatusAsUnknown() {
        val result = NativeModelCatalogParser.parse(
            """{"models":[{"id":"future","name":"Future","size_bytes":1,"status":99}]}"""
        )

        assertEquals(NativeModelInstallStatus.UNKNOWN, result.models.single().status)
    }

    @Test
    fun reportsInvalidEnvelopeInsteadOfReturningAnApparentlyValidEmptyCatalog() {
        val result = NativeModelCatalogParser.parse("""{"items":[]}""")

        assertTrue(result.models.isEmpty())
        assertNotNull(result.errorMessage)
    }

    @Test
    fun acceptsAnExplicitEmptyCatalog() {
        val result = NativeModelCatalogParser.parse("""{"models":[]}""")

        assertTrue(result.models.isEmpty())
        assertNull(result.errorMessage)
    }
}
