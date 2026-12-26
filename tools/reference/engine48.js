// Loads the owner's original engine.js without changing it. Give its path as the first argument of any tool here.
const fs = require('fs'), m = { exports: {} };
new Function('module', 'self', fs.readFileSync(process.argv[2], 'utf8'))(m, {});
const table = Array.from({ length: 256 }, (_, i) => { for (let k = 0; k < 8; k++) i = i & 1 ? 0xedb88320 ^ i >>> 1 : i >>> 1; return i >>> 0; });
const crc = x => { const d = new Uint8Array(x.buffer, x.byteOffset, x.byteLength); let c = ~0; for (let i = 0; i < d.length; i++) c = table[(c ^ d[i]) & 255] ^ c >>> 8; return (~c >>> 0).toString(16).padStart(8, '0'); };
module.exports = { E: m.exports, crc, fs };
