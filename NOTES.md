# Project notes

Read this first. It lets a new session carry on without repeating the brief.

## What this is

A standalone Windows 11 music program. **The goal since 27 December 2026 (the owner changed it):** stems go in, and the program turns them into notes, gives each one an instrument and effects, and plays the song with them. It began as a replacement for a web page called "Song workbench".

## Where we are

- **Stage 1 (study and plan): approved** ("Approve with suggestions": every suggested default is now a decision).
- **Stage 2 (move it over): approved** (26 December 2026). Version 0.2.0 did not start on the owner's Windows 11; 0.2.1 fixes that: the owner reports that it starts and plays on their computer (26 December 2026). It plays in sole-use mode through the BT-W6 dongle at 48,000, 40 ms delay. Not yet known: the results of the listening list. Results, known differences and what is unproven: `docs/stage-2/1-results.md`.
- **Stage 3 (stems): version 0.3.1.** Its checks of the stems against the original mix were what the owner stopped: "We're getting lost in endless checks and validations. That is not the point of this."
- **The new goal (27 December 2026).** The owner's words: "The goal should be to input the stems, which I've shown I can source from Google Colab notebook. Convert them into MIDI files and assign virtual instruments with virtual effects. I can hear for myself whether the result is acceptable. It's not necessary to validate that step. So I'm giving you complete authority to completely redesign this entire project if that's what it takes." And: "That's all I plan to drop into the program. The program has to do everything else, including convert to MIDI." So the eight stages no longer count.
- **Version 0.4.0: built, sent to the owner** (27 December 2026). What it does, how well, and what is unfinished: `docs/version-0.4/1-results.md`.
- **The owner tried 0.4.0 on their real song** (27 December 2026): the bass is good; the drums are wrong and the synths have gaps; `instrumental.wav` must be treated as the whole track without the vocals; if no accurate notes can be made, keep the stem; no list of songs, just drop the stems (and the original, if needed).
- **Version 0.5.0** answers those four points: `docs/version-0.5/1-results.md`.
- **The owner's verdict on 0.5.0** (27 December 2026): "It's a vast improvement. There are now very easily identifiable patterns, and the kicks are all in the right place."
- **Paused.** The owner is separating the stems of a few different tracks and will report how the program does on them. Start with what they say: 0.5.0 has only been tried on one real song.
- **Next ideas. The owner likes all of them, but said to wait before building any** (27 December 2026). Do not start until they say so: a block view (one row per part, one block per 8 bars, to switch, copy and move patterns); better sounds (own samples and VST3 plug-ins played by the same notes); tidying tools (split or join rows, move a drum hit to another sound); mixing parts of several songs; then installer, user guide and presets. Open question to them: rearrange and remix first, or better sounds first?
- **Small thing promised for the next version:** in the box for bringing in files (`app/src/Boxes.cpp`), "The whole band in one file (used if its stems are not here)" is out of date and gets cut off. It should say that it is the whole track without the vocals. "Other" should say that it includes synths.

What the owner said that shapes later work:

  - **Highlighter is only an example** (26 December 2026). Any song, in any style, must work.
  - The owner makes their own high-quality stems, so splitting inside the program is an optional extra at most: the best ready-made splitters work at 44,100 only, which clashes with the rate rule for 48,000 songs.
  - The owner's stems come from their own Colab notebook (python-audio-separator 0.49.2). It writes `stems/`, `analysis.json` and `warped/` (time-stretched copies, never used here). A corrected copy was made for them: a ZIP with `stems/`, maybe `stems finer/`, `analysis.json`, `original.wav` or `.flac`, and `notes.mid` if there is one. It has only been tested with a stand-in splitter. It is not in this repository.
  - Other songs come from Suno, up to 12 stems, sometimes with MIDI.
  - **Notes must be worked out from the audio** (26 December 2026). Suno MIDI is only a bonus: not every song comes from Suno, and the owner gets 20 downloads a month there. So finding notes has to work without any MIDI (it does since 0.4.0).
  - The notebook writes `out/<title>/stems/` with `vocals.wav`, `drums.wav`, `bass.wav`, `other.wav` and `instrumental.wav`, and does nothing with MIDI. Exactly these files get dropped. `instrumental.wav` is everything but the vocals, so the program keeps it as a muted row (`Part::band`). `other.wav` holds the synths.
  - **All their tracks are built alike** (27 December 2026): "the main elements are added every 16 bars, or minor elements are added every 8 bars, and it's really quite repeatable and easy to learn as a pattern after that. [...] you can assume that all the following tracks will stick to this pattern". And: "Once a consistent pattern has emerged, anything that is missing can be filled in a logical fashion."
  - Their choices for the sound: instruments use **the sounds from the stems**; **one row per synth**; what the notes do not explain goes in **a quiet row** of its own. Kick drums hold a steady volume, other drums repeat their volume pattern, and the brightness of the original must stay.
  - **Stop tuning on made-up songs, and ask before guessing** about anything that changes the sound.
  - No go-ahead is needed for each step any more, but keep telling cost and licence of outside parts, and say plainly what is unfinished.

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
| `docs/version-0.4/1-results.md` | What 0.4.0 does, how well, and what is unfinished |
| `docs/version-0.5/1-results.md` | What 0.5.0 changes, how well it does, when a stem is kept, and what is unfinished |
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
| Vocals | Stay a recording. Their melody is written down as notes, as an extra |
| Outside note model | Basic Pitch by Spotify, Apache 2.0, free. MuScriptor was not used: not for commercial use, locked, and it works at 16,000 only |
| Songs made of stems | Stems are played untouched. Whole-song compressors and even loudness start off, so the parts add up to exactly their sum |

