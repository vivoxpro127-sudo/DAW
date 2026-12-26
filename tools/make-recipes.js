// Writes engine/src/Recipes.cpp from the original engine.js, so that no setting is copied by hand.
// Use: node tools/make-recipes.js path/to/original/engine.js > engine/src/Recipes.cpp
const fs = require('fs'), src = fs.readFileSync(process.argv[2], 'utf8');
const m = { exports: {} };
new Function('module', 'self', src.replace('const api = { SR,', 'const api = { KITS, V: { analog, string, tines, organ, ooh }, SR,'))(m, {});
const { SOUNDS, KITS, V, GROUPS } = m.exports, q = JSON.stringify, o = [];
const put = (name, v, d) => v === undefined || v === d ? '' : `.${name} = ${v}, `;
const W = { saw: 'saw', pulse: 'pulse', tri: 'triangle', sine: 'sine' }, F = { lp: 'lowPass', hp: 'highPass', bp: 'bandPass', bell: 'bell', hs: 'highShelf', ls: 'lowShelf' };
const C = { juno: 'eighties', solina: 'stringMachine', pedal: 'pedal', wide: 'wide' };
// the guide voice is a layered synth whose settings sit inside its own function
const voice = Function('return ' + src.match(/analog\(L, R, at, len, note, vel, (\{ osc.*?\}), rand\);\n\}/s)[1])();
const synth = p => { const f = p.flt; return `.synth = { .layers = { ${p.osc.map(l => `{ ${put('wave', 'Wave::' + W[l.t])}${put('level', l.g, 1)}${put('width', l.w, .5)}${put('widthWobble', l.pwm, 0)}${put('octave', l.o, 0)}}`).join(', ')} }, ${put('voices', p.uni, 1)}${put('detune', p.det, 0)}${put('spread', p.width, 0)}.attack = ${p.amp[0]}, .decay = ${p.amp[1]}, .sustain = ${p.amp[2]}, .release = ${p.amp[3]}, .cutoff = ${f.cut}, ${put('resonance', f.q, .7)}${put('sweep', f.env, 0)}${put('sweepAttack', f.a, .002)}${put('sweepDecay', f.d, .2)}${put('sweepHold', f.s, 0)}${put('keyFollow', f.key, .4)}${put('strengthFollow', f.vel, 1.2)}${put('vibrato', p.vib, 0)}${put('noise', p.noise, 0)}${put('drive', p.drive, 0)}}`; };
for (const id in SOUNDS) {
  const s = SOUNDS[id], p = s.p || {}, f = s.fx || {}; let g, body;
  if (s.kit) { const k = KITS[s.kit], { kick: a, snare: b, hat: h, mix = {} } = k; g = 'drumKit'; body = `.kit = { { ${a.f}, ${a.top}, ${a.bend}, ${a.hold}, ${a.dec}, ${a.drv}, ${a.click}, ${a.cf} }, { ${b.f}, ${b.body}, ${b.dec}, ${b.gate || 0}, ${b.bg}, ${b.ng}, ${b.lo}, ${b.hi}, ${b.clap || 0} }, { ${h.tune}, ${h.dec}, ${h.open}, ${h.metal}, ${h.noise}, ${h.hp} }, ${mix.snare ?? .8}, ${mix.hat ?? .26} }`; for (const x in mix) if (!['snare', 'hat'].includes(x)) throw Error('new drum level ' + x); }
  else if (s.v === V.analog) { g = 'layeredSynth'; body = synth(p); }
  else if (s.v === V.ooh) { g = 'layeredSynth'; body = synth(voice); }
  else if (s.v === V.string) { g = 'pluckedString'; body = `.string = { ${put('ring', p.t60)}${put('damping', p.damp)}${put('pick', p.pick)}${put('position', p.pos)}${put('release', p.rel)}${p.dbl ? `.second = ${p.dbl}, .doubled = true ` : ''}}`; }
  else if (s.v === V.tines) { g = 'bellTone'; body = `.bell = { ${put('depth', p.idx)}${put('ratio', p.ratio)}${put('ring', p.t)}${put('release', p.rel)}${p.trem ? '.tremolo = true ' : ''}}`; }
  else if (s.v === V.organ) { g = 'organ'; body = `.organ = { { ${p.bars.map(b => `{ ${b[0]}, ${b[1]} }`).join(', ')} } }`; }
  else throw Error('unknown generator for ' + id);
  o.push(`        { .id = ${q(id)}, .name = ${q(s.n)}, .generator = Generator::${g}, ${s.mono ? '.oneChannel = true, ' : ''}\n          ${body},\n          ${f.squash ? `.evenOut = EvenOut { ${f.squash.join(', ')} }, ` : ''}${put('drive', f.drive, 0)}${f.eq ? `.tone = { ${f.eq.map(([t, a, b, c]) => `{ FilterType::${F[t]}, ${a}, ${b}${c ? ', ' + c : ''} }`).join(', ')} }, ` : ''}${f.chorus ? `.chorus = ChorusKind::${C[f.chorus]}, ` : ''}},`.replace(/\n\s+\},$/, ' },'));
}
console.log(`// Made by tools/make-recipes.js from the original engine.js. Change the tool, not this file.
#include "Recipes.h"

namespace wb {

const std::vector<Recipe>& recipes() {
    static const std::vector<Recipe> all {
${o.join('\n')}
    };
    return all;
}

const Recipe& recipeFor(const std::string& id) {
    const Recipe* spare = nullptr;
    for (auto& r : recipes()) { if (id == r.id) return r; if (std::string(r.id) == "syn-warm") spare = &r; }
    return *spare;
}

const std::vector<SoundGroup>& soundGroups() {
    static const std::vector<SoundGroup> all { ${GROUPS.map(([n, p]) => `{ ${q(n)}, ${q(p)} }`).join(', ')} };
    return all;
}

} // namespace wb`);
