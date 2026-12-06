package com.amfb.amixos

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.net.Uri
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLEncoder
import java.security.MessageDigest
import java.security.SecureRandom
import android.util.Base64

/** SPOTIFY SEARCH (AmF X1 Mixer): sign in with Spotify (Authorization Code + PKCE: no client secret in the app), search the Web API, and
 *  play a result in the app's own embedded Spotify player on the MIX page (the secure WebView player: no files, no pop-ups, Spotify's
 *  addresses only), or open it in the Spotify app. Spotify's audio itself never passes through the app's engine unless the user turns on
 *  APPS AUDIO (Android's consent prompt each time). The token is kept in the app's private storage only; SIGN OUT forgets it. */
object Spotify {
    const val CLIENT_ID = "13d45320b66d44bcbffae7b1c0e02d08"   // public (it is in every sign-in link); the secret is never used
    /** HTTPS (Spotify's redirect rule): the licence portal's page, opened straight in this app by an Android App Link
     *  (the portal serves /.well-known/assetlinks.json with this app's certificate) */
    const val REDIRECT = "https://nonimperialistically-sappy-susannah.ngrok-free.dev/spotify-callback"
    /** no scopes: search needs none (OpenAPI /search: oauth_2_0 with no scope); nothing of the user's account is read */
    private const val SCOPES = ""
    private fun p(c: Context) = Prefs.local(c)

    data class Item(val kind: String, val id: String, val title: String, val sub: String, val image: String) {
        val web get() = "https://open.spotify.com/$kind/$id"
        val uri get() = "spotify:$kind:$id"
    }

    // ---- PKCE
    fun verifier(rnd: SecureRandom = SecureRandom()): String { val b = ByteArray(64); rnd.nextBytes(b); return b64(b) }
    fun challenge(verifier: String): String = b64(MessageDigest.getInstance("SHA-256").digest(verifier.toByteArray(Charsets.US_ASCII)))
    private fun b64(b: ByteArray) = Base64.encodeToString(b, Base64.URL_SAFE or Base64.NO_PADDING or Base64.NO_WRAP)

    fun signedIn(c: Context) = !p(c).getString("spRefresh", null).isNullOrEmpty()

    /** opens Spotify's sign-in page in the browser; it comes back to [SpotifyCallbackActivity] */
    fun signIn(a: Activity) {
        val v = verifier(); val state = verifier().take(24)
        p(a).edit().putString("spVerifier", v).putString("spState", state).apply()
        val u = Uri.parse("https://accounts.spotify.com/authorize").buildUpon()
            .appendQueryParameter("response_type", "code").appendQueryParameter("client_id", CLIENT_ID)
            .appendQueryParameter("redirect_uri", REDIRECT)
            .appendQueryParameter("code_challenge_method", "S256").appendQueryParameter("code_challenge", challenge(v))
            .appendQueryParameter("state", state).build()
        runCatching { a.startActivity(Intent(Intent.ACTION_VIEW, u)) }
    }
    fun signOut(c: Context) { p(c).edit().remove("spAccess").remove("spRefresh").remove("spExpires").remove("spVerifier").remove("spState").apply() }

    /** the callback: checks the state, trades the code for tokens (off the main thread). true = signed in */
    fun finish(c: Context, data: Uri?): Boolean {
        val code = data?.getQueryParameter("code") ?: return false
        if (data.getQueryParameter("state") != p(c).getString("spState", null)) return false
        val v = p(c).getString("spVerifier", null) ?: return false
        val j = token(mapOf("grant_type" to "authorization_code", "code" to code, "redirect_uri" to REDIRECT, "client_id" to CLIENT_ID, "code_verifier" to v)) ?: return false
        save(c, j); p(c).edit().remove("spVerifier").remove("spState").apply(); return true
    }
    private fun save(c: Context, j: JSONObject) {
        val e = p(c).edit().putString("spAccess", j.optString("access_token")).putLong("spExpires", System.currentTimeMillis() + j.optLong("expires_in", 3600) * 1000 - 60_000)
        j.optString("refresh_token").takeIf { it.isNotEmpty() }?.let { e.putString("spRefresh", it) }; e.apply()
    }
    private fun token(form: Map<String, String>): JSONObject? = runCatching {
        val h = URL("https://accounts.spotify.com/api/token").openConnection() as HttpURLConnection
        h.requestMethod = "POST"; h.doOutput = true; h.connectTimeout = 10_000; h.readTimeout = 10_000
        h.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
        h.outputStream.use { it.write(form.entries.joinToString("&") { (k, v) -> k + "=" + URLEncoder.encode(v, "UTF-8") }.toByteArray()) }
        if (h.responseCode != 200) null else JSONObject(h.inputStream.bufferedReader().readText())
    }.getOrNull()

