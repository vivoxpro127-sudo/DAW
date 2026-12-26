// Writes tests/data/phrases.json: short made-up phrases that exercise every sound. Nothing here is from a real song.
let s = 2026; const r = () => { s ^= s << 13; s >>>= 0; s ^= s >>> 17; s ^= s << 5; s >>>= 0; return s / 4294967296; }, pick = a => a[r() * a.length | 0], n3 = x => Math.round(x * 1000) / 1000;
const line = (notes, count, gap, lens) => { const o = []; let t = 0; for (let i = 0; i < count; i++) { o.push([n3(t), pick(lens), pick(notes), 30 + (r() * 97 | 0)]); t += pick(gap); if (i === (count * .7 | 0)) t += 24; } return o; };
const chords = [[57, 60, 64], [53, 57, 60, 65], [48, 55, 64, 72], [50, 57, 66]];
const block = () => { const o = []; let t = 0; for (let i = 0; i < 9; i++) { for (const n of pick(chords)) o.push([n3(t + r() * .08), pick([1.5, 3.8, 6]), n + pick([0, 0, 12]), 50 + (r() * 70 | 0)]); t += pick([2, 4, 4]); if (i === 6) t += 22; } return o; };
const kit = []; for (let i = 0; i < 48; i++) { if (i % 8 === 0) kit.push([i, .5, 36, 112]); if (i % 8 === 4) kit.push([i, .5, i > 24 ? 40 : 38, 104]); kit.push([i + .013, .4, i % 7 === 6 ? 46 : 42, 60 + (r() * 50 | 0)]); if (i === 0 || i === 32) kit.push([i, 1, 49, 100]); }
[[3, 37], [9, 39], [11, 51], [13, 70], [15, 53], [19, 82], [27, 45], [28.5, 45]].forEach(([t, n]) => kit.push([t, .5, n, 90]));
const bass = [[0, 4, 21, 100], ...line([24, 28, 31, 33, 36, 40, 43], 26, [1, 2, 2, 3], [.4, 1, 1.9, 3])].map(([a, b, c, d]) => [a, b, c, d]);
console.log(JSON.stringify({ bpm: 131, seconds: 12, phrases: { drums: kit, bass, line: line([52, 57, 60, 64, 67, 71, 76, 84, 100], 26, [1, 2, 2, 3], [.4, 1, 1.9, 5]), chords: block() } }));
