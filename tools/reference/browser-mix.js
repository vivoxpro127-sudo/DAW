// Plays a made-up test song through the owner's original page in a real Chromium browser and keeps the exact result.
// Use: node browser-mix.js path/to/original/folder tests/data/mix-song.json output-folder
// The page is not changed: only the song it loads first is swapped for the test song. Needs Playwright.
const pw = require('playwright'), http = require('http'), fs = require('fs'), path = require('path');
const [, , root, songFile, out] = process.argv; process.argv[2] = path.join(root, 'engine.js');
const { E } = require('./engine48.js'), song = JSON.parse(fs.readFileSync(songFile, 'utf8')), P = JSON.parse(fs.readFileSync(path.join(__dirname, '../../tests/data/phrases.json')));
const floatWav = ch => { const n = ch[0].length, b = Buffer.alloc(58 + n * 8); b.write('RIFF', 0); b.writeUInt32LE(50 + n * 8, 4); b.write('WAVEfmt ', 8); b.writeUInt32LE(18, 16); b.writeUInt16LE(3, 20); b.writeUInt16LE(2, 22); b.writeUInt32LE(48000, 24); b.writeUInt32LE(384000, 28); b.writeUInt16LE(8, 32); b.writeUInt16LE(32, 34); b.write('fact', 38); b.writeUInt32LE(4, 42); b.writeUInt32LE(n, 46); b.write('data', 50); b.writeUInt32LE(n * 8, 54); for (let i = 0; i < n; i++) { b.writeFloatLE(ch[0][i], 58 + i * 8); b.writeFloatLE(ch[1][i], 62 + i * 8); } return b; };
for (const t of song.tracks) if (typeof t.notes === 'string') t.notes = P.phrases[t.notes];
// the "recording" is a built part made quieter, so both programs can make the very same one
const rec = E.render({ sound: 'key-bell', notes: P.phrases.line }, song.bpm, song.seconds).map(x => x.map(v => v * .3));
(async () => {
  const serve = { '/songs/highlighter.json': JSON.stringify(song), '/recording.wav': floatWav(rec) }, T = { '.html': 'text/html', '.js': 'text/javascript' };
  const s = http.createServer((q, r) => { let p = q.url.split('?')[0]; if (p === '/') p = '/index.html'; if (serve[p]) return r.end(serve[p]); const f = path.join(root, p); if (!/^\/(index\.html|app\.js|engine\.js|worker\.js)$/.test(p)) { r.writeHead(404); return r.end(); } r.writeHead(200, { 'content-type': T[path.extname(f)] }); r.end(fs.readFileSync(f)); }).listen(0);
  await new Promise(ok => s.on('listening', ok)); const b = await pw.chromium.launch(), p = await b.newPage(); console.log('Chromium', b.version());
  await p.goto('http://localhost:' + s.address().port + '/'); await p.waitForFunction(() => window.workbench?.song && workbench.state.pending === 0 && !workbench.state.loading && workbench.state.built === workbench.song.tracks.length, null, { timeout: 60000 });
  const get = async which => { const t = await p.evaluate(async which => { const o = await workbench.bounce(which < 0 ? undefined : workbench.song.tracks[which]); return o.map(x => { const u = new Uint8Array(x.buffer.slice(x.byteOffset, x.byteOffset + x.byteLength)); let q = ''; for (let i = 0; i < u.length; i += 32768) q += String.fromCharCode(...u.subarray(i, i + 32768)); return btoa(q); }); }, which); return t.map(x => { const u = Buffer.from(x, 'base64'); return new Float32Array(u.buffer.slice(u.byteOffset, u.byteOffset + u.length)); }); };
  fs.mkdirSync(out, { recursive: true });
  fs.writeFileSync(path.join(out, 'browser-mix.wav'), floatWav(await get(-1)));
  for (let i = 0; i < song.tracks.length; i++) fs.writeFileSync(path.join(out, `browser-part-${i}.wav`), floatWav(await get(i)));
  console.log('recording loudness', (await p.evaluate(() => workbench.song.tracks.find(t => t.audio).lufs))); await b.close(); s.close();
})();
