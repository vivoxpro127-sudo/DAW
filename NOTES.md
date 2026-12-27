# Project notes

Read this first. It lets a new session carry on without repeating the brief.

## What this is

A standalone Windows 11 music program, replacing a web page called "Song workbench". Stems are loaded, then replaced part by part until every sound is calculated, with no recordings. Work goes in eight stages, and each one stops for the owner's approval.

## Where we are

- **Stage 1 (study and plan): approved** ("Approve with suggestions": every suggested default is now a decision).
- **Stage 2 (move it over): approved** (26 December 2026). Version 0.2.0 did not start on the owner's Windows 11; 0.2.1 fixes that: the owner reports that it starts and plays on their computer (26 December 2026). It plays in sole-use mode through the BT-W6 dongle at 48,000, 40 ms delay. Not yet known: the results of the listening list. Results, known differences and what is unproven: `docs/stage-2/1-results.md`.
- **Stage 3 (stems): built, now version 0.3.1, waiting for the owner's approval** (27 December 2026). 0.3.1 answers the owner's first report on 0.3.0: "I already loaded in the original mix", but the program had taken it for a stem or left it out. What it does, how well, and what is unproven: `docs/stage-3/1-results.md`.
- **Next, when the owner sends things:** act on both listening lists; try the first real ZIPs from Suno and from the corrected notebook (nobody has seen the exact names, rates and bit depths of Suno's files yet).
- **Then stage 4 (effects), after approval.** Presets and templates were promised for it. Give the plan first.

What the owner said that shapes later work:

  - **Highlighter is only an example** (26 December 2026). Any song, in any style, must work.
  - The owner makes their own high-quality stems, so splitting inside the program is an optional extra at most: the best ready-made splitters work at 44,100 only, which clashes with the rate rule for 48,000 songs.
  - The owner's stems come from their own Colab notebook (python-audio-separator 0.49.2). It writes `stems/`, `analysis.json` and `warped/` (time-stretched copies, never used here). A corrected copy was made for them: a ZIP with `stems/`, maybe `stems finer/`, `analysis.json`, `original.wav` or `.flac`, and `notes.mid` if there is one. It has only been tested with a stand-in splitter. It is not in this repository.
  - Other songs come from Suno, up to 12 stems, sometimes with MIDI.
  - **Notes must be worked out from the audio** (26 December 2026). Suno MIDI is only a bonus: not every song comes from Suno, and the owner gets 20 downloads a month there. So stage 5's note detection has to work without any MIDI, and must be able to save what it finds as a MIDI file.

## Rules that must never be broken

1. No lossy audio, ever: no MP3 and the like, in or out. Turning FLAC into WAV and back is allowed, because nothing is lost (the owner's correction, 26 December 2026; before that, WAV only). Prove it with the fingerprint inside the FLAC, and never change the rate on the way. Since stage 3 the program opens FLAC too. It saves WAV only.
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
| `docs/stage-2/1-results.md` | What stage 2 delivers, how close it is, what is unproven, listening list |
| `docs/stage-3/1-results.md` | The same for stage 3 |
| `docs/build-and-run.md` | Steps for the owner to run or build it |

## Decisions

All approved by the owner with "Approve with suggestions". The faults are described in `docs/stage-1/2-faults.md`.

| Subject | Decision |
|---|---|
| Who it is for | Only the owner |
| Size to design for | 24 stems of 10 minutes; 48,000 assumed; no note files assumed |
| Song and original files | Never in this public repository |
| Screen | Drawn by the program itself, no web page inside |
| Rate rule | Strict. Not even lower-rate copies for analysis |
| Chorus | Allowed on recordings too, later |
| Song without a WAV | 48,000 until its first WAV, then that file's rate |
| Browser to match | Chrome or Edge |
| S1, S2 synths leaning right | Centred. The old placement stays available as a switch |
| S3 to S11 | Fixed as suggested, except S8 (random stream) and S11 (note preview at a fixed level), which are copied |
| C1 to C9, F1 to F11 | Fixed as suggested |
| Still to come | Light/dark switch, copy and paste, select all in the note editor |
| Songs made of stems | Stems are played untouched. Whole-song compressors and even loudness start off, so the parts add up to exactly their sum |

The owner's computer: Windows 11 laptop, Intel N150 (a low-power processor), 16 GB memory, built-in Intel graphics. Keep every later stage light on the processor. Sound: Realtek High Definition Audio built in, but the owner listens only through Bluetooth headphones (aptX Lossless) on a Creative BT-W6 USB dongle. The program cannot see the Bluetooth link, which may compress the sound or change its rate, and adds delay.

Still wanted from the owner: both listening lists, and a ZIP of a real song.

## How the code is laid out

| Folder | Contents |
|---|---|
| `engine/` | The sound: instruments, effects, mixer, WAV, ZIP. No screen, no JUCE |
| `project/` | Songs, note files, song files, project folders, undo, automatic saving, playing (`Desk`), saving (`Export`). Dropped files (`Intake` names them, `Import` makes the song). Listening (`Detect` finds beats, `Ear` the rest). No JUCE |
| `app/` | The window and the sound card, with JUCE 9.0.7. `Session` joins the song, the sound and the files; `SoundOutput` is the only code that touches a sound card. `Timeline` draws ruler and waveforms, `SongPanels` holds the panels for speed, sections and checks, `Boxes` the windows for opening and saving |
| `tests/`, `tools/test.sh` | Automatic tests. `tests/screen/` presses the real buttons of the real screen, without a sound card (`screen_tests`, `--list`, `--pictures <folder>`). `tools/reference/` makes the browser and Node references |
| `tools/rate-rule.cmake` | Stops the build if a banned, rate-changing piece is used |
| `tools/windows-from-linux/` | Makes the Windows program on Linux, for trying it in Wine |

## The original files

Not stored here, because this repository is public and they contain the owner's song. Ask the owner for `Song_workbench.zip`. Never edit the originals. The two `.flac` files (vocals 24-bit, original band 16-bit, both 48,000 and 200.5 seconds) may now be used; turned into WAV they match their own fingerprints exactly. SHA-256 fingerprints:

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

## Technical facts found in stage 2

- At 48,000 every built-in sound matches the original to the last digit the file holds. The mix matches the browser to about −80 dB (different rounding of logarithms) with two known differences: the browser drops the last thousandth of a second of a fading echo, and its saved song starts with compressors that have not settled (first 0.05 seconds quieter). Here the compressors start settled, so that a saved song equals what was played.
- The browser's compressor works in blocks of 32 samples. Playing equals the saved file to −140 dB if it starts on such a block, otherwise to −60 dB, which cannot be heard.
- The original misreads note files that contain "system messages": later notes land in the wrong place. Here they are read properly (fault F12, found in stage 2).
- JUCE's sole-use mode passes the exact rate on, and has no conversion. Its ASIO code quietly takes another rate if the wanted one is missing, and does not notice a driver that accepts a rate but reports another. So `SoundOutput` checks the list before opening and the rate after opening, times a low-delay driver in silence before its first use, keeps timing the card while it plays, and reports a card that stops asking for sound.
- Role words that name singers are not in this repository. They live in `voice-words.txt` in the `builtin` folder beside the program, one per line.
- `builtin/` beside the program holds the supplied song (`highlighter.json`, and its recordings as WAV if there are any). It is never committed.
- `WORKBENCH_HOME` (an environment variable) moves songs and settings to a test folder.
- Fonts: Figtree and Unbounded are used if their `.ttf` files (Regular, SemiBold, ExtraBold; SemiBold) are in `app/assets/fonts`. Without them the program uses Segoe UI, which Windows has.

## Technical facts found in stage 3

- Stems are kept in memory at the file's own bit depth, not as wide numbers, so 24 stems of ten minutes take 4.5 GB at 24 bits. Opening that song's ZIP takes under 30 seconds here, playing it 9% of one core, saving it with all parts 46 seconds.
- **Time.** `Timing` turns bars into seconds. A song has one speed, or a list of speeds, one per bar if it drifts. Changing the speed of a song with recordings only moves the bar lines; without recordings it changes the music.
- **Listening** works at the song's own rate with plain sums, no trained model and no lower-rate copy. Beats: a pulse from where sounds start, then the best path through it. Bars: chord changes, bass and drums. The answers are marked as guesses (`guessedSpeed`, `guessedKey`, `guessedSections`) until the owner corrects or confirms them. `toFind` says what is still to be listened for.
- Measured on 36 artificial songs: 34 speeds, about 30 keys, 134 of 144 section borders right. Tune it on real songs, not on more artificial ones.
- **Lining up**: a stem is compared with the original mix at its seven loudest places. A shift is only reported if it makes the stem fit the original better after the other stems are taken away; without that check, very regular sounds gave a false alarm of one sample.
- **The original mix** is recognised by its name (`recognise`), by the title of the open song (`expect`), and in the end by its sound (`wholeAmong` in `Ear.cpp`): a stem that holds what all the others hold together is the finished song. The owner decides with one press; nothing changes by itself. If a mix had to be left out (other sample rate, MP3), the song remembers why (`originalLeftOut`), because messages at the top of the window pass.
- **Leaks** are only reported if the quiet moments of a stem really hold the sound of the others, not merely sound at the same moments.
- A stem that is saved untouched is written bit for bit, without the usual rounding noise (`WavWriter::fits`).
- The echo does nothing while there is nothing to echo. For stems without Space that saves most of the work.
- Song files carry the whole project under `workbench.project`. If the web page's own fields were changed since, those win.
- Projects are version 2. Version 1 (0.2.1) opens, and Highlighter then saves the very same samples as 0.2.1 did.
- In JUCE, an edit that rebuilds the rows must wait until the click that caused it is over (`callAsync` with a `SafePointer`), or the program crashes. `juce::String (x, 0)` prints all decimals.

## Trying the Windows program on Linux

- `tools/windows-from-linux/prepare.sh` makes the build kit. The finished program runs in Wine 9.
- **Wine is more forgiving than Windows.** Version 0.2.0 passed every test in Wine and did not start on the owner's Windows 11, because it lacked the note (`needs.manifest`) asking for version 6 of Windows' controls library. So each build now runs `check-functions.py`, which compares every function the program asks for with Microsoft's lists and fails if one is missing.
- `compare-headers.py` compares the free descriptions of Windows' interfaces with Microsoft's (NuGet package `Microsoft.Windows.SDK.CPP`, folders `um` and `shared`). Run it when JUCE or the kit changes. Last result: 126 the same, 0 different.
- Programs from this kit always draw without the graphics card (a change `prepare.sh` makes to its JUCE copy), because the other way cannot be seen in Wine. A build with Microsoft's compiler uses the card; `WORKBENCH_DRAWING=plain` turns that off for the main window.
- Wine has no working sole-use mode with event timing, so that path can only be tested on real Windows. With Wine's ALSA sound driver, JUCE's question about 64 channels crashes Wine itself; use its PulseAudio driver.
- The low-delay path was tested with a small pretend ASIO driver (not kept here, because it needs Steinberg's header): it records what it is sent, and can offer the wrong rates, lie about its rate, run at the wrong speed or vanish. Worth making again for later stages.
- `engine_tests` and `screen_tests` also build for Windows and pass in Wine.

## Working environment

- Cloud Linux machine: no Windows, no sound card. juce.com and steinberg.net are blocked.
- Work on branch `claude/clever-ptolemy-31qkld`. No pull request unless the owner asks.
