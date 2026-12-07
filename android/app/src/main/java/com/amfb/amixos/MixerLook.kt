package com.amfb.amixos

import android.app.Activity
import android.app.AlertDialog
import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.BitmapShader
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.LinearGradient
import android.graphics.Paint
import android.graphics.Shader
import android.graphics.drawable.BitmapDrawable
import android.graphics.drawable.Drawable
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.view.Gravity
import android.widget.LinearLayout
import android.widget.TextView

/** MIXER SETTINGS (1.27.3.20 / b20): how the MIX page looks and feels. Fader style, wallpaper, haptics, keep screen on, meter peak hold,
 *  double-tap to 0 dB. Kept in the app's local prefs; read by FaderView and the MIX page. A settings sheet on the page, not a new screen. */
object MixerLook {
    enum class Fader(val title: String) { CLASSIC("Classic"), STUDIO("Studio silver"), NEON("Neon glow"), WOOD("Vintage wood") }
    enum class Wall(val title: String) { DARK("Dark (default)"), MIDNIGHT("Midnight gradient"), CARBON("Carbon fibre"), SONGKET("Songket gold"), STAGE("Stage lights"), PHOTO("My photo…") }

    private fun p(c: Context) = Prefs.local(c)
    fun fader(c: Context) = runCatching { Fader.valueOf(p(c).getString("lookFader", "STUDIO")!!) }.getOrDefault(Fader.STUDIO)
    fun wall(c: Context) = runCatching { Wall.valueOf(p(c).getString("lookWall", "MIDNIGHT")!!) }.getOrDefault(Wall.MIDNIGHT)
    fun haptic(c: Context) = p(c).getBoolean("lookHaptic", true)
    fun keepOn(c: Context) = p(c).getBoolean("lookKeepOn", false)
    fun peakHold(c: Context) = p(c).getBoolean("lookPeakHold", true)
    fun dblTap(c: Context) = p(c).getBoolean("lookDblTap", true)
    // LIQUID MODE (b23): see-through "liquid glass" keys and strips over the wallpaper (a dark wallpaper turns to Midnight so the glass shows)
    fun liquid(c: Context) = p(c).getBoolean("lookLiquid", false)
    fun setLiquid(c: Context, on: Boolean) { p(c).edit().putBoolean("lookLiquid", on).apply { if (on && wall(c) == Wall.DARK) putString("lookWall", Wall.MIDNIGHT.name) }.apply() }
    fun glass(v: android.view.View) {
        if (v is android.webkit.WebView) return
        v.background?.let { b -> b.mutate(); if (b !is BitmapDrawable) b.alpha = 150 }
        if (v is android.view.ViewGroup) for (i in 0 until v.childCount) glass(v.getChildAt(i))
    }
    fun dim(c: Context) = p(c).getInt("lookDim", 35).coerceIn(0, 80)

