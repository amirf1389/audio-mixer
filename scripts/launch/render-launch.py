#!/usr/bin/env python3
"""Render the beta launch video: render-launch.py LAUNCH_DIR SHOTS_DIR OUT.mp4 (called by make-launch-video.sh).

Reads LAUNCH_DIR/scenes.txt (same format as the tutorials: shot|x,y,w,h|narration, plus "#title" and "#lang"), speaks the
narration with espeak-ng in that language (offline), lays an original synthesized music bed under it (ducked while the voice
speaks), draws flat title cards in the SIMPLE look, highlights and captions, and writes captions.<lang>.srt + script.md.
"""
import os, sys, wave, subprocess, tempfile, textwrap, math
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ep, shots, out = sys.argv[1:4]
W, H, FPS, SR = 1920, 1080, 25, 48000
F = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'; FB = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
font = lambda n, b=False: ImageFont.truetype(FB if b else F, n)
BG, INK, MUTED, RED, AMBER = (18, 20, 24), (241, 245, 249), (148, 163, 184), (224, 52, 58), (232, 169, 58)

title, lang, scenes = 'AmF X1 Beta', 'id', []
for line in open(os.path.join(ep, 'scenes.txt'), encoding='utf-8'):
    line = line.strip()
    if line.startswith('#title'): title = line[6:].strip()
    elif line.startswith('#lang'): lang = line[5:].strip()
    elif line and not line.startswith('#'):
        shot, box, text = line.split('|', 2)
        scenes.append((shot, None if box.strip() == '-' else [int(v) for v in box.split(',')], text.strip()))
INTRO = 'AmF X1. Versi 1.0.1 Beta. Kini hadir di Indonesia.'
OUTRO = 'Ikuti beta-nya sekarang. Unduh, coba, dan kirim masukan Anda. Terima kasih.'
scenes = [('@intro', None, INTRO)] + scenes + [('@outro', None, OUTRO)]
SAY = [('AmF X1', 'A em ef eks satu'), ('1.0.1', 'satu titik nol titik satu'), ('Setup', 'setap'), ('podcast', 'podkas'), ('fader', 'feder')]
def spoken(t):
    for a, b in SAY: t = t.replace(a, b)
    return t
tmp = tempfile.mkdtemp()

def tts(text, path):
    try:
        subprocess.run(['espeak-ng', '-v', lang, '-s', '145', '-p', '45', '-w', path, spoken(text)], check=True, capture_output=True); return True
    except Exception: return False

def load(path):   # mono float at SR
    with wave.open(path) as w: r = w.getframerate(); x = np.frombuffer(w.readframes(w.getnframes()), '<i2') / 32768.0
    if r != SR: x = np.interp(np.arange(int(len(x) * SR / r)) * r / SR, np.arange(len(x)), x)
    return x

voice, timeline, t = [], [], 0.0
for i, (shot, box, text) in enumerate(scenes):
    p = os.path.join(tmp, f'{i}.wav'); x = load(p) if tts(text, p) else np.zeros(0)
    speech = len(x) / SR if len(x) else max(3.0, len(text) / 14)
    dur = round(speech + (1.6 if shot.startswith('@') else 1.1), 2)
    seg = np.zeros(int(dur * SR)); lead = int(0.45 * SR); seg[lead:lead + len(x)] = x[: len(seg) - lead]
    voice.append(seg); timeline.append((t, dur, shot, box, text)); t += dur
voice = np.concatenate(voice); total = t; N = len(voice); tt = np.arange(N) / SR

# ORIGINAL MUSIC BED: a warm four-chord pad (C - Am - F - G), a soft pulse and a light shaker, 100 BPM; ducked under the voice.
def midi(m): return 440 * 2 ** ((m - 69) / 12)
music = np.zeros((N, 2)); beat = 60 / 100; bar = 4 * beat
chords = [[48, 55, 60, 64, 67], [45, 52, 57, 60, 64], [41, 48, 53, 57, 60], [43, 50, 55, 59, 62]]
for k in range(int(total / bar) + 1):
    i0 = int(k * bar * SR); i1 = min(N, int((k + 1) * bar * SR) + int(0.3 * SR))
    if i0 >= N: break
    s = np.arange(i1 - i0) / SR; env = np.minimum(1, s / 0.6) * np.minimum(1, (s[-1] - s + 1e-3) / 0.5)
    for j, m in enumerate(chords[k % 4]):
        ph = np.random.default_rng(k * 7 + j).random() * 6.28
        tone = np.sin(2 * np.pi * midi(m) * s + ph) + 0.3 * np.sin(2 * np.pi * midi(m) * 2.003 * s) + 0.12 * np.sin(2 * np.pi * midi(m) * 3.01 * s)
        pan = (j - 2) * 0.25
        music[i0:i1, 0] += tone * env * 0.035 * (1 - pan); music[i0:i1, 1] += tone * env * 0.035 * (1 + pan)
    bassm = chords[k % 4][0] - 12; b = np.sin(2 * np.pi * midi(bassm) * s) * env * 0.08; music[i0:i1] += b[:, None]
