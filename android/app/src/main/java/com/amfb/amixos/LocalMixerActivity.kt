package com.amfb.amixos

import android.Manifest
import android.content.Context
import android.content.pm.PackageManager
import android.graphics.Color
import android.graphics.Typeface
import android.media.AudioDeviceInfo
import android.media.AudioManager
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.TextView
import androidx.appcompat.app.AlertDialog
import androidx.appcompat.app.AppCompatActivity
import com.amfb.amixos.remote.MiniJson

/** THIS PHONE: the AmF X1 mixer running on the phone itself.
 *  INPUT: any input Android offers (built-in mic, headset, USB interface ...), MONO on CH 1 or STEREO on CH 1-2 (inputs 1 and 2 of a USB
 *  interface, or a stereo mic). OUTPUT: speaker, headphones, USB, Bluetooth ... Each channel: fader, pan, mute and an INSERT RACK of
 *  AmF X1 effects (the console's rack effects; desktop VST / VST3 plug-ins are Windows / macOS / Linux binaries and cannot load on Android);
 *  MASTER: fader, limiter and its own rack. What is chosen is kept for next time. Rate and buffer come from the phone's audio HAL. */
class LocalMixerActivity : FitActivity() {
    companion object {
        /** A 10-CHANNEL DIGITAL MIXER: CH 1 .. CH 6 (the inputs: mic, stereo mic or the first six inputs of an interface) and DECK A .. D.
         *  The engine's strips are 0-5 the inputs, then the decks as stereo pairs (6-7, 8-9, 10-11, 12-13): 14 strips (the engine takes 32,
         *  the multitrack ring 16). Every channel has a fader, MUTE, a 3-band EQ ([ChannelEq]) and its own FX rack; the master has the
         *  limiter and a rack. (Before layout 2 there were 2 inputs and the decks sat on strips 2-9: [migrate] moves old saves.) */
        const val INPUTS = 6
        const val DECKS = 4
        const val STRIPS = INPUTS + 2 * DECKS
        const val CHANNELS = INPUTS + DECKS
        /** what the input feeds: CH 1 (mono), CH 1-2 (stereo) or CH 1-6 (a multi-channel interface) */
        val INPUT_MODES = listOf(1, 2, INPUTS)
        const val LAYOUT = 2
        /** OLD SAVES: the layout-1 decks were on strips 2 + 2d; their racks, knob values and chains move to the new deck strips. Once. */
        fun migrate(p: android.content.SharedPreferences) {
            if (p.getInt("layout", 1) >= LAYOUT) return
            val all = p.all; val e = p.edit(); val moved = ArrayList<Pair<String, String>>()
            for (d in 0 until DECKS) { val old = 2 + 2 * d; val now = deckStrip(d)
                for ((o, n) in listOf(rackKey(old) to rackKey(now), "chain$old" to "chain$now") + (0 until Engine.MAX_INSERTS).map { paramKey(old, it) to paramKey(now, it) })
                    (all[o] as? String)?.let { v -> e.remove(o); moved += n to v } }
            for ((n, v) in moved) e.putString(n, v)   // after every remove: a moved key may land where an old one was
            e.putInt("layout", LAYOUT).commit()
        }
        /** the engine strips of a channel (input s = s, deck d = 100 + d) */
        /** what the engine gets for a channel (input s = s, deck d = 100 + d): its fader with its group's offset (dB) and MUTE (own or group) */
        fun channelLevel(p: android.content.SharedPreferences, ch: Int): Pair<Double, Boolean> =
            if (ch >= 100) Dca.effectiveDb(p, ch, p.getFloat("deckDb${ch - 100}", 0f).toDouble()) to (Dca.effectiveMute(p, ch, p.getBoolean("deckMute${ch - 100}", false)) || soloCut(p, ch))
            else Dca.effectiveDb(p, ch, p.getFloat("db$ch", 0f).toDouble()) to (Dca.effectiveMute(p, ch, p.getBoolean("mute$ch", false)) || soloCut(p, ch))
        /** SOLO: while any channel is soloed, the channels that are not are cut from the master */
        fun soloKey(ch: Int) = if (ch >= 100) "deckSolo${ch - 100}" else "solo$ch"
        fun allChannels(): List<Int> = (0 until INPUTS).toList() + (0 until DECKS).map { 100 + it }
        fun anySolo(p: android.content.SharedPreferences) = allChannels().any { p.getBoolean(soloKey(it), false) }
        fun soloCut(p: android.content.SharedPreferences, ch: Int) = anySolo(p) && !p.getBoolean(soloKey(ch), false)
        /** the master the engine gets: the fader (+ the loudness rider), nothing while MASTER MUTE is on */
        fun masterOut(p: android.content.SharedPreferences, riderDb: Double): Double { val user = p.getFloat("masterDb", 0f).toDouble(); return if (p.getBoolean("masterMute", false)) -120.0 else if (user <= -60) user else user + riderDb }
        fun chStrips(ch: Int): List<Int> = if (ch >= 100) deckStrip(ch - 100).let { listOf(it, it + 1) } else listOf(ch)
        fun deckName(d: Int) = ('A' + d).toString()
        /** the engine strips one rack works on: a deck's rack is put on its left and its right strip alike */
        fun mates(s: Int): List<Int> = if (s >= INPUTS && s < STRIPS && (s - INPUTS) % 2 == 0) listOf(s, s + 1) else listOf(s)
        fun deckStrip(d: Int) = INPUTS + 2 * d
        /** starting the sound: (ask for the microphone, open the microphone). The output always starts, so the decks play without a microphone */
        fun audioPlan(inputWanted: Boolean, micGranted: Boolean): Pair<Boolean, Boolean> = Pair(inputWanted && !micGranted, inputWanted && micGranted)
        /** the tracks of a multitrack recording: (the strip numbers in it, the file name part); inputs mono, decks stereo */
        fun trackPlan(inChannels: Int): List<Pair<IntArray, String>> =
            (0 until inChannels).map { intArrayOf(it) to "ch${it + 1}" } + (0 until DECKS).map { d -> intArrayOf(deckStrip(d), deckStrip(d) + 1) to "deck${deckName(d)}" }
        /** the rack of a strip (-1 = master) as kept in prefs: one entry per slot, "kind" or "" */
        fun rackKey(strip: Int) = if (strip < 0) "rackMaster" else "rack$strip"
        fun paramKey(strip: Int, slot: Int) = "fx_${if (strip < 0) "m" else strip.toString()}_$slot"
    }
    private val hal by lazy { AudioHal.read(this) }
    private val rate by lazy { hal.nativeRate.takeIf { it in 8000..192000 } ?: 48000 }
    private val frames by lazy { hal.nativeFrames.takeIf { it in 32..2048 } ?: 256 }
    private val bursts by lazy { BrandProfile.of(hal).bursts }
    /** the native engine; null when it cannot load (the JVM tests): the screen is still drawn */
    private val engine: Engine? by lazy { runCatching { Engine(STRIPS, rate.toDouble()) }.getOrNull()?.also { applyAll(it) } }
    private var loop: AudioLoop? = null
    /** the mixer's real rate: the native stream may run at the device's own rate */
    private fun mixRate(): Double { val st = if (loop?.path == "aaudio") runCatching { engine?.nativeState() }.getOrNull() else null; return (st?.getOrNull(8)?.takeIf { it > 0 } ?: rate).toDouble() }
    /** THE FOUR DECKS: a song file each, on a stereo pair of strips ([deckStrip]) */
    private val decks: List<DeckPlayer> by lazy { engine?.let { e -> (0 until DECKS).map { d -> DeckPlayer(this, e, d, deckStrip(d), ::mixRate).also { it.listener = object : DeckPlayer.Listener { override fun changed(deck: DeckPlayer) { ui.post { showDecks() } } } } } } ?: emptyList() }
    private var pickFor = 0
    private val pickFile = registerForActivityResult(androidx.activity.result.contract.ActivityResultContracts.OpenDocument()) { u -> if (u != null) loadDeck(pickFor, u, true) }
    private val deckViews = HashMap<Int, DeckViews>()
    private class BarViews(val title: TextView, val time: TextView, val seek: android.widget.ProgressBar, val play: PadButton)
    private var bar: BarViews? = null
    private var barDeck: Int get() = prefs().getInt("barDeck", 0).coerceIn(0, DECKS - 1); set(v) { prefs().edit().putInt("barDeck", v).apply() }
    private fun playerBar(land: Boolean): View {
        val h = if (land) 96 else 84
        val pick = { pickFor = barDeck; runCatching { pickFile.launch(arrayOf("audio/*", "video/*")) }; Unit }
        val title = TextView(this).apply { setTextColor(Color.WHITE); textSize = 12f; maxLines = 1; ellipsize = android.text.TextUtils.TruncateAt.END; typeface = Typeface.DEFAULT_BOLD }
        val time = TextView(this).apply { setTextColor(cyan); textSize = 9f; typeface = Typeface.MONOSPACE; maxLines = 1; ellipsize = android.text.TextUtils.TruncateAt.END }
        val seek = android.widget.ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal).apply { max = 1000; layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 6) }
        val play = PadButton(this, "▶", ConsoleUi.GREEN, 16f).apply { contentDescription = "barPlay"; layoutParams = LinearLayout.LayoutParams(h, h).apply { setMargins(0, 0, 10, 0) }
            setOnClickListener { val k = decks.getOrNull(barDeck) ?: return@setOnClickListener
                if (!k.loaded) { pick(); return@setOnClickListener }
                if (k.playing) k.pause() else { if (loop == null) startAudio(); k.play() } } }
        val load = PadButton(this, getString(R.string.lm_deck_load), cyan, 11f).apply { contentDescription = "barLoad"; layoutParams = LinearLayout.LayoutParams(if (land) 150 else 118, h).apply { setMargins(8, 0, 8, 0) }; setOnClickListener { pick() } }
        bar = BarViews(title, time, seek, play)
        return LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL; tag = "playerBar"
            layoutParams = LinearLayout.LayoutParams(0, h, if (land) 2f else 1f)
            addView(play)
            addView(LinearLayout(this@LocalMixerActivity).apply { orientation = LinearLayout.VERTICAL; gravity = Gravity.CENTER_VERTICAL; contentDescription = "barDeckName"; isClickable = true
                layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1f)
                setOnClickListener { barDeck = (barDeck + 1) % DECKS; showDecks() }
                addView(time); addView(title); addView(seek) })
            addView(load) }
    }
    /** the PLAYER BAR above the faders shows its deck: the name, the song (or what to do), play / pause */
    private fun showBar() { val v = bar ?: return; val d = barDeck; val k = decks.getOrNull(d)
        v.title.text = when { k == null -> getString(R.string.lm_no_engine); k.error.isNotEmpty() -> getString(R.string.lm_deck_error, k.error); k.loaded -> k.title; else -> getString(R.string.lm_player_pick) }
        v.play.text = if (k?.playing == true) "❚❚" else "▶"; v.play.on = k?.playing == true
        if (k == null || !k.loaded) { v.time.text = getString(R.string.lm_player) + " " + deckName(d) + "  ▾"; v.seek.progress = 0 } }
    private class DeckViews(val title: TextView, val time: TextView, val seek: SeekBar, val play: PadButton, val loop: PadButton, val video: PadButton)
    // THE PICTURE of a video on a deck: one pane above the desk, for the deck whose VIDEO button is on (-1: hidden)
    private var videoDeck = -1; private var videoPane: android.widget.FrameLayout? = null; private var deckVideo: DeckVideo? = null
    private fun showVideo(d: Int) {
        val pane = videoPane ?: return; val k = decks.getOrNull(d); val u = k?.source
        if (d < 0 || k == null || u == null || !k.hasVideo) { videoDeck = -1; deckVideo?.close(); pane.visibility = View.GONE; showDecks(); return }
        videoDeck = d; pane.visibility = View.VISIBLE
        val w = resources.displayMetrics.widthPixels - 64; pane.layoutParams = pane.layoutParams.apply { height = minOf(DeckVideo.heightFor(w, 0, 0), resources.displayMetrics.heightPixels / 3) }
        deckVideo?.apply { onSize = { vw, vh -> pane.layoutParams = pane.layoutParams.apply { height = minOf(DeckVideo.heightFor(w, vw, vh), resources.displayMetrics.heightPixels / 3) }; pane.requestLayout() }; show(u) }
        showDecks()
    }
    // MASTER RECORDER: the stereo master to a file (FLAC 24-bit, the recorder's folder)
    // MULTITRACK: with it on, REC also writes every channel to its own file (inputs mono, decks stereo), beside the master
    @Volatile private var multiWriters: List<Pair<IntArray, HiRes.Writer>> = emptyList(); private var multiThread: Thread? = null
        @Volatile private var recWriter: HiRes.Writer? = null; private var recThread: Thread? = null; private var recFile: java.io.File? = null; private lateinit var recBtn: PadButton
    private val ui = Handler(Looper.getMainLooper())
    private val accent by lazy { getColor(R.color.accent) }; private val cyan by lazy { getColor(R.color.cyan) }; private val dim by lazy { getColor(R.color.dim) }
    private lateinit var body: LinearLayout; private lateinit var status: TextView; private lateinit var startBtn: PadButton
    private val meters = HashMap<String, ProgressBar>(); private val fxBtns = HashMap<Int, PadButton>()
    private class IoViews(val lamp: View, val name: TextView, val state: TextView, val meter: ProgressBar)
    private val io = HashMap<Boolean, IoViews>()   // false = INPUT, true = OUTPUT
    private fun prefs() = Prefs.local(this)
    // STRIP ZOOM: the − / + keys beside the sections show more, narrower channels or fewer, wider ones (3 to 8 across)
    // COMPACT (the AmF X1 app, not the AmF X1 Mixer app): five channels across upright, eight on its side, 3 to 10 with the zoom keys,
    // and the strip keys 40 dp tall with text that shrinks to fit
    private val compact by lazy { !Nav.standalone(this) }
    private fun baseAcross(land: Boolean) = if (compact) RemoteActivity.compactAcrossFor(land) else RemoteActivity.acrossFor(land)
    private fun maxAcross() = if (compact) 10 else 8
    /** 1.27.2: a phone upright shows TWO channels per view (wide strips, tall faders; swipe a page for the next two); a tablet and a phone on its side show more */
    private fun portraitBase() = MixerFit.portraitAcross(resources.displayMetrics.widthPixels, resources.displayMetrics.density, baseAcross(false))
    /** AmF X1 MIXER app: TWO faders on screen (swipe for the next two), so the video player has the rest of the screen */
    private fun across(land: Boolean) = if (Nav.standalone(this)) 2 else (if (land) MixerFit.across(resources.displayMetrics.widthPixels, resources.displayMetrics.density, land, baseAcross(land)) + prefs().getInt("stripZoom", 0)
        else portraitBase() + prefs().getInt("stripZoom", 0)).coerceIn(MixerFit.MIN_ACROSS, if (land) 12 else maxAcross())
    /** the video's share of the screen in the AmF X1 MIXER app: half the width on its side, up to 42 % of the height upright */
    private fun videoW() = (resources.displayMetrics.widthPixels * 0.5).toInt()
    private fun stripZoom(d: Int) { val l = resources.configuration.orientation == android.content.res.Configuration.ORIENTATION_LANDSCAPE
        val now = across(l); val next = (now + d).coerceIn(MixerFit.MIN_ACROSS, maxAcross()); if (next == now) return
        prefs().edit().putInt("stripZoom", next - (if (l) MixerFit.across(resources.displayMetrics.widthPixels, resources.displayMetrics.density, true, baseAcross(true)) else portraitBase())).apply(); render() }
    /** the master's width: as before on a big screen, never more than about a fifth of a small one */
    // PAGES (embedded): the page of channels on screen, and the keys that turn it
    private var pager: MixerFit.PagedScroll? = null
    private var pageKey: PadButton? = null
    private fun pageCount(): Int { val p = pager ?: return 1; val w = p.pageW(); val row = p.getChildAt(0)?.width ?: 0; return if (w <= 0 || row <= p.width) 1 else 1 + (row - p.width + w - 1) / w }
    private fun pageNow(): Int { val p = pager ?: return 0; val w = p.pageW(); return if (w <= 0) 0 else ((p.scrollX + w - 1) / w).coerceIn(0, pageCount() - 1) }
    private fun showPage() { pageKey?.text = "${pageNow() + 1}/${pageCount()} ›" }
    private fun turnPage(d: Int) { val p = pager ?: return; val w = p.pageW(); if (w <= 0) return
        val max = maxOf(0, (p.getChildAt(0)?.width ?: 0) - p.width); p.smoothScrollTo(((pageNow() + d).coerceIn(0, pageCount() - 1) * w).coerceIn(0, max), 0) }
    /** EMBEDDED: the AmF X1 Mixer app fills the whole screen (no status bar, no system keys; a swipe from the edge shows them for a moment) */
    private fun fullScreen() { if (!Nav.standalone(this)) return
        if (android.os.Build.VERSION.SDK_INT >= 30) window.insetsController?.let { it.hide(android.view.WindowInsets.Type.systemBars()); it.systemBarsBehavior = android.view.WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE }
        else @Suppress("DEPRECATION") { window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or View.SYSTEM_UI_FLAG_FULLSCREEN or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or View.SYSTEM_UI_FLAG_LAYOUT_STABLE } }
    override fun onWindowFocusChanged(hasFocus: Boolean) { super.onWindowFocusChanged(hasFocus); if (hasFocus) fullScreen() }
    private fun masterW(land: Boolean) = minOf(if (land) 340 else 252, (resources.displayMetrics.widthPixels * 0.22).toInt())
    private fun stripWidth(screenPx: Int, n: Int) = if (compact) RemoteActivity.compactStripWidthFor(screenPx, n, resources.displayMetrics.density)
        else maxOf((60 * resources.displayMetrics.density).toInt(), (screenPx - 40 - (masterW(land) + 8)) / maxOf(1, n) - 8)   // every channel finger-wide, as many as asked across
    /** a strip key's height and look: compact in the AmF X1 app, as before in the AmF X1 Mixer app */
    private fun keyH(h: Int = 84) = if (compact) ConsoleUi.dp(this, ConsoleUi.KEY_DP) else h
    private fun <T : android.widget.TextView> key(v: T): T = if (compact) ConsoleUi.compact(v, ConsoleUi.KEY_DP, 11).apply { setPadding(4, 0, 4, 0) } else v
    // LANDSCAPE: the screen is short, so everything above a fader is made small: no sub-title, no pan knob, FX and MUTE side by side
    private var land = false
    private fun pairKeys(col: LinearLayout) { if (!land || col.childCount < 2) return
        // the keys at the bottom of the strip (FX, EQ, MUTE: up to three) side by side in one row
        val ks = ArrayList<View>(); while (ks.size < 4 && col.childCount > 0 && col.getChildAt(col.childCount - 1) is PadButton) { ks.add(0, col.getChildAt(col.childCount - 1)); col.removeViewAt(col.childCount - 1) }
        if (ks.isEmpty()) return
        col.addView(LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL
            for (k in ks) { if (ks.size > 2 && k is android.widget.TextView) { k.setPadding(2, 0, 2, 0); if (ks.size > 3) k.textSize = 10f }; addView(k, LinearLayout.LayoutParams(0, keyH(76), 1f).apply { setMargins(2, 4, 2, 4) }) } }) }
    private fun inChannels() = prefs().getInt("inChannels", 1).takeIf { it in INPUT_MODES } ?: 1

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        runCatching { getSystemService(android.media.AudioManager::class.java)?.registerAudioDeviceCallback(outWatch, android.os.Handler(mainLooper)) }   // OUTPUT AUTO-DETECT
        if (savedInstanceState == null) AppUpdater.checkOnStart(this)   // AUTO UPDATES (at most once per 12 h)
        migrate(prefs())   // old saves (2 inputs, the decks on strips 2-9) before anything reads them
        runCatching { Engine.setDirs(filesDir.absolutePath, cacheDir.absolutePath, cacheDir.absolutePath) }
        body = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(20, 20, 20, 16); setBackgroundColor(Color.TRANSPARENT) }
        setContentView(Nav.wrap(this, body, Nav.Tab.MIXER)); applyLook()   // the MIXER tab, THIS PHONE mode
        render(); QuickMaster.listener = quickHook
        ui.post(object : Runnable { override fun run() { showMeters(); loudTick(0.05); ui.postDelayed(this, 50) } })
    }

    /** builds the whole screen from the saved choices (again after a change of input channels or devices): a header with the INPUT and
     *  OUTPUT keys, then the desk: one strip per channel and the MASTER strip on the right, like the console's own mixer */
    fun render() {
        miniWeb?.let { (it.parent as? android.view.ViewGroup)?.removeView(it) }; miniPane = null   // the player keeps playing through a re-layout (a turn of the phone)
        body.removeAllViews(); meters.clear(); fxBtns.clear(); faders.clear(); infoViews.clear()
        val modeBar = Nav.modeBar(this, true)   // DUAL MODE: THIS PHONE | CONSOLE (upright: on top; on its side: in SETUP, so the faders get the height)
        val head = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        head.addView(TextView(this).apply { text = if (Nav.standalone(this@LocalMixerActivity)) "AmF X1 MIXER" else getString(R.string.home_phone); setTextColor(accent); textSize = 14f; setTypeface(null, Typeface.BOLD); layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f) })
        startBtn = PadButton(this, getString(if (loop == null) R.string.start else R.string.stop), ConsoleUi.GREEN, 14f).apply { on = loop != null; layoutParams = LinearLayout.LayoutParams(300, 96); setOnClickListener { if (loop == null) startAudio() else stopAudio() } }
        recBtn = PadButton(this, getString(if (recWriter != null) R.string.lm_rec_stop else R.string.lm_rec), ConsoleUi.RED, 14f).apply { on = recWriter != null; layoutParams = LinearLayout.LayoutParams(220, 96).apply { setMargins(0, 0, 12, 0) }; setOnClickListener { toggleRec() } }
        // THREE SECTIONS, one at a time, so the faders get the whole screen: FADERS (the desk), MEDIA (the decks and the picture of a video)
        // and SETUP (input, output, channels, quick chains). In landscape the section keys share the top row with REC and START.
        land = resources.configuration.orientation == android.content.res.Configuration.ORIENTATION_LANDSCAPE
        val secKeys = LinkedHashMap<String, PadButton>()
        val secBar = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; tag = "sectionBar" }
        val moreRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; tag = "sectionMore"; visibility = View.GONE; setPadding(0, 0, 0, 10) }
        val embedded = Nav.standalone(this); pageKey = null; pager = null
        val appRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; tag = "appMore"; visibility = View.GONE; setPadding(0, 0, 0, 10) }
        for ((id, label) in listOf("faders" to R.string.lm_sec_faders, "studio" to R.string.lm_sec_studio, "media" to R.string.lm_sec_media, "tools" to R.string.lm_sec_tools, "setup" to R.string.lm_sec_setup))
            secKeys[id] = PadButton(this, getString(label), cyan, 12f).apply { contentDescription = "sec_$id"; layoutParams = LinearLayout.LayoutParams(0, if (land) 96 else 84, 1f).apply { setMargins(0, 0, 8, 0) } }.also { if (id == "faders" && land) secBar.addView(it) else moreRow.addView(it) }
        // SIMPLE: the bar shows FADERS and MORE. MORE opens the row with the other sections (STUDIO, MEDIA, TOOLS, SETUP); it stays open while one of them is shown.
        val moreKey = PadButton(this, getString(R.string.lm_sec_more) + "  ▾", cyan, 12f).apply { contentDescription = "sec_more"; layoutParams = LinearLayout.LayoutParams(if (land) 220 else 170, if (land) 96 else 84).apply { setMargins(0, 0, 8, 0) } }.also { secBar.addView(it) }
        for ((tag, glyph, d) in listOf(Triple("zoomOut", "−", 1), Triple("zoomIn", "+", -1)))   // − : more channels (smaller), + : fewer (bigger)
            (if (embedded) appRow else secBar).addView(PadButton(this, glyph, cyan, 16f).apply { contentDescription = tag; layoutParams = LinearLayout.LayoutParams(if (land) 96 else 84, if (land) 96 else 84).apply { setMargins(0, 0, 8, 0) }; setOnClickListener { stripZoom(d) } })
        // EMBEDDED (the AmF X1 Mixer app): one fixed screen like the display of a hardware mixer. The channels stand in PAGES that fill the
        // width exactly (the ‹ and › keys or a swipe turn the page; the master stays), there is no menu bar under the faders and the
        // system bars are hidden: the other screens of the app (PLAY, TOOLS, DEVICES, SETTINGS) are keys in the MORE rows.
        if (embedded) {
            for (t in Nav.tabs(true).filter { it != Nav.Tab.MIXER && Features.tabOn(Prefs.remote(this), it) })
                appRow.addView(PadButton(this, t.glyph + " " + getString(t.label), cyan, 11f).apply { contentDescription = "app_" + t.name.lowercase(); layoutParams = LinearLayout.LayoutParams(0, if (land) 96 else 84, 1f).apply { setMargins(0, 0, 8, 0) }; setOnClickListener { Nav.go(this@LocalMixerActivity, t.target) } })
            // APPS AUDIO on the MIX page (as PLAY has it): other apps' sound on a player strip, through Android's own consent prompt every
            // session, the capture notification while it runs, never recorded or saved, and stopped when the mixer is closed
            appRow.addView(PadButton(this, if (AppCapture.running) "■ " + getString(R.string.lm_apps_stop) else "🔒 " + getString(R.string.lm_apps_key), if (AppCapture.running) ConsoleUi.RED else cyan, 11f).apply { contentDescription = "appsAudio"; on = AppCapture.running
                layoutParams = LinearLayout.LayoutParams(0, if (land) 96 else 84, 1f).apply { setMargins(0, 0, 8, 0) }; setOnClickListener { appsAudio() } })
            // UPDATES: checks the .dev update address now (GitHub when it does not answer)
            appRow.addView(PadButton(this, "⟳ " + getString(R.string.lm_update_key), cyan, 11f).apply { contentDescription = "updateNow"
                layoutParams = LinearLayout.LayoutParams(0, if (land) 96 else 84, 1f).apply { setMargins(0, 0, 8, 0) }; setOnClickListener { AppUpdater.check(this@LocalMixerActivity, manual = true) } })
            secBar.addView(PadButton(this, "‹", cyan, 18f).apply { contentDescription = "pagePrev"; layoutParams = LinearLayout.LayoutParams(if (land) 96 else 72, if (land) 96 else 84).apply { setMargins(0, 0, 8, 0) }; setOnClickListener { turnPage(-1) } })
            pageKey = PadButton(this, "1/1 ›", cyan, 12f).apply { contentDescription = "pageNext"; layoutParams = LinearLayout.LayoutParams(if (land) 150 else 120, if (land) 96 else 84); setOnClickListener { turnPage(1) } }.also { secBar.addView(it) }
        }
        // AmF X1.apk follows the plan: the MUSIC ▾ selection is on the MIX page from CHANNEL PRO up (PRO, STUDIO, MASTER, ULTIMATE); the Mixer app always has it
        val musicOn = embedded || MusicPlan.allowed(runCatching { org.json.JSONObject(Engine.licenseJson() ?: "").optString("plan") }.getOrNull())
        appRow.addView(PadButton(this, "⚙ " + getString(R.string.lm_settings), android.graphics.Color.parseColor("#C2C7CF"), 11f).apply { contentDescription = "mixerSettingsKey"
            layoutParams = LinearLayout.LayoutParams(0, if (land) 96 else 84, 1f).apply { setMargins(0, 0, 8, 0) }; setOnClickListener { openSettings() } })
        if (musicOn) {
                // MUSIC ▾ (1.27.3.18): FIND MUSIC and SPOTIFY as a selection on this page (service chooser + search + results), not new screens
                appRow.addView(PadButton(this, "🔍 " + getString(R.string.mf_key) + " ▾", android.graphics.Color.parseColor("#E8B84A"), 11f).apply { contentDescription = "findMusicKey"
                    layoutParams = LinearLayout.LayoutParams(0, if (land) 96 else 84, 1f).apply { setMargins(0, 0, 8, 0) }; setOnClickListener { on = musicPanel?.toggle() == true } })
        }
        val setupBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }; val mediaBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        status = TextView(this).apply { setTextColor(dim); textSize = 11f; typeface = Typeface.MONOSPACE; setPadding(0, 2, 0, 10) }
        if (land) { setupBox.addView(modeBar); body.setPadding(16, 8, 16, 6); head.removeViewAt(0); head.addView(secBar.apply { layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f) }, 0); head.addView(recBtn); head.addView(startBtn); head.setPadding(0, 0, 0, 8); body.addView(head); setupBox.addView(status) }
        else { body.addView(modeBar); body.setPadding(20, 20, 20, 16); head.addView(recBtn); head.addView(startBtn); body.addView(head); body.addView(status); body.addView(secBar.apply { setPadding(0, 0, 0, 10) }) }
        // the MORE app keys were squeezed to a share of the width each (labels cut: "PLAY" → "PLAY", "DEVI…"): now each key is wide enough
        // for its label and the row scrolls sideways (b21)
        for (i in 0 until appRow.childCount) (appRow.getChildAt(i).layoutParams as? LinearLayout.LayoutParams)?.let { lp -> if (lp.weight > 0f) { lp.weight = 0f; lp.width = if (land) 230 else 210 } }
        // the row's height is set here (b22): inside the scroller the keys were cut off at the bottom
        val appScroll = android.widget.HorizontalScrollView(this).apply { isHorizontalScrollBarEnabled = false; tag = "appScroll"; isFillViewport = false
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT) }
        appRow.minimumHeight = (if (land) 96 else 84) + 10
        body.addView(moreRow); appScroll.addView(appRow, android.widget.FrameLayout.LayoutParams(android.widget.FrameLayout.LayoutParams.WRAP_CONTENT, (if (land) 96 else 84) + 10)); body.addView(appScroll)
        if (musicOn) musicPanel = MusicPanel(this) { refreshMini() }.also { body.addView(it.view, LinearLayout.LayoutParams(-1, -2).apply { setMargins(0, 0, 0, 10) }) }
        showStatus()
        // ---- INPUT / OUTPUT: two keys that open the device lists, and MONO / STEREO
        // each row: a LAMP (stopped / not open / no signal / live / clipping), the device, what it is doing and a level bar under it
        fun ioRow(tag: String, name: String, color: Int, out: Boolean, click: () -> Unit): LinearLayout {
            val lamp = View(this).apply { background = android.graphics.drawable.GradientDrawable().apply { shape = android.graphics.drawable.GradientDrawable.OVAL; setColor(IoLamp.color(IoLamp.State.STOPPED)) }
                layoutParams = LinearLayout.LayoutParams(22, 22).apply { setMargins(0, 0, 16, 0) } }
            val nameV = TextView(this).apply { text = name; setTextColor(Color.WHITE); textSize = 13f; maxLines = 1; ellipsize = android.text.TextUtils.TruncateAt.END }
            val stateV = TextView(this).apply { setTextColor(dim); textSize = 10f; typeface = Typeface.MONOSPACE; maxLines = 1; ellipsize = android.text.TextUtils.TruncateAt.END }
            val meter = ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal).apply { max = 1000; progress = 0; progressTintList = android.content.res.ColorStateList.valueOf(color)
                progressBackgroundTintList = android.content.res.ColorStateList.valueOf(0xFF0B0F15.toInt()); layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 10).apply { setMargins(0, 10, 0, 0) } }
            val row = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL
                addView(lamp)
                addView(TextView(this@LocalMixerActivity).apply { text = tag; setTextColor(color); textSize = 10f; letterSpacing = 0.15f; typeface = Typeface.DEFAULT_BOLD; layoutParams = LinearLayout.LayoutParams(170, LinearLayout.LayoutParams.WRAP_CONTENT) })
                addView(LinearLayout(this@LocalMixerActivity).apply { orientation = LinearLayout.VERTICAL; layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f); addView(nameV); addView(stateV) })
                addView(TextView(this@LocalMixerActivity).apply { text = "▾"; setTextColor(dim); textSize = 14f }) }
            io[out] = IoViews(lamp, nameV, stateV, meter)
            return LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; isClickable = true; setOnClickListener { click() }
                background = android.graphics.drawable.GradientDrawable().apply { setColor(0xFF1D2024.toInt()); cornerRadius = 16f; setStroke(2, 0xFF42474E.toInt()) }; setPadding(22, 14, 22, 14)
                layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT).apply { setMargins(0, 0, 0, 8) }
                addView(row); addView(meter); contentDescription = tag }
        }
        setupBox.addView(ioRow(getString(R.string.lm_input), deviceName(Prefs.localInDevice(this), false), cyan, false) { pickDevice(false) })
        setupBox.addView(ioRow(getString(R.string.lm_output), deviceName(Prefs.localOutDevice(this), true), accent, true) { pickDevice(true) })
        showIo()
        val chRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; setPadding(0, 0, 0, 10) }
        listOf(1 to getString(R.string.lm_mono), 2 to getString(R.string.lm_stereo), INPUTS to getString(R.string.lm_multi_in)).forEach { (n, t) ->
            chRow.addView(key(PadButton(this, t, cyan, 11f)).apply { on = inChannels() == n; contentDescription = "inMode_$n"; layoutParams = LinearLayout.LayoutParams(0, keyH(80), 1f).apply { setMargins(0, 0, if (n != INPUTS) 8 else 0, 0) }; setOnClickListener { setInChannels(n) } }) }
        // INPUT ON / OFF: OFF opens no microphone at all (the phone records nothing); the lamp then says OFF, not "open"
        val inRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; setPadding(0, 0, 0, 10) }
        listOf(true to getString(R.string.lm_input_on), false to getString(R.string.lm_input_off)).forEach { (v, t) ->
            inRow.addView(PadButton(this, t, if (v) cyan else ConsoleUi.RED, 11f).apply { on = Prefs.localInputOn(this@LocalMixerActivity) == v; layoutParams = LinearLayout.LayoutParams(0, 80, 1f).apply { setMargins(0, 0, if (v) 8 else 0, 0) }
                setOnClickListener { if (Prefs.localInputOn(this@LocalMixerActivity) != v) { Prefs.setLocalInputOn(this@LocalMixerActivity, v); restartIfRunning(); render() } } }) }
        setupBox.addView(chRow); setupBox.addView(inRow)
        val mt = PadButton(this, "", ConsoleUi.RED, 12f).apply { contentDescription = "multitrack"; layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 80).apply { setMargins(0, 0, 0, 10) } }
        fun mtLabel() { val on = prefs().getBoolean("multitrack", false); mt.on = on; mt.text = getString(if (on) R.string.lm_multi_on else R.string.lm_multi_off) }
        mt.setOnClickListener { if (recWriter != null) return@setOnClickListener; prefs().edit().putBoolean("multitrack", !prefs().getBoolean("multitrack", false)).apply(); mtLabel() }   // not while recording
        mtLabel(); setupBox.addView(mt)
        // ---- QUICK CHAINS: one tap fills the channel's rack (both channels in STEREO) with a ready chain
        setupBox.addView(TextView(this).apply { text = getString(R.string.lm_chains); setTextColor(dim); textSize = 10f; letterSpacing = 0.15f; setPadding(0, 0, 0, 6) })
        val chainRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; tag = "chainRow" }; val nowChain = LocalChains.current(prefs(), 0)
        for (c in LocalChains.chains) chainRow.addView(PadButton(this, c.glyph + " " + c.title, cyan, 11f).apply { on = nowChain == c.id; contentDescription = c.sub; setPadding(22, 0, 22, 0)
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, 80).apply { setMargins(0, 0, 8, 0) }; setOnClickListener { applyChain(c) } })
        setupBox.addView(android.widget.HorizontalScrollView(this).apply { isHorizontalScrollBarEnabled = false; setPadding(0, 0, 0, 10); addView(chainRow) })
        dcaSetup(setupBox); chromeSetup(setupBox)
        // ---- THE PICTURE of a video deck (hidden until a deck's VIDEO button is on); its sound is the deck's channel on the desk
        val tv = android.view.TextureView(this); deckVideo = DeckVideo(this, tv)
        videoPane = android.widget.FrameLayout(this).apply { tag = "localVideo"; setBackgroundColor(Color.BLACK); visibility = View.GONE; addView(tv, android.widget.FrameLayout.LayoutParams(android.widget.FrameLayout.LayoutParams.MATCH_PARENT, android.widget.FrameLayout.LayoutParams.MATCH_PARENT, android.view.Gravity.CENTER))
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0).apply { setMargins(0, 0, 0, 10) } }
        mediaBox.addView(videoPane)
        // ---- THE DESK
        val desk = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f) }
        // ---- DECKS: two song players (a card each: the file, time, seek, LOAD / PLAY / STOP / LOOP); their channels are on the desk
        val deckBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; tag = "deckBox" }; mediaBox.addView(deckBox)
        for (r in 0 until DECKS / 2) { val deckRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; setPadding(0, 0, 0, 8) }
            for (d in 2 * r..2 * r + 1) deckRow.addView(deckCard(d).apply { layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply { setMargins(if (d % 2 == 0) 0 else 6, 0, if (d % 2 == 0) 6 else 0, 0) } })
            deckBox.addView(deckRow) }
        // the channels side by side, four across in portrait, six in landscape (swipe for the rest), the master fixed on the right: every fader stays finger-wide
        val chans = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; tag = "localChannels" }; val w = stripWidth(resources.displayMetrics.widthPixels - (if (compact && land) 88 else 0) - (if (Nav.standalone(this) && land && miniOn()) videoW() + 8 else 0), across(land))   // on its side the master is 88 px wider (its two keys stand side by side)
        fun fixed(v: View) = v.apply { layoutParams = LinearLayout.LayoutParams(w, LinearLayout.LayoutParams.MATCH_PARENT).apply { setMargins(4, 0, 4, 0) } }
        for (s in 0 until INPUTS) chans.addView(fixed(stripView(s)))   // CH 1 .. CH 6, then the decks: ten channels
        if (Nav.standalone(this) && Nav.Tab.PLAY in Nav.tabs(true)) chans.addView(fixed(playersStripView()))   // beside the inputs: on screen without a swipe
        for (d in 0 until DECKS) chans.addView(fixed(deckStripView(d)))
        for (g in 0 until Dca.COUNT) { val n = Dca.members(prefs(), g, dcaChannels()).size; if (n > 0) chans.addView(fixed(dcaStripView(g, n))) }   // GROUP FADERS: one per group in use
        desk.addView(MixerFit.PagedScroll(this, if (land && !embedded) 1 else across(land)).apply { isFillViewport = true; tag = "pagedScroll"; pager = this
            setOnScrollChangeListener { _, _, _, _, _ -> showPage() }; addOnLayoutChangeListener { _, _, _, _, _, _, _, _, _ -> showPage() }; addView(chans, android.view.ViewGroup.LayoutParams(android.view.ViewGroup.LayoutParams.WRAP_CONTENT, android.view.ViewGroup.LayoutParams.MATCH_PARENT)); layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1f) })
        desk.addView(stripView(-1).apply { layoutParams = LinearLayout.LayoutParams(masterW(land), LinearLayout.LayoutParams.MATCH_PARENT).apply { setMargins(4, 0, 4, 0) } }); body.addView(desk); showDecks()
        desk.tag = "secFaders"
        // FADERS FIT THE SCREEN: once the desk has its real height the strip keys are sized for it (MixerFit), on any phone and either way up
        desk.addOnLayoutChangeListener { v, _, t, _, b, _, ot, _, ob -> if (b - t != ob - ot && b > t) v.post { MixerFit.fit(v, resources.displayMetrics.density, land) } }
        // THE MINI PLAYER: the PLAYERS link plays in a small video pane right above the faders (beside them when the phone lies on its
        // side), so the video and the faders are on one screen. It shows only in FADERS, and only when it is switched on and a link exists.
        if (Nav.standalone(this) && Nav.Tab.PLAY in Nav.tabs(true)) {
            val idx = body.indexOfChild(desk); body.removeView(desk)
            val fadersView = LinearLayout(this).apply { orientation = if (land) LinearLayout.HORIZONTAL else LinearLayout.VERTICAL; tag = "secFaders"; layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f) }
            desk.tag = "desk"; miniPane = android.widget.FrameLayout(this).apply { tag = "miniPlayer"; setBackgroundColor(Color.BLACK); visibility = View.GONE
                layoutParams = if (land) LinearLayout.LayoutParams(videoW(), LinearLayout.LayoutParams.MATCH_PARENT).apply { setMargins(0, 0, 8, 0) }
                    else LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, miniHeight()).apply { setMargins(0, 0, 0, 8) } }
            fadersView.addView(miniPane); desk.layoutParams = if (land) LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1f) else LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f)
            fadersView.addView(desk); body.addView(fadersView, idx)
            // PLAY ON THE MIX PAGE: the phone's now-playing card above the video and faders (see MixMedia)
            val mediaCard = MixMedia.card(this, { appsAudio() }, { AppCapture.running }).apply { layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT).apply { setMargins(0, 0, 0, 8) } }
            val faderAll = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; tag = "secFadersAll"; layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f) }
            body.removeView(fadersView); faderAll.addView(mediaCard); faderAll.addView(fadersView); body.addView(faderAll, idx); faderSection = faderAll
            showMini()
        } else faderSection = desk
        // THE PLAYER BAR: the song player in the row right above the faders (play / pause, the title, where it is in the song, LOAD), so a song is
        // started and mixed on one screen and the faders keep their height. It drives one of the decks (A at first; tap the title for B, C, D);
        // the deck cards with seek, STOP, LOOP and VIDEO stay in MEDIA. Upright, FADERS is the first key of the MORE row.
        secBar.addView(playerBar(land), if (land) 1 else 0)
        showBar(); showDeckTimes()
        fun scroller(t: String, v: View) = android.widget.ScrollView(this).apply { tag = t; isFillViewport = true; addView(v); layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f) }
        val toolsBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }; toolsSection(toolsBox)
        val studioView = StudioView(this, studioHost).also { studio = it }.build(land).apply { layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f) }; body.addView(studioView)
        val mediaView = scroller("secMedia", mediaBox); val setupView = scroller("secSetup", setupBox); val toolsView = scroller("secTools", toolsBox); body.addView(mediaView); body.addView(toolsView); body.addView(setupView)
        var moreOpen = prefs().getBoolean("secMore", false)
        fun showMore(sec: String) { val open = moreOpen || sec != "faders"; moreRow.visibility = if (open) View.VISIBLE else View.GONE; appRow.visibility = if (open && moreOpen && appRow.childCount > 0) View.VISIBLE else View.GONE; moreKey.on = open; moreKey.text = getString(R.string.lm_sec_more) + (if (open) "  ▴" else "  ▾") }
        // STUDIO (b23): the player bar (LOAD, MORE, the page keys) leaves the screen so the video gets the room; MORE ▾ and 💧 LIQUID stand beside SETUP
        val more2 = PadButton(this, getString(R.string.lm_sec_more) + " ▾", cyan, 12f).apply { contentDescription = "sec_more2"; layoutParams = LinearLayout.LayoutParams(0, if (land) 96 else 84, 1f).apply { setMargins(0, 0, 8, 0) } }
        moreRow.addView(more2)   // b24: MORE ▾ lives in the key row beside SETUP on every page; LIQUID is a THEME in ⚙ SETTINGS
        fun show(sec: String) { showMore(sec); secBar.visibility = if (sec == "studio") View.GONE else View.VISIBLE; moreKey.visibility = View.GONE; moreRow.visibility = View.VISIBLE; more2.on = moreOpen; more2.text = getString(R.string.lm_sec_more) + if (moreOpen) " ▴" else " ▾"; faderSection?.visibility = if (sec == "faders") View.VISIBLE else View.GONE; studioView.visibility = if (sec == "studio") View.VISIBLE else View.GONE; mediaView.visibility = if (sec == "media") View.VISIBLE else View.GONE; toolsView.visibility = if (sec == "tools") View.VISIBLE else View.GONE
            setupView.visibility = if (sec == "setup") View.VISIBLE else View.GONE; for ((id, k) in secKeys) k.on = id == sec; prefs().edit().putString("section", sec).apply() }
        for ((id, k) in secKeys) k.setOnClickListener { show(id) }
        more2.setOnClickListener { moreKey.performClick(); show(prefs().getString("section", "faders") ?: "faders") }
        moreKey.setOnClickListener { moreOpen = !moreOpen; prefs().edit().putBoolean("secMore", moreOpen).apply(); showMore(prefs().getString("section", "faders") ?: "faders") }
        show(prefs().getString("section", "faders").takeIf { it in secKeys } ?: "faders")
        if (MixerLook.liquid(this)) body.post { MixerLook.glass(body) }
        if (videoDeck >= 0) showVideo(videoDeck)
    }
    /** the phone was turned: the screen is laid out again for the new shape (the sound keeps running, nothing is restarted) */
    override fun onConfigurationChanged(newConfig: android.content.res.Configuration) { super.onConfigurationChanged(newConfig); Nav.fit(this); render() }
    private val faders = HashMap<Int, FaderView>()
    // 1.27 FADER SOURCES: the INFO header over each fader and the source picked for OTHER APPS' AUDIO while Android asks the user
    private val infoViews = HashMap<Int, TextView>()
    // 1.27 STUDIO section (StudioDeck.kt): web panel above, MIC 1 / MIC 2 / BROWSER / PLAYER / MASTER below, the status line
    private var studio: StudioView? = null
    private var cpuAt = 0L; private var wallAt = 0L; private var cpuPct = 0.0
    internal fun statusLine(): String {
        val st = if (loop?.path == "aaudio") runCatching { engine?.nativeState() }.getOrNull() else null
        val now = android.os.SystemClock.elapsedRealtime(); val cpu = android.os.Process.getElapsedCpuTime()
        if (wallAt > 0 && now - wallAt >= 500) { cpuPct = 100.0 * (cpu - cpuAt) / (now - wallAt) / Runtime.getRuntime().availableProcessors(); cpuAt = cpu; wallAt = now } else if (wallAt == 0L) { cpuAt = cpu; wallAt = now }
        val am = getSystemService(Context.AUDIO_SERVICE) as AudioManager
        val usb = am.getDevices(AudioManager.GET_DEVICES_OUTPUTS).any { it.id == (st?.getOrNull(6) ?: -1) && (it.type == AudioDeviceInfo.TYPE_USB_DEVICE || it.type == AudioDeviceInfo.TYPE_USB_HEADSET) }
        return if (loop == null) getString(R.string.st_stopped) else StudioMap.status(st?.getOrNull(8)?.takeIf { it > 0 } ?: rate, if (Prefs.localInputOn(this)) inChannels() else 0, usb, st?.getOrNull(3) ?: frames, st?.getOrNull(2) ?: 0, st?.getOrNull(4) ?: 0, cpuPct)
    }
    private val studioHost = object : StudioView.Host {
        override val engine: Engine? get() = this@LocalMixerActivity.engine
        override fun prefs() = this@LocalMixerActivity.prefs()
        override fun faderStart(ch: Int, a: FaderSources.Action) = this@LocalMixerActivity.faderStart(ch, a)
        override fun applyLevel(ch: Int) { if (ch == -1) engine?.setMaster(masterOut(prefs(), masterRider.gainDb)) else applyLevel(engine, ch) }
        override fun statusLine() = this@LocalMixerActivity.statusLine()
    }
    private var captureFor = -1
    private val captureConsent = registerForActivityResult(androidx.activity.result.contract.ActivityResultContracts.StartActivityForResult()) { r ->
        val ch = captureFor; captureFor = -1
        if (r.resultCode != RESULT_OK || r.data == null || ch < 0) { status.text = getString(R.string.lm_capture_denied); return@registerForActivityResult }
        FaderSources.bind(prefs(), ch, FaderSources.Source(FaderSources.Kind.APP, 0, getString(R.string.lm_src_apps), 48000, 2))
        AppCapture.engine = engine; AppCapture.deck = FaderSources.appDeck(ch); AppCapture.mixRate = ::mixRate
        AppCapture.paused = FaderSources.isOff(prefs().getFloat("deckDb${ch - 100}", 0f).toDouble())
        decks.getOrNull(ch - 100)?.pause(); engine?.deckRoute(ch - 100, deckStrip(ch - 100))
        startForegroundService(android.content.Intent(this, AppCaptureService::class.java).putExtra("code", r.resultCode).putExtra("data", r.data)); render() }
    /** FADER-START: the fader of [ch] left -inf (START) or reached it (STOP) */
    internal fun faderStart(ch: Int, a: FaderSources.Action) {
        if (a == FaderSources.Action.NONE) return
        val on = a == FaderSources.Action.START; val src = FaderSources.bound(prefs(), ch)
        when (src.kind) {
            FaderSources.Kind.DECK -> decks.getOrNull(ch - 100)?.let { if (on) it.play() else it.pause() }
            FaderSources.Kind.APP -> AppCapture.paused = !on
            FaderSources.Kind.NONE -> {}
            else -> { prefs().edit().putBoolean("mute$ch", !on).apply(); applyLevel(engine, ch) }
        }
    }
    private fun inputSources(): List<FaderSources.Source> {
        val am = getSystemService(Context.AUDIO_SERVICE) as AudioManager
        return am.getDevices(AudioManager.GET_DEVICES_INPUTS).filter { it.type != AudioDeviceInfo.TYPE_TELEPHONY }.map { d ->
            FaderSources.Source(FaderSources.kindOf(d.type), d.id, (d.productName?.toString()?.takeIf { it.isNotBlank() } ?: DevicesActivity.typeName(d.type)), d.sampleRates.maxOrNull() ?: 0, d.channelCounts.maxOrNull() ?: 0) }
    }
    /** SOURCE: what feeds the strip [ch]; permissions are asked for here, a refusal is said in plain words */
    /** CHANNEL PAGE (b25): a tap on a channel's name. IN / OUT (the source, the phone's input and output), CHANNEL (pan, EQ, FX, mute,
     *  solo) and PAGES (the other sections and the settings), with the channel's live level on top */
    private fun channelPage(ch: Int) {
        val d = resources.displayMetrics.density; fun px(v: Int) = (v * d).toInt()
        val color = ConsoleUi.palette[(ch + 1) % ConsoleUi.palette.size]
        val box = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(px(16), px(8), px(16), px(8)) }
        val lvl = TextView(this).apply { textSize = 13f; setTextColor(Color.parseColor("#C2C7CF")); typeface = Typeface.MONOSPACE; contentDescription = "chPageLevel" }
        box.addView(lvl)
        val bar = android.widget.ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal).apply { max = 1000; progressTintList = android.content.res.ColorStateList.valueOf(color) }
        box.addView(bar, LinearLayout.LayoutParams(-1, px(10)).apply { setMargins(0, px(4), 0, px(8)) })
        val tabs = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }; box.addView(tabs)
        val panes = listOf("io", "ch", "pg").associateWith { LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(0, px(8), 0, 0) } }
        panes.values.forEach { box.addView(it) }
        var dlg: AlertDialog? = null
        fun key(t: String, c: Int, go: () -> Unit) = PadButton(this, t, c, 13f).apply { layoutParams = LinearLayout.LayoutParams(-1, px(52)).apply { setMargins(0, px(3), 0, px(3)) }; setOnClickListener { go() } }
        fun head(t: String) = TextView(this).apply { text = t; textSize = 11f; setTextColor(Color.parseColor("#F6C453")); setPadding(0, px(10), 0, px(2)); letterSpacing = 0.08f }
        val io = panes.getValue("io")
        io.addView(head("INPUT")); io.addView(key("🎤 SOURCE · " + infoText(ch, -120.0).substringBefore(" · "), ConsoleUi.GREEN) { dlg?.dismiss(); pickSource(ch) })
        io.addView(key("🔌 PHONE INPUT · " + deviceName(Prefs.localInDevice(this), false), cyan) { dlg?.dismiss(); pickDevice(false) })
        io.addView(head("OUTPUT")); io.addView(key("🔊 PHONE OUTPUT · " + deviceName(Prefs.localOutDevice(this), true), cyan) { dlg?.dismiss(); pickDevice(true) })
        val c = panes.getValue("ch"); val p = prefs()
        c.addView(head("PAN")); c.addView(android.widget.SeekBar(this).apply { max = 200; progress = ((p.getFloat("pan$ch", 0f) + 1f) * 100).toInt(); contentDescription = "chPagePan"
            setOnSeekBarChangeListener(object : android.widget.SeekBar.OnSeekBarChangeListener { override fun onProgressChanged(sb: android.widget.SeekBar?, v: Int, u: Boolean) { if (!u) return; val f = v / 100f - 1f; p.edit().putFloat("pan$ch", f).apply(); engine?.setPan(ch, f.toDouble()) }
                override fun onStartTrackingTouch(sb: android.widget.SeekBar?) {}; override fun onStopTrackingTouch(sb: android.widget.SeekBar?) { render() } }) })
        c.addView(head("TONE & EFFECTS")); c.addView(key("EQ · " + eqLabel(ch), ConsoleUi.GREEN) { dlg?.dismiss(); showEq(ch) }); c.addView(key("FX RACK · " + fxLabel(ch), ConsoleUi.VIOLET) { dlg?.dismiss(); showRack(ch) })
        c.addView(head("CHANNEL")); c.addView(key(getString(R.string.lm_mute) + if (p.getBoolean("mute$ch", false)) " · ON" else "", ConsoleUi.RED) { val v = !p.getBoolean("mute$ch", false); p.edit().putBoolean("mute$ch", v).apply(); applyLevel(engine, ch); dlg?.dismiss(); render() })
        val pg = panes.getValue("pg")
        for ((id, label) in listOf("faders" to "🎚 FADERS", "studio" to "🎬 STUDIO", "media" to "🎵 MEDIA", "tools" to "🛠 TOOLS", "setup" to "⚙ SETUP"))
            pg.addView(key(label, cyan) { dlg?.dismiss(); findDesc(body, "sec_$id")?.performClick() })
        pg.addView(key("🎨 MIXER SETTINGS", Color.parseColor("#C2C7CF")) { dlg?.dismiss(); openSettings() })
        val tabKeys = mutableListOf<PadButton>()
        fun showPane(k: String) { panes.forEach { (id, v) -> v.visibility = if (id == k) View.VISIBLE else View.GONE }; tabKeys.forEachIndexed { i, t -> t.on = listOf("io", "ch", "pg")[i] == k } }
        for ((k, t) in listOf("io" to "IN / OUT", "ch" to "CHANNEL", "pg" to "PAGES")) tabs.addView(PadButton(this, t, cyan, 12f).apply { contentDescription = "chTab_$k"; layoutParams = LinearLayout.LayoutParams(0, px(46), 1f).apply { setMargins(px(2), 0, px(2), 0) }; setOnClickListener { showPane(k) } }.also { tabKeys.add(it) })
        showPane("io")
        val tick = object : Runnable { override fun run() { val pk = loop?.lastPeaks?.getOrElse(ch) { 0f } ?: 0f; val db = if (pk > 1e-6f) 20 * Math.log10(pk.toDouble()) else -120.0
            lvl.text = (if (loop == null) "ENGINE STOPPED · press START  ·  " else "") + (if (db <= -100) "-∞" else String.format(java.util.Locale.ROOT, "%.1f", db)) + " dBFS"
            bar.progress = (((db + 60) / 60) * 1000).toInt().coerceIn(0, 1000); ui.postDelayed(this, 80) } }
        dlg = AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert).setTitle(getString(R.string.lm_channel, ch + 1, "").trim())
            .setView(android.widget.ScrollView(this).apply { addView(box) }).setPositiveButton("DONE", null).setOnDismissListener { ui.removeCallbacks(tick) }.show()
        ui.post(tick)
    }
    private fun findDesc(v: View, d: String): View? { if (v.contentDescription == d) return v; if (v is android.view.ViewGroup) for (i in 0 until v.childCount) findDesc(v.getChildAt(i), d)?.let { return it }; return null }
    private fun pickSource(ch: Int) {
        val list = FaderSources.choices(ch, if (ch >= 100) emptyList() else inputSources())
        AlertDialog.Builder(this).setTitle(R.string.lm_source).setItems(list.map { FaderSources.icon(it.kind) + "  " + it.name }.toTypedArray()) { _, w ->
            val src = list[w]
            if (src.kind == FaderSources.Kind.NONE && src.id == FaderSources.YOUTUBE_WEB) {   // YOUTUBE (WEB PANEL): youtube.com in the STUDIO web panel
                if (ch >= 100 && FaderSources.bound(prefs(), ch).kind == FaderSources.Kind.APP) AppCapture.stop(this)
                FaderSources.bind(prefs(), ch, src); status.text = getString(R.string.lm_yt_web); openStudioYoutube(); return@setItems }
            if (src.kind == FaderSources.Kind.APP && src.id == FaderSources.YOUTUBE_APP) ytAskedAt = android.os.SystemClock.elapsedRealtime()
            val mic = checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED
            when (FaderSources.gate(src.kind, mic, false, android.os.Build.VERSION.SDK_INT, Features.isOn(this, if (src.kind == FaderSources.Kind.APP) "streaming" else "phone"))) {
                FaderSources.Gate.OFF -> status.text = getString(R.string.lm_src_off)
                FaderSources.Gate.UNSUPPORTED -> status.text = getString(R.string.lm_capture_old)
                FaderSources.Gate.NEED_MIC -> { status.text = getString(R.string.lm_src_need_mic); requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO), 1) }
                FaderSources.Gate.NEED_CAPTURE -> AlertDialog.Builder(this).setTitle(R.string.lm_src_apps).setMessage(R.string.lm_capture_notice_long)
                    .setPositiveButton(R.string.lm_capture_allow) { _, _ -> captureFor = ch; captureConsent.launch(AppCapture.consentIntent(this)) }.setNegativeButton(android.R.string.cancel, null).show()
                FaderSources.Gate.OK -> {
                    if (ch >= 100 && FaderSources.bound(prefs(), ch).kind == FaderSources.Kind.APP) AppCapture.stop(this)
                    FaderSources.bind(prefs(), ch, src)
                    if (ch < 100) { prefs().edit().putInt("inDevice", src.id).apply(); restartIfRunning() }
                    render() }
            } }.show()
    }
    private var ytAskedAt = 0L
    /** APPS AUDIO key: on = the consent prompt, then other apps' sound on the player strip the capture uses (the one already bound, else PLAYER C); off = stop at once */
    private fun appsAudio() {
        if (AppCapture.running) { AppCapture.stop(this); status.text = getString(R.string.lm_apps_stopped); render(); return }
        val ch = (100 until 100 + DECKS).firstOrNull { FaderSources.bound(prefs(), it).kind == FaderSources.Kind.APP } ?: (100 + minOf(2, DECKS - 1))
        when (FaderSources.gate(FaderSources.Kind.APP, true, false, android.os.Build.VERSION.SDK_INT, Features.isOn(this, "streaming"))) {
            FaderSources.Gate.OFF -> status.text = getString(R.string.lm_src_off)
            FaderSources.Gate.UNSUPPORTED -> status.text = getString(R.string.lm_capture_old)
            else -> AlertDialog.Builder(this).setTitle(R.string.lm_src_apps).setMessage(R.string.lm_capture_notice_long)
                .setPositiveButton(R.string.lm_capture_allow) { _, _ -> captureFor = ch; captureConsent.launch(AppCapture.consentIntent(this)) }.setNegativeButton(android.R.string.cancel, null).show()
        }
    }
    // ---- SPOTIFY (media player): now playing and transport through MediaSession / MediaController, sound through playback capture
    private var spPlayingSince = 0L
    private fun spotifyController(): android.media.session.MediaController? = if (!MediaHub.allowed(this)) null else MediaHub.controllers(this).firstOrNull { it.packageName == FaderSources.SPOTIFY_PKG }
    private fun spotifyNow(): MediaHub.Now? { val n = if (!MediaHub.allowed(this)) null else runCatching { FaderSources.spotifyNow(MediaHub.controllers(this).map { MediaHub.now(it) }) }.getOrNull()
        if (n?.playing == true) { if (spPlayingSince == 0L) spPlayingSince = android.os.SystemClock.elapsedRealtime() } else spPlayingSince = 0L; return n }
    private fun spotifyBlocked(src: FaderSources.Source) = FaderSources.spotifyBlocked(src, AppCapture.running, AppCapture.levelDb, spPlayingSince > 0, if (spPlayingSince > 0) (android.os.SystemClock.elapsedRealtime() - spPlayingSince) / 1000.0 else 0.0)
    /** control only: the fader sets the phone's media volume */
    private fun spotifyVolume(db: Double) { val am = getSystemService(Context.AUDIO_SERVICE) as AudioManager; val max = am.getStreamMaxVolume(AudioManager.STREAM_MUSIC)
        runCatching { am.setStreamVolume(AudioManager.STREAM_MUSIC, FaderSources.mediaIndex(db, max), 0) } }
    /** PREV / PLAY-PAUSE / NEXT under a Spotify strip's INFO line; without notification access a tap opens that setting */
    private fun spotifyTransport(ch: Int): View = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; contentDescription = "spTransport_$ch"
        for ((label, tag) in listOf(R.string.lm_sp_prev to "spPrev", R.string.lm_sp_toggle to "spToggle", R.string.lm_sp_next to "spNext"))
            addView(key(PadButton(this@LocalMixerActivity, getString(label), ConsoleUi.GREEN, 11f)).apply { contentDescription = tag + "_" + ch
                layoutParams = LinearLayout.LayoutParams(0, keyH(), 1f).apply { setMargins(3, 4, 3, 4) }
                setOnClickListener { val mc = spotifyController(); if (mc == null) { status.text = getString(R.string.lm_sp_need_access); runCatching { startActivity(MediaHub.accessIntent()) }; return@setOnClickListener }
                    when (tag) { "spPrev" -> MediaHub.previous(mc); "spNext" -> MediaHub.next(mc); else -> MediaHub.toggle(mc) } } }) }
    /** the STUDIO section shown with its web panel on youtube.com */
    private fun openStudioYoutube() { window.decorView.findViewWithTag<View>("sectionBar")?.let { bar -> (0 until (bar as LinearLayout).childCount).map { bar.getChildAt(it) }.firstOrNull { it.contentDescription == "sec_studio" }?.performClick() }
        window.decorView.findViewWithTag<View>("secStudio")?.let { studio?.openYoutube(it) } }
    private fun infoText(ch: Int, levelDb: Double): String {
        val src = FaderSources.bound(prefs(), ch)
        if (FaderSources.isSpotify(src)) return FaderSources.spotifyInfo(spotifyNow(), spotifyBlocked(src), AppCapture.levelDb)
        if (FaderSources.youtubeBlocked(src, AppCapture.running, AppCapture.levelDb, (android.os.SystemClock.elapsedRealtime() - ytAskedAt) / 1000.0)) return getString(R.string.lm_yt_blocked)
        val title = if (ch >= 100) prefs().getString("deckTitle${ch - 100}", null) else null
        return FaderSources.info(src, title, if (src.kind == FaderSources.Kind.APP) AppCapture.levelDb else levelDb)
    }
    private fun infoHeader(ch: Int): View = TextView(this).apply { contentDescription = "srcInfo_$ch"; text = infoText(ch, -120.0); setTextColor(Color.WHITE); val wide = !land && across(false) <= MixerFit.PHONE_ACROSS; textSize = if (wide) 12f else 9f; gravity = Gravity.CENTER; maxLines = if (wide) 2 else 1; ellipsize = android.text.TextUtils.TruncateAt.END
        setPadding(4, 0, 4, if (land) 0 else 8)
        setOnClickListener { pickSource(ch) } }.also { infoViews[ch] = it }

    /** one channel strip (0, 1) or the MASTER (-1), top to bottom: name, FX (the insert rack), pan knob or LIMIT, MUTE, the fader with
     *  its LED meter, the level in dB */
    private fun stripView(s: Int): View {
        val p = prefs(); val master = s < 0; val two = inChannels() == 2 && s in 0..1
        val color = if (master) accent else ConsoleUi.palette[(s + 1) % ConsoleUi.palette.size]
        val col = ConsoleUi.strip(this, color, 0, master).apply { layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, if (master) 1.15f else 1f).apply { setMargins(4, 0, 4, 0) } }
        col.addView(TextView(this).apply { text = if (master) getString(R.string.lm_master) else getString(R.string.lm_channel, s + 1, if (two) (if (s == 0) "L" else "R") else "").trim() + if (master) "" else "  ⋯"; setTextColor(if (master) accent else Color.WHITE); textSize = 14f; setTypeface(null, Typeface.BOLD); gravity = Gravity.CENTER
            if (!master) { contentDescription = "chPage_$s"; minHeight = 72; setOnClickListener { channelPage(s) } } })
        if (master) { if (!land) col.addView(TextView(this).apply { text = getString(R.string.lm_sub_master); setTextColor(dim); textSize = 9f; letterSpacing = 0.1f; gravity = Gravity.CENTER; setPadding(0, 0, 0, 8) }) }
        else col.addView(infoHeader(s))   // 1.27: the INFO header (source, format, level) takes the place of the old sub-title
        fun full(v: View, h: Int = keyH()) = v.apply { if (v is android.widget.TextView) key(v); layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, h).apply { setMargins(6, 4, 6, 4) } }
        col.addView(full(PadButton(this, fxLabel(s), ConsoleUi.VIOLET, 12f).apply { on = rack(s).any { it.isNotEmpty() }; setOnClickListener { showRack(s) } }.also { fxBtns[s] = it }))
        if (!master) col.addView(full(eqKey(s)))
        if (master) {
            col.addView(full(PadButton(this, getString(R.string.lm_limit), ConsoleUi.GREEN, 12f).apply { on = p.getBoolean("limiter", true)
                setOnClickListener { val v = !p.getBoolean("limiter", true); p.edit().putBoolean("limiter", v).apply(); fxModel(-1).set(FxPlus.LIMIT.onIndex, if (v) 1.0 else 0.0); on = v } }))
            if (!land) col.addView(TextView(this).apply { text = getString(R.string.lm_limit_at); setTextColor(dim); textSize = 9f; gravity = Gravity.CENTER; setPadding(0, 0, 0, 6) })
            col.addView(full(PadButton(this, getString(R.string.lm_mute), ConsoleUi.RED, 12f).apply { contentDescription = "masterMute"; on = p.getBoolean("masterMute", false)
                setOnClickListener { setMasterMute(!p.getBoolean("masterMute", false)) } }.also { masterMuteKey = it }))
            col.addView(full(fxPlusKey(-1)))
        } else {
            val defPan = if (two) (if (s == 0) -1f else 1f) else 0f
            if (!land) col.addView(KnobView(this, color).apply { value = p.getFloat("pan$s", defPan); layoutParams = LinearLayout.LayoutParams(if (compact) ConsoleUi.dp(this@LocalMixerActivity, RemoteActivity.PAN_DP) else 150, LinearLayout.LayoutParams.WRAP_CONTENT)
                onChange = { v -> p.edit().putFloat("pan$s", v).apply(); engine?.setPan(s, v.toDouble()) } })
            col.addView(full(PadButton(this, getString(R.string.lm_mute), ConsoleUi.RED, 12f).apply { on = p.getBoolean("mute$s", false)
                contentDescription = "mute_$s"; setOnClickListener { val v = !p.getBoolean("mute$s", false); p.edit().putBoolean("mute$s", v).apply(); applyLevel(engine, s); on = v } }))
            col.addView(full(soloKeyView(s))); col.addView(full(fxPlusKey(s)))
        }
        pairKeys(col)
        val key = if (master) "masterDb" else "db$s"; val readout = ConsoleUi.dbReadout(this)
        fun show(db: Double) { readout.text = com.amfb.amixos.remote.DaemonClient.fmtDb(db) }
        val db0 = p.getFloat(key, 0f).toDouble(); show(if (db0 <= -60) -120.0 else db0)
        col.addView(FaderView(this, color).apply { progress = (com.amfb.amixos.remote.DaemonClient.dbToPos(if (db0 <= -60) -120.0 else db0) * 1000).toInt()
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f)
            onMove = { pos -> val db = com.amfb.amixos.remote.DaemonClient.posToDb(pos / 1000.0); val set = if (db <= -60) -60.0 else db; val was = p.getFloat(key, 0f).toDouble(); p.edit().putFloat(key, set.toFloat()).apply(); show(db); if (!master) faderStart(s, FaderSources.action(was, set)); if (master) engine?.setMaster(masterOut(p, masterRider.gainDb)) else { lmTouch(s); applyLevel(engine, s) } } }.also { faders[s] = it })
        col.addView(readout)
        return col
    }
    private fun card() = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; background = getDrawable(R.drawable.card_bg); setPadding(28, 22, 28, 22)
        layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT).apply { setMargins(0, 8, 0, 8) } }

    // ---- THE 3-BAND EQ of a channel (input s = s, deck d = 100 + d) and the TONE presets of the preset pack on it, see [ChannelEq]
    private val eqKeys = HashMap<Int, PadButton>()
    private val eqLoaded = HashSet<Int>()   // the strips whose EQ slot holds the ISO EQ now
    private fun eqLabel(ch: Int) = getString(if (ChannelEq.flat(ChannelEq.of(prefs(), ch))) R.string.lm_eq else R.string.lm_eq_on)
    private fun eqKey(ch: Int) = PadButton(this, eqLabel(ch), ConsoleUi.GREEN, 12f).apply { on = !ChannelEq.flat(ChannelEq.of(prefs(), ch)); contentDescription = "eq_$ch"; setOnClickListener { showEq(ch) } }.also { eqKeys[ch] = it }
    /** the channel's EQ into the engine: nothing loaded while it is flat */
    internal fun applyEq(e: Engine?, ch: Int) { e ?: return; val b = ChannelEq.of(prefs(), ch)
        for (t in chStrips(ch)) {
            if (ChannelEq.flat(b)) { if (eqLoaded.remove(t)) e.insert(t, Engine.EQ_SLOT, ""); continue }
            if (t !in eqLoaded) { if (e.insert(t, Engine.EQ_SLOT, "isoeq") != 0) continue; eqLoaded += t; e.insertSet(t, Engine.EQ_SLOT, "q", 0.0); e.insertSet(t, Engine.EQ_SLOT, "colour", 0.0); e.insertSet(t, Engine.EQ_SLOT, "output", 0.5) }
            for (i in 0 until 10) e.insertSet(t, Engine.EQ_SLOT, ChannelEq.IDS[i], ChannelEq.knob(b[i])) } }
    private fun eqChanged(ch: Int) { applyEq(engine, ch); eqKeys[ch]?.apply { text = eqLabel(ch); on = !ChannelEq.flat(ChannelEq.of(prefs(), ch)) } }
    /** LOW / MID / HIGH of a channel (dB) */
    internal fun setEq(ch: Int, low: Double, mid: Double, high: Double) { ChannelEq.set(prefs(), ch, low, mid, high); eqChanged(ch) }
    /** a TONE preset of the pack onto one channel (null takes it off) */
    internal fun applyTone(ch: Int, t: PresetPack.Tone?) { ChannelEq.setTone(prefs(), ch, t); eqChanged(ch) }
    /** an EFFECT preset of the pack into a channel's rack (strip of the channel: an input or a deck's left strip): the first free slot,
     *  else the last one; its values kept as the knobs are. The slot used. */
    internal fun applyEffectPreset(s: Int, fx: PresetPack.Effect): Int {
        val l = rack(s); val slot = l.indexOfFirst { it.isEmpty() }.takeIf { it >= 0 } ?: (Engine.MAX_INSERTS - 1)
        for (t in mates(s)) engine?.insert(t, slot, fx.kind)
        l[slot] = fx.kind; saveRack(s, l); prefs().edit().remove(paramKey(s, slot)).apply()
        fx.values.forEach { (id, v) -> for (t in mates(s)) engine?.insertSet(t, slot, id, v); setParam(s, slot, id, v) }
        fxBtns[s]?.apply { text = fxLabel(s); on = true }; return slot
    }
    private fun showEq(ch: Int) {
        val p = prefs(); val name = chName(ch)
        val box = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(40, 20, 40, 10); tag = "eqPanel" }
        val vals = doubleArrayOf(ChannelEq.low(p, ch), ChannelEq.mid(p, ch), ChannelEq.high(p, ch))
        val labels = listOf(R.string.lm_eq_low, R.string.lm_eq_mid, R.string.lm_eq_high); val bars = ArrayList<SeekBar>(); val texts = ArrayList<TextView>()
        fun fmt(v: Double) = String.format(java.util.Locale.US, "%+.1f", v)
        for (i in 0..2) { val t = TextView(this).apply { text = getString(labels[i], fmt(vals[i])); setTextColor(Color.WHITE); textSize = 13f }; texts += t; box.addView(t)
            box.addView(SeekBar(this).apply { contentDescription = "eqBand$i"; max = 48; progress = ((vals[i] + 12) * 2).toInt(); setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onProgressChanged(sb: SeekBar, v: Int, user: Boolean) { if (!user) return; vals[i] = v / 2.0 - 12; t.text = getString(labels[i], fmt(vals[i])); setEq(ch, vals[0], vals[1], vals[2]) }
                override fun onStartTrackingTouch(sb: SeekBar) {}; override fun onStopTrackingTouch(sb: SeekBar) {} }) }.also { bars += it }) }
        val tones = PresetPack.current(this)?.tone.orEmpty()
        val toneBtn = Button(this).apply { contentDescription = "eqTone"; text = getString(R.string.lm_eq_tone, ChannelEq.toneName(p, ch).ifEmpty { getString(R.string.lm_eq_tone_none) }) }
        toneBtn.setOnClickListener { if (tones.isEmpty()) return@setOnClickListener
            AlertDialog.Builder(this).setTitle(R.string.fx_presets).setItems((listOf("— " + getString(R.string.lm_eq_tone_none)) + tones.map { "${it.category} · ${it.name}" }).toTypedArray()) { _, w ->
                applyTone(ch, if (w == 0) null else tones[w - 1]); toneBtn.text = getString(R.string.lm_eq_tone, ChannelEq.toneName(p, ch).ifEmpty { getString(R.string.lm_eq_tone_none) }) }.show() }
        box.addView(toneBtn)
        box.addView(Button(this).apply { text = getString(R.string.lm_eq_flat); contentDescription = "eqFlat"; setOnClickListener { ChannelEq.reset(p, ch); eqChanged(ch)
            for (i in 0..2) { vals[i] = 0.0; bars[i].progress = 24; texts[i].text = getString(labels[i], fmt(0.0)) }; toneBtn.text = getString(R.string.lm_eq_tone, getString(R.string.lm_eq_tone_none)) } })
        AlertDialog.Builder(this).setTitle(getString(R.string.lm_eq_title, name)).setView(ScrollView(this).apply { addView(box) }).setPositiveButton(android.R.string.ok, null).show()
    }

    // ---- INSERT RACK
    private fun rack(s: Int): MutableList<String> { val l = prefs().getString(rackKey(s), "").orEmpty().split('|').toMutableList(); while (l.size < Engine.MAX_INSERTS) l.add(""); return l.take(Engine.MAX_INSERTS).toMutableList() }
    private fun saveRack(s: Int, l: List<String>) = prefs().edit().putString(rackKey(s), l.joinToString("|")).apply()
    private fun fxLabel(s: Int): String { val n = rack(s).count { it.isNotEmpty() }; return if (n == 0) getString(R.string.lm_fx_add) else getString(R.string.lm_fx_n, n) }
    private val catalog: List<Pair<String, String>> by lazy {
        @Suppress("UNCHECKED_CAST") val l = runCatching { MiniJson.parse(Engine.fxCatalogJson()) as List<Map<String, Any?>> }.getOrDefault(emptyList())
        l.map { it["kind"].toString() to it["name"].toString() } }
    private fun showRack(s: Int) {
        val dlg = AlertDialog.Builder(this).setTitle(if (s < 0) getString(R.string.lm_rack_master) else if (s >= INPUTS) getString(R.string.lm_deck, deckName((s - INPUTS) / 2)) + " · FX" else getString(R.string.lm_rack_ch, s + 1)).setPositiveButton(android.R.string.ok, null).create()
        val holder = ScrollView(this)
        fun refresh() { holder.removeAllViews(); holder.addView(rackPanel(s, catalog, { slot -> engine?.insertJson(s, slot) ?: "null" }, { refresh() })); fxBtns[s]?.apply { text = fxLabel(s); on = rack(s).any { it.isNotEmpty() } } }
        refresh(); dlg.setView(holder); dlg.setOnDismissListener { fxBtns[s]?.apply { text = fxLabel(s); on = rack(s).any { it.isNotEmpty() } } }; dlg.show()
    }
    /** the rack of one strip: four slots, each empty (+ ADD) or an effect with BYPASS, REMOVE, MIX and its knobs. [slotJson] gives what the
     *  engine reports for a slot (a test passes made-up JSON); [changed] redraws. */
    fun rackPanel(s: Int, cat: List<Pair<String, String>>, slotJson: (Int) -> String, changed: () -> Unit): View {
        val box = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(24, 12, 24, 12); setBackgroundColor(Color.parseColor("#1D2024")) }
        val names = rack(s)
        // THE PRESET PACK on this channel: any factory effect preset into the rack's first free slot (the last slot when it is full)
        val pack = PresetPack.current(this)?.effects.orEmpty()
        if (pack.isNotEmpty()) box.addView(Button(this).apply { text = getString(R.string.lm_fx_pack_s); contentDescription = "fxPack"; setOnClickListener {
            AlertDialog.Builder(this@LocalMixerActivity).setTitle(R.string.fx_presets).setItems(pack.map { "${it.category} · ${it.name}" }.toTypedArray()) { _, w -> applyEffectPreset(s, pack[w]); changed() }.show() } })
        for (slot in 0 until Engine.MAX_INSERTS) {
            val c = card(); box.addView(c)
            val kind = names[slot]
            if (kind.isEmpty()) {
                c.addView(Button(this).apply { text = getString(R.string.lm_slot_add_s, slot + 1); setOnClickListener {
                    if (cat.isEmpty()) return@setOnClickListener
                    AlertDialog.Builder(this@LocalMixerActivity).setTitle(R.string.lm_pick_fx).setItems(cat.map { it.second }.toTypedArray()) { _, w ->
                        val k = cat[w].first; if (engine == null || mates(s).map { engine?.insert(it, slot, k) }.all { it == 0 }) { val l = rack(s); l[slot] = k; saveRack(s, l); prefs().edit().remove(paramKey(s, slot)).apply() }; changed() }.show() } })
                continue
            }
            @Suppress("UNCHECKED_CAST") val st = runCatching { MiniJson.parse(slotJson(slot)) as? Map<String, Any?> }.getOrNull()
                ?: mapOf("kind" to kind, "name" to (cat.firstOrNull { it.first == kind }?.second ?: kind), "bypass" to false, "mix" to 1.0, "params" to emptyList<Any>())
            // the effect as a plug-in face: power (bypass), PRESETS, a knob per parameter
            c.addView(PluginFace.build(this, st, slot, object : PluginFace.Host {
                override fun set(id: String, value: Double) { for (t in mates(s)) engine?.insertSet(t, slot, id, value); setParam(s, slot, id, value) }
                override fun remove() { for (t in mates(s)) engine?.insert(t, slot, ""); val l = rack(s); l[slot] = ""; saveRack(s, l); prefs().edit().remove(paramKey(s, slot)).apply() }
                override fun changed() = changed()
                override fun text(id: String) = liveText(s, slot, id)
            }))
        }
        return box
    }
    private fun liveText(s: Int, slot: Int, id: String): String? { @Suppress("UNCHECKED_CAST") val st = runCatching { MiniJson.parse(engine?.insertJson(s, slot) ?: "null") as? Map<String, Any?> }.getOrNull() ?: return null
        @Suppress("UNCHECKED_CAST") return (st["params"] as? List<Map<String, Any?>>)?.firstOrNull { it["id"] == id }?.get("text")?.toString() }
    /** a slot's knob values kept as "id=value;id=value" so the rack comes back as it was */
    private fun setParam(s: Int, slot: Int, id: String, v: Double) {
        val m = LinkedHashMap<String, String>(); prefs().getString(paramKey(s, slot), "").orEmpty().split(';').filter { '=' in it }.forEach { m[it.substringBefore('=')] = it.substringAfter('=') }
        m[id] = String.format(java.util.Locale.US, "%.4f", v); prefs().edit().putString(paramKey(s, slot), m.entries.joinToString(";") { it.key + "=" + it.value }).apply()
    }
    /** puts the saved levels, pans, mutes, limiter and racks onto a fresh engine */
    /** a QUICK CHAIN onto the input channel(s): saved, and put into the running engine slot by slot (an emptied slot is taken out) */
    internal fun applyChain(c: LocalChains.Chain) {
        for (s in 0 until inChannels()) { LocalChains.save(prefs(), s, c, Engine.MAX_INSERTS)
            engine?.let { e -> for (slot in 0 until Engine.MAX_INSERTS) { val f = c.slots.getOrNull(slot); e.insert(s, slot, f?.kind ?: ""); f?.params?.forEach { (id, v) -> e.insertSet(s, slot, id, v) } } } }
        render()
    }
    // ---- OUTPUT AUTO-DETECT (1.27.3.15): wired headphones, Bluetooth or the phone speaker -> the matching MONITOR chain on the MASTER.
    // Only while the master holds nothing, or a chain this put there (a rack set by hand is never replaced); off with the pref autoMonitor.
    private val outWatch = object : android.media.AudioDeviceCallback() {
        override fun onAudioDevicesAdded(d: Array<out android.media.AudioDeviceInfo>) = autoMonitor()
        override fun onAudioDevicesRemoved(d: Array<out android.media.AudioDeviceInfo>) = autoMonitor() }
    private fun activeOutputType(): Int {
        val am = getSystemService(android.media.AudioManager::class.java) ?: return -1
        val outs = am.getDevices(android.media.AudioManager.GET_DEVICES_OUTPUTS).map { it.type }
        val order = listOf(android.media.AudioDeviceInfo.TYPE_WIRED_HEADPHONES, android.media.AudioDeviceInfo.TYPE_WIRED_HEADSET, 22, android.media.AudioDeviceInfo.TYPE_BLUETOOTH_A2DP, 26, 27, android.media.AudioDeviceInfo.TYPE_BUILTIN_SPEAKER)
        return order.firstOrNull { it in outs } ?: -1   // Android plays to the first of these that is connected
    }
    internal fun autoMonitor() {
        val p = prefs(); if (!p.getBoolean("autoMonitor", true)) return
        val c = LocalChains.monitorFor(activeOutputType()) ?: return
        val cur = p.getString("chain-1", "").orEmpty(); val rack = p.getString(rackKey(-1), "").orEmpty().split('|').filter { it.isNotEmpty() }
        if (cur == c.id) return
        if (rack.isNotEmpty() && !cur.startsWith("mon_")) return   // the user's own master rack stays
        LocalChains.save(p, -1, c, Engine.MAX_INSERTS)
        engine?.let { e -> for (slot in 0 until Engine.MAX_INSERTS) { val f = c.slots.getOrNull(slot); e.insert(-1, slot, f?.kind ?: ""); f?.params?.forEach { (id, v) -> e.insertSet(-1, slot, id, v) } } }
        android.widget.Toast.makeText(this, getString(R.string.lm_auto_monitor, c.title), android.widget.Toast.LENGTH_SHORT).show()
    }
    // ---- FX+ : a channel's (input s, deck 100 + d, master -1) compressor, limiter, gate and de-esser in the engine, from a key under its fader
    private var fxDialog: android.app.AlertDialog? = null
    private fun fxStrips(ch: Int): List<Int> = if (ch < 0) listOf(-1) else chStrips(ch)
    internal fun fxModel(ch: Int): FxPlusModel { val p = prefs(); val fresh = !p.contains("fxp:l:$ch:A")
        return FxPlusModel(p, "l:$ch", ch < 0) { v -> engine?.let { e -> fxStrips(ch).forEach { t -> e.setDynamics(t, v) } }; fxPlusKeys[ch]?.on = FxPlus.anyOn(v, ch < 0) }
            .also { if (fresh && ch < 0 && !p.getBoolean("limiter", true)) it.set(FxPlus.LIMIT.onIndex, 0.0) } }
    private val fxPlusKeys = HashMap<Int, PadButton>()
    private fun fxPlusKey(ch: Int) = PadButton(this, getString(R.string.fxp_button), ConsoleUi.CYAN, 12f).apply { contentDescription = if (ch < 0) "fxPlusMaster" else "fxPlus_$ch"
        on = FxPlus.anyOn(FxPlus.decode(prefs().getString("fxp:l:$ch:A", null), ch < 0), ch < 0); setOnClickListener { showFxPlus(ch) } }.also { fxPlusKeys[ch] = it }
    internal fun showFxPlus(ch: Int) {
        fxDialog?.dismiss(); val title = when { ch < 0 -> getString(R.string.lm_master); ch >= 100 -> deckName(ch - 100); else -> getString(R.string.lm_channel, ch + 1, "").trim() }
        fxDialog = FxPlusPanel.show(this, getString(R.string.fxp_title, title), fxModel(ch), if (ch < 0) null else ({ fxDialog?.dismiss(); showEq(ch) })) { cb -> engine?.let { cb(it.dynamicsGr(fxStrips(ch).first())) } }
    }
    private fun applyAll(e: Engine) {
        val p = prefs(); val two = inChannels() == 2
        for (s in 0 until INPUTS) { e.setGain(s, p.getFloat("db$s", 0f).toDouble()); e.setPan(s, p.getFloat("pan$s", if (two && s < 2) (if (s == 0) -1f else 1f) else 0f).toDouble()); e.setMute(s, p.getBoolean("mute$s", false)) }
        for (d in 0 until DECKS) { val l = deckStrip(d); val db = p.getFloat("deckDb$d", 0f).toDouble(); val mu = p.getBoolean("deckMute$d", false)   // a deck: its left and right on their own strips
            e.setGain(l, db); e.setGain(l + 1, db); e.setPan(l, -1.0); e.setPan(l + 1, 1.0); e.setMute(l, mu); e.setMute(l + 1, mu) }
        for (ch in (0 until INPUTS) + (0 until DECKS).map { 100 + it }) { applyLevel(e, ch); applyEq(e, ch) }   // each channel with its group fader and group mute, and its EQ
        PhoneDucker.apply(e, PhoneDucker.load(p), duckRoles())   // DUCKER: CH (voice) over the DECKS (music)
        e.setMaster(masterOut(p, 0.0)); e.setLimiter(p.getBoolean("limiter", true), -0.5, 100.0)
        for (ch in listOf(-1) + allChannels()) if (p.contains("fxp:l:$ch:A")) { val v = FxPlus.decode(p.getString("fxp:l:$ch:A", null).takeUnless { p.getBoolean("fxp:l:$ch:ab", false) } ?: p.getString("fxp:l:$ch:B", null), ch < 0); fxStrips(ch).forEach { t -> e.setDynamics(t, v) } }   // FX+ as left
        for (s in listOf(-1) + (0 until INPUTS) + (0 until DECKS).map { deckStrip(it) }) rack(s).forEachIndexed { slot, k -> if (k.isNotEmpty()) for (t in mates(s)) if (e.insert(t, slot, k) == 0)
            p.getString(paramKey(s, slot), "").orEmpty().split(';').filter { '=' in it }.forEach { e.insertSet(t, slot, it.substringBefore('='), it.substringAfter('=').toDoubleOrNull() ?: 0.0) } }
    }

    // ---- DEVICES
    private fun deviceName(id: Int, out: Boolean): String {
        if (id == 0) return getString(if (out) R.string.lm_out_system else R.string.lm_in_system)
        val am = getSystemService(Context.AUDIO_SERVICE) as AudioManager
        val d = am.getDevices(if (out) AudioManager.GET_DEVICES_OUTPUTS else AudioManager.GET_DEVICES_INPUTS).firstOrNull { it.id == id } ?: return getString(R.string.lm_gone)
        return (d.productName?.toString()?.takeIf { it.isNotBlank() } ?: "") + "  ·  " + DevicesActivity.typeName(d.type)
    }
    private fun pickDevice(out: Boolean) {
        val am = getSystemService(Context.AUDIO_SERVICE) as AudioManager
        val list = am.getDevices(if (out) AudioManager.GET_DEVICES_OUTPUTS else AudioManager.GET_DEVICES_INPUTS).filter { !(out && it.type == AudioDeviceInfo.TYPE_TELEPHONY) }
        val labels = listOf(getString(if (out) R.string.lm_out_system else R.string.lm_in_system)) + list.map { d ->
            val ch = d.channelCounts.distinct().sorted(); (d.productName?.toString()?.takeIf { it.isNotBlank() } ?: "") + "  ·  " + DevicesActivity.typeName(d.type) + (if (ch.isNotEmpty()) "  ·  " + ch.joinToString("/") + " ch" else "") }
        AlertDialog.Builder(this).setTitle(if (out) R.string.lm_output else R.string.lm_input).setItems(labels.toTypedArray()) { _, w ->
            prefs().edit().putInt(if (out) "outDevice" else "inDevice", if (w == 0) 0 else list[w - 1].id).apply(); restartIfRunning(); render() }.show()
    }
    private fun setInChannels(n: Int) {
        val p = prefs(); if (inChannels() == n) return
        p.edit().putInt("inChannels", n).remove("pan0").remove("pan1").apply()
        engine?.let { e -> for (s in 0..1) e.setPan(s, if (n == 2) (if (s == 0) -1.0 else 1.0) else 0.0) }   // only CH 1-2 pair up; the decks keep their own pans
        restartIfRunning(); render()
    }
    private fun restartIfRunning() { if (loop != null) { stopAudio(); startAudio() } }

    // ---- AUDIO
    private fun startAudio() {
        // INPUT OFF: no microphone is opened and none is asked for. Input ON but no permission yet: the output still starts (the decks,
        // pads and tone play) and the permission is asked for; once granted the loop restarts with the microphone
        val (ask, inOn) = audioPlan(Prefs.localInputOn(this), checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED)
        if (ask) requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO), 1)
        val e = engine ?: run { status.text = getString(R.string.lm_no_engine); return }
        loop = AudioLoop(e, rate, frames, Prefs.localOutDevice(this), Prefs.localInDevice(this), bursts, inChannels(), inOn).also { it.start() }
        if (::startBtn.isInitialized) { startBtn.text = getString(R.string.stop); startBtn.on = true }
        ui.postDelayed({ showStatus() }, 400)
    }
    private fun stopAudio() { stopTone(); decks.forEach { it.pause() }; loop?.stop(); loop = null; if (::startBtn.isInitialized) { startBtn.text = getString(R.string.start); startBtn.on = false }; showStatus() }
    private fun showStatus() {
        if (!::status.isInitialized) return
        val l = loop; val ch = runCatching { Engine.aaudioInChannels() }.getOrDefault(0)
        status.text = if (l == null) getString(R.string.lm_stopped, rate, frames) else getString(R.string.lm_running, l.path.uppercase(), rate, frames, if (l.path == "aaudio") (if (ch == 2) "STEREO" else if (ch == 1) "MONO" else "—") else "MONO")
    }
    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode == 1 && grantResults.firstOrNull() == PackageManager.PERMISSION_GRANTED) { if (loop != null) restartIfRunning() else startAudio() }
    }
    /** THE INPUT / OUTPUT INDICATOR: is each side open, which device it really is, and the level going in and out. A side that did not
     *  open (no microphone permission, a refused device) shows red; open but silent shows amber; sound shows green with its level. */
    private fun showIo() {
        val l = loop; val running = l != null && l.path.isNotEmpty()
        val st = if (l?.path == "aaudio") runCatching { engine?.nativeState() }.getOrNull() else null
        val inOpen = Prefs.localInputOn(this) && when (l?.path) { "aaudio" -> st?.get(5) == 1; "java" -> true; else -> false }   // INPUT OFF never reads as open
        val outOpen = when (l?.path) { "aaudio" -> st?.get(0) == 1 && st[1] == 0; "java" -> true; else -> false }
        val inPk = l?.lastInPeaks?.let { a -> (0 until minOf(inChannels(), a.size)).maxOfOrNull { a[it] } } ?: 0f
        val outPk = l?.lastPeaks?.let { p -> maxOf(p.getOrElse(STRIPS) { 0f }, p.getOrElse(STRIPS + 1) { 0f }) } ?: 0f
        paintIo(running, inOpen, outOpen, inPk, outPk, st?.get(7) ?: 0, st?.get(6) ?: 0)
    }
    /** draws both indicators; [inReal] / [outReal] are the device ids AAudio really opened (0 = not known) */
    internal fun paintIo(running: Boolean, inOpen: Boolean, outOpen: Boolean, inPk: Float, outPk: Float, inReal: Int, outReal: Int) {
        for ((out, open, pk) in listOf(Triple(false, inOpen, inPk), Triple(true, outOpen, outPk))) {
            val v = io[out] ?: continue; val s = IoLamp.of(running, open, pk)
            ((v.lamp.background) as? android.graphics.drawable.GradientDrawable)?.setColor(IoLamp.color(s))
            v.meter.progress = if (s == IoLamp.State.SIGNAL || s == IoLamp.State.CLIP || s == IoLamp.State.SILENT) IoLamp.pos(pk) else 0
            // "the phone's choice": name the device it really took (AAudio says which)
            val chosen = if (out) Prefs.localOutDevice(this) else Prefs.localInDevice(this); val real = if (out) outReal else inReal
            val using = if (chosen == 0 && real > 0) getString(R.string.io_using, deviceName(real, out)) else ""
            v.state.text = when (s) {
                IoLamp.State.STOPPED -> getString(R.string.io_stopped)
                IoLamp.State.NOT_OPEN -> getString(if (out) R.string.io_out_not_open else if (!Prefs.localInputOn(this)) R.string.io_in_off else R.string.io_in_not_open)
                IoLamp.State.SILENT -> getString(R.string.io_silent) + using
                IoLamp.State.SIGNAL -> getString(R.string.io_signal, String.format(java.util.Locale.ROOT, "%.0f", IoLamp.db(pk))) + using
                IoLamp.State.CLIP -> getString(R.string.io_clip) + using }
            v.state.setTextColor(if (s == IoLamp.State.STOPPED) dim else IoLamp.color(s))
        }
    }
    private fun showMeters() {
        showIo()
        showDeckTimes(); showLevels()
        val p = loop?.lastPeaks ?: return
        fun lvl(v: Float) = (((if (v > 1e-6f) 20 * Math.log10(v.toDouble()) else -120.0) + 60) / 60 * 1000).toInt().coerceIn(0, 1000)
        for (s in 0 until INPUTS) faders[s]?.apply { level = lvl(p.getOrElse(s) { 0f }); clip = p.getOrElse(s) { 0f } >= 1f }
        fun dbOf(v: Float) = if (v > 1e-6f) 20 * Math.log10(v.toDouble()) else -120.0
        studio?.tick(p)
        for ((ch, tv) in infoViews) { val pk = if (ch >= 100) deckStrip(ch - 100).let { maxOf(p.getOrElse(it) { 0f }, p.getOrElse(it + 1) { 0f }) } else p.getOrElse(ch) { 0f }; tv.text = infoText(ch, dbOf(pk)) }
        for (d in 0 until DECKS) faders[100 + d]?.apply { val l = deckStrip(d); val m = maxOf(p.getOrElse(l) { 0f }, p.getOrElse(l + 1) { 0f }); level = lvl(m); clip = m >= 1f }
        faders[-1]?.apply { val m = maxOf(p.getOrElse(STRIPS) { 0f }, p.getOrElse(STRIPS + 1) { 0f }); level = lvl(m); clip = m >= 1f }
    }
    private var musicPanel: MusicPanel? = null
    // MIXER SETTINGS (b20): wallpaper, fader style, feel. The sheet opens from ⚙ on the page; a change re-draws the page.
    private val pickWall = registerForActivityResult(androidx.activity.result.contract.ActivityResultContracts.OpenDocument()) { u -> if (u != null) { MixerLook.photoPicked(this, u); applyLook(); render() } }
    private fun applyLook() { window.decorView.background = MixerLook.wallpaper(this); clearBacks(window.decorView); if (MixerLook.liquid(this)) body.post { MixerLook.glass(body) }
        if (MixerLook.keepOn(this)) window.addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON) else if (!(::recBtn.isInitialized && recBtn.on)) window.clearFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON) }
    /** the page's own frames were painted solid: make the wrappers between the window and the strips see-through so the wallpaper shows */
    private fun clearBacks(v: View) { if (v === body) return; if (v is android.view.ViewGroup) { if (v !== window.decorView && (v is android.widget.ScrollView || v is android.widget.FrameLayout || v.id == android.R.id.content)) v.background = null; for (i in 0 until v.childCount) clearBacks(v.getChildAt(i)) } }
    private fun openSettings() = MixerLook.show(this, { applyLook(); render() }, { pickWall.launch(arrayOf("image/*")) })
    private fun refreshMini() { val e = StreamPlayerActivity.lastEmbed(this); if (e != null && miniWeb != null && miniUrl != e.url) closeMini(); miniUrl = e?.url; showMini() }
    override fun onResume() { super.onResume(); autoMonitor(); val e = StreamPlayerActivity.lastEmbed(this); if (e != null && miniWeb != null && miniUrl != e.url) closeMini(); miniUrl = e?.url; showMini() }
    private var miniUrl: String? = null
    override fun onDestroy() { runCatching { getSystemService(android.media.AudioManager::class.java)?.unregisterAudioDeviceCallback(outWatch) }; if (isFinishing && AppCapture.running) AppCapture.stop(this)   // APPS AUDIO never outlives the mixer
        fxDialog?.dismiss(); fxDialog = null; if (QuickMaster.listener === quickHook) QuickMaster.listener = null; stopTone(); closeMini(); deckVideo?.close(); stopRec(); decks.forEach { it.release() }; stopAudio(); runCatching { engine?.close() }; super.onDestroy() }

    // ---- DECKS
    private fun loadDeck(d: Int, u: android.net.Uri, fresh: Boolean) {
        if (fresh) runCatching { contentResolver.takePersistableUriPermission(u, android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION) }   // the deck comes back next time
        val name = runCatching { contentResolver.query(u, arrayOf(android.provider.OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c -> if (c.moveToFirst()) c.getString(0) else null } }.getOrNull() ?: u.lastPathSegment.orEmpty()
        prefs().edit().putString("deckUri$d", u.toString()).putString("deckTitle$d", name).apply()
        decks.getOrNull(d)?.load(u, name); showDecks()
    }
    private fun deckCard(d: Int): View {
        val c = card(); val letter = deckName(d)
        c.addView(TextView(this).apply { text = getString(R.string.lm_deck, letter); setTextColor(cyan); textSize = 11f; letterSpacing = 0.15f; typeface = Typeface.DEFAULT_BOLD })
        val title = TextView(this).apply { setTextColor(Color.WHITE); textSize = 12f; maxLines = 1; ellipsize = android.text.TextUtils.TruncateAt.END }; c.addView(title)
        val time = TextView(this).apply { setTextColor(dim); textSize = 10f; typeface = Typeface.MONOSPACE }; c.addView(time)
        val seek = SeekBar(this).apply { max = 1000; setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
            override fun onProgressChanged(sb: SeekBar, v: Int, user: Boolean) {}
            override fun onStartTrackingTouch(sb: SeekBar) {}
            override fun onStopTrackingTouch(sb: SeekBar) { decks.getOrNull(d)?.let { k -> if (k.durationUs > 0) k.seek(k.durationUs * sb.progress / 1000) } } }) }
        c.addView(seek)
        val row = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        fun btn(t: String, col: Int, f: () -> Unit) = PadButton(this, t, col, 11f).apply { layoutParams = LinearLayout.LayoutParams(0, 76, 1f).apply { setMargins(2, 4, 2, 0) }; setOnClickListener { f() } }.also { row.addView(it) }
        btn(getString(R.string.lm_deck_load), cyan) { pickFor = d; runCatching { pickFile.launch(arrayOf("audio/*", "video/*")) } }
        val play = btn("▶", ConsoleUi.GREEN) { val k = decks.getOrNull(d) ?: return@btn; if (k.playing) k.pause() else { if (loop == null) startAudio(); k.play() } }
        btn("■", ConsoleUi.RED) { decks.getOrNull(d)?.stop() }
        val lp = btn(getString(R.string.lm_deck_loop), ConsoleUi.AMBER) { decks.getOrNull(d)?.let { k -> k.loop = !k.loop; prefs().edit().putBoolean("deckLoop$d", k.loop).apply(); showDecks() } }
        val vid = btn(getString(R.string.lm_deck_video), ConsoleUi.AMBER) { showVideo(if (videoDeck == d) -1 else d) }.apply { contentDescription = "deckVideo$d" }
        c.addView(row)
        deckViews[d] = DeckViews(title, time, seek, play, lp, vid)
        // the deck chosen last time comes back (if Android still lets the app read it)
        val saved = prefs().getString("deckUri$d", null)
        if (saved != null && decks.getOrNull(d)?.loaded == false) { decks[d].loop = prefs().getBoolean("deckLoop$d", false); runCatching { loadDeck(d, android.net.Uri.parse(saved), false) } }
        return c
    }
    private fun showDecks() { for (d in 0 until DECKS) { val v = deckViews[d] ?: continue; val k = decks.getOrNull(d)
        v.title.text = when { k == null -> getString(R.string.lm_no_engine); k.error.isNotEmpty() -> getString(R.string.lm_deck_error, k.error); k.loaded -> k.title; else -> getString(R.string.lm_deck_empty) }
        v.play.text = if (k?.playing == true) "❚❚" else "▶"; v.play.on = k?.playing == true; v.loop.on = k?.loop == true; v.video.on = videoDeck == d; v.video.visibility = if (k?.hasVideo == true) View.VISIBLE else View.GONE }
        if (videoDeck >= 0 && decks.getOrNull(videoDeck)?.hasVideo != true) showVideo(-1)
        showBar(); showDeckTimes() }
    private fun showDeckTimes() { if (videoDeck >= 0) decks.getOrNull(videoDeck)?.let { k -> deckVideo?.follow(k.playing, k.positionUs / 1000) }
        bar?.let { v -> decks.getOrNull(barDeck)?.takeIf { it.loaded }?.let { k -> val pos = k.positionUs; v.time.text = getString(R.string.lm_player) + " " + deckName(barDeck) + " ▾  " + DeckPlayer.clock(pos) + " / " + DeckPlayer.clock(k.durationUs); if (k.durationUs > 0) v.seek.progress = (pos * 1000 / k.durationUs).toInt() } }
        for (d in 0 until DECKS) { val v = deckViews[d] ?: continue; val k = decks.getOrNull(d) ?: continue
        val pos = k.positionUs; v.time.text = DeckPlayer.clock(pos) + " / " + DeckPlayer.clock(k.durationUs)
        if (!v.seek.isPressed && k.durationUs > 0) v.seek.progress = (pos * 1000 / k.durationUs).toInt() } }
    /** a deck's channel on the desk: one stereo strip (its left and right strips together): name, MUTE, fader with meter, level */
    /** THE PLAYERS CHANNEL: the level and the mute of the official player on the PLAYERS tab. A link, not an audio path: the streamed
     *  song is not passed through this mixer (no effects, no recording); the strip tells the player how loud to play. */
    private fun playersStripView(): View {
        val p = prefs(); val color = accent
        val col = ConsoleUi.strip(this, color, 0, false).apply { tag = "playersStrip"; layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1f).apply { setMargins(4, 0, 4, 0) } }
        col.addView(TextView(this).apply { text = getString(R.string.lm_players); setTextColor(Color.WHITE); textSize = 14f; setTypeface(null, Typeface.BOLD); gravity = Gravity.CENTER })
        if (!land) col.addView(TextView(this).apply { text = getString(R.string.lm_sub_players); setTextColor(dim); textSize = 9f; letterSpacing = 0.1f; gravity = Gravity.CENTER; setPadding(0, 0, 0, 8) })
        col.addView(PadButton(this, getString(R.string.lm_players_video), cyan, 12f).apply { contentDescription = "miniToggle"; on = p.getBoolean("miniPlayer", true) && StreamPlayerActivity.lastEmbed(this@LocalMixerActivity) != null
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 84).apply { setMargins(6, 4, 6, 4) }
            setOnClickListener { if (StreamPlayerActivity.lastEmbed(this@LocalMixerActivity) == null) { Nav.go(this@LocalMixerActivity, StreamPlayerActivity::class.java); return@setOnClickListener }   // no link yet: pick one first
                val v = !p.getBoolean("miniPlayer", true); p.edit().putBoolean("miniPlayer", v).apply(); on = v; showMini() }
            setOnLongClickListener { Nav.go(this@LocalMixerActivity, StreamPlayerActivity::class.java); true } })
        col.addView(PadButton(this, getString(R.string.lm_mute), ConsoleUi.RED, 12f).apply { contentDescription = "playersMute"; on = p.getBoolean("playersMute", false); layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 84).apply { setMargins(6, 4, 6, 4) }
            setOnClickListener { val v = !p.getBoolean("playersMute", false); p.edit().putBoolean("playersMute", v).apply(); on = v; PlayersBus.apply(this@LocalMixerActivity) } })
        pairKeys(col)
        val note = TextView(this).apply { contentDescription = "playersNote"; setTextColor(dim); textSize = 9f; gravity = Gravity.CENTER; setPadding(4, 2, 4, 2)
            text = getString(when { !PlayersBus.loaded -> R.string.lm_players_none; PlayersBus.volumeWorks() -> R.string.lm_players_volume; else -> R.string.lm_players_mute_only }) }
        if (!land) col.addView(note)
        val readout = ConsoleUi.dbReadout(this); fun show(db: Double) { readout.text = com.amfb.amixos.remote.DaemonClient.fmtDb(db) }
        val db0 = p.getFloat("playersDb", 0f).toDouble(); show(if (db0 <= -60) -120.0 else db0)
        col.addView(FaderView(this, color).apply { contentDescription = "playersFader"; progress = (com.amfb.amixos.remote.DaemonClient.dbToPos(if (db0 <= -60) -120.0 else minOf(0.0, db0)) * 1000).toInt()
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f)
            onMove = { pos -> val db = minOf(0.0, com.amfb.amixos.remote.DaemonClient.posToDb(pos / 1000.0)); val set = if (db <= -60) -60.0 else db   // a player has no gain above its own full level
                p.edit().putFloat("playersDb", set.toFloat()).apply(); show(if (set <= -60) -120.0 else set); PlayersBus.apply(this@LocalMixerActivity) } })
        col.addView(readout)
        return col
    }
    private var miniPane: android.widget.FrameLayout? = null; private var miniWeb: android.webkit.WebView? = null; private var faderSection: View? = null
    /** the mini player's height upright: 16:9 of the width, never more than a quarter of the screen (the faders keep the rest) */
    private fun miniHeight() = minOf(resources.displayMetrics.widthPixels * 9 / 16 + 120, (resources.displayMetrics.heightPixels * 0.30).toInt())   // upright: the faders keep most of the height
    private fun miniOn() = prefs().getBoolean("miniPlayer", true) && StreamPlayerActivity.lastEmbed(this) != null
    /** shows or hides the mini player above the faders: on when switched on and the PLAYERS tab has a link */
    private fun showMini() {
        val pane = miniPane ?: return; val e = StreamPlayerActivity.lastEmbed(this)
        if (!prefs().getBoolean("miniPlayer", true) || e == null) { closeMini(); pane.visibility = View.GONE; return }
        pane.visibility = View.VISIBLE
        miniWeb?.let { if (it.parent == null) pane.addView(it, android.widget.FrameLayout.LayoutParams(android.widget.FrameLayout.LayoutParams.MATCH_PARENT, android.widget.FrameLayout.LayoutParams.MATCH_PARENT)) }
        if (miniWeb == null) { val w = StreamPlayerActivity.buildPlayer(this, e) { closeMini() }; miniWeb = w; pane.removeAllViews(); pane.addView(w, android.widget.FrameLayout.LayoutParams(android.widget.FrameLayout.LayoutParams.MATCH_PARENT, android.widget.FrameLayout.LayoutParams.MATCH_PARENT)) }
    }
    private fun closeMini() { val w = miniWeb ?: return; miniWeb = null; PlayersBus.detach(w); (w.parent as? android.view.ViewGroup)?.removeView(w); runCatching { w.stopLoading(); w.loadUrl("about:blank"); w.destroy() } }
    // ---- GROUP FADERS (DCA): see [Dca]. Channels: inputs 0 / 1, decks 100 + d (as the faders are keyed)
    internal fun dcaChannels(): List<Int> = (0 until INPUTS).toList() + (0 until DECKS).map { 100 + it }   // all ten channels
    private fun chName(ch: Int) = if (ch >= 100) getString(R.string.lm_deck, deckName(ch - 100)) else getString(R.string.lm_channel, ch + 1, "").trim()
    /** puts one channel's level and mute into the engine: its own fader and MUTE with its group's offset and MUTE */
    /** QUICK MASTER (the row over the bottom bar on every screen): the engine and the master fader follow it */
    private val quickHook: () -> Unit = { ui.post { val p = prefs(); engine?.setMaster(masterOut(p, masterRider.gainDb)); masterMuteKey?.on = p.getBoolean("masterMute", false); faders[-1]?.progress = (com.amfb.amixos.remote.DaemonClient.dbToPos(p.getFloat("masterDb", 0f).toDouble().let { if (it <= -60) -120.0 else it }) * 1000).toInt() } }
    private val soloKeys = HashMap<Int, PadButton>(); private var masterMuteKey: PadButton? = null
    private fun soloKeyView(ch: Int) = PadButton(this, getString(R.string.lm_solo), ConsoleUi.AMBER, 12f).apply { contentDescription = "solo_$ch"; on = prefs().getBoolean(soloKey(ch), false); setOnClickListener { toggleSolo(ch) } }.also { soloKeys[ch] = it }
    /** CHROMEBOOK MODE: the arrow keys move the master as on the console (1 dB, with SHIFT 0.1 dB) */
    override fun dispatchKeyEvent(e: android.view.KeyEvent): Boolean {
        val step = ChromeFrame.masterStep(e, currentFocus is android.widget.EditText)
        if (step != null && ChromeFrame.active(this)) { if (e.action == android.view.KeyEvent.ACTION_DOWN) { val p = prefs(); p.edit().putFloat("masterDb", ChromeFrame.stepMaster(p.getFloat("masterDb", 0f).toDouble(), step).toFloat()).commit(); quickHook(); QuickMaster.changed(this) }; return true }
        return super.dispatchKeyEvent(e)
    }
    /** SOLO: one channel (or several) alone on the master; every channel's level is sent again */
    internal fun toggleSolo(ch: Int) { val p = prefs(); val v = !p.getBoolean(soloKey(ch), false); p.edit().putBoolean(soloKey(ch), v).commit()
        for (c in allChannels()) { applyLevel(engine, c); soloKeys[c]?.on = p.getBoolean(soloKey(c), false) } }
    /** MASTER MUTE (also the quick bar's MUTE on every screen) */
    internal fun setMasterMute(on: Boolean) { val p = prefs(); p.edit().putBoolean("masterMute", on).commit(); engine?.setMaster(masterOut(p, masterRider.gainDb)); masterMuteKey?.on = on; QuickMaster.changed(this) }
    internal fun applyLevel(e: Engine?, ch: Int) { e ?: return; val p = prefs()
        val (db, mu) = channelLevel(p, ch); val off = lmOffset[ch] ?: 0.0
        val g = if (off <= PhoneLoudness.FLOOR + 0.1 || db <= -60) -120.0 else minOf(PhoneLoudness.MAX_DB, db + off)   // LOUDNESS MANAGER: fader + DCA, then the ride and auto on/off
        for (t in chStrips(ch)) { e.setGain(t, g); e.setMute(t, mu) }
    }
    private fun applyGroup(g: Int) { for (ch in dcaChannels()) if (Dca.groupOf(prefs(), ch) == g) applyLevel(engine, ch) }
    private fun dcaStripView(g: Int, n: Int): View {
        val p = prefs(); val color = ConsoleUi.AMBER
        val col = ConsoleUi.strip(this, color, 0, false).apply { tag = "dca$g"; layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1f).apply { setMargins(4, 0, 4, 0) } }
        col.addView(TextView(this).apply { text = getString(R.string.lm_dca, g + 1); setTextColor(color); textSize = 14f; setTypeface(null, Typeface.BOLD); gravity = Gravity.CENTER })
        if (!land) col.addView(TextView(this).apply { text = getString(R.string.lm_dca_sub, n); setTextColor(dim); textSize = 9f; letterSpacing = 0.1f; gravity = Gravity.CENTER; setPadding(0, 0, 0, 8) })
        col.addView(key(PadButton(this, getString(R.string.lm_mute), ConsoleUi.RED, 12f)).apply { on = Dca.muted(p, g); contentDescription = "dcaMute$g"; layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, keyH()).apply { setMargins(6, 4, 6, 4) }
            setOnClickListener { val v = !Dca.muted(p, g); Dca.setMuted(p, g, v); applyGroup(g); on = v } })
        pairKeys(col)
        val readout = ConsoleUi.dbReadout(this); fun show(db: Double) { readout.text = com.amfb.amixos.remote.DaemonClient.fmtDb(db) }
        val db0 = Dca.level(p, g); show(if (db0 <= Dca.FLOOR) -120.0 else db0)
        col.addView(FaderView(this, color).apply { contentDescription = "dcaFader$g"; progress = (com.amfb.amixos.remote.DaemonClient.dbToPos(if (db0 <= Dca.FLOOR) -120.0 else db0) * 1000).toInt()
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f)
            onMove = { pos -> val db = com.amfb.amixos.remote.DaemonClient.posToDb(pos / 1000.0); Dca.setLevel(p, g, if (db <= Dca.FLOOR) Dca.FLOOR else db); show(db); applyGroup(g) } }.also { faders[200 + g] = it })
        col.addView(readout); return col
    }
    private fun sectionTitle(box: LinearLayout, t: String) = box.addView(TextView(this).apply { text = t; setTextColor(dim); textSize = 10f; letterSpacing = 0.15f; setPadding(0, 10, 0, 6) })
    private fun dcaSetup(box: LinearLayout) {
        sectionTitle(box, getString(R.string.lm_dca_title))
        box.addView(ConsoleUi.moreLine(TextView(this).apply { text = getString(R.string.lm_dca_help); setTextColor(dim); textSize = 11f; setPadding(0, 0, 0, 6) }))
        val row = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; tag = "dcaRow" }
        for (ch in dcaChannels()) { val g = Dca.groupOf(prefs(), ch)
            row.addView(PadButton(this, chName(ch) + "  ·  " + (if (g < 0) getString(R.string.lm_dca_none) else getString(R.string.lm_dca, g + 1)), ConsoleUi.AMBER, 11f).apply { on = g >= 0; contentDescription = "dcaAssign_$ch"; setPadding(22, 0, 22, 0)
                layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, 80).apply { setMargins(0, 0, 8, 0) }; setOnClickListener { Dca.cycle(prefs(), ch); applyLevel(engine, ch); render() } }) }
        box.addView(android.widget.HorizontalScrollView(this).apply { isHorizontalScrollBarEnabled = false; setPadding(0, 0, 0, 10); addView(row) })
    }
    private fun chromeSetup(box: LinearLayout) {
        sectionTitle(box, getString(R.string.cb_mode_title))
        val row = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; setPadding(0, 0, 0, 10) }; val now = ChromeFrame.mode(this)
        for ((m, t) in listOf("auto" to R.string.cb_mode_auto, "on" to R.string.cb_mode_on, "off" to R.string.cb_mode_off))
            row.addView(PadButton(this, getString(t), cyan, 11f).apply { on = now == m; contentDescription = "cbMode_$m"; layoutParams = LinearLayout.LayoutParams(0, 80, 1f).apply { setMargins(0, 0, 8, 0) }
                setOnClickListener { if (ChromeFrame.mode(this@LocalMixerActivity) != m) { ChromeFrame.setMode(this@LocalMixerActivity, m); recreate() } } })
        box.addView(row)
    }
    // ---- TOOLS: the TONE (through deck D's channel, see [MixerTools]) and a LEVEL meter from the engine's meters
    private var tone: MixerTools.ToneFeeder? = null
    private var toneKind = "sine"; private var toneDb = -20.0
    private var lvlViews: List<TextView> = emptyList()
    private fun toolsSection(box: LinearLayout) {
        val p = prefs(); toneKind = p.getString("toneKind", "sine").takeIf { it in MixerTools.kinds } ?: "sine"; toneDb = p.getInt("toneDb", -20).toDouble()
        sectionTitle(box, getString(R.string.lm_tone_title))
        box.addView(TextView(this).apply { text = getString(R.string.lm_tone_help, deckName(MixerTools.TONE_DECK)); setTextColor(dim); textSize = 11f; setPadding(0, 0, 0, 6) })
        val kinds = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; setPadding(0, 0, 0, 8) }; val kindKeys = HashMap<String, PadButton>()
        for ((k, t) in listOf("sine" to R.string.lm_tone_sine, "pink" to R.string.lm_tone_pink))
            kinds.addView(PadButton(this, getString(t), cyan, 11f).apply { on = toneKind == k; contentDescription = "toneKind_$k"; layoutParams = LinearLayout.LayoutParams(0, 80, 1f).apply { setMargins(0, 0, 8, 0) }
                setOnClickListener { toneKind = k; p.edit().putString("toneKind", k).apply(); for ((kk, b) in kindKeys) b.on = kk == k; tuneTone() } }.also { kindKeys[k] = it })
        box.addView(kinds)
        val lvl = TextView(this).apply { text = getString(R.string.lm_tone_level, toneDb.toInt()); setTextColor(Color.WHITE); textSize = 12f }
        box.addView(lvl)
        box.addView(SeekBar(this).apply { contentDescription = "toneLevel"; max = 60; progress = toneDb.toInt() + 60; setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
            override fun onProgressChanged(sb: SeekBar, v: Int, user: Boolean) { toneDb = (v - 60).toDouble(); p.edit().putInt("toneDb", v - 60).apply(); lvl.text = getString(R.string.lm_tone_level, v - 60); tuneTone() }
            override fun onStartTrackingTouch(sb: SeekBar) {}; override fun onStopTrackingTouch(sb: SeekBar) {} }) })
        val st = TextView(this).apply { tag = "toneStatus"; setTextColor(dim); textSize = 11f; setPadding(0, 6, 0, 6) }
        box.addView(PadButton(this, getString(if (tone?.on == true) R.string.lm_tone_on else R.string.lm_tone_off), ConsoleUi.GREEN, 12f).apply { on = tone?.on == true; contentDescription = "toneToggle"
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 84)
            setOnClickListener { val now = toggleTone(st); on = now; text = getString(if (now) R.string.lm_tone_on else R.string.lm_tone_off) } })
        box.addView(st)
        sectionTitle(box, getString(R.string.lm_level_title))
        box.addView(TextView(this).apply { text = getString(R.string.lm_level_help, p.getInt("splCal", 120)); setTextColor(dim); textSize = 11f; setPadding(0, 0, 0, 6) })
        lvlViews = listOf("lvlMaster", "lvlInput", "lvlSpl").map { t -> TextView(this).apply { tag = t; setTextColor(Color.WHITE); textSize = 18f; typeface = Typeface.MONOSPACE; setPadding(0, 4, 0, 4) }.also { box.addView(it) } }
        duckSection(box)
        loudSection(box)
        showLevels()
    }
    // ---- DUCKER · VOICE OVER MUSIC (see [PhoneDucker]): the CH inputs key, the decks go down
    internal fun duckRoles(): IntArray = PhoneDucker.roles(INPUTS, (0 until DECKS).map { deckStrip(it) }, STRIPS)
    private var duckNow: TextView? = null
    private fun duckSection(box: LinearLayout) {
        val p = prefs(); sectionTitle(box, getString(R.string.lm_duck_title))
        box.addView(ConsoleUi.moreLine(TextView(this).apply { text = getString(R.string.lm_duck_help); setTextColor(dim); textSize = 11f; setPadding(0, 0, 0, 6) }))
        box.addView(PadButton(this, getString(if (PhoneDucker.load(p).on) R.string.lm_duck_on else R.string.lm_duck_off), ConsoleUi.GREEN, 12f).apply { on = PhoneDucker.load(p).on; contentDescription = "duckToggle"
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 84)
            setOnClickListener { val v = PhoneDucker.load(p).let { it.copy(on = !it.on) }; PhoneDucker.save(p, v); PhoneDucker.apply(engine, v, duckRoles()); on = v.on; text = getString(if (v.on) R.string.lm_duck_on else R.string.lm_duck_off) } })
        for ((k, from, to) in PhoneDucker.controls) {
            val label = TextView(this).apply { setTextColor(Color.WHITE); textSize = 12f }
            fun show(x: Double) { label.text = getString(when (k) { "thresholdDb" -> R.string.lm_duck_thresholdDb; "depthDb" -> R.string.lm_duck_depthDb; "attackMs" -> R.string.lm_duck_attackMs; "holdMs" -> R.string.lm_duck_holdMs; "releaseMs" -> R.string.lm_duck_releaseMs; else -> R.string.lm_duck_liftDb }, x) }
            val now = PhoneDucker.get(PhoneDucker.load(p), k); show(now); box.addView(label)
            box.addView(SeekBar(this).apply { contentDescription = "duck_$k"; max = 1000; progress = ((now - from) / (to - from) * 1000).toInt()
                setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                    override fun onProgressChanged(sb: SeekBar, v: Int, user: Boolean) { if (!user) return; val x = from + (to - from) * v / 1000.0; val nv = PhoneDucker.with(PhoneDucker.load(p), k, x); PhoneDucker.save(p, nv); PhoneDucker.apply(engine, nv, duckRoles()); show(PhoneDucker.get(nv, k)) }
                    override fun onStartTrackingTouch(sb: SeekBar) {}; override fun onStopTrackingTouch(sb: SeekBar) {} }) })
        }
        duckNow = TextView(this).apply { tag = "duckNow"; setTextColor(cyan); textSize = 14f; typeface = Typeface.MONOSPACE; setPadding(0, 4, 0, 8) }.also { box.addView(it) }
    }
    // ---- LOUDNESS MANAGER (see [PhoneLoudness]): AUTO FADER and AUTO ON/OFF per channel, the master target
    internal val riders = HashMap<Int, PhoneLoudness.Rider>()
    internal val lmOffset = HashMap<Int, Double>()
    internal val masterRider = PhoneLoudness.MasterRider()
    private var loudNow: TextView? = null
    private val loudKeys = HashMap<String, PadButton>()
    private fun lmTouch(ch: Int) { val r = riders[ch] ?: return; if (!PhoneLoudness.rideOn(prefs(), ch)) return; r.touch(); lmOffset[ch] = r.gateDb }
    /** one meter tick: every managed channel's ride / on-off from its input peak (before the fader), the master target from the master's peak */
    internal fun loudTick(dt: Double, inPeaks: FloatArray? = runCatching { engine?.inputPeaks() }.getOrNull(), masterPeak: Double? = null) {
        val p = prefs(); val v = PhoneLoudness.load(p)
        for (ch in dcaChannels()) {
            val ride = PhoneLoudness.rideOn(p, ch); val gate = PhoneLoudness.gateOn(p, ch)
            if (!ride && !gate && (lmOffset[ch] ?: 0.0) == 0.0) { riders.remove(ch); continue }
            val r = riders.getOrPut(ch) { PhoneLoudness.Rider() }
            val pk = inPeaks?.let { a -> chStrips(ch).maxOf { a.getOrElse(it) { 0f } }.toDouble() } ?: 0.0
            r.feed(pk, dt); val (db, mu) = channelLevel(p, ch)
            val off = r.step(dt, db, mu, ride, gate, v)
            if (lmOffset[ch] == null || kotlin.math.abs(off - (lmOffset[ch] ?: 0.0)) > 0.01) {
                lmOffset[ch] = off; applyLevel(engine, ch)
                val user = if (ch >= 100) p.getFloat("deckDb${ch - 100}", 0f).toDouble() else p.getFloat("db$ch", 0f).toDouble()
                faders[ch]?.progress = (com.amfb.amixos.remote.DaemonClient.dbToPos(if (user <= -60) -120.0 else minOf(PhoneLoudness.MAX_DB, user + r.rideDb)) * 1000).toInt()   // the fader moves with the ride
            }
        }
        val mp = masterPeak ?: loop?.lastPeaks?.let { maxOf(it.getOrElse(STRIPS) { 0f }, it.getOrElse(STRIPS + 1) { 0f }).toDouble() } ?: 0.0
        val before = masterRider.gainDb; val g = masterRider.step(mp, dt, v)
        if (kotlin.math.abs(g - before) > 0.005 || (!v.masterOn && before != 0.0)) engine?.setMaster(masterOut(p, g))
    }
    private fun loudSection(box: LinearLayout) {
        val p = prefs(); sectionTitle(box, getString(R.string.lm_loud_title)); loudKeys.clear()
        box.addView(ConsoleUi.moreLine(TextView(this).apply { text = getString(R.string.lm_loud_help); setTextColor(dim); textSize = 11f; setPadding(0, 0, 0, 6) }))
        box.addView(PadButton(this, getString(if (PhoneLoudness.load(p).masterOn) R.string.lm_loud_master_on else R.string.lm_loud_master_off), ConsoleUi.GREEN, 12f).apply { on = PhoneLoudness.load(p).masterOn; contentDescription = "loudMaster"
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 84)
            setOnClickListener { val nv = PhoneLoudness.load(p).let { it.copy(masterOn = !it.masterOn) }; PhoneLoudness.save(p, nv); if (nv.masterOn && !p.getBoolean("limiter", true)) { p.edit().putBoolean("limiter", true).apply(); fxModel(-1).set(FxPlus.LIMIT.onIndex, 1.0) }   // the limiter is the safety
                on = nv.masterOn; text = getString(if (nv.masterOn) R.string.lm_loud_master_on else R.string.lm_loud_master_off) } })
        val presets = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; setPadding(0, 6, 0, 6) }
        for ((name, t) in PhoneLoudness.presets) presets.addView(PadButton(this, getString(R.string.lm_loud_preset, name, t), cyan, 10f).apply { contentDescription = "loudPreset_$name"; on = PhoneLoudness.load(p).masterTarget == t
            layoutParams = LinearLayout.LayoutParams(0, 76, 1f).apply { setMargins(0, 0, 6, 0) }
            setOnClickListener { PhoneLoudness.save(p, PhoneLoudness.load(p).copy(masterTarget = t)); for ((k, b) in loudKeys) if (k.startsWith("preset_")) b.on = k == "preset_$name" } }.also { loudKeys["preset_$name"] = it })
        box.addView(presets)
        val all = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; setPadding(0, 0, 0, 6) }
        for ((k, t) in listOf("ride" to R.string.lm_loud_all_ride, "gate" to R.string.lm_loud_all_gate)) all.addView(PadButton(this, getString(t), if (k == "ride") cyan else ConsoleUi.AMBER, 11f).apply { contentDescription = "loudAll_$k"
            on = dcaChannels().all { if (k == "ride") PhoneLoudness.rideOn(p, it) else PhoneLoudness.gateOn(p, it) }
            layoutParams = LinearLayout.LayoutParams(0, 80, 1f).apply { setMargins(0, 0, 6, 0) }
            setOnClickListener { val nv = !on; for (ch in dcaChannels()) { if (k == "ride") PhoneLoudness.setRide(p, ch, nv) else PhoneLoudness.setGate(p, ch, nv); loudKeys["${k}_$ch"]?.on = nv }; on = nv } })
        box.addView(all)
        for ((k, from, to) in PhoneLoudness.controls) {
            val label = TextView(this).apply { setTextColor(Color.WHITE); textSize = 12f }
            fun show(x: Double) { label.text = getString(when (k) { "target" -> R.string.lm_loud_target; "rangeDb" -> R.string.lm_loud_rangeDb; "gateDb" -> R.string.lm_loud_gateDb; else -> R.string.lm_loud_holdS }, x) }
            val now = PhoneLoudness.get(PhoneLoudness.load(p), k); show(now); box.addView(label)
            box.addView(SeekBar(this).apply { contentDescription = "loud_$k"; max = 1000; progress = ((now - from) / (to - from) * 1000).toInt()
                setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                    override fun onProgressChanged(sb: SeekBar, v: Int, user: Boolean) { if (!user) return; val x = from + (to - from) * v / 1000.0; val nv = PhoneLoudness.with(PhoneLoudness.load(p), k, x); PhoneLoudness.save(p, nv); show(PhoneLoudness.get(nv, k)) }
                    override fun onStartTrackingTouch(sb: SeekBar) {}; override fun onStopTrackingTouch(sb: SeekBar) {} }) })
        }
        for (ch in dcaChannels()) {
            val row = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL; setPadding(0, 2, 0, 2) }
            row.addView(TextView(this).apply { text = chName(ch); setTextColor(Color.WHITE); textSize = 11f; layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1.2f) })
            for ((k, t) in listOf("ride" to R.string.lm_loud_ride, "gate" to R.string.lm_loud_gate)) row.addView(PadButton(this, getString(t), if (k == "ride") cyan else ConsoleUi.AMBER, 10f).apply { contentDescription = "loud_${k}_$ch"
                on = if (k == "ride") PhoneLoudness.rideOn(p, ch) else PhoneLoudness.gateOn(p, ch); layoutParams = LinearLayout.LayoutParams(0, 70, 1f).apply { setMargins(4, 0, 0, 0) }
                setOnClickListener { val nv = !on; if (k == "ride") PhoneLoudness.setRide(p, ch, nv) else PhoneLoudness.setGate(p, ch, nv); on = nv } }.also { loudKeys["${k}_$ch"] = it })
            box.addView(row)
        }
        loudNow = TextView(this).apply { tag = "loudNow"; setTextColor(cyan); textSize = 14f; typeface = Typeface.MONOSPACE; setPadding(0, 4, 0, 8) }.also { box.addView(it) }
    }
    private fun tuneTone() { tone?.gen?.let { g -> synchronized(g) { g.kind = toneKind; g.levelDb = toneDb } } }
    /** TONE ON / OFF; true = it is now on. It needs the running mixer and DECK D free. */
    internal fun toggleTone(status: TextView): Boolean {
        if (tone?.on == true) { stopTone(); status.text = ""; return false }
        val e = engine; if (e == null || loop == null) { status.text = getString(R.string.lm_tone_need_start); return false }
        if (decks.getOrNull(MixerTools.TONE_DECK)?.playing == true) { status.text = getString(R.string.lm_tone_deck_busy, deckName(MixerTools.TONE_DECK)); return false }
        val t = tone ?: MixerTools.ToneFeeder(e, MixerTools.TONE_DECK, deckStrip(MixerTools.TONE_DECK), ::mixRate).also { tone = it }
        tuneTone(); t.start(); status.text = ""; return true
    }
    private fun stopTone() { tone?.stop() }
    private fun showLevels() { if (lvlViews.size < 3) return; val l = loop; val pk = l?.lastPeaks; val inPk = l?.lastInPeaks?.getOrNull(0) ?: 0f
        val master = pk?.let { maxOf(it.getOrElse(STRIPS) { 0f }, it.getOrElse(STRIPS + 1) { 0f }) } ?: 0f
        lvlViews[0].text = getString(R.string.lm_level_master, MixerTools.fmt(MixerTools.dbfs(master), "dBFS"))
        lvlViews[1].text = getString(R.string.lm_level_input, MixerTools.fmt(MixerTools.dbfs(inPk), "dBFS"))
        lvlViews[2].text = getString(R.string.lm_level_spl, MixerTools.fmt(MixerTools.spl(inPk, prefs().getInt("splCal", 120)), "dB SPL"))
        duckNow?.text = getString(R.string.lm_duck_now, PhoneDucker.reductionDb(engine, PhoneDucker.load(prefs())))
        loudNow?.text = getString(R.string.lm_loud_now, MixerTools.fmt(masterRider.shortTerm, "").trim(), masterRider.gainDb) }

    private fun deckStripView(d: Int): View {
        val p = prefs(); val color = ConsoleUi.palette[(d + 3) % ConsoleUi.palette.size]; val l = deckStrip(d)
        val col = ConsoleUi.strip(this, color, 0, false).apply { layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1f).apply { setMargins(4, 0, 4, 0) } }
        col.addView(TextView(this).apply { text = getString(R.string.lm_deck, deckName(d)); setTextColor(Color.WHITE); textSize = 14f; setTypeface(null, Typeface.BOLD); gravity = Gravity.CENTER })
        col.addView(infoHeader(100 + d))   // 1.27: the INFO header in place of the old sub-title
        if (FaderSources.isSpotify(FaderSources.bound(p, 100 + d))) col.addView(spotifyTransport(100 + d))
        col.addView(key(PadButton(this, fxLabel(l), ConsoleUi.VIOLET, 12f)).apply { on = rack(l).any { it.isNotEmpty() }; layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, keyH()).apply { setMargins(6, 4, 6, 4) }
            setOnClickListener { showRack(l) } }.also { fxBtns[l] = it })   // the deck's own rack: the same effects on its left and its right
        col.addView(key(eqKey(100 + d)).apply { layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, keyH()).apply { setMargins(6, 4, 6, 4) } })
        col.addView(key(PadButton(this, getString(R.string.lm_mute), ConsoleUi.RED, 12f)).apply { on = p.getBoolean("deckMute$d", false); layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, keyH()).apply { setMargins(6, 4, 6, 4) }
            contentDescription = "deckMute_$d"; setOnClickListener { val v = !p.getBoolean("deckMute$d", false); p.edit().putBoolean("deckMute$d", v).apply(); applyLevel(engine, 100 + d); on = v } })
        col.addView(key(soloKeyView(100 + d)).apply { layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, keyH()).apply { setMargins(6, 4, 6, 4) } })
        col.addView(key(fxPlusKey(100 + d)).apply { layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, keyH()).apply { setMargins(6, 4, 6, 4) } })
        pairKeys(col)
        val readout = ConsoleUi.dbReadout(this); fun show(db: Double) { readout.text = com.amfb.amixos.remote.DaemonClient.fmtDb(db) }
        val db0 = p.getFloat("deckDb$d", 0f).toDouble(); show(if (db0 <= -60) -120.0 else db0)
        col.addView(FaderView(this, color).apply { progress = (com.amfb.amixos.remote.DaemonClient.dbToPos(if (db0 <= -60) -120.0 else db0) * 1000).toInt()
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f)
            onMove = { pos -> val db = com.amfb.amixos.remote.DaemonClient.posToDb(pos / 1000.0); val set = if (db <= -60) -60.0 else db; val was = p.getFloat("deckDb$d", 0f).toDouble(); p.edit().putFloat("deckDb$d", set.toFloat()).apply(); faderStart(100 + d, FaderSources.action(was, set))
                val sp = FaderSources.bound(p, 100 + d); if (FaderSources.isSpotify(sp) && spotifyBlocked(sp)) spotifyVolume(set); show(db); lmTouch(100 + d); applyLevel(engine, 100 + d) } }.also { faders[100 + d] = it })
        col.addView(readout); return col
    }

    // ---- MASTER RECORDER: the master as it is heard, to FLAC 24-bit in the recorder's folder (TOOLS → RECORDER lists it)
    internal fun spotifyOnStrip() = (100 until 100 + DECKS).any { FaderSources.isSpotify(FaderSources.bound(prefs(), it)) }
    private fun toggleRec() { if (recWriter != null) stopRec() else startRec() }
    private fun startRec() {
        val e = engine ?: return
        if (spotifyOnStrip()) { status.text = getString(R.string.lm_sp_no_rec); return }   // SPOTIFY is live only, captured or not
        if (AppCapture.running && (100 until 100 + DECKS).any { FaderSources.isYoutube(FaderSources.bound(prefs(), it)) }) { status.text = getString(R.string.lm_yt_no_rec); return }   // YOUTUBE is live only
        if (loop == null) startAudio()
        val dir = java.io.File(getExternalFilesDir(null) ?: filesDir, "recordings").apply { mkdirs() }
        val f = java.io.File(dir, "mix_" + java.text.SimpleDateFormat("yyyy-MM-dd_HH-mm-ss", java.util.Locale.US).format(java.util.Date()) + ".flac")
        val rateNow = mixRate().toInt(); val w = runCatching { HiRes.open(f.path, 2, rateNow, "flac24", "tpdf") }.getOrNull()
        if (w == null) { status.text = getString(R.string.rec_cannot_write, runCatching { HiRes.lastError() }.getOrDefault("")); return }
        recWriter = w; recFile = f; e.recArm(true)
        if (prefs().getBoolean("multitrack", false)) startMultitrack(e, dir, f.nameWithoutExtension, rateNow)
        recThread = kotlin.concurrent.thread(name = "amix-master-rec", isDaemon = true) { val buf = FloatArray(2 * 4096)
            while (recWriter != null) { val n = e.recPop(buf, 4096); if (n > 0) recWriter?.write(buf, n) else Thread.sleep(10) } }
        recBtn.text = getString(R.string.lm_rec_stop); recBtn.on = true; window.addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
    }
    private fun stopRec() {
        val w = recWriter ?: return; engine?.recArm(false); recWriter = null; recThread?.join(1000); recThread = null; val tracks = stopMultitrack()
        val buf = FloatArray(2 * 4096); engine?.let { e -> while (true) { val n = e.recPop(buf, 4096); if (n <= 0) break; w.write(buf, n) } }   // what is left
        val dropped = engine?.recDropped() ?: 0L; w.finish()
        if (::recBtn.isInitialized) { recBtn.text = getString(R.string.lm_rec); recBtn.on = false }; window.clearFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        status.text = getString(R.string.lm_rec_saved, recFile?.name.orEmpty()) + (if (tracks > 0) " · " + getString(R.string.lm_multi_saved, tracks) else "") + if (dropped > 0) " · " + getString(R.string.lm_rec_dropped, dropped) else ""
    }
    private fun startMultitrack(e: Engine, dir: java.io.File, base: String, rate: Int) {
        val ws = trackPlan(inChannels()).mapNotNull { (strips, name) -> runCatching { HiRes.open(java.io.File(dir, base + "_" + name + ".flac").path, strips.size, rate, "flac24", "tpdf") }.getOrNull()?.let { strips to it } }
        if (ws.isEmpty()) return
        multiWriters = ws; e.multiArm(true)
        multiThread = kotlin.concurrent.thread(name = "amix-multitrack", isDaemon = true) {
            android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_BACKGROUND)   // the tracks are written at low priority: the sound never waits for them
            val n = STRIPS; val buf = FloatArray(n * 4096); val one = FloatArray(2 * 4096)
            fun drain(): Int { val got = e.multiPop(buf, n, 4096); if (got > 0) for ((strips, w) in multiWriters) { val c = strips.size
                for (i in 0 until got) for (k in 0 until c) one[i * c + k] = buf[i * n + strips[k]]
                w.write(one, got) }; return got }
            while (multiWriters.isNotEmpty()) { if (drain() <= 0) Thread.sleep(10) }
        }
    }
    private fun stopMultitrack(): Int {
        val ws = multiWriters; if (ws.isEmpty()) return 0
        engine?.multiArm(false); val t = multiThread; multiWriters = emptyList(); t?.join(1000); multiThread = null
        engine?.let { e -> val n = STRIPS; val buf = FloatArray(n * 4096); val one = FloatArray(2 * 4096)
            while (true) { val got = e.multiPop(buf, n, 4096); if (got <= 0) break; for ((strips, w) in ws) { val c = strips.size; for (i in 0 until got) for (k in 0 until c) one[i * c + k] = buf[i * n + strips[k]]; w.write(one, got) } } }
        ws.forEach { it.second.finish() }; return ws.size
    }
}
