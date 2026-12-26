// Runs every original sound on the test phrases and prints a fingerprint of the result: exact, down to the last digit.
// Use: node make-fingerprints.js path/to/engine.js tests/data/phrases.json > tests/data/fingerprints.txt
const { E, crc, fs } = require('./engine48.js'), P = JSON.parse(fs.readFileSync(process.argv[3], 'utf8'));
for (const id in E.SOUNDS) for (const k of id.startsWith('drums') ? ['drums'] : id.startsWith('bass') ? ['bass'] : ['line', 'chords']) {
  const o = E.render({ sound: id, notes: P.phrases[k] }, P.bpm, P.seconds);
  console.log('part', id, k, crc(o[0]), o[1] ? crc(o[1]) : '-');
}
const d = E.duck(P.phrases.drums, P.bpm, P.seconds, 8000), s = E.space(1.5, 11);
console.log('pump', crc(d)); console.log('room', crc(s[0]), crc(s[1]));
const a = E.render({ sound: 'syn-bright', notes: P.phrases.chords }, P.bpm, P.seconds), m = a.map(x => x.map(v => v * 3)); E.master(m[0], m[1]); console.log('final', crc(m[0]), crc(m[1]));
console.log('wav', crc(E.wav24(a))); console.log("loudness", E.loudness(a[0], a[1]));
