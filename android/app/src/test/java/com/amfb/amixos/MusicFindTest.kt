package com.amfb.amixos

import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner

@RunWith(RobolectricTestRunner::class)
class MusicFindTest {
    @Test fun everyServiceBuildsItsSearch() {
        val w = MusicFind.services.associate { it.id to it.web("Rosé new trick").toString() }
        assertEquals("https://open.spotify.com/search/Ros%C3%A9%20new%20trick", w["spotify"])
        assertEquals("https://music.apple.com/us/search?term=Ros%C3%A9%20new%20trick", w["apple"])
        assertEquals("https://music.youtube.com/search?q=Ros%C3%A9%20new%20trick", w["ytm"])
        assertEquals(5, MusicFind.services.size)
        assertEquals("spotify:search:a%20b", MusicFind.services[0].app("a b").toString())
    }
}
