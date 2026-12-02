'use strict';
// A small MPEG-DASH player of our own (no third-party player): reads a STATIC, single-period MPD, picks the best audio and video
// representation the browser can decode (MediaSource.isTypeSupported) and appends the init segment and then each media segment, in order,
// into a Media Source Extensions SourceBuffer. Addressing: SegmentTemplate (with $Number$ / $Time$ and SegmentTimeline), SegmentList and
// SegmentBase (the 'sidx' index box read by byte range). Live (type="dynamic") and multi-period manifests are refused with a clear message.
// Works in a browser (window.AmfDash) and in Node (require) for the parser tests.
(function (root, factory) {
  if (typeof module === 'object' && module.exports) module.exports = factory();
  else root.AmfDash = factory();
})(typeof self !== 'undefined' ? self : this, function () {
  // ---- a minimal XML reader (elements, attributes, text; namespaces reduced to local names). Enough for MPDs; no DTDs, no entities beyond the five.
  const ENT = { amp: '&', lt: '<', gt: '>', quot: '"', apos: "'" };
  const unesc = s => s.replace(/&(amp|lt|gt|quot|apos|#\d+|#x[0-9a-f]+);/gi, (m, e) => e[0] === '#' ? String.fromCodePoint(e[1] === 'x' || e[1] === 'X' ? parseInt(e.slice(2), 16) : parseInt(e.slice(1), 10)) : ENT[e.toLowerCase()]);
  const local = n => n.includes(':') ? n.slice(n.indexOf(':') + 1) : n;
  function parseXml(text) {
    const rootNode = { name: '#doc', attrs: {}, children: [], text: '' }, stack = [rootNode];
    const re = /<!--[\s\S]*?-->|<\?[\s\S]*?\?>|<!\[CDATA\[([\s\S]*?)\]\]>|<!DOCTYPE[^>]*>|<\/\s*([\w:.-]+)\s*>|<([\w:.-]+)((?:\s+[\w:.-]+\s*=\s*(?:"[^"]*"|'[^']*'))*)\s*(\/?)>|([^<]+)/g;
    let m;
    while ((m = re.exec(String(text)))) {
      const top = stack[stack.length - 1];
      if (m[1] !== undefined) top.text += m[1];
      else if (m[2]) { if (stack.length > 1 && top.name === local(m[2])) stack.pop(); else throw new Error('malformed XML: unexpected </' + m[2] + '>'); }
      else if (m[3]) {
        const el = { name: local(m[3]), attrs: {}, children: [], text: '' }, ar = /([\w:.-]+)\s*=\s*(?:"([^"]*)"|'([^']*)')/g; let a;
        while ((a = ar.exec(m[4] || ''))) el.attrs[local(a[1])] = unesc(a[2] !== undefined ? a[2] : a[3]);
        top.children.push(el); if (!m[5]) stack.push(el);
      } else if (m[6] !== undefined) top.text += unesc(m[6]);
    }
    if (stack.length !== 1) throw new Error('malformed XML: <' + stack[stack.length - 1].name + '> is not closed');
    return rootNode.children.find(c => c.name) || null;
  }
  const kids = (el, name) => el ? el.children.filter(c => c.name === name) : [];
  const kid = (el, name) => kids(el, name)[0] || null;

  // ISO 8601 duration (PnYnMnDTnHnMnS; years and months as 365 / 30 days) -> seconds, or null.
  function parseDuration(s) {
    const m = /^-?P(?:(\d+(?:\.\d+)?)Y)?(?:(\d+(?:\.\d+)?)M)?(?:(\d+(?:\.\d+)?)D)?(?:T(?:(\d+(?:\.\d+)?)H)?(?:(\d+(?:\.\d+)?)M)?(?:(\d+(?:\.\d+)?)S)?)?$/.exec(String(s || '').trim());
    if (!m || s === 'P' || /T$/.test(s)) return null;
    const [y, mo, d, h, mi, se] = m.slice(1).map(v => Number(v || 0));
    return y * 31536000 + mo * 2592000 + d * 86400 + h * 3600 + mi * 60 + se;
  }

  function resolveUrl(base, rel) {
    if (!rel) return base;
    try { return new URL(rel, base).href; } catch (_) { return rel; }
  }
  const baseOf = (el, base) => { const b = kid(el, 'BaseURL'); return b && b.text.trim() ? resolveUrl(base, b.text.trim()) : base; };

  // $RepresentationID$ $Number$ $Bandwidth$ $Time$ with optional %0Nd, and $$.
  function fillTemplate(t, v) {
    return String(t).replace(/\$(RepresentationID|Number|Bandwidth|Time|)(?:%0(\d+)d)?\$/g, (all, id, w) => {
      if (id === '') return '$';
      const val = id === 'RepresentationID' ? v.id : id === 'Number' ? v.number : id === 'Bandwidth' ? v.bandwidth : v.time;
      return w ? String(val).padStart(Number(w), '0') : String(val);
    });
  }

  // Inherited segment information: Period -> AdaptationSet -> Representation, nearer levels win attribute by attribute.
  function mergeSeg(levels, name) {
    let out = null;
    for (const el of levels) { const s = kid(el, name); if (!s) continue; out = { attrs: { ...(out ? out.attrs : {}), ...s.attrs }, el: s, timeline: kid(s, 'SegmentTimeline') || (out && out.timeline), init: kid(s, 'Initialization') || (out && out.init), urls: kids(s, 'SegmentURL').length ? kids(s, 'SegmentURL') : (out ? out.urls : []) }; }
    return out;
  }

  function segmentsFor(rep, levels, base, periodDur) {
    const tpl = mergeSeg(levels, 'SegmentTemplate');
    if (tpl) {
      const a = tpl.attrs, ts = Number(a.timescale || 1), start = Number(a.startNumber != null ? a.startNumber : 1), v = { id: rep.id, bandwidth: rep.bandwidth };
      const init = a.initialization ? { url: resolveUrl(base, fillTemplate(a.initialization, v)) } : null;
      const segs = [];
      if (!a.media) throw new Error('SegmentTemplate without a media attribute');
      if (tpl.timeline) {
        let t = 0, n = start;
        const S = kids(tpl.timeline, 'S');
        S.forEach((s, i) => {
          if (s.attrs.t != null) t = Number(s.attrs.t);
          const d = Number(s.attrs.d); let r = Number(s.attrs.r || 0);
          if (r < 0) { const next = S[i + 1] && S[i + 1].attrs.t != null ? Number(S[i + 1].attrs.t) : (periodDur != null ? periodDur * ts : t + d); r = Math.max(0, Math.ceil((next - t) / d) - 1); }
          for (let k = 0; k <= r; k++, n++, t += d) segs.push({ url: resolveUrl(base, fillTemplate(a.media, { ...v, number: n, time: t })), time: t / ts, duration: d / ts });
        });
      } else {
        const d = Number(a.duration);
        if (!d) throw new Error('SegmentTemplate needs a duration attribute or a SegmentTimeline');
        if (periodDur == null) throw new Error('the manifest has no duration, so the number of segments is unknown');
        const count = Math.ceil(periodDur * ts / d - 1e-9);
        for (let k = 0; k < count; k++) segs.push({ url: resolveUrl(base, fillTemplate(a.media, { ...v, number: start + k, time: k * d })), time: k * d / ts, duration: Math.min(d / ts, periodDur - k * d / ts) });
      }
      return { init, segments: segs, mode: 'SegmentTemplate' };
    }
    const list = mergeSeg(levels, 'SegmentList');
    if (list) {
      const a = list.attrs, ts = Number(a.timescale || 1), d = Number(a.duration || 0) / ts;
      const init = list.init ? { url: resolveUrl(base, list.init.attrs.sourceURL || ''), range: list.init.attrs.range || null } : null;
      const segs = list.urls.map((u, k) => ({ url: resolveUrl(base, u.attrs.media || ''), range: u.attrs.mediaRange || null, time: k * d, duration: d }));
      if (!segs.length) throw new Error('SegmentList without SegmentURL');
      return { init, segments: segs, mode: 'SegmentList' };
    }
    const sb = mergeSeg(levels, 'SegmentBase');
    // SegmentBase, or a bare BaseURL: one file; the segments come from its 'sidx' box (indexRange) once it is fetched.
    return { init: sb && sb.init && sb.init.attrs.range ? { url: base, range: sb.init.attrs.range } : null, segments: [], indexRange: sb ? sb.attrs.indexRange || null : null, mode: 'SegmentBase', url: base };
  }

  const kindOf = (as, rep) => {
    const ct = as.attrs.contentType || '', mt = (rep && rep.attrs.mimeType) || as.attrs.mimeType || '';
    return /^audio/.test(ct) || /^audio\//.test(mt) ? 'audio' : /^video/.test(ct) || /^video\//.test(mt) ? 'video' : /^text|^application\/(ttml|mp4)/.test(ct + mt) ? 'text' : 'other';
  };

  // MPD text -> { type, duration, minBufferTime, adaptationSets: [{ kind, lang, representations: [{ id, bandwidth, mimeType, codecs, type, width, height, init, segments, ... }] }] }
  function parseMpd(text, manifestUrl = 'http://localhost/') {
    const mpd = parseXml(text);
    if (!mpd || mpd.name !== 'MPD') throw new Error('not an MPEG-DASH manifest (no <MPD>)');
    if ((mpd.attrs.type || 'static') === 'dynamic') throw new Error('live (dynamic) MPEG-DASH manifests are not supported; only on-demand (static) ones');
    const periods = kids(mpd, 'Period');
    if (!periods.length) throw new Error('the manifest has no Period');
    if (periods.length > 1) throw new Error('multi-period manifests are not supported (' + periods.length + ' periods)');
    const period = periods[0], base0 = baseOf(mpd, manifestUrl), pBase = baseOf(period, base0);
    const duration = parseDuration(period.attrs.duration) != null ? parseDuration(period.attrs.duration) : parseDuration(mpd.attrs.mediaPresentationDuration);
    const sets = [];
    for (const as of kids(period, 'AdaptationSet')) {
      const aBase = baseOf(as, pBase), reps = [];
      for (const r of kids(as, 'Representation')) {
        const at = k => r.attrs[k] != null ? r.attrs[k] : as.attrs[k];
        const rep = { id: r.attrs.id || String(reps.length), bandwidth: Number(r.attrs.bandwidth || 0), mimeType: at('mimeType') || '', codecs: at('codecs') || '',
          width: at('width') ? Number(at('width')) : null, height: at('height') ? Number(at('height')) : null, audioSamplingRate: at('audioSamplingRate') ? Number(at('audioSamplingRate')) : null };
        rep.type = rep.codecs ? `${rep.mimeType}; codecs="${rep.codecs}"` : rep.mimeType;
        Object.assign(rep, segmentsFor(rep, [period, as, r], baseOf(r, aBase), duration));
        reps.push(rep);
      }
      if (reps.length) sets.push({ kind: kindOf(as, kids(as, 'Representation')[0]), lang: as.attrs.lang || null, representations: reps });
    }
    if (!sets.some(s => s.kind === 'audio' || s.kind === 'video')) throw new Error('no audio or video in the manifest');
    return { type: 'static', duration, minBufferTime: parseDuration(mpd.attrs.minBufferTime), adaptationSets: sets };
  }

  // The highest-bandwidth representation the browser can decode, or null. isSupported(type) -> bool (MediaSource.isTypeSupported).
  function chooseRepresentation(set, isSupported, maxBandwidth = Infinity) {
    const ok = set.representations.filter(r => { try { return !!isSupported(r.type); } catch (_) { return false; } });
    if (!ok.length) return null;
    const under = ok.filter(r => r.bandwidth <= maxBandwidth);
    return (under.length ? under : ok).slice().sort((a, b) => (under.length ? b.bandwidth - a.bandwidth : a.bandwidth - b.bandwidth))[0];
  }
  // One audio and (optionally) one video representation for the browser: { audio, video } (either may be null); throws when nothing plays.
  function pickTracks(mpd, isSupported) {
    const pickKind = kind => { for (const s of mpd.adaptationSets.filter(x => x.kind === kind)) { const r = chooseRepresentation(s, isSupported); if (r) return r; } return null; };
    const audio = pickKind('audio'), video = pickKind('video');
    if (!audio && !video) throw new Error('this browser can decode none of the manifest\'s formats (' + mpd.adaptationSets.flatMap(s => s.representations.map(r => r.type)).join(', ') + ')');
    return { audio, video };
  }

  // 'sidx' (ISO/IEC 14496-12 segment index) -> [{ range: "a-b", time, duration }]. `offset` is the file offset where the box starts.
  function parseSidx(buf, offset = 0) {
    const dv = new DataView(buf instanceof ArrayBuffer ? buf : buf.buffer, buf.byteOffset || 0, buf.byteLength);
    let p = 0;
    while (p + 8 <= dv.byteLength) {
      const size = dv.getUint32(p), type = String.fromCharCode(dv.getUint8(p + 4), dv.getUint8(p + 5), dv.getUint8(p + 6), dv.getUint8(p + 7));
      if (type === 'sidx') {
        const v = dv.getUint8(p + 8); let q = p + 12;
        q += 4; const ts = dv.getUint32(q); q += 4;
        let ept, first;
        if (v === 0) { ept = dv.getUint32(q); first = dv.getUint32(q + 4); q += 8; } else { ept = Number(dv.getBigUint64(q)); first = Number(dv.getBigUint64(q + 8)); q += 16; }
        q += 2; const count = dv.getUint16(q); q += 2;
        let at = offset + p + size + first, t = ept; const out = [];
        for (let i = 0; i < count; i++, q += 12) {
          const ref = dv.getUint32(q), dur = dv.getUint32(q + 4);
          if (ref & 0x80000000) throw new Error('hierarchical sidx is not supported');
          const len = ref & 0x7fffffff;
          out.push({ range: at + '-' + (at + len - 1), time: t / ts, duration: dur / ts }); at += len; t += dur;
        }
        return out;
      }
      if (size < 8) break; p += size;
    }
    throw new Error('no sidx box in the index range');
  }

  // ---- the player (browser only). video: an HTMLMediaElement; returns { manifest, tracks, destroy() }.
  async function play(video, url, { g = (typeof globalThis !== 'undefined' ? globalThis : {}), onStatus = () => {}, aheadSeconds = 30 } = {}) {
    const MS = g.MediaSource || g.ManagedMediaSource; if (!MS) throw new Error('this browser has no Media Source Extensions');
    const fetchBytes = async (u, range) => { const r = await g.fetch(u, range ? { headers: { Range: 'bytes=' + range } } : {}); if (!r.ok) throw new Error('HTTP ' + r.status + ' for ' + u); return r.arrayBuffer(); };
    const res = await g.fetch(url); if (!res.ok) throw new Error('HTTP ' + res.status + ' for the manifest');
    const manifest = parseMpd(await res.text(), res.url || url);
    const tracks = pickTracks(manifest, t => MS.isTypeSupported(t));
    for (const r of [tracks.audio, tracks.video]) if (r && r.mode === 'SegmentBase' && !r.segments.length) {
      if (!r.indexRange) { r.segments = [{ url: r.url, range: r.init ? (Number(r.init.range.split('-')[1]) + 1) + '-' : null, time: 0, duration: manifest.duration || 0 }]; continue; }
      const start = Number(r.indexRange.split('-')[0]); r.segments = parseSidx(await fetchBytes(r.url, r.indexRange), start).map(s => ({ ...s, url: r.url }));
    }
    const ms = new MS(); let stopped = false; const objUrl = g.URL.createObjectURL(ms); video.src = objUrl;
    if ('disableRemotePlayback' in video && g.ManagedMediaSource && MS === g.ManagedMediaSource) video.disableRemotePlayback = true;
    await new Promise(ok => ms.addEventListener('sourceopen', ok, { once: true }));
    if (manifest.duration) try { ms.duration = manifest.duration; } catch (_) {}
    const wait = (sb) => new Promise(ok => sb.addEventListener('updateend', ok, { once: true }));
    const buffered = () => { const b = video.buffered; for (let i = 0; i < b.length; i++) if (video.currentTime >= b.start(i) - 0.5 && video.currentTime <= b.end(i)) return b.end(i) - video.currentTime; return 0; };
    const feed = async (rep) => {
      const sb = ms.addSourceBuffer(rep.type);
      const append = async (buf) => { for (;;) { try { sb.appendBuffer(buf); await wait(sb); return; } catch (e) { if (e && e.name === 'QuotaExceededError' && video.currentTime > 10) { sb.remove(0, video.currentTime - 5); await wait(sb); } else throw e; } } };
      if (rep.init) await append(await fetchBytes(rep.init.url, rep.init.range));
      for (let i = 0; i < rep.segments.length && !stopped; i++) {
        while (!stopped && rep.segments[i].time - video.currentTime > aheadSeconds && buffered() > aheadSeconds / 2) await new Promise(ok => setTimeout(ok, 500));
        if (stopped) return;
        const s = rep.segments[i]; await append(await fetchBytes(s.url, s.range));
        onStatus({ kind: rep.mimeType.split('/')[0], segment: i + 1, of: rep.segments.length });
      }
    };
    const feeds = [tracks.video, tracks.audio].filter(Boolean).map(feed);
    Promise.all(feeds).then(() => { if (!stopped && ms.readyState === 'open') try { ms.endOfStream(); } catch (_) {} }, e => { if (!stopped) { onStatus({ error: e.message }); try { ms.endOfStream('network'); } catch (_) {} } });
    return { manifest, tracks, destroy() { stopped = true; try { video.removeAttribute('src'); video.load(); } catch (_) {} try { g.URL.revokeObjectURL(objUrl); } catch (_) {} } };
  }

  // Is this address a DASH manifest? (".mpd" before any query / fragment)
  const isMpd = u => /\.mpd(?:[?#]|$)/i.test(String(u || ''));

  return { parseXml, parseDuration, fillTemplate, parseMpd, chooseRepresentation, pickTracks, parseSidx, play, isMpd };
});
