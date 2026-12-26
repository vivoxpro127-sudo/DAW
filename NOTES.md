# Project notes

Read this first. It lets a new session carry on without repeating the brief.

## What this is

A standalone Windows 11 music program, replacing a web page called "Song workbench". Stems are loaded, then replaced part by part until every sound is calculated, with no recordings. Work goes in eight stages, and each one stops for the owner's approval.

## Where we are

- **Stage 1 (study and plan): delivered, waiting for approval.** No program code has been written.
- Next: record the owner's answers below, then start stage 2.

## Rules that must never be broken

1. WAV only. Never convert audio from or to another format.
2. Never change a sample rate anywhere, even inside a feature. No playing faster or slower to change pitch. No higher rate inside effects.
3. One rate per project, taken from its first WAV. Refuse others and say why.
4. Play only through Windows exclusive mode or ASIO, at the project's rate. Never fall back.
5. If a feature seems to need a rate change, stop and ask.
6. Never remove or simplify an ability without asking. Never present unfinished work as finished.
7. Ask before anything that changes sound or behaviour. Tell the owner the cost and licence of any outside component first.
8. Plain language, short replies. Say if anything costs over $20.

## Documents

| File | Contents |
|---|---|
| `docs/stage-1/1-current-abilities.md` | Checklist for the first version |
| `docs/stage-1/2-faults.md` | Faults, each needing "fix" or "copy" |
| `docs/stage-1/3-design-and-risks.md` | Design, risks, licences, questions |

## Decisions

| Date | Decision | By |
|---|---|---|
| – | None approved yet | – |

## The original files

Not stored here, because this repository is public and they contain the owner's song. Ask the owner for `Song_workbench.zip`. Never edit the originals, and do not use or convert the two `.flac` files. SHA-256 fingerprints:

| File | Fingerprint |
|---|---|
| `index.html` | `999f3813b4d8e86354e54ff1a6bf9be1b13742a114abcb1cde3faccf4117e19a` |
| `app.js` | `24ba69b9b249c2b21ebcdf68cd8ffcf2470b5a8db261f71a9c57aa52783819da` |
| `engine.js` | `52a146588f5c866bd6428de0e0b7929405ab4aa971f2e97a01fd458c17c9e3c0` |
| `worker.js` | `1092bb308f9682be9e5d397504b38da43ae4f058b794d8585cc477e6d737ef98` |
| `songs/highlighter.json` | `d9e581e9201a30dde9eba4affee0042888797fd4c88122f547cb21e0703f4524` |

## Technical facts found in stage 1

For whoever writes the code. Measured with the original page in Chromium 159.

- `engine.js` runs in Node, and repeats exactly.
- Random numbers run in one stream per part (`rng(sound name length * 13 + 5)`), in note order. Unused draws must be kept, such as the first one in `organ`. Drum variations depend on a hit's place in the list.
- Each `DynamicsCompressorNode` delays by 288 samples (6 ms) at 48,000 and adds make-up gain: +3.28 dB for the first, +1.71 dB for the second. The finished song is therefore 576 samples later than single parts.
- `analog()` places layers with `sp * width * (u % 2 ? 1 : -1)`. With an even number of layers this sends both outer layers right. That is fault S1.
- `duck()` runs at 8,000 a second and the browser stretches it.
- Values fixed in samples that must become seconds: control updates every 16 (`analog`, `chorus`), 4096-long buffers (`string`, `chorus`), `string` fade-in of 50, `tines` 60, `organ` 240, 700 and 2400, kick click 1400, drum fade 300, hi-hat cut-off 480, shortest note 600, stretch lead-in 200, limiter 240.
- Values applied once per sample, so their tone changes with the rate: `string` damping and pick filter, `space` filter, all noise levels.
- Highlighter without vocals: loudness −10.74 before the final step, −14.00 after, peak −3.8 dB.
- JUCE classes that change rate and are banned: `AudioTransportSource` rate correction, `ResamplingAudioSource`, `SamplerVoice`, `dsp::Convolution`, `dsp::Oversampling`. Also banned: shared Windows audio and DirectSound.

## Working environment

- Cloud Linux machine: no Windows, no sound card. juce.com and steinberg.net are blocked.
- Work on branch `claude/clever-ptolemy-31qkld`. No pull request unless the owner asks.
