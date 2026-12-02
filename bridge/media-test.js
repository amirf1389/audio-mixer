'use strict';
// Media tests (collected by test.js): browser codec capability probe, MIME types and byte ranges, the /media/ endpoint, the MPEG-DASH parser.
const test = require('node:test');
const assert = require('node:assert');
const fs = require('node:fs'), os = require('node:os'), path = require('node:path');
const codecs = require('./codecs');
const mime = require('./mime');
const dash = require('./dash');
const fixture = n => fs.readFileSync(path.join(__dirname, 'fixtures', 'dash', n), 'utf8');

// A stand-in browser: which MSE types it takes, what decodingInfo answers, whether WebCodecs encodes H.264.
function fakeWindow({ mse = () => true, mca = () => ({ supported: true, smooth: true, powerEfficient: false }), enc = () => ({ supported: true }), noMse, noMca, noEnc } = {}) {
  const calls = [];
  const g = { navigator: {} };
  if (!noMse) g.MediaSource = { isTypeSupported: t => mse(t) };
  if (!noMca) g.navigator.mediaCapabilities = { decodingInfo: async cfg => { calls.push(cfg); return mca(cfg); } };
  if (!noEnc) g.VideoEncoder = { isConfigSupported: async cfg => { calls.push({ enc: cfg }); return enc(cfg); } };
  return { g, calls };
}

test('codecs: canPlayWithMse is null without MediaSource, else what isTypeSupported says', () => {
  assert.strictEqual(codecs.canPlayWithMse('audio/mp4; codecs="ec-3"', {}), null);
  const { g } = fakeWindow({ mse: t => t.includes('mp4a') });
  assert.strictEqual(codecs.canPlayWithMse('audio/mp4; codecs="mp4a.40.2"', g), true);
  assert.strictEqual(codecs.canPlayWithMse('audio/mp4; codecs="ec-3"', g), false);
  assert.strictEqual(codecs.canPlayWithMse('x', { MediaSource: { isTypeSupported() { throw new Error('bad'); } } }), false);
});

test('codecs: canPlayWithMca asks decodingInfo for media-source audio (spatial and channels for the Atmos checks)', async () => {
  assert.strictEqual(await codecs.canPlayWithMca('audio/mp4; codecs="ec-3"', false, null, { navigator: {} }), null);
  const { g, calls } = fakeWindow({ mca: cfg => ({ supported: !cfg.audio.spatialRendering, smooth: true, powerEfficient: true }) });
  assert.deepStrictEqual(await codecs.canPlayWithMca('audio/mp4; codecs="ec-3"', false, null, g), { supported: true, smooth: true, powerEfficient: true });
  assert.deepStrictEqual(calls[0], { type: 'media-source', audio: { contentType: 'audio/mp4; codecs="ec-3"', spatialRendering: false } });
  assert.deepStrictEqual(await codecs.canPlayWithMca('audio/mp4; codecs="ec-3"', true, 16, g), { supported: false, smooth: true, powerEfficient: true });
  assert.deepStrictEqual(calls[1], { type: 'media-source', audio: { contentType: 'audio/mp4; codecs="ec-3"', spatialRendering: true, channels: '16' } });
  const bad = { navigator: { mediaCapabilities: { decodingInfo: async () => { throw new TypeError('unsupported config'); } } } };
  assert.deepStrictEqual(await codecs.canPlayWithMca('audio/mp4; codecs="ac-4.02.01.03"', true, null, bad), { supported: false, smooth: false, powerEfficient: false });
});