rng = np.random.default_rng(11)
for q in range(int(total / beat)):
    i0 = int(q * beat * SR); s = np.arange(int(0.25 * SR)) / SR; i1 = min(N, i0 + len(s))
    if i0 >= N: break
    kick = np.sin(2 * np.pi * (48 + 70 * np.exp(-s * 30)) * s) * np.exp(-s * 14) * 0.16
    music[i0:i1] += kick[: i1 - i0, None]
    h0 = int((q + 0.5) * beat * SR); hs = np.arange(int(0.06 * SR)); h1 = min(N, h0 + len(hs))
    if h0 < N: sh = rng.standard_normal(len(hs)) * np.exp(-hs / SR * 60) * 0.025; music[h0:h1, 0] += sh[: h1 - h0] * 0.8; music[h0:h1, 1] += sh[: h1 - h0]
lvl = np.convolve(np.abs(voice), np.ones(int(0.12 * SR)) / int(0.12 * SR), 'same')
duck = 1 - 0.65 * np.clip(lvl / 0.04, 0, 1)
duck = np.convolve(duck, np.ones(int(0.25 * SR)) / int(0.25 * SR), 'same')
fade = np.minimum(1, tt / 1.5) * np.minimum(1, (total - tt) / 2.5)
mix = music * (duck * fade)[:, None] + voice[:, None] * 0.9
mix /= max(1.0, np.abs(mix).max() / 0.89)
with wave.open(os.path.join(tmp, 'mix.wav'), 'wb') as w:
    w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes((mix * 32767).astype('<i2').tobytes())

def ts(x): h, r = divmod(x, 3600); m, s = divmod(r, 60); return f'{int(h):02d}:{int(m):02d}:{int(s):02d},{int(round((s % 1) * 1000)) % 1000:03d}'
with open(os.path.join(ep, f'captions.{lang}.srt'), 'w', encoding='utf-8') as f:
    for k, (s0, d, _, _, txt) in enumerate(timeline, 1): f.write(f'{k}\n{ts(s0 + 0.3)} --> {ts(s0 + d - 0.1)}\n{txt}\n\n')
with open(os.path.join(ep, 'script.md'), 'w', encoding='utf-8') as f:
    f.write(f'# {title}\n\nGenerated by `scripts/launch/make-launch-video.sh` from `scenes.txt`. Footage: real offscreen screenshots of the console '
            f'in Bahasa Indonesia (`amixos --shots DIR --lang {lang}`), SIMPLE look. Voice: espeak-ng `{lang}` (offline). Music: original, synthesized in the renderer.\n\n'
            '| Time | Screen | Narration (Bahasa Indonesia) |\n|---|---|---|\n')
    for s0, d, shot, _, txt in timeline: f.write(f'| {int(s0)//60}:{int(s0)%60:02d} | {shot.lstrip("@")} | {txt} |\n')

