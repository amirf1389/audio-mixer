package com.amfb.amixos

import android.view.View
import android.view.ViewGroup
import android.widget.LinearLayout
import android.widget.TextView

/** FADERS FIT THE SCREEN: a strip's keys (FX, EQ, MUTE, SOLO ...) are sized from the height the desk really has, so the fader keeps at
 *  least [FADER_SHARE] of its strip on any phone, upright or on its side, and nothing is cut off at the bottom. */
object MixerFit {
    const val FADER_SHARE = 0.42
    const val MIN_KEY_DP = 22
    const val MAX_KEY_DP = 40
    const val LAND_KEY_DP = 30
    /** the height of one key (px) for a strip [stripPx] tall with [keys] keys and [fixedPx] of titles and readout */
    fun keyPx(stripPx: Int, keys: Int, fixedPx: Int, density: Float, maxDp: Int = MAX_KEY_DP): Int {
        if (keys <= 0) return 0
        val room = (stripPx * (1 - FADER_SHARE) - fixedPx).toInt() / keys
        return room.coerceIn((MIN_KEY_DP * density).toInt(), (maxDp * density).toInt())
    }
    /** 1.27.2 PHONE UPRIGHT: two channels per view (a page), wide strips and tall faders; a swipe moves one page. Tablets keep [base]. */
    const val PHONE_ACROSS = 2
    const val MIN_ACROSS = 2
    const val TABLET_DP = 600
    fun portraitAcross(widthPx: Int, density: Float, base: Int): Int = if (widthPx / density < TABLET_DP) PHONE_ACROSS else base
    /** the page a swipe lands on: the nearest page start (or the next / previous one after a fling), clamped to the scroll range */
    fun snapTo(scrollX: Int, pageW: Int, maxScroll: Int, flingDir: Int = 0): Int {
        if (pageW <= 0) return scrollX.coerceIn(0, maxOf(0, maxScroll))
        val page = if (flingDir == 0) Math.round(scrollX.toDouble() / pageW).toInt() else (scrollX / pageW) + (if (flingDir > 0) 1 else 0)
        return (page * pageW).coerceIn(0, maxOf(0, maxScroll))
    }
    /** the channels' scroller: upright it moves a page of [perPage] strips at a time */
    class PagedScroll(c: android.content.Context, private val perPage: Int) : android.widget.HorizontalScrollView(c) {
        private var fling = 0
        fun pageW(): Int { val row = getChildAt(0) as? ViewGroup ?: return 0; val s = row.getChildAt(0) ?: return 0
            val lp = s.layoutParams as? ViewGroup.MarginLayoutParams; return (s.width + (lp?.leftMargin ?: 0) + (lp?.rightMargin ?: 0)) * perPage }
        override fun fling(velocityX: Int) { if (perPage <= 1) super.fling(velocityX) else fling = Integer.signum(velocityX) }
        override fun onTouchEvent(ev: android.view.MotionEvent): Boolean { val r = super.onTouchEvent(ev)
            if (perPage > 1 && (ev.actionMasked == android.view.MotionEvent.ACTION_UP || ev.actionMasked == android.view.MotionEvent.ACTION_CANCEL)) { val d = fling; fling = 0
                post { smoothScrollTo(snapTo(scrollX, pageW(), (getChildAt(0)?.width ?: 0) - width, d), 0) } }
            return r }
    }
    /** channels across: upright as asked, on its side as many as fit at ~[stripDp] dp each (the rest by a swipe) */
    fun across(widthPx: Int, density: Float, land: Boolean, base: Int, stripDp: Int = 84): Int =
        if (!land) base else maxOf(base, ((widthPx / density - 140) / stripDp).toInt()).coerceAtMost(12)

    private fun isKey(v: View) = v is TextView && v !is android.widget.EditText && (v.layoutParams?.height ?: 0) > 0
    /** sizes the keys of every strip under [root] for the strips' real height; returns the number of strips fitted */
    fun fit(root: View, density: Float, land: Boolean = false): Int {   // on its side the keys stay smaller (LAND_KEY_DP): the height is short
        var n = 0
        fun walk(v: View) {
            if (v is LinearLayout && v.orientation == LinearLayout.VERTICAL && (0 until v.childCount).any { v.getChildAt(it) is FaderView } && v.height > 0) {
                val keys = ArrayList<View>(); var fixed = v.paddingTop + v.paddingBottom
                for (i in 0 until v.childCount) { val c = v.getChildAt(i); if (c.visibility == View.GONE || c is FaderView) continue
                    val lp = c.layoutParams as? ViewGroup.MarginLayoutParams; val m = (lp?.topMargin ?: 0) + (lp?.bottomMargin ?: 0)
                    if (isKey(c)) { keys += c; fixed += m } else if (c is LinearLayout && c.orientation == LinearLayout.HORIZONTAL && (0 until c.childCount).any { isKey(c.getChildAt(it)) }) { keys += c; fixed += m } else fixed += c.measuredHeight + m }
                val k = keyPx(v.height, keys.size, fixed, density, if (land) LAND_KEY_DP else MAX_KEY_DP)
                for (c in keys) { if (c is LinearLayout) { for (j in 0 until c.childCount) c.getChildAt(j).let { if (isKey(it)) it.layoutParams = it.layoutParams.apply { height = k } }; c.layoutParams = c.layoutParams.apply { height = k } }
                    else c.layoutParams = c.layoutParams.apply { height = k } }
                n++; return }
            if (v is ViewGroup) for (i in 0 until v.childCount) walk(v.getChildAt(i))
        }
        walk(root); if (n > 0) root.requestLayout(); return n
    }
}