    /** the wallpaper drawable for the MIX page (a dark veil on top keeps the strips readable) */
    fun wallpaper(a: Activity): Drawable {
        val w = a.resources.displayMetrics.widthPixels.coerceAtLeast(400); val h = a.resources.displayMetrics.heightPixels.coerceAtLeast(400)
        val bmp: Bitmap = when (wall(a)) {
            Wall.DARK -> return GradientDrawable().apply { setColor(Color.parseColor("#0B0F15")) }
            Wall.PHOTO -> photo(a, w, h) ?: return GradientDrawable().apply { setColor(Color.parseColor("#0B0F15")) }
            else -> draw(wall(a), w, h)
        }
        val c = Canvas(bmp); c.drawColor(Color.argb(dim(a) * 255 / 100, 0, 0, 0))
        return BitmapDrawable(a.resources, bmp)
    }
    private fun photo(a: Activity, w: Int, h: Int): Bitmap? = runCatching {
        val u = Uri.parse(p(a).getString("lookPhoto", null) ?: return null)
        val o = BitmapFactory.Options().apply { inJustDecodeBounds = true }; a.contentResolver.openInputStream(u)?.use { BitmapFactory.decodeStream(it, null, o) }
        var s = 1; while (o.outWidth / (s * 2) >= w && o.outHeight / (s * 2) >= h) s *= 2
        val src = a.contentResolver.openInputStream(u)?.use { BitmapFactory.decodeStream(it, null, BitmapFactory.Options().apply { inSampleSize = s }) } ?: return null
        val k = maxOf(w.toFloat() / src.width, h.toFloat() / src.height); val sw = (src.width * k).toInt(); val sh = (src.height * k).toInt()
        val sc = Bitmap.createScaledBitmap(src, sw, sh, true); Bitmap.createBitmap(sc, (sw - w) / 2, (sh - h) / 2, w, h).copy(Bitmap.Config.ARGB_8888, true)
    }.getOrNull()
    private fun draw(kind: Wall, w: Int, h: Int): Bitmap {
        val b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888); val c = Canvas(b); val pt = Paint(Paint.ANTI_ALIAS_FLAG)
        when (kind) {
            Wall.MIDNIGHT -> { pt.shader = LinearGradient(0f, 0f, w.toFloat(), h.toFloat(), intArrayOf(0xFF0B1026.toInt(), 0xFF1B1035.toInt(), 0xFF06131F.toInt()), null, Shader.TileMode.CLAMP); c.drawRect(0f, 0f, w.toFloat(), h.toFloat(), pt) }
            Wall.CARBON -> { val t = Bitmap.createBitmap(16, 16, Bitmap.Config.ARGB_8888); val tc = Canvas(t); tc.drawColor(0xFF101216.toInt())
                val q = Paint().apply { color = 0xFF1A1D22.toInt() }; tc.drawRect(0f, 0f, 8f, 8f, q); tc.drawRect(8f, 8f, 16f, 16f, q)
                pt.shader = BitmapShader(t, Shader.TileMode.REPEAT, Shader.TileMode.REPEAT); c.drawRect(0f, 0f, w.toFloat(), h.toFloat(), pt) }
            Wall.SONGKET -> { c.drawColor(0xFF1A0B12.toInt()); pt.color = 0x55E8B84A; pt.style = Paint.Style.STROKE; pt.strokeWidth = 2f; val s = 64f
                var y = 0f; while (y < h + s) { var x = 0f; while (x < w + s) { val path = android.graphics.Path().apply { moveTo(x, y - s / 2); lineTo(x + s / 2, y); lineTo(x, y + s / 2); lineTo(x - s / 2, y); close() }
                    c.drawPath(path, pt); c.drawCircle(x, y, 4f, pt); x += s }; y += s } }
            Wall.STAGE -> { c.drawColor(0xFF05060A.toInt())
                for ((cx, col) in listOf(0.2f to 0x66C026D3, 0.5f to 0x6622D3EE, 0.8f to 0x66F59E0B)) { pt.shader = android.graphics.RadialGradient(w * cx, 0f, h * 0.9f, intArrayOf(col, 0x00000000), null, Shader.TileMode.CLAMP); c.drawRect(0f, 0f, w.toFloat(), h.toFloat(), pt) } }
            else -> c.drawColor(0xFF0B0F15.toInt())
        }
        return b
    }

    /** the settings sheet: every choice applies at once (onChange re-applies the look); PHOTO asks for a picture through pickPhoto */
    fun show(a: Activity, onChange: () -> Unit, pickPhoto: () -> Unit) {
        val d = a.resources.displayMetrics.density; fun px(v: Int) = (v * d).toInt()
        val box = LinearLayout(a).apply { orientation = LinearLayout.VERTICAL; setPadding(px(18), px(12), px(18), px(8)) }
        fun head(t: String) = box.addView(TextView(a).apply { text = t; textSize = 12f; setTextColor(Color.parseColor("#E8B84A")); setPadding(0, px(14), 0, px(6)); letterSpacing = 0.1f })
        fun chips(names: List<String>, sel: Int, pick: (Int) -> Unit) {
            val row = android.widget.HorizontalScrollView(a); val r = LinearLayout(a); row.addView(r)
            val views = names.mapIndexed { i, n -> TextView(a).apply { text = n; textSize = 13f; setPadding(px(12), px(8), px(12), px(8)); contentDescription = "look_$n"
                layoutParams = LinearLayout.LayoutParams(-2, -2).apply { setMargins(0, 0, px(8), 0) } } }
            fun paint(s: Int) = views.forEachIndexed { i, v -> v.setTextColor(if (i == s) Color.BLACK else Color.WHITE)
                v.background = GradientDrawable().apply { cornerRadius = px(16).toFloat(); setColor(if (i == s) Color.parseColor("#E8B84A") else Color.parseColor("#2A2E36")) } }
            views.forEachIndexed { i, v -> v.setOnClickListener { paint(i); pick(i) }; r.addView(v) }; paint(sel); box.addView(row)
        }
        fun toggle(t: String, key: String, def: Boolean) = box.addView(android.widget.Switch(a).apply { text = t; setTextColor(Color.WHITE); textSize = 14f; isChecked = p(a).getBoolean(key, def)
            setPadding(0, px(8), 0, px(8)); contentDescription = key; setOnCheckedChangeListener { _, on -> p(a).edit().putBoolean(key, on).apply(); onChange() } })
        head("THEME"); chips(listOf("Solid", "Liquid glass"), if (liquid(a)) 1 else 0) { setLiquid(a, it == 1); onChange() }
        head("FADER STYLE"); chips(Fader.values().map { it.title }, fader(a).ordinal) { p(a).edit().putString("lookFader", Fader.values()[it].name).apply(); onChange() }
        head("WALLPAPER"); chips(Wall.values().map { it.title }, wall(a).ordinal) { i -> val wv = Wall.values()[i]
            if (wv == Wall.PHOTO) pickPhoto() else { p(a).edit().putString("lookWall", wv.name).apply(); onChange() } }
        head("WALLPAPER DIMMING"); box.addView(android.widget.SeekBar(a).apply { max = 80; progress = dim(a); contentDescription = "lookDim"
            setOnSeekBarChangeListener(object : android.widget.SeekBar.OnSeekBarChangeListener { override fun onProgressChanged(s: android.widget.SeekBar?, v: Int, u: Boolean) {}
                override fun onStartTrackingTouch(s: android.widget.SeekBar?) {}
                override fun onStopTrackingTouch(s: android.widget.SeekBar?) { p(a).edit().putInt("lookDim", progress).apply(); onChange() } }) })
        head("FEEL")
        toggle("Vibrate when a fader passes 0 dB", "lookHaptic", true)
        toggle("Double-tap a fader to reset it to 0 dB", "lookDblTap", true)
        toggle("Meter peak hold", "lookPeakHold", true)
        toggle("Keep the screen on while mixing", "lookKeepOn", false)
        AlertDialog.Builder(a, android.R.style.Theme_DeviceDefault_Dialog_Alert).setTitle("⚙  MIXER SETTINGS")
            .setView(android.widget.ScrollView(a).apply { addView(box) }).setPositiveButton("DONE", null).show()
    }
    fun photoPicked(a: Activity, u: Uri) {
        runCatching { a.contentResolver.takePersistableUriPermission(u, android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION) }
        p(a).edit().putString("lookPhoto", u.toString()).putString("lookWall", Wall.PHOTO.name).apply()
    }
}
