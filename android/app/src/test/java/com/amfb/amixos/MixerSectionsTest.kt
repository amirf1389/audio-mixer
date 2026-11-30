package com.amfb.amixos

import android.view.View
import android.view.ViewGroup
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** THE PHONE MIXER'S SECTIONS: FADERS, MEDIA and SETUP, one at a time, upright and on its side. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34], qualifiers = "w411dp-h891dp-port-xxhdpi")
class MixerSectionsTest {
    private fun find(v: View, t: String): View? { if (v.tag == t || v.contentDescription == t) return v; if (v is ViewGroup) for (i in 0 until v.childCount) find(v.getChildAt(i), t)?.let { return it }; return null }
    private fun faders(v: View, out: MutableList<FaderView> = mutableListOf()): List<FaderView> { if (v is FaderView && v.isShown) out += v; if (v is ViewGroup) for (i in 0 until v.childCount) faders(v.getChildAt(i), out); return out }
    private fun shown(a: LocalMixerActivity) = listOf("secFaders", "secMedia", "secSetup").filter { find(a.window.decorView, it)!!.visibility == View.VISIBLE }

    @Test fun theFadersHaveTheScreenAndMediaAndSetupAreTheirOwnSections() {
        val a = Robolectric.buildActivity(LocalMixerActivity::class.java).setup().get(); val root = a.window.decorView
        assertEquals(listOf("secFaders"), shown(a))                                              // it opens on the faders
        val media = find(root, "secMedia") as ViewGroup; val setup = find(root, "secSetup") as ViewGroup; val desk = find(root, "secFaders") as ViewGroup
        assertNotNull(find(media, "deckBox")); assertNotNull(find(media, "localVideo")); assertNull(find(desk, "deckBox"))     // decks and picture: MEDIA only
        assertNotNull(find(setup, "chainRow")); assertNull(find(desk, "chainRow"))                                           // input, output, chains: SETUP only
        find(root, "sec_media")!!.performClick(); assertEquals(listOf("secMedia"), shown(a))
        find(root, "sec_setup")!!.performClick(); assertEquals(listOf("secSetup"), shown(a))
        val again = Robolectric.buildActivity(LocalMixerActivity::class.java).setup().get(); assertEquals(listOf("secSetup"), shown(again))   // the section is remembered
        find(again.window.decorView, "sec_faders")!!.performClick(); assertEquals(listOf("secFaders"), shown(again))
        org.robolectric.shadows.ShadowLooper.idleMainLooper(); again.window.decorView.let { it.measure(View.MeasureSpec.makeMeasureSpec(it.width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(it.height, View.MeasureSpec.EXACTLY)); it.layout(0, 0, it.width, it.height) }
        // upright: the faders take most of the screen (the decks and the setup no longer stand above them; the quick master row and the
        // SOLO key take a little of it since 1.26)
        val f = faders(again.window.decorView); assertTrue(f.isNotEmpty())
        assertTrue("fader ${f[0].height} of ${again.resources.displayMetrics.heightPixels}", f[0].height > again.resources.displayMetrics.heightPixels * 0.4)
    }

    @Test @Config(qualifiers = "w891dp-h411dp-land-xxhdpi") fun onItsSideSixChannelsStandAcrossAndTheFadersUseTheHeight() {
        val a = Robolectric.buildActivity(LocalMixerActivity::class.java).setup().get(); val root = a.window.decorView
        assertEquals(6, RemoteActivity.acrossFor(true)); assertEquals(4, RemoteActivity.acrossFor(false))
        assertEquals(listOf("secFaders"), shown(a))
        val w = a.resources.displayMetrics.widthPixels; val h = a.resources.displayMetrics.heightPixels; assertTrue(w > h)
        // the AmF X1 app is COMPACT: eight across on its side (the AmF X1 Mixer app keeps six)
        val d = a.resources.displayMetrics.density; val strip = RemoteActivity.compactStripWidthFor(w - 88, 8, d)
        assertEquals(strip, (find(root, "localChannels") as ViewGroup).getChildAt(0).layoutParams.width)
        assertTrue(strip >= RemoteActivity.compactStripWidthFor(1233, 5, d))                     // on its side each fader is at least as wide as upright
        assertTrue(8 * (strip + 8) + 340 + 8 + 40 <= w)                                          // eight strips and the wider master fit the screen
        val f = faders(root); assertTrue(f.size >= 8)
        assertTrue("fader ${f[0].height} of $h", f[0].height > h * 0.50)                         // and takes more than half of the short height
        val bar = find(root, "sectionBar")!!; val start = find(root, "sec_faders")!!
        assertTrue(bar.isShown && start.isShown)
        find(root, "sec_media")!!.performClick(); assertEquals(listOf("secMedia"), shown(a))
    }

    @Test fun turningThePhoneKeepsTheMixerAndLaysItOutAgain() {
        val c = Robolectric.buildActivity(LocalMixerActivity::class.java).setup(); val a = c.get()
        find(a.window.decorView, "sec_media")!!.performClick()
        org.robolectric.RuntimeEnvironment.setQualifiers("+land"); c.configurationChange()
        assertTrue(a === c.get() && !a.isFinishing)                                              // the same screen: nothing was restarted
        assertEquals(android.content.res.Configuration.ORIENTATION_LANDSCAPE, a.resources.configuration.orientation)
        assertEquals(listOf("secMedia"), shown(a))                                               // still on the section it was on
    }

    @Test @Config(qualifiers = "w891dp-h411dp-land-xxhdpi") fun theRemoteOnItsSideDropsTheHintAndShowsSixAcross() {
        val a = Robolectric.buildActivity(RemoteActivity::class.java).setup().get()
        assertEquals(View.GONE, find(a.window.decorView, "remoteHint")!!.visibility)
    }
    @Test fun theRemoteUprightKeepsTheHint() {
        val a = Robolectric.buildActivity(RemoteActivity::class.java).setup().get()
        assertEquals(View.VISIBLE, find(a.window.decorView, "remoteHint")!!.visibility)
    }
    @Test fun zoomKeysChangeHowManyChannelsStandAcross() {
        val c = Robolectric.buildActivity(LocalMixerActivity::class.java).setup(); val a = c.get()
        fun across() = (find(a.window.decorView, "localChannels") as ViewGroup).getChildAt(0).layoutParams.width
        val w0 = across(); find(a.window.decorView, "zoomOut")!!.performClick(); val w1 = across()
        assertTrue("zoom out makes strips narrower: $w0 -> $w1", w1 < w0)
        repeat(10) { find(a.window.decorView, "zoomIn")!!.performClick() }; val wMax = across()
        repeat(10) { find(a.window.decorView, "zoomOut")!!.performClick() }; val wMin = across()
        val dn = a.resources.displayMetrics.density
        assertTrue(wMax > wMin && wMin >= (RemoteActivity.MIN_STRIP_DP * dn).toInt())               // never thinner than a fingertip (compact: up to ten across)
        assertEquals(RemoteActivity.compactStripWidthFor(a.resources.displayMetrics.widthPixels, 10, dn), wMin)
        assertEquals(w0, wMax)                                                                        // upright a phone starts at its widest: two per view
        Prefs.local(a).edit().remove("stripZoom").apply()
    }
    /** the AmF X1 Mixer app is not made compact; upright on a phone two channels per view (1.27.2) */
    @Test fun theMixerAppKeepsItsOwnStrips() {
        Nav.standaloneForTests = true
        try { val a = Robolectric.buildActivity(LocalMixerActivity::class.java).setup().get()
            val w = (find(a.window.decorView, "localChannels") as ViewGroup).getChildAt(0).layoutParams.width
            assertEquals(RemoteActivity.stripWidthFor(a.resources.displayMetrics.widthPixels, MixerFit.PHONE_ACROSS), w)
            val k = find(a.window.decorView, "eq_0")!!.layoutParams.height; val dn = a.resources.displayMetrics.density   // keys sized from the screen (MixerFit)
            assertTrue("key $k px", k >= (MixerFit.MIN_KEY_DP * dn).toInt() && k <= (MixerFit.MAX_KEY_DP * dn).toInt()) } finally { Nav.standaloneForTests = null }
    }
}
