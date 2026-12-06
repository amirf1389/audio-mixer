package com.amfb.amixos

import android.content.SharedPreferences

/** QUICK CHAINS of the phone's own mixer: one tap fills a channel's insert rack with a ready chain of AmF X1 effects (and their
 *  settings), instead of picking four effects one by one. A chain replaces what the rack held. Used on the mixer itself and from the
 *  THIS PHONE section of HOME. The lists are pure (tested without a phone); the kinds are the engine's own rack effects. */
object LocalChains {
    /** one effect of a chain: its kind and the knobs that differ from the effect's own start values (0 .. 1) */
    data class Fx(val kind: String, val params: Map<String, Double> = emptyMap())
    data class Chain(val id: String, val glyph: String, val title: String, val sub: String, val slots: List<Fx>)

    val chains: List<Chain> = listOf(
        Chain("voice", "🎤", "VOICE", "Speech that stays clear and even: noise off, level held, sharp S softened", listOf(Fx("clean"), Fx("rider"), Fx("deesser"))),
        Chain("podcast", "🎧", "PODCAST", "A close, steady voice: noise off, level held, gentle levelling, a little air", listOf(Fx("clean"), Fx("rider"), Fx("opto"), Fx("exciter"))),
        Chain("stream", "📡", "LIVE STREAM", "For a phone stream: noise off, level held, glued and loud without clipping", listOf(Fx("clean"), Fx("rider"), Fx("glue"), Fx("maximizer"))),
        Chain("karaoke", "🎶", "KARAOKE", "A singing voice with a bounce and a hall around it",
            listOf(Fx("rider"), Fx("doubler"), Fx("pingpong", mapOf("left" to 0.1351, "right" to 0.2095, "feedback" to 0.35, "tone" to 0.5, "spread" to 1.0, "lowcut" to 0.3)), Fx("hall"))),   // 220 ms left, 330 ms right
        Chain("singer", "🎙", "SINGER", "A lead vocal: S softened, levelled, a room, a little air", listOf(Fx("deesser"), Fx("opto"), Fx("room"), Fx("exciter"))),
        Chain("autoeq", "🎚", "AUTO EQ", "The voice is shaped towards a clear target while you speak or sing; then the level held", listOf(Fx("automiceq", mapOf("target" to 0.25, "amount" to 0.7, "range" to 0.5, "speed" to 0.5)), Fx("rider"))),
        Chain("nopeaks", "⚡", "NO PEAKS", "Clicks, pops and hits taken out, the rest of the sound untouched; then the level held", listOf(Fx("peakremover", mapOf("sens" to 0.5, "amount" to 0.5, "release" to 0.2, "listen" to 0.0)), Fx("rider"))),
        // MIC PACK (1.27.3.15)
        Chain("broadcast", "📻", "BROADCAST", "Radio voice: noise off, level held, smooth levelling, S softened", listOf(Fx("clean"), Fx("rider"), Fx("opto"), Fx("deesser"))),
        Chain("gaming", "🎮", "GAMING MIC", "Headset mic for games: feedback held off, noise off, glued, S softened", listOf(Fx("antifeedback"), Fx("clean"), Fx("glue"), Fx("deesser"))),
        Chain("noisyroom", "🌫", "NOISY ROOM", "Hiss and room noise taken down, then the voice cleaned and held", listOf(Fx("dehiss"), Fx("clean"), Fx("rider"), Fx("deesser"))),
        Chain("meeting", "💼", "MEETING / CALL", "A clear call voice: noise off, shaped towards a clear target, level held", listOf(Fx("clean"), Fx("automiceq", mapOf("target" to 0.25, "amount" to 0.6, "range" to 0.5, "speed" to 0.5)), Fx("rider"))),
        Chain("deepradio", "🎙", "DEEP RADIO", "A big close voice: noise off, thick levelling, a little air, loud", listOf(Fx("clean"), Fx("opto"), Fx("exciter"), Fx("maximizer"))),
        Chain("asmr", "🤫", "SOFT / ASMR", "A quiet close voice: hiss off, gentle levelling, a little air", listOf(Fx("dehiss"), Fx("opto"), Fx("exciter"))),
        // MOVIE SCENES
        Chain("moviedialog", "🎬", "MOVIE DIALOGUE", "Films and series: voices brought forward, levels held, no sudden peaks", listOf(Fx("multiband"), Fx("rider"), Fx("maximizer"))),
        Chain("movienight", "🌙", "MOVIE NIGHT", "Late-night films: loud scenes held down, quiet speech lifted", listOf(Fx("multiband"), Fx("glue"), Fx("rider"), Fx("maximizer"))),
        Chain("cinema", "🍿", "CINEMA ROOM", "A big room sound: deeper low end, wider stereo, a room around it", listOf(Fx("subsynth"), Fx("imager"), Fx("room"))),
        // MUSIC APPS (APPS AUDIO / the embedded players): a listening sound per service, levels matched (each service plays at its own loudness)
        Chain("spotify", "🟢", "SPOTIFY", "Spotify's -14 LUFS music: a touch of low end and air, peaks held", listOf(Fx("wshape"), Fx("rider"), Fx("maximizer"))),
        Chain("youtube", "▶", "YOUTUBE", "Mixed loudness and older uploads: levels evened out, a little sparkle, peaks held", listOf(Fx("rider"), Fx("multiband"), Fx("exciter"), Fx("maximizer"))),
        Chain("tidal", "🌊", "TIDAL / HI-RES", "Hi-res and lossless: kept clean and open, only a light level hold", listOf(Fx("rider"), Fx("imager"))),
        Chain("applemusic", "🍎", "APPLE MUSIC", "Apple's -16 LUFS music: brought up to the others, warm low end, peaks held", listOf(Fx("rider"), Fx("subsynth"), Fx("maximizer"))),
        // MONITOR (OUTPUT AUTO-DETECT puts these on the MASTER when the phone's output changes)
        Chain("mon_headphones", "🎧", "HEADPHONES", "Wired headphones: tuned flat, your ears protected from sudden loud peaks", listOf(Fx("isoeq"), Fx("protect"))),
        Chain("mon_bt", "🅱", "BLUETOOTH", "Bluetooth earbuds or headphones: levels held, ears protected (Bluetooth adds its own delay)", listOf(Fx("isoeq"), Fx("rider"), Fx("protect"))),
        Chain("mon_speaker", "📱", "PHONE SPEAKER", "The phone's own speaker: lows it cannot play taken out of the way, louder and clearer", listOf(Fx("multiband"), Fx("maximizer"))),
        Chain("clear", "∅", "EMPTY RACK", "Takes every effect off the channel", emptyList()))

