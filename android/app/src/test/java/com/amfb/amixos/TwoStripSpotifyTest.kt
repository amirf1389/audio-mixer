package com.amfb.amixos

import android.graphics.Bitmap
import android.graphics.Canvas
import android.os.Looper
import android.view.View
import android.widget.LinearLayout
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config
import java.io.File
import java.io.FileOutputStream

/** 1.27.2: two channel strips per view on a phone upright (a swipe moves a page), and SPOTIFY (media player) as a player strip source. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34], qualifiers = "w411dp-h891dp-xxhdpi")
class TwoStripSpotifyTest {
    @After fun reset() { Nav.standaloneForTests = null }
    private fun open(): LocalMixerActivity {
        Nav.standaloneForTests = true
        val a = Robolectric.buildActivity(LocalMixerActivity::class.java).setup().visible().get(); layout(a); return a
    }
    private fun layout(a: LocalMixerActivity) { val dm = a.resources.displayMetrics; val root = a.window.decorView
        repeat(3) { root.measure(View.MeasureSpec.makeMeasureSpec(dm.widthPixels, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(dm.heightPixels, View.MeasureSpec.EXACTLY)); root.layout(0, 0, dm.widthPixels, dm.heightPixels); shadowOf(Looper.getMainLooper()).idle() } }
    private fun shot(a: LocalMixerActivity, f: File) { val r = a.window.decorView; val b = Bitmap.createBitmap(r.width, r.height, Bitmap.Config.ARGB_8888); r.draw(Canvas(b)); f.parentFile?.mkdirs(); FileOutputStream(f).use { b.compress(Bitmap.CompressFormat.PNG, 100, it) } }
    private val out get() = File(System.getProperty("amfx.shots2ch") ?: "build/shots2ch")

    @Test fun layoutMath() {
        assertEquals(2, MixerFit.portraitAcross(1233, 3f, 4)); assertEquals(2, MixerFit.portraitAcross(720, 2f, 5))
        assertEquals(4, MixerFit.portraitAcross(1600, 2f, 4))                                       // a tablet keeps more across
        assertEquals(0, MixerFit.snapTo(100, 500, 2000)); assertEquals(500, MixerFit.snapTo(300, 500, 2000))
        assertEquals(500, MixerFit.snapTo(100, 500, 2000, 1)); assertEquals(0, MixerFit.snapTo(499, 500, 2000, -1))
        assertEquals(1800, MixerFit.snapTo(1900, 500, 1800))                                        // the last page stops at the end
    }

    @Test fun twoWideStripsPerView() {
        val a = open(); val root = a.window.decorView; val dn = a.resources.displayMetrics.density
        val row = root.findViewWithTag<View>("localChannels") as LinearLayout; val sc = root.findViewWithTag<MixerFit.PagedScroll>("pagedScroll")
        val shown = (0 until row.childCount).map { row.getChildAt(it) }.filter { it.left >= 0 && it.right <= sc.width }
        assertEquals("two strips fully in view", 2, shown.size)
        assertTrue("strips wider than 140 dp: ${row.getChildAt(0).width / dn}", row.getChildAt(0).width / dn >= 140)
        val faders = shown.flatMap { s -> (0 until (s as LinearLayout).childCount).map { s.getChildAt(it) } }.filterIsInstance<FaderView>()
        for (f in faders) assertTrue("fader ${f.height / dn} dp tall", f.height / dn >= 200)
        assertTrue("more channels a page away", row.childCount > 2 && sc.pageW() > 0)
        assertTrue("the INFO line readable", (root.findViewWithContentDescription("srcInfo_0") as android.widget.TextView).textSize / a.resources.displayMetrics.scaledDensity >= 12f)
        shot(a, File(out, "mixer-portrait-2ch.png"))
        // VIDEO FRAMES: the real desk, swiped one page at a time (eased), for the mp4
        val frames = File(out, "frames").apply { mkdirs() }; var n = 0; val pw = sc.pageW(); val max = row.width - sc.width
        repeat(12) { shot(a, File(frames, String.format("f%04d.png", n++))) }
        var x = 0; while (x < max) { val to = MixerFit.snapTo(x + pw, pw, max); for (i in 1..12) { val t = i / 12.0; val e = t * t * (3 - 2 * t); sc.scrollTo((x + (to - x) * e).toInt(), 0); layout(a); shot(a, File(frames, String.format("f%04d.png", n++))) }
            x = to; repeat(10) { shot(a, File(frames, String.format("f%04d.png", n++))) } }
    }

    @Test fun spotifySourceLogic() {
        val sp = FaderSources.Source(FaderSources.Kind.APP, FaderSources.SPOTIFY_APP, FaderSources.SPOTIFY_NAME)
        assertTrue(FaderSources.choices(100, emptyList()).any { FaderSources.isSpotify(it) && it.name == "SPOTIFY (media player)" })
        assertFalse(FaderSources.choices(0, emptyList()).any { FaderSources.isSpotify(it) })          // a player strip source only
        assertTrue(FaderSources.liveOnly(sp)); assertEquals(sp, FaderSources.decode(FaderSources.encode(sp)))
        fun now(pkg: String, playing: Boolean) = MediaHub.Now(pkg, "Song", "Artist", "", playing, 0, 0, 0, 1f, false)
        assertNull(FaderSources.spotifyNow(listOf(now("com.other", true))))
        assertEquals(true, FaderSources.spotifyNow(listOf(now(FaderSources.SPOTIFY_PKG, false), now(FaderSources.SPOTIFY_PKG, true)))?.playing)
        assertFalse(FaderSources.spotifyBlocked(sp, true, -20.0, true, 10.0))                       // sound comes through
        assertFalse(FaderSources.spotifyBlocked(sp, true, -120.0, true, 2.0))                       // too soon to say
        assertFalse(FaderSources.spotifyBlocked(sp, true, -120.0, false, 10.0))                     // paused: silence is expected
        assertTrue(FaderSources.spotifyBlocked(sp, true, -120.0, true, 5.0))
        assertEquals("▣ SPOTIFY · silent: Spotify does not allow capture, control only", FaderSources.spotifyInfo(now(FaderSources.SPOTIFY_PKG, true), true, -120.0))
        assertTrue(FaderSources.spotifyInfo(now(FaderSources.SPOTIFY_PKG, true), false, -12.0).startsWith("▣ Song — Artist"))
        assertEquals(0, FaderSources.mediaIndex(-60.0, 15)); assertEquals(15, FaderSources.mediaIndex(0.0, 15)); assertEquals(8, FaderSources.mediaIndex(-6.0, 15))
    }

    @Test fun spotifyStripHasTransportAndBlocksRecording() {
        Nav.standaloneForTests = true
        val ctx = org.robolectric.RuntimeEnvironment.getApplication()
        FaderSources.bind(Prefs.local(ctx), 100, FaderSources.Source(FaderSources.Kind.APP, FaderSources.SPOTIFY_APP, FaderSources.SPOTIFY_NAME))
        val a = open(); val root = a.window.decorView
        for (t in listOf("spPrev_100", "spToggle_100", "spNext_100")) assertTrue(t, root.findViewWithContentDescription(t) != null)
        assertTrue(a.spotifyOnStrip())
        assertTrue((root.findViewWithContentDescription("srcInfo_100") as android.widget.TextView).text.contains("SPOTIFY"))
        val row = root.findViewWithTag<View>("localChannels") as LinearLayout; val sc = root.findViewWithTag<MixerFit.PagedScroll>("pagedScroll")
        val strip = root.findViewWithContentDescription("srcInfo_100")!!.parent as View
        val col = generateSequence(strip) { it.parent as? View }.first { it.parent === row }
        sc.scrollTo(minOf(col.left - 4, row.width - sc.width), 0); layout(a)
        assertTrue("the Spotify strip in view", col.left - sc.scrollX >= 0 && col.right - sc.scrollX <= sc.width)
        shot(a, File(out, "mixer-spotify-strip.png"))
        FaderSources.bind(Prefs.local(ctx), 100, FaderSources.Source(FaderSources.Kind.DECK, 0, "PLAYER A"))
    }
    private fun View.findViewWithContentDescription(d: String): View? { if (contentDescription == d) return this
        if (this is android.view.ViewGroup) for (i in 0 until childCount) getChildAt(i).findViewWithContentDescription(d)?.let { return it }; return null }
}
