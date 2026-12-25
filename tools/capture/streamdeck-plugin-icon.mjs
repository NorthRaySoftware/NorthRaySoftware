// Makes the Stream Deck plug-in's own icon (PNG, 256 and 512 pixels, which Stream Deck requires) from Capture's icon,
// apps/capture/resources/northray-capture.svg, with the Chromium that Playwright uses. Run when that icon changes:
//   node tools/capture/streamdeck-plugin-icon.mjs
import { createRequire } from 'node:module';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const { chromium } = createRequire(import.meta.url)('playwright');
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const svg = readFileSync(path.join(root, 'apps/capture/resources/northray-capture.svg'), 'utf8');
const out = path.join(root, 'apps/capture/streamdeck/com.northray.capture.sdPlugin/imgs');
const browser = await chromium.launch();
for (const [size, name] of [[256, 'plugin.png'], [512, 'plugin@2x.png']]) {
  const page = await browser.newPage({ viewport: { width: size, height: size }, deviceScaleFactor: 1 });
  await page.setContent(`<html><body style="margin:0;background:transparent">${svg.replace('<svg', `<svg width="${size}" height="${size}"`)}</body></html>`);
  await page.screenshot({ path: path.join(out, name), omitBackground: true, clip: { x: 0, y: 0, width: size, height: size } });
  await page.close();
}
await browser.close();
console.log('plugin icons written');
