package com.nairoclip.app

import android.content.Context
import androidx.datastore.preferences.core.booleanPreferencesKey
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.stringPreferencesKey
import androidx.datastore.preferences.preferencesDataStore
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.map

private val Context.nairoclipPreferences by preferencesDataStore(name = "nairoclip_preferences")

data class NativeAppPreferences(
    val language: String = "简体中文",
    val appearance: String = "跟随系统",
    val launchPage: String = "首页",
    val showGuide: Boolean = true,
    val draftNotifications: Boolean = false,
    val exportNotifications: Boolean = true,
    val membershipNotifications: Boolean = false
)

/** Persistent settings for native non-editor pages. */
object NativePreferencesRepository {
    private val LANGUAGE = stringPreferencesKey("language")
    private val APPEARANCE = stringPreferencesKey("appearance")
    private val LAUNCH_PAGE = stringPreferencesKey("launch_page")
    private val SHOW_GUIDE = booleanPreferencesKey("show_guide")
    private val DRAFT_NOTIFICATIONS = booleanPreferencesKey("draft_notifications")
    private val EXPORT_NOTIFICATIONS = booleanPreferencesKey("export_notifications")
    private val MEMBERSHIP_NOTIFICATIONS = booleanPreferencesKey("membership_notifications")

    fun observe(context: Context): Flow<NativeAppPreferences> =
        context.nairoclipPreferences.data.map { values ->
            NativeAppPreferences(
                language = values[LANGUAGE] ?: "简体中文",
                appearance = values[APPEARANCE] ?: "跟随系统",
                launchPage = values[LAUNCH_PAGE] ?: "首页",
                showGuide = values[SHOW_GUIDE] ?: true,
                draftNotifications = values[DRAFT_NOTIFICATIONS] ?: false,
                exportNotifications = values[EXPORT_NOTIFICATIONS] ?: true,
                membershipNotifications = values[MEMBERSHIP_NOTIFICATIONS] ?: false
            )
        }

    suspend fun setLanguage(context: Context, value: String) {
        context.nairoclipPreferences.edit { it[LANGUAGE] = value }
    }

    suspend fun setAppearance(context: Context, value: String) {
        context.nairoclipPreferences.edit { it[APPEARANCE] = value }
    }

    suspend fun setLaunchPage(context: Context, value: String) {
        context.nairoclipPreferences.edit { it[LAUNCH_PAGE] = value }
    }

    suspend fun setShowGuide(context: Context, value: Boolean) {
        context.nairoclipPreferences.edit { it[SHOW_GUIDE] = value }
    }

    suspend fun setDraftNotifications(context: Context, value: Boolean) {
        context.nairoclipPreferences.edit { it[DRAFT_NOTIFICATIONS] = value }
    }

    suspend fun setExportNotifications(context: Context, value: Boolean) {
        context.nairoclipPreferences.edit { it[EXPORT_NOTIFICATIONS] = value }
    }

    suspend fun setMembershipNotifications(context: Context, value: Boolean) {
        context.nairoclipPreferences.edit { it[MEMBERSHIP_NOTIFICATIONS] = value }
    }
}
