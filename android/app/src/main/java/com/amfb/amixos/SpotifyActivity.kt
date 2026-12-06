package com.amfb.amixos

import android.app.Activity
import android.graphics.BitmapFactory
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.os.Bundle
import android.view.Gravity
import android.view.KeyEvent
import android.view.inputmethod.EditorInfo
import android.widget.EditText
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import java.net.URL

/** SPOTIFY: search (signed in with Spotify), tap a result = it plays in the MIX page's embedded player, ↗ = open it in the Spotify app */
class SpotifyActivity : Activity() {
    private var nowBar: LinearLayout? = null; private var nowText: TextView? = null; private var playKey: TextView? = null; private var paused = true
    private lateinit var list: LinearLayout; private lateinit var status: TextView; private lateinit var signKey: TextView
    private val green = Color.parseColor("#1ED760")

    override fun onCreate(b: Bundle?) {
        super.onCreate(b); CaptureGuard.apply(this)
        val d = resources.displayMetrics.density; fun px(v: Int) = (v * d).toInt()
        val on = getColor(R.color.md_on_surface); val dim = Color.parseColor("#C2C7CF")
        val root = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(px(16), px(16), px(16), px(8)); setBackgroundColor(getColor(R.color.md_surface)) }
        val head = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        head.addView(TextView(this).apply { text = "♫ SPOTIFY"; textSize = 20f; typeface = Typeface.DEFAULT_BOLD; setTextColor(green) }, LinearLayout.LayoutParams(0, -2, 1f))
        signKey = TextView(this).apply { textSize = 12f; typeface = Typeface.DEFAULT_BOLD; setTextColor(green); setPadding(px(12), px(8), px(12), px(8)); contentDescription = "spSign"
            background = GradientDrawable().apply { cornerRadius = px(16).toFloat(); setStroke(px(1), green) }
            setOnClickListener { if (Spotify.signedIn(this@SpotifyActivity)) { Spotify.signOut(this@SpotifyActivity); paint() } else Spotify.signIn(this@SpotifyActivity) } }
        head.addView(signKey); head.addView(TextView(this).apply { text = "✕"; textSize = 20f; setTextColor(on); setPadding(px(14), 0, 0, 0); setOnClickListener { finish() } })
        root.addView(head)
        val q = EditText(this).apply { hint = getString(R.string.sp_hint); setSingleLine(); imeOptions = EditorInfo.IME_ACTION_SEARCH; contentDescription = "spQuery"; setTextColor(on)
            setOnEditorActionListener { v, id, e -> if (id == EditorInfo.IME_ACTION_SEARCH || e?.keyCode == KeyEvent.KEYCODE_ENTER) { search(v.text.toString()); true } else false } }
        root.addView(q, LinearLayout.LayoutParams(-1, -2).apply { setMargins(0, px(12), 0, px(4)) })
        status = TextView(this).apply { textSize = 11f; setTextColor(dim) }; root.addView(status)
        // THE SPOTIFY APP (App Remote SDK): what it plays and ⏮ ⏯ ⏭; ↗ on a result plays it there
        val bar = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL; visibility = android.view.View.GONE; setPadding(0, px(6), 0, px(6)) }
        nowText = TextView(this).apply { textSize = 12f; setTextColor(on); maxLines = 2 }; bar.addView(nowText, LinearLayout.LayoutParams(0, -2, 1f))
        fun k(t: String, f: () -> Unit) = TextView(this).apply { text = t; textSize = 20f; setTextColor(green); setPadding(px(10), px(4), px(10), px(4)); setOnClickListener { f() } }
        bar.addView(k("⏮") { SpotifyRemote.previous() }); playKey = k("⏯") { SpotifyRemote.toggle(paused) }; bar.addView(playKey); bar.addView(k("⏭") { SpotifyRemote.next() })
        nowBar = bar; root.addView(bar)
        list = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        root.addView(ScrollView(this).apply { addView(list) }, LinearLayout.LayoutParams(-1, 0, 1f))
        // ATTRIBUTION (Spotify Developer Terms): the results and their artwork are Spotify's
        root.addView(TextView(this).apply { text = getString(R.string.sp_attrib); textSize = 10f; setTextColor(dim); gravity = Gravity.CENTER; setPadding(0, px(6), 0, 0) })
        setContentView(root); paint()
    }
    override fun onResume() { super.onResume(); paint() }
    override fun onStart() { super.onStart()
        if (SpotifyRemote.installed(this)) SpotifyRemote.connect(this, { t, a, p -> runOnUiThread { paused = p; nowBar?.visibility = android.view.View.VISIBLE
            nowText?.text = (if (p) "⏸ " else "▶ ") + t + (if (a.isNotEmpty()) " · $a" else "") + "\n" + getString(R.string.sp_in_app); playKey?.text = if (p) "▶" else "⏸" } },
            { why -> runOnUiThread { nowBar?.visibility = android.view.View.GONE; if (status.text.isEmpty()) status.text = getString(R.string.sp_remote_fail, why) } }) }
    override fun onStop() { SpotifyRemote.disconnect(); super.onStop() }
    private fun paint() {
        val inn = Spotify.signedIn(this)
        signKey.text = getString(if (inn) R.string.sp_signout else R.string.sp_signin)
        if (!inn) status.text = getString(R.string.sp_need_signin) else if (status.text == getString(R.string.sp_need_signin)) status.text = ""
    }
    private fun search(text: String) {
        val q = text.trim(); if (q.isEmpty()) return
        if (!Spotify.signedIn(this)) { Spotify.signIn(this); return }
        status.text = getString(R.string.sp_searching); list.removeAllViews()
        Thread {
            val r = Spotify.search(this, q)
            runOnUiThread { if (isFinishing) return@runOnUiThread
                when (r) { is Spotify.Result.Err -> { status.text = r.why; paint() }
                    is Spotify.Result.Ok -> if (r.items.isEmpty()) status.text = getString(R.string.sp_none) else { status.text = getString(R.string.sp_tap); r.items.forEach { addRow(it) } } } }
        }.start()
    }
    private fun addRow(it: Spotify.Item) {
        val d = resources.displayMetrics.density; fun px(v: Int) = (v * d).toInt()
        val row = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL; setPadding(0, px(6), 0, px(6)); isClickable = true; contentDescription = "spItem"
            setOnClickListener { _ -> Spotify.playEmbedded(this@SpotifyActivity, it); finish() } }
        val art = ImageView(this).apply { scaleType = ImageView.ScaleType.CENTER_CROP; setBackgroundColor(Color.parseColor("#2A2D35")) }
        row.addView(art, LinearLayout.LayoutParams(px(48), px(48)).apply { setMargins(0, 0, px(10), 0) })
        val t = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        t.addView(TextView(this).apply { text = it.title; textSize = 14f; typeface = Typeface.DEFAULT_BOLD; setTextColor(getColor(R.color.md_on_surface)); maxLines = 1; ellipsize = android.text.TextUtils.TruncateAt.END })
        t.addView(TextView(this).apply { text = it.sub; textSize = 11f; setTextColor(Color.parseColor("#C2C7CF")); maxLines = 1; ellipsize = android.text.TextUtils.TruncateAt.END })
        row.addView(t, LinearLayout.LayoutParams(0, -2, 1f))
        row.addView(TextView(this).apply { text = "↗"; textSize = 20f; setTextColor(green); setPadding(px(14), px(4), px(4), px(4)); contentDescription = "spOpenApp"; setOnClickListener { _ -> if (!SpotifyRemote.play(it.uri)) Spotify.openApp(this@SpotifyActivity, it) } })
        list.addView(row)
        if (it.image.startsWith("https://i.scdn.co/")) Thread { val bm = runCatching { URL(it.image).openStream().use { s -> BitmapFactory.decodeStream(s) } }.getOrNull()
            if (bm != null) runOnUiThread { art.setImageBitmap(bm) } }.start()
    }
}

/** the sign-in comes back here (https://…/spotify-callback, an App Link): the code is traded for a token, then the MIX page comes back (MUSIC ▾ panel) */
class SpotifyCallbackActivity : Activity() {
    override fun onCreate(b: Bundle?) {
        super.onCreate(b); val data = intent?.data
        Thread { val ok = Spotify.finish(this, data)
            runOnUiThread { android.widget.Toast.makeText(this, getString(if (ok) R.string.sp_signed_in else R.string.sp_failed), android.widget.Toast.LENGTH_SHORT).show()
                startActivity(android.content.Intent(this, LocalMixerActivity::class.java).addFlags(android.content.Intent.FLAG_ACTIVITY_CLEAR_TOP or android.content.Intent.FLAG_ACTIVITY_SINGLE_TOP)); finish() } }.start()
    }
}