The owner's computer: Windows 11 laptop, Intel N150 (a low-power processor), 16 GB memory, built-in Intel graphics. Keep every later stage light on the processor. Sound: Realtek High Definition Audio built in, but the owner listens only through Bluetooth headphones (aptX Lossless) on a Creative BT-W6 USB dongle. The program cannot see the Bluetooth link, which may compress the sound or change its rate, and adds delay.

Still wanted from the owner: both listening lists, and a ZIP of a real song.

## How the code is laid out

| Folder | Contents |
|---|---|
| `engine/` | The sound: instruments, effects, mixer, WAV, ZIP. No screen, no JUCE |
| `project/` | Songs, note files, song files, project folders, undo, automatic saving, playing (`Desk`), saving (`Export`). Dropped files (`Intake` names them, `Import` makes the song). Listening (`Detect` finds beats, `Ear` the rest). **Stems to notes and instruments:** `Convert` runs it all; `Loops` works out drums and synths of songs built from loops; for the rest `NoteModel` and `NoteFinder` find notes, `DrumFinder` drums, `Attack` exact moments, `Learn` makes instruments and kits, `Taught` holds what was taught. No JUCE |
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
- `builtin/` beside the program held the supplied song up to 0.4 (`highlighter.json`, and its recordings as WAV if there are any). It is never committed.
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

## Technical facts found for version 0.4

- **The rate rule holds.** Basic Pitch normally wants 22,050. Here its input picture is worked out directly at the song's own rate (`NoteModel`), so no sound is ever converted. Its numbers are in `project/thirdparty/basic-pitch`, made by `tools/make-note-model.py`.
- **Notes.** The model proposes far too many notes. `NoteFinder` gives each one 31 clues, and small decision trees choose, twice: the second time they also see which neighbours were chosen. Taught with invented music only (`tools/teaching`).
- **Drums.** A small network finds hits. Rules after it matter as much: of two alike drums at one moment only the surer one counts; hats that a kick or snare seems to hold are checked against hats that sound alone; hats that come in two lengths become closed and open.
- **Instruments.** `OwnTone` holds the strength of 28 overtones at 9 moments, plus 14 values for the instrument's body, all calculated anew for each note at the song's rate. `fitTone` in `Learn` fits all notes of a stem at once. `OwnKit` holds single drum hits, unmixed from each other by least squares, played at their own pitch only.
- **Following the stem.** `Course` keeps how loud a stem is in 26 ranges of tones over time; `follow` moves the instrument towards it (0.6 for tones, 0 for drums).
- **Parts.** A part keeps its stem as one of its `sources`. `Part::stem()` says which, `converted()` whether notes were made from it, `ownSound()` which made instrument it has. "Hear the stems" plays `asBareStem`.
- **Unfinished work goes on.** `Song::findNotes` is saved in the project, so closing the program half way does no harm. `takeIn` puts the result into a song that was edited meanwhile.
- **Effects** at rest change nothing, bit for bit. Playing equals saving, so no effect may move by itself: Width first had a slow wobble, which depended on when you pressed Play.
- MIDI files use 4,800 ticks per beat. 24,000 made long songs look damaged to some programs.
- The made drum kits are WAV files in `Instruments/` inside the project folder, and go along when a project is packed. Projects are version 3; versions 1 and 2 open.

## Technical facts found for version 0.5

- **`Loops`** (drums, and every stem that is not bass or voice). A picture of the stem, laid exactly on the sixteenth notes, is cut into blocks of 8 bars. Each block becomes one loop of 1, 2 or 4 bars, the middle of its repeats. A small network (`Net`) learns up to 28 drum or 48 synth sounds together with their places; alike ones are joined, sounds that always come together are glued, unclear ones are split. The loops are laid over the whole song again: levels that are nearly equal become equal, gaps in a steady drum pattern are filled. Then every sound is cut out of the stem, all of them are played, compared with the stem and corrected, four times.
- **Before all that** the stem is compared with itself one loop later (`itself`). Below `kRepeats` it has no pattern, and the older way is used. `canLoop`: the song needs one number of beats in every bar.
- **Keep the stem or not:** `closeEnough` in `Convert.h`. The notes are played and must reach .6 (drums .7) and 95% of `itself`. Measured on the owner's song: drums .79 with `itself` .75, synths .74 with .72; 0.4.0 reached .70 and .38. The packed Windows program gives exactly the numbers of the Linux build. Counting which tone of the main line is loudest gives 406 of 464 for the result and 407 for the stem itself, so that count cannot get better. A howl through noise reaches .66 with 48 sounds although it has no pattern, which is why a fixed limit alone is not enough.
- **Sounds.** `KitSound`: key, take, usual drum, name, and the other notes in it if it is a chord. The part plays them through `ownKit`, each at its own pitch. A key that never occurs borrows its neighbour's sound, moved in pitch by changing its tones, not its speed. For another instrument and for MIDI files `writtenOut` turns chords into all their notes. `soundRows` gives the rows of the note editor.
- **Rows.** `Part::from` is the stem that a row was made of, `Part::band` marks the whole track without the vocals. `Song::insteadOf` says what is heard instead of a part, so that nothing is heard twice. `moveStem` and `removePart` take the rows along.
- **Synths** are sorted into rows by when they play, not by how they sound. Sounds without a clear pitch go to "Effects".
- **The start.** The program opens without a song (`DropHere`). The last one is offered as "Go on with ...". Highlighter no longer comes with the program; `Library` can still open it.
- Projects are version 4. Versions 1 to 3 open.
- The owner's real stems are private and were only in the session's scratch folder. Never commit them or anything cut from them, nor the title.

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
