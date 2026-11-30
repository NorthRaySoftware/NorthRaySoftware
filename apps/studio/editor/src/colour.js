// NorthRay Writing Studio: colours that read on the page (0.127). WCAG contrast, and the nearest colour of the
// same hue that reaches 4.5:1 on a background, for bible names shown in their entry's colour.

export function hexRgb(h) {
  const m = /^#?([0-9a-f]{6})$/i.exec(String(h || "").trim());
  if (!m) return null;
  const n = parseInt(m[1], 16);
  return [(n >> 16) & 255, (n >> 8) & 255, n & 255];
}
export function cssRgb(c) { const m = String(c).match(/[\d.]+/g); return m && m.length >= 3 ? m.slice(0, 3).map(Number) : null; }
export function luminance([r, g, b]) {
  const f = (v) => { v /= 255; return v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4); };
  return 0.2126 * f(r) + 0.7152 * f(g) + 0.0722 * f(b);
}
export function contrast(a, b) { const x = luminance(a), y = luminance(b); return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05); }
export function rgbHsl([r, g, b]) {
  r /= 255; g /= 255; b /= 255;
  const mx = Math.max(r, g, b), mn = Math.min(r, g, b), l = (mx + mn) / 2;
  if (mx === mn) return [0, 0, l];
  const d = mx - mn, s = l > 0.5 ? d / (2 - mx - mn) : d / (mx + mn);
  const h = mx === r ? (g - b) / d + (g < b ? 6 : 0) : mx === g ? (b - r) / d + 2 : (r - g) / d + 4;
  return [h / 6, s, l];
}
export function hslRgb([h, s, l]) {
  if (!s) return [l, l, l].map((v) => Math.round(v * 255));
  const q = l < 0.5 ? l * (1 + s) : l + s - l * s, p = 2 * l - q;
  const t = (x) => { x = (x + 1) % 1; return x < 1 / 6 ? p + (q - p) * 6 * x : x < 1 / 2 ? q : x < 2 / 3 ? p + (q - p) * (2 / 3 - x) * 6 : p; };
  return [t(h + 1 / 3), t(h), t(h - 1 / 3)].map((v) => Math.round(v * 255));
}
// The colour, as near as it can stay, that reads at 4.5:1 on `bg`: darker on a light page, lighter on a dark one.
export function readableOn(rgb, bg) {
  if (contrast(rgb, bg) >= 4.5) return rgb;
  const [h, s, l0] = rgbHsl(rgb);
  const darker = luminance(bg) > 0.18;
  for (let i = 1; i <= 100; i++) {
    const l = darker ? l0 * (1 - i / 100) : l0 + (1 - l0) * (i / 100);
    const c = hslRgb([h, s, l]);
    if (contrast(c, bg) >= 4.5) return c;
  }
  return darker ? [0, 0, 0] : [255, 255, 255];
}
