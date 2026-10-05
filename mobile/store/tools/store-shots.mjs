// Google Play screenshots of the real app (served locally), connected to a
// simulated GLYPH: a fictional team in the Dolomites. Android phone size,
// 360 x 800 at 3x = 1080 x 2400. frames.py adds the captions.
//   python -m http.server 8790   (from the repository root)
//   node mobile/store/tools/store-shots.mjs <puppeteer-core dir> <chrome exe> <out dir>
import { createRequire } from 'node:module';
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';

const [pptrDir, chromeExe, outDir] = process.argv.slice(2);
const require = createRequire(join(pptrDir, 'package.json'));
const puppeteer = require(pptrDir);
mkdirSync(outDir, { recursive: true });

const browser = await puppeteer.launch({ executablePath: chromeExe, headless: true, args: ['--no-sandbox', '--hide-scrollbars'] });
const page = await browser.newPage();
await page.setViewport({ width: 360, height: 800, deviceScaleFactor: 3, isMobile: true, hasTouch: true });
page.on('pageerror', (e) => console.log('pageerror', e.message));
await page.evaluateOnNewDocument(() => {
  try { localStorage.setItem('glyph_guide_seen_v3', '1'); } catch (e) {}
  // As inside the Android app: the native bridge is there (no web-only bits).
  window.GlyphNative = { isApp: true, platform: 'android', features: { usb: true }, usb: { devices: async () => [] } };
});
await page.goto('http://127.0.0.1:8790/dashboard/glyph.html', { waitUntil: 'networkidle2', timeout: 60000 });
await page.addStyleTag({ content: '#toasts{display:none!important}' });
const wait = (ms) => new Promise((r) => setTimeout(r, ms));

await page.evaluate(() => {
  const ov = document.getElementById('glyph-security-overlay'); if (ov) ov.style.display = 'none';
  window.sendCmd = async () => true;
  window.bleWrite = async () => true;
  window.armLegacyProbe = () => {};
  const feed = (l) => handleIncomingData({ target: { value: new TextEncoder().encode(l) } });
  onConnected();
  ['SYS_VER:05.10.26', 'SYS_CAPS:books|rm|routefit|setup|cfg|clock|pair|trip|hold|routemem|lic|terrain|repeater',
   'SYS_LIC:ok|3C84279F1A20', 'SYS_SETUP:done', 'SYS_CFG:1|868|60|GLYPH-01', 'SYS_PAIR:1|1|1', 'SYS_TIME:14:32',
   'SYS_BATT:86', 'SYS_SATS:11', 'SYS_ENV:9.6,64', 'SYS_GPS:46.61420,12.29610', 'SYS_HEALTH:OK', 'SYS_SD:1',
   'SYS_REC:0', 'SYS_TEAMNAME:ALPINE', 'SYS_SEC:1', 'SYS_PWR:0',
   'SYS_MATE:MAYA|46.62510|12.30210|40', 'SYS_MATE:SAM|46.60390|12.28200|95', 'SYS_STATE_END'].forEach(feed);
  for (const id of ['setup', 'usb-setup', 'lic-setup', 'pair-banner', 'custom-modal']) {
    const el = document.getElementById(id); if (el) el.style.display = 'none';
  }
  const box = document.getElementById('chat-box');
  if (box) box.innerHTML = '';
  appendMsg('[ALPINE] MAYA: At the upper hut. Taking a 20 min break', 'rx', { restored: true });
  appendMsg('Copy. We are 1.5 km behind you, on the red trail', 'tx', { status: 'sent', restored: true });
  appendMsg('[ALPINE] SAM: Fog coming in over the ridge, stay on the marked path', 'rx', { restored: true });
  appendMsg('Got it. Meet you at the cross in 40 min', 'tx', { status: 'sent', restored: true });
  appendMsg('[ALPINE] MAYA: Perfect, tea is on me', 'rx', { restored: true });
});
const tab = async (id, idx) => {
  await page.evaluate((id, idx) => switchTab(id, document.querySelectorAll('.nav-btn')[idx]), id, idx);
  await wait(900);
};
const shot = async (name) => { await page.screenshot({ path: join(outDir, name + '.png') }); console.log('shot', name); };

await tab('tab-status', 0); await shot('1-status');
await tab('tab-comms', 1);
await page.evaluate(() => { const b = document.getElementById('chat-box'); if (b) b.scrollTop = b.scrollHeight; });
await shot('2-comms');
await tab('tab-map', 2);
await wait(2500);
console.log('route:', await page.evaluate(async () => {
  document.getElementById('start-location').value = 'Misurina';
  document.getElementById('end-location').value = 'Rifugio Locatelli';
  setRouteProfile('foot');
  const route = await fetchRoute('foot', [L.latLng(46.5826, 12.2539), L.latLng(46.6369, 12.3061)]);
  if (!route) return 'no route';
  showRouteSummary('Misurina → Rifugio Locatelli · On foot');
  showRoute(routePath(route));
  creditRouters();
  return (route.distance / 1000).toFixed(2) + ' km';
}));
await wait(6000);
await shot('3-route');
await page.evaluate(() => {
  const s = document.getElementById('route-sheet');
  if (s && !s.classList.contains('collapsed')) toggleSheet();
  map.setZoom(map.getZoom() + 1);
});
await wait(6000);
await shot('4-map');
await tab('tab-files', 3); await shot('5-files');
await tab('tab-control', 4); await shot('6-control');
await page.evaluate(() => {
  const el = document.getElementById('usb-setup');
  el.style.display = '';
  el.classList.remove('done');
  document.getElementById('usb-title').textContent = 'Install firmware';
  showUsbIntro();
  document.getElementById('usb-skip').textContent = 'Close';
  document.getElementById('usb-ready').classList.add('hidden');
  document.getElementById('btn-usb-flash').textContent = 'Install';
  document.getElementById('usb-code-row').classList.add('hidden');
  el.classList.add('show');
  el.setAttribute('aria-hidden', 'false');
});
await wait(800);
await shot('7-install');
await browser.close();
