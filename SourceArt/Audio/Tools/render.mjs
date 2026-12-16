// Renders the slice sound set (card AUD-02, It's History, a game by Apoth/TP).
//
// Every sound is synthesised by the audio engine in SourceArt/Audio/Demo/index.html,
// rendered offline in headless Chromium, and written as a 44.1 kHz 16-bit WAV to
// SourceArt/Audio/Renders/<folder>/<asset>.wav. The list is Data/Audio/slice_manifest.json.
// Same manifest + same engine = same files (every render is seeded).
//
// Run from the repo root:   node SourceArt/Audio/Tools/render.mjs [id-filter]
// Needs Playwright with Chromium (require('playwright')).
import { createRequire } from 'node:module';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const require = createRequire(import.meta.url);
const { chromium } = require('playwright');

const here = path.dirname(fileURLToPath(import.meta.url));
const repo = path.resolve(here, '..', '..', '..');
const manifest = JSON.parse(fs.readFileSync(path.join(repo, 'Data', 'Audio', 'slice_manifest.json'), 'utf8'));
const outRoot = path.join(repo, 'SourceArt', 'Audio', 'Renders');
const filter = process.argv[2] || '';

const browser = await chromium.launch();
const page = await browser.newPage();
const errors = [];
page.on('pageerror', e => errors.push(e.message));
page.on('console', m => { if (m.type() === 'error') errors.push(m.text()); });
await page.goto(pathToFileURL(path.join(repo, 'SourceArt', 'Audio', 'Demo', 'index.html')).href);
await page.waitForFunction(() => typeof window.IHRender === 'function');

const report = [];
for (const s of manifest.sounds) {
  if (filter && !s.id.includes(filter)) continue;
  const job = { ...s };
  if (s.kind === 'oneshot') {
    job.seconds = await page.evaluate(id => (window.IHGame[id] || [0])[0], s.id);
    if (!job.seconds) { errors.push(`no GAME entry for ${s.id}`); continue; }
  }
  const r = await page.evaluate(j => window.IHRender(j), job);
  const dir = path.join(outRoot, s.folder);
  fs.mkdirSync(dir, { recursive: true });
  const file = path.join(dir, `${s.asset}.wav`);
  fs.writeFileSync(file, Buffer.from(r.wav, 'base64'));
  const row = { id: s.id, file: path.relative(repo, file).split(path.sep).join('/'), seconds: +r.seconds.toFixed(3), channels: r.channels, peakDb: r.peakDb, rmsDb: r.rmsDb, loop: s.loop };
  report.push(row);
  console.log(`${s.id.padEnd(26)} ${row.seconds.toFixed(2).padStart(6)} s  ${r.channels}ch  peak ${r.peakDb} dB  rms ${r.rmsDb} dB`);
}
await browser.close();

if (!filter) fs.writeFileSync(path.join(outRoot, 'render_report.json'), JSON.stringify(report, null, 1) + '\n');
const silent = report.filter(r => r.rmsDb < -60);
if (silent.length) errors.push(`silent renders: ${silent.map(r => r.id).join(', ')}`);
if (errors.length) { console.error('ERRORS:\n' + errors.join('\n')); process.exit(1); }
console.log(`${report.length} files rendered, no errors`);
