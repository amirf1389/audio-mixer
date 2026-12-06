package com.amfb.amixos

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.os.Bundle
import android.view.Gravity
import android.view.inputmethod.EditorInfo
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView

/** FIND MUSIC (1.27.3.17): one search, five services. A tap opens the song's search straight in that service's own app (its web page when
 *  the app is not installed), so no link is copied or pasted; APPS AUDIO then brings its sound onto a fader. Spotify can also be searched
 *  and played inside the mixer (SpotifyActivity). Pure parts (the addresses) are tested without a phone. */
object MusicFind {
    data class Service(val id: String, val name: String, val color: String, val pkg: String?, val app: (String) -> Uri?, val web: (String) -> Uri)
    private fun e(q: String) = Uri.encode(q.trim())
    val services = listOf(
        Service("spotify", "Spotify", "#1DB954", FaderSources.SPOTIFY_PKG, { q -> Uri.parse("spotify:search:" + e(q)) }, { q -> Uri.parse("https://open.spotify.com/search/" + e(q)) }),
        Service("apple", "Apple Music", "#FA2D48", "com.apple.android.music", { null }, { q -> Uri.parse("https://music.apple.com/us/search?term=" + e(q)) }),
        Service("tidal", "TIDAL", "#00A3C4", "com.aspiro.tidal", { null }, { q -> Uri.parse("https://listen.tidal.com/search?q=" + e(q)) }),
        Service("deezer", "Deezer", "#A238FF", "deezer.android.app", { q -> Uri.parse("deezer://www.deezer.com/search/" + e(q)) }, { q -> Uri.parse("https://www.deezer.com/search/" + e(q)) }),
        Service("ytm", "YouTube Music", "#FF0033", "com.google.android.apps.youtube.music", { null }, { q -> Uri.parse("https://music.youtube.com/search?q=" + e(q)) }))

    /** opens [q] in [s]: its app (search intent or deep link), else its web page (which Android may hand to the app itself) */
    fun open(a: Activity, s: Service, q: String) {
        if (q.isBlank()) return
        val tries = buildList {
            s.app(q)?.let { add(Intent(Intent.ACTION_VIEW, it).apply { s.pkg?.let(::setPackage) }) }
            if (s.pkg != null) add(Intent("android.media.action.MEDIA_PLAY_FROM_SEARCH").setPackage(s.pkg).putExtra(android.app.SearchManager.QUERY, q.trim()))
            add(Intent(Intent.ACTION_VIEW, s.web(q)))
        }
        for (i in tries) if (runCatching { a.startActivity(i) }.isSuccess) return
    }
}

class MusicFindActivity : Activity() {
    override fun onCreate(b: Bundle?) {
        super.onCreate(b); CaptureGuard.apply(this)
        val d = resources.displayMetrics.density; fun px(v: Int) = (v * d).toInt()
        val on = getColor(R.color.md_on_surface); val dim = Color.parseColor("#C2C7CF")
        val root = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(px(16), px(16), px(16), px(8)); setBackgroundColor(getColor(R.color.md_surface)) }
        val head = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        head.addView(TextView(this).apply { text = getString(R.string.mf_title); textSize = 20f; typeface = Typeface.DEFAULT_BOLD; setTextColor(on) }, LinearLayout.LayoutParams(0, -2, 1f))
        head.addView(TextView(this).apply { text = "✕"; textSize = 20f; setTextColor(on); setPadding(px(14), 0, 0, 0); setOnClickListener { finish() } })
        root.addView(head)
        val q = EditText(this).apply { hint = getString(R.string.mf_hint); setSingleLine(); imeOptions = EditorInfo.IME_ACTION_SEARCH; contentDescription = "mfQuery"; setTextColor(on)
            setText(Prefs.local(this@MusicFindActivity).getString("mfLast", "")) }
        root.addView(q, LinearLayout.LayoutParams(-1, -2).apply { setMargins(0, px(12), 0, px(4)) })
        root.addView(TextView(this).apply { text = getString(R.string.mf_note); textSize = 11f; setTextColor(dim); setPadding(0, 0, 0, px(8)) })
        val list = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        fun go(s: MusicFind.Service) { val t = q.text.toString(); if (t.isBlank()) { q.requestFocus(); return }
            Prefs.local(this).edit().putString("mfLast", t.trim()).apply(); MusicFind.open(this, s, t) }
        // Spotify inside the mixer: its own search that plays in the embedded player
        list.addView(TextView(this).apply { text = "♫ " + getString(R.string.mf_spotify_here); textSize = 14f; typeface = Typeface.DEFAULT_BOLD; setTextColor(Color.parseColor("#1ED760")); gravity = Gravity.CENTER
            minHeight = px(48); setPadding(px(12), px(10), px(12), px(10)); contentDescription = "mfSpotifyHere"
            background = GradientDrawable().apply { cornerRadius = px(12).toFloat(); setStroke(px(1), Color.parseColor("#1ED760")) }
            setOnClickListener { startActivity(Intent(this@MusicFindActivity, SpotifyActivity::class.java)) } }, LinearLayout.LayoutParams(-1, -2).apply { setMargins(0, 0, 0, px(10)) })
        for (s in MusicFind.services) {
            val c = Color.parseColor(s.color)
            list.addView(TextView(this).apply { text = getString(R.string.mf_open_in, s.name); textSize = 16f; typeface = Typeface.DEFAULT_BOLD; setTextColor(Color.WHITE); gravity = Gravity.CENTER
                minHeight = px(56); contentDescription = "mf_" + s.id
                background = GradientDrawable().apply { cornerRadius = px(12).toFloat(); setColor(c) }
                setOnClickListener { go(s) } }, LinearLayout.LayoutParams(-1, -2).apply { setMargins(0, 0, 0, px(10)) })
        }
        q.setOnEditorActionListener { _, id, _ -> if (id == EditorInfo.IME_ACTION_SEARCH) { go(MusicFind.services[0]); true } else false }
        root.addView(ScrollView(this).apply { addView(list) }, LinearLayout.LayoutParams(-1, 0, 1f))
        setContentView(root)
    }
}