    fun byId(id: String): Chain? = chains.firstOrNull { it.id == id }
    /** the rack as the mixer keeps it: one entry per slot, "kind" or "", joined with | ([max] slots; a longer chain is cut) */
    fun rackString(c: Chain, max: Int): String = (c.slots.map { it.kind } + List(max) { "" }).take(max).joinToString("|")
    /** a slot's knobs as the mixer keeps them: id=value;id=value */
    fun paramString(f: Fx): String = f.params.entries.joinToString(";") { it.key + "=" + String.format(java.util.Locale.US, "%.4f", it.value.coerceIn(0.0, 1.0)) }

    /** writes the chain into the saved rack of [strip] (0 = CH 1 ...), replacing what was there; the mixer loads it when it opens */
    fun save(prefs: SharedPreferences, strip: Int, c: Chain, max: Int) {
        val e = prefs.edit().putString(LocalMixerActivity.rackKey(strip), rackString(c, max))
        for (slot in 0 until max) { val f = c.slots.getOrNull(slot); if (f == null || f.params.isEmpty()) e.remove(LocalMixerActivity.paramKey(strip, slot)) else e.putString(LocalMixerActivity.paramKey(strip, slot), paramString(f)) }
        e.putString("chain$strip", c.id).apply()
    }
    /** the chain a strip was given last ("" = none, or the rack was changed by hand since) */
    fun current(prefs: SharedPreferences, strip: Int): String {
        val id = prefs.getString("chain$strip", "").orEmpty(); val c = byId(id) ?: return ""
        return if (prefs.getString(LocalMixerActivity.rackKey(strip), "").orEmpty().split('|').filter { it.isNotEmpty() } == c.slots.map { it.kind }) id else ""
    }

    /** OUTPUT AUTO-DETECT: the monitor chain for an Android output type (AudioDeviceInfo.TYPE_*), null = leave the master as it is */
    fun monitorFor(type: Int): Chain? = when (type) {
        android.media.AudioDeviceInfo.TYPE_WIRED_HEADPHONES, android.media.AudioDeviceInfo.TYPE_WIRED_HEADSET, 22 /* USB_HEADSET */ -> byId("mon_headphones")
        android.media.AudioDeviceInfo.TYPE_BLUETOOTH_A2DP, android.media.AudioDeviceInfo.TYPE_BLUETOOTH_SCO, 26 /* BLE_HEADSET */, 27 /* BLE_SPEAKER */ -> byId("mon_bt")
        android.media.AudioDeviceInfo.TYPE_BUILTIN_SPEAKER -> byId("mon_speaker")
        else -> null }
}
