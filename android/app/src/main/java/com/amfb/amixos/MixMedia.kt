package com.amfb.amixos

import android.app.Activity
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.TextView

/** PLAY ON THE MIX PAGE (AmF X1 Mixer): the music playing on this phone (TIDAL, Spotify, Deezer or any player) as a card over the faders:
 *  artwork, title · artist · app, ⏮ ⏯ ⏭, and ON FADER, which puts that app's sound on a player strip. Read through Android's media
 *  session API (MediaController, with the notification access the user gave PLAY); nothing is recorded or sent anywhere. ON FADER uses
 *  the same secure capture as APPS AUDIO: Android's consent prompt each session, the capture notification, never saved, stopped when the
 *  mixer closes. The card hides while nothing plays and the media access is off. */
object MixMedia {
    fun card(a: Activity, onFader: () -> Unit, capturing: () -> Boolean): View {
        val d = a.resources.displayMetrics.density; fun px(v: Int) = (v * d).toInt()
        val on = a.getColor(R.color.md_on_surface); val dim = Color.parseColor("#C2C7CF"); val cyan = Color.parseColor("#7FD8E8")
        val box = LinearLayout(a).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL; tag = "mixNowPlaying"; visibility = View.GONE
            setPadding(px(8), px(6), px(8), px(6)); background = GradientDrawable().apply { cornerRadius = px(14).toFloat(); setColor(a.getColor(R.color.md_surface_container_high)) } }
        val art = ImageView(a).apply { scaleType = ImageView.ScaleType.CENTER_CROP; clipToOutline = true
            background = GradientDrawable().apply { cornerRadius = px(8).toFloat(); setColor(Color.parseColor("#2A2D35")) } }
        box.addView(art, LinearLayout.LayoutParams(px(52), px(52)).apply { setMargins(0, 0, px(10), 0) })
        val texts = LinearLayout(a).apply { orientation = LinearLayout.VERTICAL }
        val title = TextView(a).apply { textSize = 14f; setTextColor(on); typeface = Typeface.DEFAULT_BOLD; maxLines = 1; ellipsize = android.text.TextUtils.TruncateAt.END }
        val sub = TextView(a).apply { textSize = 11f; setTextColor(dim); maxLines = 1; ellipsize = android.text.TextUtils.TruncateAt.END }
        texts.addView(title); texts.addView(sub); box.addView(texts, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        fun key(t: String, desc: String) = TextView(a).apply { text = t; textSize = 17f; gravity = Gravity.CENTER; setTextColor(on); contentDescription = desc; isClickable = true
            background = GradientDrawable().apply { cornerRadius = px(10).toFloat(); setColor(Color.parseColor("#3A4556")) } }
        val prev = key("⏮", "mixPrev"); val play = key("▶", "mixPlay"); val next = key("⏭", "mixNext")
        val fader = TextView(a).apply { textSize = 10f; gravity = Gravity.CENTER; typeface = Typeface.DEFAULT_BOLD; contentDescription = "mixOnFader"; isClickable = true; setTextColor(cyan)
            background = GradientDrawable().apply { cornerRadius = px(10).toFloat(); setStroke(px(1), cyan) }; setOnClickListener { onFader() } }
        for (k in listOf(prev, play, next)) box.addView(k, LinearLayout.LayoutParams(px(44), px(44)).apply { setMargins(px(4), 0, 0, 0) })
        box.addView(fader, LinearLayout.LayoutParams(px(64), px(44)).apply { setMargins(px(6), 0, 0, 0) })
        val h = Handler(Looper.getMainLooper()); var lastTitle = ""
        val upd = object : Runnable { override fun run() {
            if (a.isDestroyed || a.isFinishing) return
            val mc = if (MediaHub.allowed(a)) MediaHub.controllers(a).let { l -> l.firstOrNull { MediaHub.now(it).playing } ?: l.firstOrNull() } else null
            val n = mc?.let { MediaHub.now(it) }
            if (mc == null || n == null || n.title.isEmpty()) box.visibility = View.GONE else {
                box.visibility = View.VISIBLE
                title.text = n.title; sub.text = listOf(n.artist, MediaHub.appName(n.pkg)).filter { it.isNotEmpty() }.joinToString(" · ")
                if (n.title != lastTitle) { lastTitle = n.title; art.setImageBitmap(MediaHub.art(mc)) }
                play.text = if (n.playing) "⏸" else "▶"
                val now = { h.removeCallbacks(this); h.postDelayed(this, 300) }
                play.setOnClickListener { MediaHub.toggle(mc); now() }; prev.setOnClickListener { MediaHub.previous(mc); now() }; next.setOnClickListener { MediaHub.next(mc); now() }
            }
            val cap = capturing(); fader.text = if (cap) "■ STOP" else "ON\nFADER"; fader.setTextColor(if (cap) ConsoleUi.RED else cyan)
            if (box.isAttachedToWindow) h.postDelayed(this, 1500) } }
        box.addOnAttachStateChangeListener(object : View.OnAttachStateChangeListener {
            override fun onViewAttachedToWindow(v: View) { h.removeCallbacks(upd); h.post(upd) }
            override fun onViewDetachedFromWindow(v: View) { h.removeCallbacks(upd) } })
        return box
    }
}
