// The design language of the AmF X1 console: obsidian background, glass panels, WING orange rail, amber accents, mono type. Two modes:
// dark (the stage look) and light (daylight / print), switched by `dark` (Main.qml binds it to settings.darkTheme). Every colour is an
// explicit #RRGGBB or Qt.rgba; the pages never hard-code a background, they take deep / card / chrome and the ov() overlays from here.
pragma Singleton
import QtQuick

QtObject {
    property bool dark: true
    // COLOUR THEMES (SETTINGS > GENERAL > Colour theme): the console's own graphite, or CHOCOLATE (base #66370A), OCEAN, FOREST, PLUM. Each
    // is a dark family whose surfaces are lighter / darker tones of one base colour; ink, muted and dim keep WCAG AA (4.5:1) on every surface.
    // The light look (white) ignores the scheme. Faders, meters and panels take these surfaces, so they follow the theme.
    property string scheme: ""
    readonly property var schemes: ({
        chocolate: { obsidian: "#1e1003", deep: "#170c02", chrome: "#2a1604", card: "#2e1905", cardRaised: "#3f2207", head: "#66370A", ink: "#fdf3e7", muted: "#e3c9a8", dim: "#d0ad85", accent: "#e8a050" },
        ocean:     { obsidian: "#06141f", deep: "#040e16", chrome: "#081a28", card: "#0b2233", cardRaised: "#123247", head: "#0b3d5c", ink: "#eef7fc", muted: "#a9cde0", dim: "#86afc6", accent: "#3cc8db" },
        forest:    { obsidian: "#0a140d", deep: "#070f09", chrome: "#0f1d14", card: "#13241a", cardRaised: "#1b3324", head: "#1f4d2b", ink: "#f0f8f1", muted: "#b4d4bb", dim: "#9cc2a3", accent: "#34d399" },
        plum:      { obsidian: "#160b17", deep: "#100711", chrome: "#1c0f1e", card: "#241326", cardRaised: "#321b35", head: "#4a1f4d", ink: "#fbf0fc", muted: "#dcbfe0", dim: "#b896bc", accent: "#c084fc" },
        // COCKPIT: a glass-cockpit flight deck look: matte grey-blue panels, square backlit push-keys (white legend when off; a lit bar in
        // green ON, amber WARN / MUTE / CLIP, cyan SELECTED), throttle-grey fader caps, green / amber / red meters. An original look.
        // 1.27.3.15: MIDNIGHT (deep blue-black, studio night), CRIMSON (dark red, live stage), SONGKET (black and woven gold), NEON (dark violet, magenta accent)
        midnight:  { obsidian: "#0a0d18", deep: "#070912", chrome: "#0e1222", card: "#121830", cardRaised: "#1a2242", head: "#1f2a55", ink: "#eef1ff", muted: "#b6bfe6", dim: "#97a2d0", accent: "#7c9cff" },
        crimson:   { obsidian: "#1a0809", deep: "#130506", chrome: "#220b0d", card: "#2a0e11", cardRaised: "#3a1418", head: "#5c1a20", ink: "#fff1f2", muted: "#f0c2c6", dim: "#d99ba1", accent: "#ff5a6e" },
        songket:   { obsidian: "#120f08", deep: "#0c0a05", chrome: "#18140b", card: "#1e190e", cardRaised: "#2a2314", head: "#4a3a12", ink: "#fff8e6", muted: "#e8d6a8", dim: "#cdb680", accent: "#e8b84a" },
        neon:      { obsidian: "#0f0a19", deep: "#0a0611", chrome: "#140d22", card: "#1a102c", cardRaised: "#24173c", head: "#3a1d5e", ink: "#f8f0ff", muted: "#d4c2f0", dim: "#b49cd8", accent: "#ff4fd8" },
        cockpit:   { obsidian: "#151a1f", deep: "#0e1216", chrome: "#1a2027", card: "#1c2329", cardRaised: "#252e36", head: "#2c3640", ink: "#f4f7fa", muted: "#c3ccd5", dim: "#9eaab6", accent: "#22d3ee" } })
    readonly property var pal: dark && schemes[scheme] !== undefined ? schemes[scheme] : null
    readonly property bool cockpit: pal !== null && scheme === "cockpit"   // the push-key style: square keys, matte bezels, lit legends
    readonly property color obsidian: pal ? pal.obsidian : dark ? "#0d0f12" : "#e8ebf0"      // the window
    readonly property color deep: pal ? pal.deep : dark ? "#0a0b0d" : "#dfe3ea"          // meters, canvases, fader tracks, text fields
    // GLASS: the header, the rail and the panels let the AURORA colour behind them through; cardSolid is for menus and popups over a page
    property bool glass: false   // FLAT: every page is flat graphite tiles on a flat desk (true brings the translucent panels over the aurora back)
    property color accent: orange                                       // the colour of the section open now (Main.qml sets it)
    readonly property color chrome: pal ? pal.chrome : glass ? (dark ? Qt.rgba(0.027, 0.039, 0.063, 0.62) : Qt.rgba(1, 1, 1, 0.70)) : (dark ? "#121418" : "#ffffff")        // the header bar
    readonly property color card: pal ? (fluid ? Qt.rgba(Qt.lighter(pal.card, 1.0).r, Qt.lighter(pal.card, 1.0).g, Qt.lighter(pal.card, 1.0).b, 0.90) : pal.card) : glass ? (dark ? Qt.rgba(0.047, 0.063, 0.094, 0.64) : Qt.rgba(1, 1, 1, 0.78)) : fluid ? (dark ? Qt.rgba(0.086, 0.094, 0.110, 0.90) : Qt.rgba(0.957, 0.965, 0.976, 0.92)) : (dark ? "#16181c" : "#f4f6f9")
    readonly property color cardSolid: pal ? pal.card : dark ? "#16181c" : "#ffffff"
    readonly property color cardRaised: pal ? pal.cardRaised : dark ? "#1d2026" : "#eef1f6"
    readonly property color head: pal ? pal.head : dark ? "#262a31" : "#d5dae2"            // the header bar of a section
    readonly property color line: dark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.18)
    readonly property color lineSoft: dark ? Qt.rgba(1, 1, 1, 0.06) : Qt.rgba(0, 0, 0, 0.09)
    readonly property color ink: pal ? pal.ink : dark ? "#f1f5f9" : "#0f172a"
    readonly property color muted: pal ? pal.muted : dark ? "#94a3b8" : "#3f4b5c"
    readonly property color dim: pal ? pal.dim : dark ? "#7b8aa0" : "#526074"       // AA (4.5:1) on the cards in both looks
    // MALAYSIA: the colours of songket cloth and the hibiscus (bunga raya). Gold is the console's own colour; red warns.
    readonly property color songket: dark ? "#e8b84a" : "#8f6508"        // the woven gold thread
    readonly property color bunga: dark ? "#f0304f" : "#d11a3c"          // hibiscus red
    readonly property color nila: dark ? "#3b5bdb" : "#1e3a8a"           // indigo, the ground of the cloth
    readonly property color orange: pal ? pal.accent : dark ? "#e8a93a" : "#8f6508"          // the console's accent: songket gold
    readonly property color orangeGlow: Qt.rgba(0.91, 0.72, 0.29, 0.45)
    readonly property color amber: cockpit ? "#ffb21e" : dark ? "#fbbf24" : "#9a5504"
    readonly property color cyan: cockpit ? "#2fd8f0" : dark ? "#3cc8db" : "#0e7490"   // calmer than pure neon: the most used accent
    readonly property color emerald: cockpit ? "#3ee07a" : dark ? "#10b981" : "#047857"
    readonly property color danger: cockpit ? "#ff3b3b" : dark ? "#f0304f" : "#d11a3c"
    readonly property color violet: dark ? "#8b5cf6" : "#6d28d9"
    readonly property color pink: dark ? "#f472b6" : "#b02a5f"
    readonly property string product: "AmF X1"
    readonly property string vendor: "AMFB Audio"
    readonly property string mono: "JetBrains Mono, DejaVu Sans Mono, Consolas, monospace"
    readonly property string sans: "Inter, Segoe UI, Roboto, sans-serif"
    // FLUID GLASS (1.26): frosted panels without a real-time blur. A panel is a semi-transparent fill over a soft vertical sheen (glassTop at
    // the top edge, the card colour below) with a hairline edge; corners follow one radius scale; state changes ease over motionMs. In the
    // BATTERY profile (graphics.lowPower, bound in Main.qml) fluid and motion are off: solid fills, no gradients, no animation. The colour
    // themes (CHOCOLATE, OCEAN ...) keep their own surfaces; the sheen is derived from them, so every theme stays glass on top.
    property bool fluid: true
    property bool motion: true
    readonly property int motionMs: motion ? 140 : 0
    readonly property int radiusS: cockpit ? 2 : 6       // buttons, chips, fields
    readonly property int radius: cockpit ? 4 : 12       // tiles and panels
    readonly property int radiusL: cockpit ? 6 : 16      // page-level sections
    readonly property color glassTop: pal ? Qt.lighter(pal.card, 1.22) : dark ? Qt.rgba(0.16, 0.18, 0.22, fluid ? 0.92 : 1) : Qt.rgba(1, 1, 1, fluid ? 0.97 : 1)
    readonly property color glassEdge: dark ? Qt.rgba(1, 1, 1, 0.18) : Qt.rgba(0, 0, 0, 0.16)
    readonly property var stripColors: ["#f59e0b", "#22d3ee", "#a78bfa", "#34d399", "#f472b6", "#fb923c", "#60a5fa", "#facc15"]
    // an overlay a pages puts on a panel: white on the dark theme, black on the light one, the same strength
    // BUTTON COLOUR HARMONY: every button colour passes through here, so that all of them share one saturation and lightness band
    // (no neon next to pastel) and the gradient only shifts gently. Glass (translucent) colours stay glass.
    // COCKPIT keys: an unlit key is a matte bezel (a dark face, a hint lighter at the top); a lit key keeps the dark face and takes a soft
    // inner glow of its light (green / amber / cyan), brighter at the top like a backlit legend; the fader cap is throttle grey.
    readonly property color keyFace: "#232b33"
    readonly property color capTop: cockpit ? "#7d858c" : "#3a4150"
    readonly property color capMid: cockpit ? "#4f565d" : "#1c222d"
    readonly property color capBottom: cockpit ? "#62696f" : "#2a3140"
    function keyMix(c, k) { c = Qt.lighter(c, 1.0); const f = Qt.lighter(keyFace, 1.0), a = Math.min(1, c.a < 0.6 ? c.a * 2.2 : k); return Qt.rgba(f.r + (c.r - f.r) * a, f.g + (c.g - f.g) * a, f.b + (c.b - f.b) * a, 1) }
    function harm(c) { c = Qt.lighter(c, 1.0); if (c.a < 0.6) return c; const h = c.hslHue < 0 ? 0 : c.hslHue, sat = c.hslHue < 0 ? 0 : Math.min(c.hslSaturation, dark ? 0.58 : 0.55);
        return Qt.hsla(h, sat, Math.max(dark ? 0.46 : 0.40, Math.min(dark ? 0.58 : 0.52, c.hslLightness)), c.a) }
    function btnTop(c) { if (cockpit) { const q = Qt.lighter(c, 1.0); return q.a < 0.3 ? Qt.lighter(keyFace, 1.18) : keyMix(q, 0.42) } c = Qt.lighter(c, 1.0); if (c.a < 0.6) return Qt.rgba(c.r, c.g, c.b, Math.min(1, c.a * 1.1)); const h = harm(c); return Qt.hsla(Math.max(0, h.hslHue), Math.max(0, h.hslSaturation), Math.min(0.64, h.hslLightness + 0.02), h.a) }
    function btnBottom(c) { if (cockpit) { const q = Qt.lighter(c, 1.0); return q.a < 0.3 ? Qt.darker(keyFace, 1.12) : keyMix(q, 0.16) } c = Qt.lighter(c, 1.0); if (c.a < 0.6) return Qt.rgba(c.r, c.g, c.b, c.a * 0.9); const h = harm(c); return Qt.hsla(Math.max(0, h.hslHue), Math.max(0, h.hslSaturation), Math.max(0.30, h.hslLightness - 0.02), h.a) }
    function ov(a) { return dark ? Qt.rgba(1, 1, 1, a) : Qt.rgba(0, 0, 0, a); }
    function groupColor(g) {
        switch (g) {
        case "MIX": return amber; case "ROUTE": return dark ? "#818cf8" : "#4f46e5"; case "METER": return emerald; case "SOURCE": return cyan;
        case "DEVICE": return "#f59e0b"; case "SYSTEM": return dark ? "#a1a1aa" : "#52525b"; case "HELP": return dark ? "#38bdf8" : "#0369a1"; default: return orange;
        }
    }
    // device kinds (engine: classifyDevice): a sign and a word for the lists and the header
    function kindIcon(k) { switch (k) { case "headphones": return "◖◗"; case "headset": return "◖◗"; case "speakers": return "◢"; case "microphone": return "⏚"; case "interface": return "☷"; case "bluetooth": return "ᛒ"; case "digital": return "⎚"; case "line": return "⇄"; case "app": return "▶"; case "wrapper": return "◇"; default: return "◌" } }
    // SPEAKERS ON A DIGITAL CABLE: an output Windows calls S/PDIF or HDMI is where the speakers / amplifier / soundbar are: shown as SPEAKERS,
    // with the cable after it (kindNote); a digital INPUT stays DIGITAL
    function outKindName(k) { return k === "digital" ? "SPEAKERS" : kindName(k) }
    function kindNote(k, name) { if (k !== "digital") return ""; const n = (name || "").toLowerCase(); return /hdmi|displayport|display audio|nvidia|amd high|intel\(r\) display/.test(n) ? " · HDMI" : " · S/PDIF" }
    function kindName(k) { switch (k) { case "headphones": return "HEADPHONES"; case "headset": return "HEADSET"; case "speakers": return "SPEAKERS"; case "microphone": return "MICROPHONE"; case "interface": return "AUDIO INTERFACE"; case "bluetooth": return "BLUETOOTH"; case "digital": return "DIGITAL OUT"; case "line": return "LINE"; case "app": return "APP AUDIO"; case "wrapper": return "ASIO WRAPPER"; default: return "DEVICE" } }
    function dbText(v) { return v <= -119 ? "-inf" : (v > 0 ? "+" : "") + v.toFixed(1); }
}
