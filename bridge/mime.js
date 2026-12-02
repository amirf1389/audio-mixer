'use strict';
// MIME types by file extension for what the bridge serves (the page files and the /media/ folder), and byte ranges for media requests
// (players seek, and MPEG-DASH SegmentBase manifests fetch the init segment and the segment index by byte range).
const path = require('node:path');

const PAGE = {
  '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.css': 'text/css', '.json': 'application/json', '.png': 'image/png', '.svg': 'image/svg+xml',
};
// Container types; a codecs parameter only where the extension fixes the codec.
const MEDIA = {
  '.mpd': 'application/dash+xml',
  '.mp4': 'video/mp4', '.m4v': 'video/mp4', '.m4a': 'audio/mp4', '.m4s': 'video/iso.segment', '.cmfv': 'video/mp4', '.cmfa': 'audio/mp4',
  '.mov': 'video/quicktime', '.webm': 'video/webm', '.weba': 'audio/webm', '.mkv': 'video/x-matroska', '.mka': 'audio/x-matroska',
  '.ts': 'video/mp2t', '.m3u8': 'application/vnd.apple.mpegurl',
  '.mp3': 'audio/mpeg', '.aac': 'audio/aac', '.flac': 'audio/flac', '.wav': 'audio/wav',
  '.ogg': 'audio/ogg', '.oga': 'audio/ogg', '.opus': 'audio/ogg; codecs=opus',
  '.ac3': 'audio/ac3', '.eac3': 'audio/eac3', '.ec3': 'audio/eac3', '.ac4': 'audio/ac4',
  '.vtt': 'text/vtt; charset=utf-8',
};
const ext = f => path.extname(String(f || '')).toLowerCase();
const typeFor = f => PAGE[ext(f)] || MEDIA[ext(f)] || 'application/octet-stream';
const isMedia = f => Object.prototype.hasOwnProperty.call(MEDIA, ext(f));

// "bytes=a-b" | "bytes=a-" | "bytes=-n" against a file of `size` bytes -> { start, end } (inclusive), null when absent, false when not satisfiable.
// One range only; a multi-range request is answered as a whole (null), which HTTP allows.
function parseRange(header, size) {
  if (!header) return null;
  const m = /^bytes=(\d*)-(\d*)$/.exec(String(header).trim());
  if (!m) return String(header).includes(',') ? null : false;
  let start, end;
  if (m[1] === '' && m[2] === '') return false;
  if (m[1] === '') { const n = Number(m[2]); if (!n) return false; start = Math.max(0, size - n); end = size - 1; }
  else { start = Number(m[1]); end = m[2] === '' ? size - 1 : Math.min(Number(m[2]), size - 1); }
  if (!Number.isSafeInteger(start) || start >= size || end < start) return false;
  return { start, end };
}

// A file under the media folder for the request path after /media/, or null (outside the folder, dotfiles, not a media type).
function resolveMedia(dir, rel) {
  if (!dir || typeof rel !== 'string' || rel.includes('\0')) return null;
  const base = path.resolve(dir), file = path.resolve(base, '.' + path.posix.normalize('/' + rel));
  if (!file.startsWith(base + path.sep)) return null;
  if (path.relative(base, file).split(path.sep).some(p => p.startsWith('.'))) return null;
  return isMedia(file) ? file : null;
}

module.exports = { PAGE, MEDIA, typeFor, isMedia, parseRange, resolveMedia };
