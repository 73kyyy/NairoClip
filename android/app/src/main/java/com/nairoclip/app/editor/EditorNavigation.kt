package com.nairoclip.app.editor

/** Tool navigation is independent of the project, selection and playback clock. */
data class EditorNavigation(
    val category: String? = null,
    val panel: String? = null,
    val panelModes: Map<String, String> = emptyMap(),
    val effectList: String? = null
) {
    fun toggleCategory(id: String): EditorNavigation {
        require(id.isNotBlank())
        return copy(category = id.takeUnless { it == category }, panel = null, effectList = null)
    }

    fun openEffectList(id: String): EditorNavigation {
        check(category != null) { "Select a tool category first" }
        require(id.isNotBlank())
        return copy(effectList = id, panel = null)
    }

    fun openPanel(id: String): EditorNavigation {
        check(category != null) { "Select a tool category first" }
        require(id.isNotBlank())
        return copy(panel = id)
    }

    fun setMode(mode: String): EditorNavigation {
        val id = checkNotNull(panel) { "No parameter panel is open" }
        require(mode.isNotBlank())
        return copy(panelModes = panelModes + (id to mode))
    }

    /** System back and the toolbar arrow consume exactly one level. */
    fun back(): EditorNavigation = when {
        panel != null -> copy(panel = null)
        effectList != null -> copy(effectList = null)
        category != null -> copy(category = null)
        else -> this
    }
}
