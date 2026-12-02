'use strict';
// PLAYBACK CAPABILITIES of the browser the page runs in: what Media Source Extensions (MSE) accept, what the Media Capabilities API says
// about decoding (supported / smooth / power-efficient), and whether the browser's own WebCodecs encoder takes H.264.
// No dependencies; works in a browser (window.AmfCodecs) and in Node (require) with a stand-in window for tests.
// Nothing here decodes or encodes: the browser does, with the codecs it (and the operating system) licensed. AmF X1 ships no H.264 encoder.
(function (root, factory) {
  if (typeof module === 'object' && module.exports) module.exports = factory();
  else root.AmfCodecs = factory();
})(typeof self !== 'undefined' ? self : this, function () {
  const G = () => (typeof globalThis !== 'undefined' ? globalThis : {});

  // MSE: null when the browser has no MediaSource, else true / false.
  function canPlayWithMse(mimeType, g = G()) {
    if (!g || !('MediaSource' in g) || !g.MediaSource) return null;
    try { return !!g.MediaSource.isTypeSupported(mimeType); } catch (_) { return false; }
  }

  // Media Capabilities (audio, MSE playback): resolves to { supported, smooth, powerEfficient } or null when the API is missing.
  async function canPlayWithMca(contentType, spatialRendering = false, channels = null, g = G()) {
    const mc = g && g.navigator && g.navigator.mediaCapabilities;
    if (!mc || typeof mc.decodingInfo !== 'function') return null;
    const audio = { contentType, spatialRendering: !!spatialRendering };
    if (channels != null) audio.channels = String(channels);
    try { return pick(await mc.decodingInfo({ type: 'media-source', audio })); } catch (_) { return { supported: false, smooth: false, powerEfficient: false }; }
  }

  // Media Capabilities (video, MSE playback) at a given picture size.
  async function canPlayVideoWithMca(contentType, { width = 1920, height = 1080, bitrate = 5000000, framerate = 30 } = {}, g = G()) {
    const mc = g && g.navigator && g.navigator.mediaCapabilities;
    if (!mc || typeof mc.decodingInfo !== 'function') return null;
    try { return pick(await mc.decodingInfo({ type: 'media-source', video: { contentType, width, height, bitrate, framerate } })); } catch (_) { return { supported: false, smooth: false, powerEfficient: false }; }
  }

  // WebCodecs encoder (the browser's own, often the operating system's hardware encoder): { supported } or null when WebCodecs is missing.
  async function canEncodeWithWebCodecs(codec, { width = 1280, height = 720, bitrate = 2000000, framerate = 30 } = {}, g = G()) {
    const VE = g && g.VideoEncoder;
    if (!VE || typeof VE.isConfigSupported !== 'function') return null;
    try { const r = await VE.isConfigSupported({ codec, width, height, bitrate, framerate }); return { supported: !!(r && r.supported), smooth: null, powerEfficient: null }; }
    catch (_) { return { supported: false, smooth: null, powerEfficient: null }; }
  }

  function pick(r) { return { supported: !!(r && r.supported), smooth: !!(r && r.smooth), powerEfficient: !!(r && r.powerEfficient) }; }

  // The table the remote shows. Plain names only.
  const PROBES = [
    { id: 'aac', kind: 'audio', name: 'AAC-LC', type: 'audio/mp4; codecs="mp4a.40.2"' },
    { id: 'opus', kind: 'audio', name: 'Opus', type: 'audio/mp4; codecs="opus"' },
    { id: 'flac', kind: 'audio', name: 'FLAC', type: 'audio/mp4; codecs="flac"' },
    { id: 'mp3', kind: 'audio', name: 'MP3', type: 'audio/mpeg' },
    { id: 'ec3', kind: 'audio', name: 'Dolby Digital Plus', type: 'audio/mp4; codecs="ec-3"' },
    { id: 'ac4', kind: 'audio', name: 'Dolby AC-4', type: 'audio/mp4; codecs="ac-4.02.01.03"' },
    { id: 'ec3-atmos', kind: 'audio', name: 'Dolby Digital Plus, Atmos (spatial)', type: 'audio/mp4; codecs="ec-3"', spatial: true, channels: 16 },
    { id: 'ac4-atmos', kind: 'audio', name: 'Dolby AC-4, Atmos (spatial)', type: 'audio/mp4; codecs="ac-4.02.01.03"', spatial: true },
    { id: 'h264-base', kind: 'video', name: 'H.264 Baseline 3.0', type: 'video/mp4; codecs="avc1.42E01E"', width: 1280, height: 720 },
    { id: 'h264-high', kind: 'video', name: 'H.264 High 4.0', type: 'video/mp4; codecs="avc1.640028"' },
    { id: 'hevc', kind: 'video', name: 'HEVC (H.265) Main', type: 'video/mp4; codecs="hvc1.1.6.L120.90"' },
    { id: 'vp9', kind: 'video', name: 'VP9', type: 'video/webm; codecs="vp09.00.40.08"' },
    { id: 'av1', kind: 'video', name: 'AV1 Main', type: 'video/mp4; codecs="av01.0.08M.08"' },
    { id: 'h264-enc', kind: 'encode', name: 'H.264 encoding (browser WebCodecs)', codec: 'avc1.42E01E', type: 'avc1.42E01E' },
  ];

  // Every probe, in table order: [{ id, kind, name, type, mse, supported, smooth, powerEfficient }] (null = the browser cannot say).
  async function probeAll(g = G(), probes = PROBES) {
    const out = [];
    for (const p of probes) {
      let r;
      if (p.kind === 'encode') r = await canEncodeWithWebCodecs(p.codec, {}, g);
      else if (p.kind === 'video') r = await canPlayVideoWithMca(p.type, p.width ? { width: p.width, height: p.height, bitrate: 2500000 } : {}, g);
      else r = await canPlayWithMca(p.type, !!p.spatial, p.channels != null ? p.channels : null, g);
      const mse = p.kind === 'encode' ? null : canPlayWithMse(p.type, g);
      out.push({ id: p.id, kind: p.kind, name: p.name, type: p.type, mse,
        supported: r ? r.supported : (mse == null ? null : mse), smooth: r ? r.smooth : null, powerEfficient: r ? r.powerEfficient : null });
    }
    return out;
  }

  return { canPlayWithMse, canPlayWithMca, canPlayVideoWithMca, canEncodeWithWebCodecs, probeAll, PROBES };
});
