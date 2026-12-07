package com.amfb.amixos

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Canvas
import android.graphics.LinearGradient
import android.graphics.Paint
import android.graphics.RectF
import android.graphics.Shader
import android.graphics.Typeface
import android.view.MotionEvent
import android.view.View
import com.amfb.amixos.remote.DaemonClient

/** A console fader: a vertical track with the dB scale (+10 .. -∞, the console's fader law), a cap you drag, and the channel's meter
 *  beside it (green / yellow / red, with a peak hold). progress 0..1000 is the fader position; level 0..1000 the meter.
 *  Drag moves relative to where the finger went down (no jump); a double tap puts the fader at 0 dB. */
class FaderView(ctx: Context, private val accent: Int = 0xFFFFB590.toInt()) : View(ctx) {
    var progress = 750; set(v) { field = v.coerceIn(0, 1000); invalidate() }
    var level = 0; set(v) { field = v.coerceIn(0, 1000); if (v >= hold) { hold = v; holdAt = System.currentTimeMillis() }; if (field >= CLIP_POS) clipLatched = true; invalidate() }
    /** the engine's clip flag; a clip (or a level above 0 dBFS) LATCHES the red lamp until the meter is tapped */
    var clip = false; set(v) { field = v; if (v) clipLatched = true; invalidate() }
    var clipLatched = false; private set
    fun clearClip() { clipLatched = false; hold = 0; invalidate() }
    var onMove: ((Int) -> Unit)? = null
    var onTouchState: ((Boolean) -> Unit)? = null
    /** CHROMEBOOK MODE (and any mouse): the wheel moves the fader, as a drag would */
    override fun onGenericMotionEvent(e: android.view.MotionEvent): Boolean {
        if (e.action == android.view.MotionEvent.ACTION_SCROLL && isEnabled) { val v = e.getAxisValue(android.view.MotionEvent.AXIS_VSCROLL); if (v != 0f) { val p = ChromeFrame.wheel(progress, v); if (p != progress) { progress = p; onMove?.invoke(p) }; return true } }
        return super.onGenericMotionEvent(e)
    }
    private var hold = 0; private var holdAt = 0L
    private val track = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFF05080C.toInt() }
    private val tick = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFF3A4656.toInt(); strokeWidth = 2f }
    private val text = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFFC2C7CF.toInt(); textSize = 26f; typeface = Typeface.MONOSPACE; textAlign = Paint.Align.RIGHT }
    private val cap = Paint(Paint.ANTI_ALIAS_FLAG); private val line = Paint(Paint.ANTI_ALIAS_FLAG).apply { strokeWidth = 8f }
    private val meter = Paint(); private val holdP = Paint().apply { color = 0xFFFFFFFF.toInt() }; private val clipP = Paint().apply { color = 0xFFEF4444.toInt() }
    // BIGGER FADER: the cap grows with the strip (a finger-sized handle on a wide strip), the track and the scale with it
    private val capH get() = (width * 0.46f).coerceIn(72f, 150f); private val pad get() = capH * 0.5f + 14f

    private val capRect = RectF(); private val topRect = RectF(); private val trackRect = RectF(); private val meterRect = RectF()
    override fun onSizeChanged(w: Int, h: Int, ow: Int, oh: Int) {
        text.textSize = (w * 0.125f).coerceIn(18f, 26f)   // the scale's numbers fit beside the track on a narrow strip ("+10" was cut on the left)   // the meter's colours depend on the height only: made once per size, not on every frame
        // green below -3 dBFS, amber from -3 dBFS, red above 0 dBFS (the danger zones of the console's meters)
        val warn = (WARN_POS / 1000f); val red = (CLIP_POS / 1000f)
        meter.shader = LinearGradient(0f, h - pad, 0f, pad, intArrayOf(0xFF16A34A.toInt(), 0xFF16A34A.toInt(), 0xFFEAB308.toInt(), 0xFFEAB308.toInt(), 0xFFEF4444.toInt(), 0xFFEF4444.toInt()), floatArrayOf(0f, warn, warn + 0.001f, red - 0.012f, red - 0.011f, 1f), Shader.TileMode.CLAMP)
    }
    private fun yOf(p: Int) = pad + (1 - p / 1000f) * (height - 2 * pad)
    override fun onMeasure(w: Int, h: Int) { setMeasuredDimension(resolveSize(150, w), resolveSize(620, h)) }
    override fun onDraw(c: Canvas) {
        val w = width.toFloat(); val tx = w * 0.42f; val mx = w * 0.74f; val mw = w * 0.12f
        trackRect.set(tx - 12, pad, tx + 12, height - pad); c.drawRoundRect(trackRect, 12f, 12f, track)
        for (db in listOf(10.0, 5.0, 0.0, -5.0, -10.0, -20.0, -30.0, -40.0, -60.0, -120.0)) {
            val y = yOf((DaemonClient.dbToPos(db) * 1000).toInt()); c.drawLine(tx - 30, y, tx - 16, y, tick)
            if ((db == 10.0 || db == 0.0 || db == -10.0 || db == -20.0 || db == -40.0 || db == -120.0) && kotlin.math.abs(y - yOf(progress)) > capH / 2 + 6) c.drawText(if (db <= -120) "∞" else (if (db > 0) "+" else "") + db.toInt(), tx - 34, y + 9, text)
        }
        // the meter: an LED ladder, 0..1000 of the meter range, green / amber / red by height
        meterRect.set(mx - 3, pad - 3, mx + mw + 3, height - pad + 3); c.drawRoundRect(meterRect, 5f, 5f, track)
        val top = pad + (1 - level / 1000f) * (height - 2 * pad); val seg = 9f; var yy = height - pad
        while (yy - seg + 2 >= pad) { if (yy <= top) break; c.drawRect(mx, maxOf(top, yy - seg + 2), mx + mw, yy, meter); yy -= seg }
        if (!peakOn) hold = 0 else if (System.currentTimeMillis() - holdAt > 1500) hold = maxOf(level, hold - 8)
        val hy = pad + (1 - hold / 1000f) * (height - 2 * pad); if (hold > 0) c.drawRect(mx, hy - 2, mx + mw, hy + 2, holdP)
        clipP.color = if (clip || clipLatched) 0xFFEF4444.toInt() else 0xFF3A1D1D.toInt(); c.drawRoundRect(mx - 3, pad - 22, mx + mw + 3, pad - 8, 4f, 4f, clipP)
        drawCap(c, w, tx)
    }
    // FADER REDESIGN (b20): the style comes from MIXER SETTINGS. A lit fill below the cap in the strip's colour, a machined cap with a
    // shadow and a centre line, and a dB bubble beside the cap while it is held.
    private val style = MixerLook.fader(ctx); private val peakOn = MixerLook.peakHold(ctx); private val dbl = MixerLook.dblTap(ctx); private val buzz = MixerLook.haptic(ctx)
    private var held = false
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG); private val shadow = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0x66000000 }
    private val bubble = Paint(Paint.ANTI_ALIAS_FLAG); private val bubbleT = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFF000000.toInt(); typeface = Typeface.DEFAULT_BOLD; textAlign = Paint.Align.CENTER }
    private fun drawCap(c: Canvas, w: Float, tx: Float) {
        val y = yOf(progress)
        // the lit part of the track: from the bottom up to the cap
        fill.shader = LinearGradient(0f, height - pad, 0f, y, intArrayOf((accent and 0x00FFFFFF) or 0x30000000, (accent and 0x00FFFFFF) or (if (style == MixerLook.Fader.NEON) -0x1000000 else -0x56000000)), null, Shader.TileMode.CLAMP)
        c.drawRoundRect(tx - 6, y, tx + 6, height - pad, 6f, 6f, fill)
        val r = capRect.apply { set(tx - w * 0.34f, y - capH / 2, tx + w * 0.34f, y + capH / 2) }
        c.drawRoundRect(r.left + 4, r.top + 8, r.right + 4, r.bottom + 8, 14f, 14f, shadow)
        val (top, mid, bot) = when (style) {
            MixerLook.Fader.CLASSIC -> Triple(0xFF3B4658.toInt(), 0xFF42474E.toInt(), 0xFF2A2E34.toInt())
            MixerLook.Fader.STUDIO -> Triple(0xFFF1F3F6.toInt(), 0xFFB9BFC8.toInt(), 0xFF7D848F.toInt())
            MixerLook.Fader.NEON -> Triple(0xFF1B1F2A.toInt(), 0xFF10131A.toInt(), 0xFF0A0C12.toInt())
            MixerLook.Fader.WOOD -> Triple(0xFFB07A45.toInt(), 0xFF8A5A2E.toInt(), 0xFF5E3B1B.toInt())
        }
        cap.shader = LinearGradient(0f, r.top, 0f, r.bottom, intArrayOf(top, mid, bot), floatArrayOf(0f, 0.45f, 1f), Shader.TileMode.CLAMP)
        c.drawRoundRect(r, 14f, 14f, cap); cap.shader = null
        if (style == MixerLook.Fader.NEON) { line.strokeWidth = 3f; line.style = Paint.Style.STROKE; line.color = accent; c.drawRoundRect(r, 14f, 14f, line); line.style = Paint.Style.FILL }
        cap.color = if (style == MixerLook.Fader.STUDIO) 0x33000000 else 0x55000000
        for (k in listOf(-0.32f, -0.18f, 0.18f, 0.32f)) c.drawRect(r.left + 12, y + capH * k - 1f, r.right - 12, y + capH * k + 1f, cap)   // grip lines
        line.strokeWidth = 7f; line.color = if (style == MixerLook.Fader.STUDIO) 0xFF111111.toInt() else accent; c.drawLine(r.left + 6, y, r.right - 6, y, line)
        if (held) {   // the dB bubble
            val db = DaemonClient.posToDb(progress / 1000.0); val t = if (db <= -100) "-∞" else String.format(java.util.Locale.ROOT, "%+.1f", db)
            bubbleT.textSize = (w * 0.16f).coerceIn(20f, 30f); val bw = bubbleT.measureText(t) + 20; val by = (y - capH / 2 - 14).coerceAtLeast(bubbleT.textSize + 8)
            bubble.color = accent or -0x1000000; c.drawRoundRect(tx - bw / 2, by - bubbleT.textSize - 4, tx + bw / 2, by + 6, 10f, 10f, bubble); c.drawText(t, tx, by, bubbleT)
        }
    }
    companion object {
        /** -3 dBFS and 0 dBFS on the meter's 0..1000 scale (linear dB from the -60 dB floor up to 0 dBFS at the top) */
        const val WARN_POS = 950
        const val CLIP_POS = 1000
    }
    private var downY = 0f; private var downP = 0; private var lastTap = 0L
    @SuppressLint("ClickableViewAccessibility")
    override fun onTouchEvent(e: MotionEvent): Boolean {
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> { if (e.x >= width * 0.68f && clipLatched) { clearClip(); return true }   // a tap on the meter clears the clip lamp
                parent?.requestDisallowInterceptTouchEvent(true); downY = e.y; downP = progress; held = true; onTouchState?.invoke(true)
                val now = System.currentTimeMillis(); if (dbl && now - lastTap < 300) { progress = 750; onMove?.invoke(progress) }; lastTap = now }
            MotionEvent.ACTION_MOVE -> { val p = downP + ((downY - e.y) / (height - 2 * pad) * 1000).toInt(); if (p.coerceIn(0, 1000) != progress) { val was = progress; progress = p; if (buzz && (was - 750) * (progress - 750) <= 0 && was != progress) performHapticFeedback(android.view.HapticFeedbackConstants.CLOCK_TICK); onMove?.invoke(progress) } }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> { held = false; invalidate(); onTouchState?.invoke(false) }
        }
        return true
    }
}