    /** a valid access token (refreshed when needed), or null: sign in again */
    fun access(c: Context): String? {
        val a = p(c).getString("spAccess", null)
        if (!a.isNullOrEmpty() && System.currentTimeMillis() < p(c).getLong("spExpires", 0)) return a
        val r = p(c).getString("spRefresh", null) ?: return null
        val j = token(mapOf("grant_type" to "refresh_token", "refresh_token" to r, "client_id" to CLIENT_ID)) ?: run { signOut(c); return null }
        save(c, j); return j.optString("access_token")
    }

    /** what a search gave: the items, or the reason (Spotify's own error message where it sent one) */
    sealed class Result { data class Ok(val items: List<Item>) : Result(); data class Err(val why: String, val signIn: Boolean = false) : Result() }

    /** off the main thread: GET /v1/search (OpenAPI: q, type, limit 1..50; 200 / 401 / 403 / 429). 429: waits Retry-After (or 1, 2, 4 s),
     *  at most 3 tries, never a tight loop. 401: the token is refreshed once, then sign-in again. */
    fun search(c: Context, q: String): Result {
        var t = access(c) ?: return Result.Err("Sign in with Spotify.", signIn = true)
        var refreshed = false; var wait = 1000L
        repeat(3) {
            val h = runCatching { URL("https://api.spotify.com/v1/search?type=track,album,playlist&limit=15&q=" + URLEncoder.encode(q.take(200), "UTF-8")).openConnection() as HttpURLConnection }.getOrNull()
                ?: return Result.Err("No connection.")
            h.connectTimeout = 10_000; h.readTimeout = 10_000; h.setRequestProperty("Authorization", "Bearer $t")
            val code = runCatching { h.responseCode }.getOrDefault(-1)
            when {
                code == 200 -> return runCatching { Result.Ok(parse(h.inputStream.bufferedReader().readText())) }.getOrElse { Result.Err("Spotify sent an answer the app could not read.") }
                code == 401 && !refreshed -> { refreshed = true; p(c).edit().remove("spAccess").apply(); t = access(c) ?: return Result.Err("Signed out by Spotify: sign in again.", signIn = true) }
                code == 401 -> { signOut(c); return Result.Err("Signed out by Spotify: sign in again.", signIn = true) }
                code == 429 -> { val ra = h.getHeaderField("Retry-After")?.toLongOrNull()?.times(1000) ?: wait
                    if (ra > 30_000) return Result.Err("Spotify asks to wait ${ra / 1000} s (too many searches)."); Thread.sleep(ra); wait *= 2 }
                code == -1 -> return Result.Err("No connection.")
                else -> return Result.Err(errorMessage(h, code))
            }
        }
        return Result.Err("Spotify is busy (too many searches): try again in a minute.")
    }
    /** the ErrorObject's message (OpenAPI: { error: { status, message } }) */
    private fun errorMessage(h: HttpURLConnection, code: Int): String {
        val m = runCatching { JSONObject(h.errorStream.bufferedReader().readText()).optJSONObject("error")?.optString("message") }.getOrNull()
        return when (code) { 403 -> "Spotify refused" + (m?.let { ": $it" } ?: ": this account may not be added to the app (Development mode: User Management).")
            else -> "Spotify error $code" + (m?.takeIf { it.isNotBlank() }?.let { ": $it" } ?: "") }
    }