test('codecs: the probe table covers audio, Dolby formats by plain name, H.264 / HEVC / VP9 / AV1 and the WebCodecs H.264 encoder', async () => {
  const ids = codecs.PROBES.map(p => p.id);
  assert.deepStrictEqual(ids, ['aac', 'opus', 'flac', 'mp3', 'ec3', 'ac4', 'ec3-atmos', 'ac4-atmos', 'h264-base', 'h264-high', 'hevc', 'vp9', 'av1', 'h264-enc']);
  assert.ok(codecs.PROBES.find(p => p.id === 'ec3').name === 'Dolby Digital Plus' && codecs.PROBES.find(p => p.id === 'ac4').name === 'Dolby AC-4');
  assert.ok(codecs.PROBES.every(p => !/[™®]/.test(p.name)));
  const { g, calls } = fakeWindow({ mse: t => !/hvc1|ac-4/.test(t), mca: cfg => ({ supported: !/hvc1|ac-4/.test((cfg.audio || cfg.video).contentType), smooth: true, powerEfficient: !!cfg.video }) });
  const rows = await codecs.probeAll(g);
  assert.strictEqual(rows.length, 14);
  const by = Object.fromEntries(rows.map(r => [r.id, r]));
  assert.strictEqual(by.aac.supported, true); assert.strictEqual(by.aac.mse, true);
  assert.strictEqual(by.ac4.supported, false); assert.strictEqual(by.hevc.mse, false);
  assert.strictEqual(by['h264-high'].powerEfficient, true);
  assert.deepStrictEqual(calls.find(c => c.audio && c.audio.spatialRendering && c.audio.channels), { type: 'media-source', audio: { contentType: 'audio/mp4; codecs="ec-3"', spatialRendering: true, channels: '16' } });
  assert.ok(calls.some(c => c.video && c.video.contentType === 'video/mp4; codecs="avc1.42E01E"' && c.video.width === 1280));
  assert.deepStrictEqual(by['h264-enc'], { id: 'h264-enc', kind: 'encode', name: 'H.264 encoding (browser WebCodecs)', type: 'avc1.42E01E', mse: null, supported: true, smooth: null, powerEfficient: null });
  assert.ok(calls.some(c => c.enc && c.enc.codec === 'avc1.42E01E'));
  // an old browser: no Media Capabilities, no WebCodecs -> MSE answers "supported", the rest is unknown (null)
  const old = await codecs.probeAll(fakeWindow({ noMca: true, noEnc: true, mse: t => /mp4a|avc1/.test(t) }).g);
  const ob = Object.fromEntries(old.map(r => [r.id, r]));
  assert.strictEqual(ob.aac.supported, true); assert.strictEqual(ob.ec3.supported, false); assert.strictEqual(ob.aac.smooth, null);
  assert.strictEqual(ob['h264-enc'].supported, null);
  const none = await codecs.probeAll({});
  assert.ok(none.every(r => r.supported === null && r.mse === null));
});

test('MIME: media extensions get their registered types; codecs only where the extension fixes them', () => {
  const t = mime.typeFor;
  assert.strictEqual(t('a.mp4'), 'video/mp4'); assert.strictEqual(t('A.M4V'), 'video/mp4'); assert.strictEqual(t('song.m4a'), 'audio/mp4');
  assert.strictEqual(t('show.mpd'), 'application/dash+xml'); assert.strictEqual(t('seg-00001.m4s'), 'video/iso.segment');
  assert.strictEqual(t('x.eac3'), 'audio/eac3'); assert.strictEqual(t('x.ec3'), 'audio/eac3'); assert.strictEqual(t('x.ac4'), 'audio/ac4'); assert.strictEqual(t('x.ac3'), 'audio/ac3');
  assert.strictEqual(t('x.flac'), 'audio/flac'); assert.strictEqual(t('x.ogg'), 'audio/ogg'); assert.strictEqual(t('x.opus'), 'audio/ogg; codecs=opus');
  assert.strictEqual(t('x.mp3'), 'audio/mpeg'); assert.strictEqual(t('x.webm'), 'video/webm'); assert.strictEqual(t('index.html'), 'text/html; charset=utf-8');
  assert.strictEqual(t('x.exe'), 'application/octet-stream'); assert.strictEqual(t(''), 'application/octet-stream');
  assert.strictEqual(mime.isMedia('a.mpd'), true); assert.strictEqual(mime.isMedia('a.js'), false);
});

test('MIME: byte ranges and the media folder resolver', () => {
  const r = mime.parseRange;
  assert.strictEqual(r(undefined, 100), null);
  assert.deepStrictEqual(r('bytes=0-9', 100), { start: 0, end: 9 });
  assert.deepStrictEqual(r('bytes=90-', 100), { start: 90, end: 99 });
  assert.deepStrictEqual(r('bytes=-10', 100), { start: 90, end: 99 });
  assert.deepStrictEqual(r('bytes=50-500', 100), { start: 50, end: 99 });
  assert.strictEqual(r('bytes=100-', 100), false); assert.strictEqual(r('bytes=9-1', 100), false); assert.strictEqual(r('bytes=-', 100), false); assert.strictEqual(r('items=1-2', 100), false);
  assert.strictEqual(r('bytes=0-1,5-6', 100), null);   // several ranges: the whole file
  const dir = path.join(os.tmpdir(), 'amfx-media');
  assert.strictEqual(mime.resolveMedia(dir, 'a/b.mp4'), path.join(dir, 'a', 'b.mp4'));
  for (const bad of ['.hidden/x.mp4', 'a/.x.mp4', 'notes.txt', 'a\0.mp4']) assert.strictEqual(mime.resolveMedia(dir, bad), null, bad);
  for (const up of ['../x.mp4', '../../etc/passwd.mp4', 'a/../../../y.mp4']) { const f = mime.resolveMedia(dir, up); assert.ok(f === null || f.startsWith(dir + path.sep), up); }   // clamped to the folder
  assert.strictEqual(mime.resolveMedia(null, 'a.mp4'), null);
});

