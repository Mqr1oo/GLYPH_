// Saves each .card of cards.html as a 1600 x 1200 JPEG in ../images/.
//   node shoot.mjs <puppeteer-core dir> <chrome exe>
import { createRequire } from 'node:module';
import { mkdirSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const [pptrDir, chromeExe] = process.argv.slice(2);
const require = createRequire(join(pptrDir, 'package.json'));
const puppeteer = require(pptrDir);
const here = dirname(fileURLToPath(import.meta.url));
mkdirSync(join(here, '..', 'images'), { recursive: true });
const names = ['01-cover', '02-features', '03-inside', '04-build', '05-app', '06-print'];

const browser = await puppeteer.launch({ executablePath: chromeExe, headless: true, args: ['--no-sandbox'] });
const page = await browser.newPage();
await page.setViewport({ width: 1600, height: 1200, deviceScaleFactor: 1 });
await page.goto(pathToFileURL(join(here, 'cards.html')).href, { waitUntil: 'networkidle0', timeout: 60000 });
await page.evaluate(() => document.fonts.ready);
console.log('fonts', await page.evaluate(() => [document.fonts.check('40px "League Gothic"'), document.fonts.check('20px "JetBrains Mono"')]));
const cards = await page.$$('.card');
for (let i = 0; i < cards.length; i++) {
  await cards[i].screenshot({ path: join(here, '..', 'images', `${names[i]}.jpg`), type: 'jpeg', quality: 90 });
}
console.log('cards', cards.length);
await browser.close();