def flag(d, x, y, w, h): d.rectangle([x, y, x + w, y + h // 2], fill=RED); d.rectangle([x, y + h // 2, x + w, y + h], fill=(250, 250, 250))
def card(kind):
    im = Image.new('RGB', (W, H), BG); d = ImageDraw.Draw(im)
    d.rounded_rectangle([140, 300, W - 140, 780], 24, fill=(22, 24, 28), outline=(44, 48, 56), width=2)
    flag(d, 200, 360, 72, 48)
    if kind == '@intro':
        d.text((300, 352), 'AmF X1', font=font(56, True), fill=INK)
        d.text((200, 450), '1.0.1 Beta', font=font(120, True), fill=AMBER)
        d.text((200, 620), 'Kini hadir di Indonesia', font=font(56), fill=INK)
        d.text((200, 700), 'Konsol mixer audio · tampilan baru yang lebih sederhana', font=font(32), fill=MUTED)
    else:
        d.text((300, 352), 'AmF X1 1.0.1 Beta', font=font(48, True), fill=INK)
        d.text((200, 460), 'Ikuti beta-nya sekarang', font=font(96, True), fill=AMBER)
        d.text((200, 610), 'Unduh, coba, dan kirim masukan Anda.', font=font(52), fill=INK)
        d.text((200, 700), 'AMFB Audio · Windows · macOS · Linux · Android', font=font(32), fill=MUTED)
    return im
cards = {'@intro': card('@intro'), '@outro': card('@outro')}
S = min(W / 1380, H / 860); OX = (W - 1380 * S) / 2
def base(shot):
    im = Image.new('RGB', (W, H), (8, 9, 12)); sc = Image.open(os.path.join(shots, shot + '.png')).convert('RGB')
    im.paste(sc.resize((int(1380 * S), H), Image.LANCZOS), (int(OX), 0)); return im
def caption(im, text):
    d = ImageDraw.Draw(im, 'RGBA'); lines = textwrap.wrap(text, 64); h = 34 + 54 * len(lines)
    d.rounded_rectangle([120, H - h - 40, W - 120, H - 24], 18, fill=(12, 14, 18, 225))
    for k, l in enumerate(lines): d.text((W // 2, H - h - 16 + 54 * k), l, font=font(42), fill=(255, 255, 255), anchor='mt')
    d.rounded_rectangle([24, 18, 420, 66], 12, fill=(12, 14, 18, 210)); flag(d, 40, 30, 36, 24)
    d.text((90, 42), 'AmF X1 · 1.0.1 Beta', font=font(26, True), fill=INK, anchor='lm')
ease = lambda x: 0.5 - 0.5 * math.cos(math.pi * min(1, max(0, x)))

enc = subprocess.Popen(['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', f'{W}x{H}', '-r', str(FPS), '-i', '-',
    '-i', os.path.join(tmp, 'mix.wav'), '-c:v', 'libx264', '-preset', 'medium', '-crf', '24', '-pix_fmt', 'yuv420p',
    '-c:a', 'aac', '-b:a', '160k', '-ar', '48000', '-shortest', '-movflags', '+faststart', out], stdin=subprocess.PIPE)
for s0, d, shot, box, text in timeline:
    n = int(round(d * FPS)); img = cards.get(shot) or base(shot)
    if box: bx, by, bw, bh = OX + box[0] * S, box[1] * S, box[2] * S, box[3] * S; cx, cy = bx + bw / 2, by + bh / 2
    zmax = 1.0 if not box else max(1.0, min(1.5, 0.55 * W / bw, 0.55 * H / bh))
    for f in range(n):
        t1 = f / FPS; a = ease(t1 / 1.2) if box else 0; z = 1 + (zmax - 1) * a
        if shot.startswith('@'):
            fr = img.copy(); fade = min(1, t1 / 0.6, (d - t1) / 0.6)
        else:
            if not box: z = 1 + 0.04 * t1 / d   # a slow push-in on full-page shots
            vw, vh = W / z, H / z
            x0 = min(max(W / 2 + ((cx if box else W / 2) - W / 2) * a - vw / 2, 0), W - vw); y0 = min(max(H / 2 + ((cy if box else H / 2) - H / 2) * a - vh / 2, 0), H - vh)
            fr = img.resize((W, H), Image.BILINEAR, box=(x0, y0, x0 + vw, y0 + vh)) if z > 1.001 else img.copy(); fade = min(1, t1 / 0.3, (d - t1) / 0.3)
            if box and t1 > 1.0:
                dr = ImageDraw.Draw(fr); X0, Y0 = (bx - x0) * z, (by - y0) * z; X1, Y1 = X0 + bw * z, Y0 + bh * z
                dr.rounded_rectangle([X0 - 8, Y0 - 8, X1 + 8, Y1 + 8], 12, outline=AMBER, width=int(5 + 2 * math.sin(t1 * 5)))
            caption(fr, text)
        if fade < 1: fr = Image.blend(Image.new('RGB', (W, H)), fr, max(0, fade))
        enc.stdin.write(fr.tobytes())
enc.stdin.close(); enc.wait(); sys.exit(enc.returncode)
