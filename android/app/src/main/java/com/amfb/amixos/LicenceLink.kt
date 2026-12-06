package com.amfb.amixos

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.net.Uri

/** MANAGE LICENCE ONLINE: the customer licence site of the vendor's licence server (<server>/licence/), opened with this device's machine code
 *  and plan filled in, the same link the console's LICENSE page opens. Only an https server (or one on this device) is used; the machine code
 *  keeps only the characters a machine code has, the plan only a known plan name, so nothing else can get into the link. */
object LicenceLink {
    const val KEY = "licenceServer"
    /** the public licence portal the console also uses by default (native/amixos/src/Update.h) */
    /** 1.27.3.6: the ngrok .dev address, the same as the console uses while licence.amirfakhribadri.my waits for its DNS */
    const val DEFAULT_SERVER = "https://nonimperialistically-sappy-susannah.ngrok-free.dev"
    const val OLD_SERVER = "https://licence.amirfakhribadri.my"   // the own domain: used by itself once it answers (probe)
    private val PLANS = setOf("basic", "pro", "studio", "master", "ultimate")

    const val AUTO_KEY = "licenceServerAuto"
    /** a typed address wins; otherwise the own domain once [probe] found it answering, else the ngrok address */
    fun server(c: Context): String {
        val auto = Prefs.local(c).getString(AUTO_KEY, null)?.takeIf { it == OLD_SERVER } ?: DEFAULT_SERVER
        return Prefs.local(c).getString(KEY, null)?.takeIf { it.isNotBlank() && it.trimEnd('/') != OLD_SERVER } ?: auto
    }
    /** off the main thread: does https://licence.amirfakhribadri.my answer as the portal? remembered, and undone when it stops answering */
    fun probe(c: Context) {
        val up = runCatching {
            val k = java.net.URL("$OLD_SERVER/api/health").openConnection() as javax.net.ssl.HttpsURLConnection
            k.connectTimeout = 6000; k.readTimeout = 6000; k.setRequestProperty("User-Agent", "AmF-X1-android")
            k.inputStream.use { String(it.readBytes(), Charsets.UTF_8).contains("\"ok\":true") }.also { k.disconnect() }
        }.getOrDefault(false)
        Prefs.local(c).edit().putString(AUTO_KEY, if (up) OLD_SERVER else DEFAULT_SERVER).apply()
    }

    /** the link, or null when [server] is not an https address (or http on this device) */
    fun url(server: String, machine: String?, edition: String?): String? {
        val base = server.trim().trimEnd('/')
        val m = Regex("^(https)://([A-Za-z0-9.-]+)(:\\d{1,5})?(/[A-Za-z0-9._~/-]*)?$").matchEntire(base)
            ?: Regex("^(http)://(127\\.0\\.0\\.1|localhost)(:\\d{1,5})?(/[A-Za-z0-9._~/-]*)?$").matchEntire(base) ?: return null
        if (m.groupValues[2].isEmpty()) return null
        val code = (machine ?: "").trim().uppercase().filter { it in 'A'..'Z' || it in '0'..'9' || it == '-' }.take(64).takeIf { it.length >= 8 }
        val plan = (edition ?: "").trim().lowercase().takeIf { it in PLANS }
        val q = listOfNotNull(code?.let { "machine=$it" }, plan?.let { "edition=$it" }).joinToString("&")
        return "$base/licence/" + if (q.isEmpty()) "" else "?$q"
    }

    /** the link for this device: the machine code and plan from the engine's licence (amix_license_json) */
    fun forLicence(c: Context, licenceJson: String?): String? {
        val j = runCatching { org.json.JSONObject(licenceJson ?: "") }.getOrNull()
        return url(server(c), j?.optString("machine"), j?.optString("plan"))
    }

    fun open(a: Activity, link: String) { runCatching { a.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(link)).addCategory(Intent.CATEGORY_BROWSABLE)) } }
}
