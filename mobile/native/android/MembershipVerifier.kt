package com.nairoclip.app

import android.content.Context
import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import android.util.Base64
import org.json.JSONObject
import java.net.URL
import java.nio.charset.StandardCharsets
import java.security.KeyFactory
import java.security.Signature
import java.security.spec.X509EncodedKeySpec
import java.util.UUID
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import javax.net.ssl.HttpsURLConnection

/**
 * Native-only online membership heartbeat client.
 * The proposed backend contract is in docs/AI_MODEL_NATIVE_UI_CONTRACT.md.
 * Missing backend or pinned key fails closed; WebView cannot submit entitlements.
 */
internal class MembershipVerifier(
    context: Context,
    private val engine: NativeEngineBridge,
    private val onStateChanged: () -> Unit
) : AutoCloseable {
    private val appContext = context.applicationContext
    private val executor = Executors.newSingleThreadScheduledExecutor { runnable ->
        Thread(runnable, "nc-membership-verifier").apply { isDaemon = true }
    }
    @Volatile private var inFlight = false
    @Volatile private var closed = false
    @Volatile var lastError: String? = null
        private set
    @Volatile private var lastAttemptAtMs = 0L

    init {
        // Refresh before the Core's 30-minute authorization lease expires.
        executor.scheduleWithFixedDelay({
            android.os.Handler(android.os.Looper.getMainLooper()).post {
                verifyNow(force = true)
            }
        }, HEARTBEAT_REFRESH_MINUTES, HEARTBEAT_REFRESH_MINUTES, TimeUnit.MINUTES)
    }

    @Synchronized
    fun verifyNow(force: Boolean = false) {
        val now = System.currentTimeMillis()
        if (closed || inFlight || (!force && now - lastAttemptAtMs < RETRY_INTERVAL_MS)) return
        inFlight = true
        lastAttemptAtMs = now
        executor.execute {
            try {
                verifyBlocking()
            } catch (failure: Throwable) {
                lastError = failure.message ?: "会员状态验证失败"
                runCatching { engine.markHeartbeatNetworkError() }
            } finally {
                inFlight = false
                if (!closed) android.os.Handler(android.os.Looper.getMainLooper()).post { onStateChanged() }
            }
        }
    }

    private fun verifyBlocking() {
        val backend = BuildConfig.AUTH_BACKEND.trim().trimEnd('/')
        require(backend.startsWith("https://")) { "AUTH_BACKEND 未配置 HTTPS 地址" }
        val publicKeyPem = BuildConfig.MEMBERSHIP_JWS_PUBLIC_KEY.trim()
        require(publicKeyPem.isNotEmpty()) { "会员 JWS 公钥未配置" }

        val nonce = base64Url(ByteArray(24).also { java.security.SecureRandom().nextBytes(it) })
        val request = JSONObject()
            .put("nonce", nonce)
            .put("device_id", installationId())
            .put("platform", "android")
            .put("app_version", BuildConfig.VERSION_NAME)
            .put("client_time_unix", System.currentTimeMillis() / 1000)

        val connection = URL("$backend/v1/app/access/heartbeat").openConnection() as HttpsURLConnection
        try {
            connection.requestMethod = "POST"
            connection.instanceFollowRedirects = false
            connection.connectTimeout = 12_000
            connection.readTimeout = 12_000
            connection.doOutput = true
            connection.setRequestProperty("Content-Type", "application/json; charset=utf-8")
            connection.setRequestProperty("Accept", "application/json")
            connection.setRequestProperty("Cache-Control", "no-store")
            AuthSessionStore.read(appContext)?.let { token ->
                connection.setRequestProperty("Authorization", "Bearer $token")
            }
            connection.outputStream.use {
                it.write(request.toString().toByteArray(StandardCharsets.UTF_8))
            }
            val status = connection.responseCode
            val stream = if (status in 200..299) connection.inputStream else connection.errorStream
            val responseText = stream?.bufferedReader(StandardCharsets.UTF_8)?.use { it.readText() }.orEmpty()
            require(responseText.length <= MAX_RESPONSE_CHARS) { "会员服务器响应超过大小限制" }
            require(status in 200..299) { "会员服务器返回 HTTP $status" }
            val response = JSONObject(responseText)
            val compactJws = response.optString("token")
            require(compactJws.isNotBlank() && compactJws.length <= MAX_TOKEN_CHARS) {
                "会员服务器未返回有效签名授权令牌"
            }

            val claims = verifyJws(compactJws, publicKeyPem)
            val now = System.currentTimeMillis() / 1000
            require(claims.optString("iss") == EXPECTED_ISSUER) { "会员令牌签发方不匹配" }
            require(claims.optString("aud") == EXPECTED_AUDIENCE) { "会员令牌受众不匹配" }
            require(claims.optString("nonce") == nonce) { "会员令牌 nonce 不匹配" }
            require(claims.optString("sub").isNotBlank()) { "会员令牌缺少 subject" }

            val issuedAt = claims.optLong("iat", 0)
            val expiresAt = claims.optLong("exp", 0)
            require(issuedAt > 0 && expiresAt > now) { "会员令牌已过期或时间字段缺失" }
            require(issuedAt <= now + CLOCK_SKEW_SECONDS) { "会员令牌签发时间异常" }
            require(now - issuedAt <= CLOCK_SKEW_SECONDS) { "会员令牌过旧" }
            require(expiresAt - issuedAt in 1L..MAX_TOKEN_LIFETIME_SECONDS) {
                "会员令牌有效期超过安全上限"
            }

            val tier = when (claims.optString("tier").lowercase()) {
                "free" -> 0
                "pro" -> 1
                else -> throw IllegalStateException("会员服务器返回未知会员等级")
            }
            val lifetime = claims.optBoolean("lifetime", false)
            val entitlementExpiresAt = claims.optLong("expires_at_unix", 0)
            val serverTime = claims.optLong("server_time_unix", 0)
            require(serverTime > 0) { "会员令牌缺少服务端时间" }
            val connectivity = appContext.getSystemService(Context.CONNECTIVITY_SERVICE) as ConnectivityManager
            val activeNetwork = connectivity.activeNetwork
            val capabilities = activeNetwork?.let { connectivity.getNetworkCapabilities(it) }
            require(capabilities != null &&
                capabilities.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET) &&
                capabilities.hasCapability(NetworkCapabilities.NET_CAPABILITY_VALIDATED)) {
                "会员校验响应返回时网络已断开"
            }
            engine.appAccessSetNetworkState(true)

            val coreResponse = JSONObject()
                .put("signature_valid", 1)
                .put("server_locked", if (claims.optBoolean("server_locked", false)) 1 else 0)
                .put("server_time_unix", serverTime)
                .put("tier", tier)
                .put("lifetime", if (lifetime) 1 else 0)
                .put("expires_at_unix", entitlementExpiresAt)
                .put("active_devices", claims.optInt("active_devices", 0))
                .put("device_limit", claims.optInt("device_limit", 0))
                .put("message", claims.optString("message", "账号与会员状态验证成功"))

            val applied = JSONObject(engine.applyVerifiedHeartbeat(coreResponse.toString()))
            require(applied.optBoolean("ok", false)) {
                applied.optString("message").ifBlank { "Core 拒绝会员授权响应" }
            }
            val result = applied.optJSONObject("result")
            val verdict = result?.optInt("verdict", -1) ?: -1
            if (verdict != 0) {
                lastError = result?.optString("message").orEmpty().ifBlank { "账号被服务端限制或会员状态无效" }
            } else {
                lastError = null
            }
        } finally {
            connection.disconnect()
        }
    }

    private fun verifyJws(token: String, publicKeyPem: String): JSONObject {
        val parts = token.split('.')
        require(parts.size == 3) { "会员授权令牌格式无效" }
        val headerBytes = decodeBase64Url(parts[0])
        val payloadBytes = decodeBase64Url(parts[1])
        val signatureBytes = decodeBase64Url(parts[2])
        val header = JSONObject(String(headerBytes, StandardCharsets.UTF_8))
        require(header.optString("alg") == "RS256") { "会员授权令牌签名算法不受支持" }

        val encodedKey = publicKeyPem
            .replace("-----BEGIN PUBLIC KEY-----", "")
            .replace("-----END PUBLIC KEY-----", "")
            .replace(Regex("\\s"), "")
        val keyBytes = Base64.decode(encodedKey, Base64.DEFAULT)
        val publicKey = KeyFactory.getInstance("RSA")
            .generatePublic(X509EncodedKeySpec(keyBytes))
        val verifier = Signature.getInstance("SHA256withRSA")
        verifier.initVerify(publicKey)
        verifier.update((parts[0] + "." + parts[1]).toByteArray(StandardCharsets.US_ASCII))
        require(verifier.verify(signatureBytes)) { "会员授权令牌签名验证失败" }
        return JSONObject(String(payloadBytes, StandardCharsets.UTF_8))
    }

    private fun installationId(): String {
        val prefs = appContext.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
        val existing = prefs.getString(PREF_DEVICE_ID, null)
        if (!existing.isNullOrBlank()) return existing
        val created = UUID.randomUUID().toString()
        prefs.edit().putString(PREF_DEVICE_ID, created).apply()
        return created
    }

    private fun base64Url(bytes: ByteArray): String =
        Base64.encodeToString(bytes, Base64.URL_SAFE or Base64.NO_PADDING or Base64.NO_WRAP)

    private fun decodeBase64Url(value: String): ByteArray =
        Base64.decode(value, Base64.URL_SAFE or Base64.NO_WRAP)

    override fun close() {
        closed = true
        executor.shutdownNow()
    }

    companion object {
        private const val PREFS_NAME = "nairoclip_access_gate"
        private const val PREF_DEVICE_ID = "installation_id"
        private const val EXPECTED_ISSUER = "nairoclip-auth"
        private const val EXPECTED_AUDIENCE = "nairoclip-app"
        private const val RETRY_INTERVAL_MS = 10_000L
        private const val CLOCK_SKEW_SECONDS = 300L
        private const val MAX_TOKEN_LIFETIME_SECONDS = 1800L
        private const val HEARTBEAT_REFRESH_MINUTES = 25L
        private const val MAX_RESPONSE_CHARS = 65_536
        private const val MAX_TOKEN_CHARS = 16_384
    }
}
