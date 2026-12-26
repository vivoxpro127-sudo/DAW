// Makes small made-up note files (.mid) and notes down what the original's reader makes of them.
// Use: node note-files.js path/to/original/engine.js > ../../tests/data/note-files.json
const E = require(require('path').resolve(process.argv[2])), out = [];
const vl = v => { const o = [v & 127]; while (v >>= 7) o.unshift(v & 127 | 128); return o; }, u4 = v => [v >>> 24, v >>> 16 & 255, v >>> 8 & 255, v & 255], T = s => [...Buffer.from(s, 'utf8')];
const file = (beat, ...tracks) => [...T('MThd'), 0, 0, 0, 6, 0, 1, 0, tracks.length, beat >> 8, beat & 255, ...tracks.flatMap(t => { const b = [...t.flatMap(([d, ...x]) => [...vl(d), ...x.flat()]), 0, 255, 47, 0]; return [...T('MTrk'), ...u4(b.length), ...b]; })];
const meta = (d, k, x) => [d, 255, k, ...vl(x.length), x], speed = (d, bpm) => { const u = Math.round(6e7 / bpm); return meta(d, 81, [u >> 16, u >> 8 & 255, u & 255]); }, name = s => meta(0, 3, T(s));
const add = (what, bytes) => out.push({ what, bytes: Buffer.from(bytes).toString('base64'), original: E.readMidi(Uint8Array.from(bytes).buffer) });
add('plain, with words and sections', file(480, [name('Test song'), speed(0, 131), meta(0, 6, T('Intro')), meta(7680 + 100, 6, T('Verse 1'))], [name('Vocal line'), [0, 192, 53], meta(0, 5, T('Hel')), [0, 144, 60, 96], [240, 128, 60, 0], meta(0, 5, T('lo')), [0, 144, 62, 80], [500, 144, 62, 0]]));
add('running status, channel 10 and two channels in one track', file(96, [speed(0, 120), [0, 153, 36, 100], [24, 36, 0], [0, 38, 90], [24, 38, 0], [0, 144, 40, 70], [0, 193, 33], [0, 145, 41, 60], [96, 129, 41, 0], [0, 128, 40, 0]]));
add('several speeds', file(480, [speed(0, 90), speed(1920, 127.5), speed(9600, 100)], [name('Strings'), [0, 144, 60, 100], [960, 128, 60, 0], [960, 144, 64, 100], [480, 128, 64, 0], [7440, 144, 67, 100], [480, 128, 67, 0]]));
add('no speed given, no names, overlapping and unfinished notes', file(384, [[0, 144, 50, 64], [10, 144, 50, 65], [90, 128, 50, 0], [90, 128, 50, 0], [5, 144, 52, 1], [1, 144, 52, 0], [30, 146, 70, 127]], [[7, 147, 71, 127], [50, 131, 71, 0]]));
// (no system messages here: the original skips too little of them and then misreads every later note)
add('pedal, slides and pressure to skip', file(480, [name('Lead'), [0, 176, 64, 127], [3, 224, 0, 80], [0, 208, 40], [0, 160, 60, 5], [0, 192, 81], [0, 144, 72, 99], [480, 128, 72, 64]]));
add('speed first given later', file(480, [[0, 144, 60, 90], [480, 128, 60, 0], speed(0, 150), [0, 144, 61, 90], [4800, 128, 61, 0]]));
console.log(JSON.stringify(out, null, 1));