test('bridge /media/: off without BRIDGE_MEDIA_DIR; Content-Type, 206 ranges, 416, no traversal or non-media files', async () => {
  const { server } = require('./server');
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'amfx-media-'));
  const bytes = Buffer.from(Array.from({ length: 100 }, (_, i) => i));
  fs.writeFileSync(path.join(tmp, 'clip.mp4'), bytes); fs.writeFileSync(path.join(tmp, 'show.mpd'), fixture('static-template.mpd')); fs.writeFileSync(path.join(tmp, 'notes.txt'), 'x');
  fs.writeFileSync(path.join(tmp, 'a.eac3'), 'x');
  const before = process.env.BRIDGE_MEDIA_DIR;
  await new Promise(r => server.listen(0, '127.0.0.1', r));
  const base = `http://127.0.0.1:${server.address().port}/media/`;
  try {
    delete process.env.BRIDGE_MEDIA_DIR;
    assert.strictEqual((await fetch(base + 'clip.mp4')).status, 404);
    process.env.BRIDGE_MEDIA_DIR = tmp;
    let res = await fetch(base + 'clip.mp4');
    assert.strictEqual(res.status, 200); assert.strictEqual(res.headers.get('content-type'), 'video/mp4'); assert.strictEqual(res.headers.get('accept-ranges'), 'bytes');
    assert.strictEqual(Buffer.from(await res.arrayBuffer()).length, 100);
    res = await fetch(base + 'clip.mp4', { headers: { Range: 'bytes=10-19' } });
    assert.strictEqual(res.status, 206); assert.strictEqual(res.headers.get('content-range'), 'bytes 10-19/100');
    assert.deepStrictEqual([...Buffer.from(await res.arrayBuffer())], [10, 11, 12, 13, 14, 15, 16, 17, 18, 19]);
    res = await fetch(base + 'clip.mp4', { headers: { Range: 'bytes=500-' } }); assert.strictEqual(res.status, 416); assert.strictEqual(res.headers.get('content-range'), 'bytes */100'); await res.arrayBuffer();
    res = await fetch(base + 'show.mpd'); assert.strictEqual(res.headers.get('content-type'), 'application/dash+xml'); assert.match(await res.text(), /<MPD/);
    res = await fetch(base + 'a.eac3'); assert.strictEqual(res.headers.get('content-type'), 'audio/eac3'); await res.arrayBuffer();
    res = await fetch(base + 'clip.mp4', { method: 'HEAD' }); assert.strictEqual(res.status, 200); assert.strictEqual(res.headers.get('content-length'), '100');
    for (const p of ['notes.txt', '..%2Fpackage.json', '..%2F..%2Fpackage.json', 'missing.mp4', '%E0%A4%A']) { const x = await fetch(base + p); assert.ok([400, 404].includes(x.status), p + ' ' + x.status); await x.arrayBuffer(); }
  } finally {
    if (before === undefined) delete process.env.BRIDGE_MEDIA_DIR; else process.env.BRIDGE_MEDIA_DIR = before;
    server.closeAllConnections(); server.close(); fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('DASH: ISO durations, template fill, the XML reader', () => {
  assert.strictEqual(dash.parseDuration('PT1H2M3.5S'), 3723.5); assert.strictEqual(dash.parseDuration('P1DT1S'), 86401); assert.strictEqual(dash.parseDuration('PT0S'), 0);
  assert.strictEqual(dash.parseDuration('bad'), null); assert.strictEqual(dash.parseDuration('P'), null); assert.strictEqual(dash.parseDuration('PT'), null);
  assert.strictEqual(dash.fillTemplate('$RepresentationID$/$Number%05d$-$Time$-$Bandwidth$$$.m4s', { id: 'v1', number: 7, time: 90000, bandwidth: 800 }), 'v1/00007-90000-800$.m4s');
  const x = dash.parseXml('<?xml version="1.0"?><!-- c --><a:Root x="1 &amp; 2" y=\'q\'><B/><C>t&lt;</C></a:Root>');
  assert.strictEqual(x.name, 'Root'); assert.strictEqual(x.attrs.x, '1 & 2'); assert.strictEqual(x.attrs.y, 'q'); assert.strictEqual(x.children[1].text, 't<');
  assert.throws(() => dash.parseXml('<a><b></a>'), /malformed/); assert.throws(() => dash.parseXml('<a>'), /not closed/);
  assert.strictEqual(dash.isMpd('https://h/x/show.mpd?token=1'), true); assert.strictEqual(dash.isMpd('https://h/x/clip.mp4'), false);
});

test('DASH: static SegmentTemplate ($Number$, duration) with BaseURL resolution', () => {
  const m = dash.parseMpd(fixture('static-template.mpd'), 'http://h/x/manifest.mpd');
  assert.strictEqual(m.type, 'static'); assert.strictEqual(m.duration, 10); assert.strictEqual(m.minBufferTime, 2);
  assert.strictEqual(m.adaptationSets.length, 1);
  const a = m.adaptationSets[0]; assert.strictEqual(a.kind, 'audio'); assert.strictEqual(a.lang, 'en');
  const r = a.representations[0];
  assert.strictEqual(r.type, 'audio/mp4; codecs="mp4a.40.2"'); assert.strictEqual(r.mode, 'SegmentTemplate'); assert.strictEqual(r.audioSamplingRate, 48000);
  assert.deepStrictEqual(r.init, { url: 'http://h/x/media/aac-128k/init.mp4' });
  assert.deepStrictEqual(r.segments.map(s => s.url), ['http://h/x/media/aac-128k/seg-00001.m4s', 'http://h/x/media/aac-128k/seg-00002.m4s', 'http://h/x/media/aac-128k/seg-00003.m4s']);
  assert.deepStrictEqual(r.segments.map(s => [s.time, s.duration]), [[0, 4], [4, 4], [8, 2]]);
});

test('DASH: multi-representation audio + video (SegmentTimeline, $Time$), picking what the browser decodes', () => {
  const m = dash.parseMpd(fixture('multi-rep.mpd'), 'https://cdn.example.org/show/manifest.mpd');
  assert.deepStrictEqual(m.adaptationSets.map(s => s.kind), ['video', 'audio', 'text']);
  const v = m.adaptationSets[0].representations[0];
  assert.strictEqual(v.type, 'video/mp4; codecs="avc1.640028"'); assert.strictEqual(v.width, 1280);
  assert.deepStrictEqual(v.segments.map(s => s.url.replace('https://cdn.example.org/show/', '')), ['v/720p/0.m4s', 'v/720p/180000.m4s', 'v/720p/360000.m4s', 'v/720p/540000.m4s']);
  assert.deepStrictEqual(v.segments.map(s => s.time), [0, 2, 4, 6]);
  const a = m.adaptationSets[1].representations[0];
  assert.deepStrictEqual(a.segments.map(s => s.url.replace('https://cdn.example.org/show/', '')), ['a/ddp/0.m4s', 'a/ddp/1.m4s']);
  // a browser with H.264 Baseline and AAC only
  let t = dash.pickTracks(m, ty => /avc1\.42E01E|mp4a/.test(ty));
  assert.strictEqual(t.video.id, '360p'); assert.strictEqual(t.audio.id, 'aac');
  // a browser that decodes everything: the highest bandwidth of each
  t = dash.pickTracks(m, () => true);
  assert.strictEqual(t.video.id, '720p'); assert.strictEqual(t.audio.id, 'ddp');
  // a bandwidth cap
  assert.strictEqual(dash.chooseRepresentation(m.adaptationSets[0], () => true, 1000000).id, '360p');
  assert.strictEqual(dash.chooseRepresentation(m.adaptationSets[0], () => true, 10).id, '360p');   // nothing under the cap: the smallest
  // audio only when the video formats are not decodable
  t = dash.pickTracks(m, ty => /mp4a/.test(ty)); assert.strictEqual(t.video, null); assert.strictEqual(t.audio.id, 'aac');
  assert.throws(() => dash.pickTracks(m, () => false), /can decode none/);
});

test('DASH: SegmentList (sourceURL, mediaRange) and SegmentBase (indexRange, sidx)', () => {
  const m = dash.parseMpd(fixture('segment-list.mpd'), 'http://h/m.mpd');
  const r = m.adaptationSets[0].representations[0];
  assert.strictEqual(r.mode, 'SegmentList'); assert.strictEqual(r.type, 'audio/mp4; codecs="mp4a.40.2"');
  assert.deepStrictEqual(r.init, { url: 'https://cdn.example.org/track/init.mp4', range: '0-799' });
  assert.deepStrictEqual(r.segments, [
    { url: 'https://cdn.example.org/track/s1.m4s', range: null, time: 0, duration: 2 },
    { url: 'https://cdn.example.org/track/s2.m4s', range: null, time: 2, duration: 2 },
    { url: 'https://cdn.example.org/track/all.mp4', range: '1000-1999', time: 4, duration: 2 }]);
  const b = dash.parseMpd(fixture('segment-base.mpd'), 'http://h/v/m.mpd').adaptationSets[0].representations[0];
  assert.strictEqual(b.mode, 'SegmentBase'); assert.strictEqual(b.url, 'http://h/v/video-1080.mp4'); assert.strictEqual(b.indexRange, '800-899');
  assert.deepStrictEqual(b.init, { url: 'http://h/v/video-1080.mp4', range: '0-799' }); assert.deepStrictEqual(b.segments, []);
  // a version-0 sidx: timescale 1000, two references of 1000 and 2000 bytes, 4 s each; the box starts at file offset 800
  const box = Buffer.alloc(56); box.writeUInt32BE(56, 0); box.write('sidx', 4); box.writeUInt32BE(1, 12); box.writeUInt32BE(1000, 16); box.writeUInt32BE(0, 20); box.writeUInt32BE(0, 24); box.writeUInt16BE(2, 30);
  box.writeUInt32BE(1000, 32); box.writeUInt32BE(4000, 36); box.writeUInt32BE(2000, 44); box.writeUInt32BE(4000, 48);
  assert.deepStrictEqual(dash.parseSidx(new Uint8Array(box), 800), [{ range: '856-1855', time: 0, duration: 4 }, { range: '1856-3855', time: 4, duration: 4 }]);
  assert.throws(() => dash.parseSidx(new Uint8Array(16)), /no sidx/);
});

test('DASH: live (dynamic), multi-period and non-MPD documents are refused with a clear message', () => {
  assert.throws(() => dash.parseMpd(fixture('dynamic.mpd')), /live \(dynamic\) MPEG-DASH manifests are not supported/);
  assert.throws(() => dash.parseMpd(fixture('static-template.mpd').replace('</Period>', '</Period><Period id="2"></Period>')), /multi-period/);
  assert.throws(() => dash.parseMpd('<html></html>'), /not an MPEG-DASH manifest/);
  assert.throws(() => dash.parseMpd('<MPD type="static"><Period><AdaptationSet mimeType="audio/mp4"><SegmentTemplate media="$Number$.m4s" duration="2"/><Representation id="a" bandwidth="1"/></AdaptationSet></Period></MPD>'), /no duration/);
});

test('browser remote: loads the capability probe and the DASH player from the service, and its CSP lets MSE play', () => {
  const root = path.join(__dirname, '..');
  const page = fs.readFileSync(path.join(root, 'engine/cpp/app/daemon/remote_page.html'), 'utf8');
  const daemon = fs.readFileSync(path.join(root, 'engine/cpp/app/daemon/daemon.cpp'), 'utf8');
  const cmake = fs.readFileSync(path.join(root, 'engine/cpp/CMakeLists.txt'), 'utf8');
  assert.match(page, /<script src="\/remote\/codecs\.js"><\/script>/); assert.match(page, /<script src="\/remote\/dash\.js"><\/script>/);
  assert.match(page, /PLAYBACK CAPABILITIES/); assert.match(page, /id="mpU"/);
  assert.ok(daemon.includes('"/remote/codecs.js"') && daemon.includes('"/remote/dash.js"'));
  assert.match(daemon, /script-src 'self' 'unsafe-inline'/); assert.match(daemon, /media-src 'self' blob:/);
  assert.ok(cmake.includes('bridge/codecs.js') && cmake.includes('bridge/dash.js'));
  for (const f of ['codecs.js', 'dash.js']) { const s = fs.readFileSync(path.join(__dirname, f), 'utf8'); assert.ok(!/@\w+@/.test(s) && !s.includes(')AMFXJS"'), f + ' must survive the CMake embedding'); }
});
