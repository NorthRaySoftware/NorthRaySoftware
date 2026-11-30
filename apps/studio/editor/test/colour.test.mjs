import test from "node:test";
import assert from "node:assert/strict";
import { hexRgb, contrast, readableOn, rgbHsl } from "../src/colour.js";

test("bible-name colours read on the page and keep their hue (0.127)", () => {
  const white = [255, 255, 255], dark = [20, 27, 44];
  for (const hex of ["#E8C547", "#3E7BD6", "#2E9A6C", "#C9476A", "#7AA9F0", "#FFFFFF", "#000000", "#808080"]) {
    const rgb = hexRgb(hex);
    for (const bg of [white, dark]) {
      const out = readableOn(rgb, bg);
      assert.ok(contrast(out, bg) >= 4.5, `${hex} on ${bg}: ${contrast(out, bg).toFixed(2)}`);
      const [h0, s0] = rgbHsl(rgb), [h1, s1] = rgbHsl(out);
      if (s0 > 0.1 && s1 > 0.1) assert.ok(Math.abs(h0 - h1) < 0.03 || Math.abs(h0 - h1) > 0.97, `${hex}: hue kept`);
    }
  }
  // A colour that already reads is left exactly as it is.
  assert.deepEqual(readableOn(hexRgb("#B3439E"), white), hexRgb("#B3439E"));
});
