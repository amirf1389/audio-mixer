package com.amfb.amixos

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner

@RunWith(RobolectricTestRunner::class)
class SpotifyTest {
    @Test fun pkceChallengeMatchesRfc7636Example() {
        // RFC 7636 appendix B
        assertEquals("E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM", Spotify.challenge("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk"))
        val v = Spotify.verifier(); assertTrue(v.length in 43..128 && v.all { it.isLetterOrDigit() || it == '-' || it == '_' })
    }
    @Test fun parseKeepsOnlyValidIds() {
        val j = """{"tracks":{"items":[{"id":"4uLU6hMCjMI75M1A2tKUQC","name":"Song","artists":[{"name":"A"}],"album":{"name":"Al","images":[{"url":"https://i.scdn.co/image/x"}]}},
            {"id":"bad/../id","name":"X"}]},"albums":{"items":[{"id":"1DFixLWuPkv3KT3TnV35m3","name":"Alb","artists":[{"name":"B"}],"images":[]}]},
            "playlists":{"items":[null,{"id":"37i9dQZF1DXcBWIGoYBM5M","name":"Hits","owner":{"display_name":"Spotify"},"images":[]}]}}"""
        val r = Spotify.parse(j)
        assertEquals(listOf("track", "album", "playlist"), r.map { it.kind })
        assertEquals("https://open.spotify.com/track/4uLU6hMCjMI75M1A2tKUQC", r[0].web)
        assertEquals("spotify:playlist:37i9dQZF1DXcBWIGoYBM5M", r[2].uri)
        assertTrue(StreamLinks.parse(r[0].web) != null)   // the embedded player accepts the link
    }
}