    /** the search answer as a list: tracks first, then albums, then playlists (ids checked, so nothing else reaches a link) */
    fun parse(json: String): List<Item> {
        val o = JSONObject(json); val out = ArrayList<Item>(); val okId = Regex("^[A-Za-z0-9]{10,40}$")
        for ((key, kind) in listOf("tracks" to "track", "albums" to "album", "playlists" to "playlist")) {
            val a = o.optJSONObject(key)?.optJSONArray("items") ?: continue
            for (i in 0 until a.length()) {
                val x = a.optJSONObject(i) ?: continue; val id = x.optString("id"); if (!okId.matches(id)) continue
                val artists = x.optJSONArray("artists")?.let { l -> (0 until l.length()).mapNotNull { l.optJSONObject(it)?.optString("name") } }.orEmpty()
                val sub = when (kind) { "track" -> artists.joinToString(", ") + " · " + (x.optJSONObject("album")?.optString("name") ?: "")
                    "album" -> artists.joinToString(", ") + " · album"; else -> (x.optJSONObject("owner")?.optString("display_name") ?: "") + " · playlist" }
                val imgs = (if (kind == "track") x.optJSONObject("album")?.optJSONArray("images") else x.optJSONArray("images"))
                val img = imgs?.let { l -> (0 until l.length()).mapNotNull { l.optJSONObject(it)?.optString("url") }.lastOrNull { it.startsWith("https://") } } ?: ""
                out += Item(kind, id, x.optString("name"), sub.trim(' ', '·'), img)
            }
        }
        return out
    }

    /** PLAY: the result in the MIX page's embedded Spotify player (the PLAYERS link for Spotify) */
    fun playEmbedded(c: Context, it: Item) { Prefs.local(c).edit().putString("playerService", "SPOTIFY").putString("playerLink_SPOTIFY", it.web).putBoolean("miniPlayer", true).apply() }
    /** OPEN IN SPOTIFY: the Spotify app (or the web page when it is not installed) */
    fun openApp(a: Activity, it: Item) {
        val i = Intent(Intent.ACTION_VIEW, Uri.parse(it.uri)).setPackage(FaderSources.SPOTIFY_PKG)
        if (runCatching { a.startActivity(i) }.isFailure) runCatching { a.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(it.web))) }
    }
}

/** SPOTIFY APP REMOTE (the Spotify Android SDK, App Remote 0.8.0): plays a search result in the Spotify app on this phone and shows / controls
 *  what it plays (⏮ ⏯ ⏭). Needs the Spotify app installed; Spotify asks once to allow AmF X1 Mixer (its own consent screen). Only the
 *  player API is used; nothing of the account is read. Disconnected when the screen closes. */
object SpotifyRemote {
    private var remote: com.spotify.android.appremote.api.SpotifyAppRemote? = null
    val connected get() = remote?.isConnected == true
    fun installed(c: Context) = com.spotify.android.appremote.api.SpotifyAppRemote.isSpotifyInstalled(c)
    fun connect(c: Context, onState: (title: String, artist: String, paused: Boolean) -> Unit, onFail: (String) -> Unit) {
        if (connected) return
        val params = com.spotify.android.appremote.api.ConnectionParams.Builder(Spotify.CLIENT_ID).setRedirectUri(Spotify.REDIRECT).showAuthView(true).build()
        com.spotify.android.appremote.api.SpotifyAppRemote.connect(c, params, object : com.spotify.android.appremote.api.Connector.ConnectionListener {
            override fun onConnected(r: com.spotify.android.appremote.api.SpotifyAppRemote) { remote = r
                r.playerApi.subscribeToPlayerState().setEventCallback { s -> s.track?.let { t -> onState(t.name ?: "", t.artist?.name ?: "", s.isPaused) } } }
            override fun onFailure(e: Throwable) { remote = null; onFail(e.message ?: e.javaClass.simpleName) }
        })
    }
    fun disconnect() { remote?.let { com.spotify.android.appremote.api.SpotifyAppRemote.disconnect(it) }; remote = null }
    fun play(uri: String) = remote?.playerApi?.play(uri) != null
    fun toggle(paused: Boolean) { remote?.playerApi?.let { if (paused) it.resume() else it.pause() } }
    fun next() { remote?.playerApi?.skipNext() }
    fun previous() { remote?.playerApi?.skipPrevious() }
}
