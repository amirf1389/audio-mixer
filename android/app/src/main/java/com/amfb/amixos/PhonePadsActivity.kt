package com.amfb.amixos

import android.Manifest
import android.content.pm.PackageManager
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.media.AudioFormat
import android.media.AudioRecord
import android.media.MediaPlayer
import android.media.MediaRecorder
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.widget.Button
import android.widget.GridLayout
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.appcompat.app.AlertDialog
import java.io.File
import java.io.RandomAccessFile
import kotlin.concurrent.thread

/** RECORD PAD on the phone (as SAMPLES > RECORD PAD in AmF X1 on the computer): record the microphone straight onto one of 100 pads and
 *  tap the pad to play it as a sound effect. Up to 30 seconds a pad; recording a pad again replaces its take; long press a pad to rename
 *  or clear it. Takes are 48 kHz 16-bit mono WAV in the app's own folder (files/pad-recordings, no storage permission). Several pads can
 *  sound at once. */
class PhonePadsActivity : FitActivity() {
    companion object { const val MAX_PADS = 100; const val MAX_SECONDS = 30; const val RATE = 48000 }
    private val ui = Handler(Looper.getMainLooper())
    private val accent = Color.parseColor("#FFB590"); private val dim = Color.parseColor("#C2C7CF"); private val red = Color.parseColor("#EF4444")
    private lateinit var status: TextView; private lateinit var recBtn: Button; private lateinit var grid: GridLayout
    private var selected = 1; private var armed = false
    @Volatile private var recording = false; private var worker: Thread? = null; private var startedAt = 0L
    private val players = ArrayList<MediaPlayer>()
    private fun folder() = File(filesDir, "pad-recordings").apply { mkdirs() }
    private fun fileOf(n: Int) = File(folder(), String.format("pad-%03d.wav", n))
    private fun names() = getSharedPreferences("phone_pads", MODE_PRIVATE)
    private fun nameOf(n: Int) = names().getString("name$n", null) ?: "PAD $n"

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val root = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(24, 24, 24, 32) }
        root.addView(TextView(this).apply { text = "RECORD PAD"; setTextColor(accent); textSize = 14f; setTypeface(null, Typeface.BOLD) })
        root.addView(TextView(this).apply { text = "Pick a pad, press ● REC, make the sound, press ■ STOP. Tap a pad to play it. Long press: rename or clear. 100 pads, up to $MAX_SECONDS s each."; setTextColor(dim); textSize = 12f; setPadding(0, 4, 0, 12) })
        val bar = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        recBtn = Button(this).apply { text = "● REC"; setTextColor(red); setOnClickListener { if (recording) stopRec() else startRec() } }
        bar.addView(recBtn)
        bar.addView(Button(this).apply { text = "STOP ALL"; setOnClickListener { stopAll() } })
        bar.addView(Button(this).apply { text = if (armed) "TAP = PICK" else "TAP = PLAY"; setOnClickListener { armed = !armed; text = if (armed) "TAP = PICK" else "TAP = PLAY"; paint() } })
        root.addView(bar)
        status = TextView(this).apply { setTextColor(dim); textSize = 12f; setPadding(0, 8, 0, 8) }; root.addView(status)
        grid = GridLayout(this).apply { columnCount = 4 }; root.addView(grid)
        setContentView(ScrollView(this).apply { addView(root) })
        build(); paint()
    }

    private fun build() {
        val w = (resources.displayMetrics.widthPixels - 48) / 4
        for (n in 1..MAX_PADS) grid.addView(TextView(this).apply {
            tag = n; gravity = Gravity.CENTER; textSize = 11f; setTextColor(Color.WHITE); setPadding(6, 18, 6, 18)
            layoutParams = GridLayout.LayoutParams().apply { width = w - 8; height = w - 8; setMargins(4, 4, 4, 4) }
            setOnClickListener { tap(n) }
            setOnLongClickListener { edit(n); true }
        })
    }
    private fun paint() {
        var used = 0
        for (i in 0 until grid.childCount) { val v = grid.getChildAt(i) as TextView; val n = v.tag as Int; val has = fileOf(n).exists(); if (has) used++
            v.text = "$n\n${if (has) nameOf(n) else "empty"}"; v.alpha = if (has) 1f else 0.5f
            v.background = GradientDrawable().apply { cornerRadius = 14f; setColor(if (has) Color.parseColor("#2A2D35") else Color.parseColor("#17191E")); if (n == selected) setStroke(5, if (recording) red else accent) } }
        if (!recording) status.text = "Pad $selected selected · $used of $MAX_PADS pads recorded"
    }
    private fun tap(n: Int) {
        if (recording) return
        val f = fileOf(n)
        if (armed || !f.exists()) { selected = n; paint(); return }
        selected = n; paint(); play(f)
    }
    private fun play(f: File) {
        runCatching { val p = MediaPlayer(); p.setDataSource(f.path); p.setOnCompletionListener { it.release(); players.remove(it) }; p.prepare(); p.start(); players.add(p)
            while (players.size > 8) players.removeAt(0).run { runCatching { stop() }; release() } }
            .onFailure { status.text = "Could not play pad: ${it.message}" }
    }
    private fun stopAll() { for (p in players) runCatching { p.stop(); p.release() }; players.clear() }

    private fun startRec() {
        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) { requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO), 11); return }
        val min = AudioRecord.getMinBufferSize(RATE, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT)
        val rec = runCatching { AudioRecord(MediaRecorder.AudioSource.UNPROCESSED, RATE, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT, maxOf(min, 8192)) }.getOrNull()
            ?.takeIf { it.state == AudioRecord.STATE_INITIALIZED }
            ?: runCatching { AudioRecord(MediaRecorder.AudioSource.MIC, RATE, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT, maxOf(min, 8192)) }.getOrNull()
        if (rec == null || rec.state != AudioRecord.STATE_INITIALIZED) { status.text = "The microphone did not open"; return }
        stopAll(); val n = selected; val tmp = File(folder(), "pad-$n.tmp")
        recording = true; startedAt = System.currentTimeMillis(); recBtn.text = "■ STOP"; paint()
        worker = thread(name = "pad-rec") {
            val buf = ShortArray(2048); var frames = 0L; val limit = RATE.toLong() * MAX_SECONDS
            RandomAccessFile(tmp, "rw").use { out ->
                out.setLength(0); out.write(ByteArray(44)); rec.startRecording()
                val bytes = ByteArray(buf.size * 2)
                while (recording && frames < limit) { val r = rec.read(buf, 0, buf.size); if (r <= 0) continue
                    for (i in 0 until r) { bytes[2 * i] = (buf[i].toInt() and 0xFF).toByte(); bytes[2 * i + 1] = (buf[i].toInt() shr 8).toByte() }
                    out.write(bytes, 0, r * 2); frames += r }
                runCatching { rec.stop() }; rec.release()
                out.seek(0); out.write(wavHeader(frames))
            }
            ui.post { recording = false; recBtn.text = "● REC"
                if (frames < RATE / 20) { tmp.delete(); status.text = "Too short, nothing saved" }
                else { fileOf(n).delete(); tmp.renameTo(fileOf(n)); status.text = String.format("Pad %d recorded: %.1f s", n, frames / RATE.toDouble()) }
                paint(); ui.postDelayed({ if (!recording) paint() }, 2500) }
        }
        ticker.run()
    }
    private val ticker = object : Runnable { override fun run() { if (!recording) return; val s = (System.currentTimeMillis() - startedAt) / 1000.0
        status.text = String.format("● Recording pad %d … %.1f s of %d", selected, s, MAX_SECONDS); if (s >= MAX_SECONDS) stopRec() else ui.postDelayed(this, 100) } }
    private fun stopRec() { recording = false }

    private fun wavHeader(frames: Long): ByteArray {
        val data = frames * 2; val b = java.nio.ByteBuffer.allocate(44).order(java.nio.ByteOrder.LITTLE_ENDIAN)
        b.put("RIFF".toByteArray()); b.putInt((36 + data).toInt()); b.put("WAVE".toByteArray()); b.put("fmt ".toByteArray()); b.putInt(16)
        b.putShort(1); b.putShort(1); b.putInt(RATE); b.putInt(RATE * 2); b.putShort(2); b.putShort(16); b.put("data".toByteArray()); b.putInt(data.toInt())
        return b.array()
    }
    private fun edit(n: Int) {
        if (recording) return
        selected = n; paint()
        val input = android.widget.EditText(this).apply { setText(nameOf(n)); setSingleLine() }
        AlertDialog.Builder(this).setTitle("Pad $n").setView(input)
            .setPositiveButton("Save name") { _, _ -> names().edit().putString("name$n", input.text.toString().trim().take(24).ifEmpty { "PAD $n" }).apply(); paint() }
            .setNeutralButton("Clear pad") { _, _ -> fileOf(n).delete(); names().edit().remove("name$n").apply(); paint() }
            .setNegativeButton("Cancel", null).show()
    }
    override fun onRequestPermissionsResult(code: Int, p: Array<out String>, r: IntArray) {
        super.onRequestPermissionsResult(code, p, r)
        if (code == 11 && r.firstOrNull() == PackageManager.PERMISSION_GRANTED) startRec() else if (code == 11) status.text = "Microphone permission is needed to record a pad"
    }
    override fun onPause() { if (recording) stopRec(); super.onPause() }
    override fun onDestroy() { stopAll(); super.onDestroy() }
}
