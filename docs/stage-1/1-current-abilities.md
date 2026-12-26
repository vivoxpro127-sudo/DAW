# 1. What the workbench does today

This is the checklist for the first version. Every numbered line must work in the new program and match the original, unless you change it.

**How it was checked.** I read all of the code and ran the original page here, unmodified. I left out the two recordings, as you asked. The zip is identical to the copy on your claude.ai account.

**Words used**

| Word | Meaning |
|---|---|
| dB | Unit of level. 6 dB up is about double the signal |
| Loudness | The broadcast measure of how loud something seems. −14 is typical for streaming, −23 is quieter |
| Step | A quarter of a beat. There are 16 in a bar |
| Note file | A `.mid` file: which notes are played, with no sound in it |
| Compressor | Turns loud moments down automatically |

## Corrections to your list

| Your list | What the code does |
|---|---|
| Files open by button or by dragging | Only note files and song files can be dragged in, one at a time. **Dropped audio is ignored** |
| Optional vocal and original band recordings | Any audio type the browser can read is accepted, not only WAV. The new program will take WAV only |
| Highlighter | Nine parts: drums, bass, synth, guitar, strings, one vocal recording, and three muted guide-voice parts, one per singer |
| Pump with the beat | Not offered on drums |
| Undo and redo, 60 steps | Leaves out solo, repeat, play position and "Hear the original band". Cleared when you change song |
| Light and dark | Follows the computer's setting. There is no switch |
| Loudness of the finished song | Set to −14. Playback is not. Highlighter without vocals plays at −10.7, so the saved file is about 3 dB quieter than what you hear |
| Remove a saved song | The second press must come within 4 seconds |

## A. Songs

| No. | Ability |
|---|---|
| A1 | Opens with the song used last, or Highlighter |
| A2 | Song list: Highlighter plus every saved song |
| A3 | "Open a song" window: name, note or song file, vocals, original band, Cancel, Open |
| A4 | File types: `.mid`, `.midi`, `.json` |
| A5 | Dropping a note or song file opens that window with the file filled in |
| A6 | If no name is typed, uses the song file's title, or else the file name |
| A7 | Messages for: no file chosen, not a note file, damaged file, no notes inside, not one of our song files |
| A8 | Adding vocals mutes the guide voices, places the vocal above them and replaces any earlier vocal |
| A9 | "Start this song again" (built-in) or "Remove this song" (others), with a second press to confirm |
| A10 | Song length is the end of the last note plus 2 seconds, rounded up |

**Reading a note file**

| No. | Ability |
|---|---|
| A11 | The speed used for most of the song becomes the song's speed. Notes at other speeds keep their real timing |
| A12 | One part per track and channel. Channel 10 is drums |
| A13 | Reads part names, section markers (moved to the nearest bar) and sung words |
| A14 | Guesses each part's role from its name, then from any words, then from its instrument number |

**Starting values given to each role**

| Role | Sound | Volume (dB) | Pump (dB) | Space | Colour |
|---|---|---|---|---|---|
| Drums | Tight pop kit | 3 | 0 | 0.08 | yellow `#ffd91a` |
| Bass | Round synth bass | 1 | 8 | 0.15 | pink `#ff5fa8` |
| Synth | Warm 80s synth | −2 | 6 | 0.18 | cyan `#35d6f5` |
| Guitar | New wave guitar | −4 | 3 | 0.25 | green `#7be04a` |
| Strings | 80s string machine | −4 | 4 | 0.30 | orange `#ff9a3d` |
| Keys | Electric piano | −4 | 4 | 0.22 | lilac `#b79bff` |
| Brass | Synth brass | −4 | 0 | 0.18 | coral `#ff7a59` |
| Lead | Hollow new wave synth | −2 | 0 | 0.22 | blue `#4d8dff` |
| Voice (guide) | Guide voice | 4 | 0 | 0.12 | magenta `#e85bff` |
| Voice (recording) | – | 4 | 0 | 0 | magenta `#e85bff` |

Tone starts at 0 for all. Highlighter has its own saved values, which will be copied exactly.

## B. Playing

| No. | Ability |
|---|---|
| B1 | Play and pause. Starts again from the beginning if at the end |
| B2 | Display: time, total time, section name, bar number |
| B3 | Section buttons, sized by length, with the current one marked. A song without sections gets one every 8 bars |
| B4 | "Repeat section" repeats the current section. Pressing another section moves the repeat |
| B5 | Click on any part to jump there. A line shows the position on every part |
| B6 | "Hear the original band" (shown only if there is one). Vocals carry on, other parts go silent and dim |
| B7 | At the end, playback stops and returns to the start |
| B8 | A changed sound swaps in during playback with a 0.04 second fade |

## C. Parts

| No. | Control | Range | Step | Notes |
|---|---|---|---|---|
| C1 | Sound list | 26 sounds | – | The matching family is listed first. Drum parts see drum kits only, other parts never do |
| C2 | Volume | −24 to 14 dB | 0.5 | |
| C3 | Mute | on/off | – | Muting the drums also stops the pump |
| C4 | Solo | one part at a time | – | Overrides mute. Not saved |
| C5 | More / Close | – | – | One part open at a time |
| C6 | Tone | −1 to 1 | 0.05 | Up to 10 dB darker or brighter above 2,400 vibrations a second |
| C7 | Space | 0 to 1 | 0.02 | Amount sent to the shared room echo |
| C8 | Pump with the beat | 0 to 14 dB | 0.5 | Dips on each kick and snare. Not on drums |
| C9 | Picture of the part | – | – | Notes drawn by pitch and strength, or the vocal's waveform |
| C10 | Messages on the part | – | – | Building, percent built, megabytes loaded, recording missing |

**Band styles (C11).** One press changes every part except voices. The matching style stays highlighted.

| Role | Closest to Suno | 80s new wave | Club night | Soft and dreamy | Punchy pop |
|---|---|---|---|---|---|
| Drums | Tight pop | Big 80s | Club | Soft | Punchy |
| Bass | Round synth | Picked guitar | Rubbery | Deep smooth | Gritty |
| Synth | Warm 80s | Hollow new wave | Bright wide | Soft dreamy pad | Plucky |
| Guitar | New wave | New wave | Muted | Clean | Crunchy |
| Strings | 80s machine | 80s machine | Smooth | Smooth | 80s machine |
| Keys | Electric piano | Glassy bells | Pop organ | Glassy bells | Electric piano |
| Brass | Synth brass | Synth brass | Synth brass | Soft dreamy pad | Synth brass |
| Lead | Hollow new wave | Hollow new wave | Bright wide | Glassy bells | Plucky |

## D. Note editor

| No. | Ability |
|---|---|
| D1 | Shows 2, 4 (at first) or 8 bars, with Earlier and Later buttons. Follows playback |
| D2 | Drag a note to move it, or its right edge to change its length. Drums have no length |
| D3 | Double-click an empty spot to add a note: strength 95, half a beat long |
| D4 | Choose several by dragging across empty space. Shift adds to the choice, Shift-click adds or removes one |
| D5 | Delete, Softer and Louder buttons. Strength moves by 10, between 15 and 125 |
| D6 | "Snap to beat", on at first except for voices. It moves notes in whole steps |
| D7 | Clicking a note plays it, unless the song is playing. It ignores the part's volume, tone and space |
| D8 | Word box on voice parts, for one chosen note |
| D9 | Shows the notes in view plus 3 either side, at least 15 rows, with C notes labelled |
| D10 | Drums show named rows: kick, snare, clap, tom, hi-hat, open hat and crash always, others if used |
| D11 | Notes stay between 12 and 108 and cannot start before the song |

## E. Keyboard and mouse

| No. | Keys | Action |
|---|---|---|
| E1 | Space | Play and pause |
| E2 | Ctrl+Z, Ctrl+Shift+Z | Undo, redo |
| E3 | Left, Right in the editor | Move chosen notes one step, or a quarter step with snap off |
| E4 | Up, Down in the editor | Move one semitone, or an octave with Shift |
| E5 | Delete, Backspace in the editor | Remove chosen notes |
| E6 | Tab, Enter, Esc, arrows on sliders | Normal behaviour: move between controls, press, close a window, adjust |

Every control also has a name for screen readers. That will be kept.

## F. Saving

| No. | Ability |
|---|---|
| F1 | "Save files" window: finished song (ticked), each part (not ticked), note file (ticked), song file (ticked) |
| F2 | One `.zip` named after the song, parts in a `Parts` folder, characters Windows dislikes removed |
| F3 | WAV, 48,000 measurements a second, 24-bit, two-channel, with 1.5 seconds of tail |
| F4 | Finished song: every unmuted part. Solo and "Hear the original band" are ignored |
| F5 | Each part: volume, tone, space and pump included; whole-mix compressors and loudness step left out. Muted parts are skipped |
| F6 | Note file: names, notes, words, sections, speed, always marked four beats to a bar |
| F7 | Song file: everything except the recordings |
| F8 | Progress messages, and it waits for unfinished parts |
| F9 | Changes kept automatically half a second after each edit |
| F10 | Undo and Redo buttons, greyed out when empty |

**What a song file holds:** title, speed, length, sections, where the original band is, and for each part its name, role, sound, volume, pump, space, tone, mute, notes, and for a recording its location and measured loudness. A note is start, length, pitch, strength and an optional word.

## G. How the sound is made, in order

**Building each instrument part (G1)**

1. Each note is calculated by one of five methods: layered synth, plucked string, bell tone, organ or drum hit.
2. If the sound uses "even out" or "drive", the part is first set to a fixed peak level.
3. Effects run in this order: even out → drive → tone filters → chorus. They restart after gaps of more than about 2.6 seconds between notes.
4. The whole part is set to a loudness of −23, so changing a sound never upsets the balance.

**Mixing (G2)**, for playback and saving alike

1. Tone → pump dip → volume.
2. A share goes to one room echo, which is calculated, not recorded. It lasts 1.5 seconds.
3. Recorded vocals are matched to the same −23 loudness. The original band is not.
4. First whole-mix compressor: starts at −16 dB, 2:1, reacts in 0.015 s, lets go in 0.2 s.
5. Boost of 1.35 times.
6. Second whole-mix compressor: starts at −3 dB, 20:1, reacts in 0.002 s, lets go in 0.1 s.

**Hidden behaviour measured in the browser (G3).** Each compressor also delays the sound by 0.006 seconds and adds its own boost of 3.3 and 1.7 dB. None of this is written in the workbench code, but it is part of the sound and will be copied.

**Finished song only (G4):** loudness set to −14, peaks held below −1 dB by looking 0.005 seconds ahead, then rounded to 24 bits with a tiny fixed noise.

## H. The 26 sounds

The new program will take every number from the original code. Listed here are the method and effects.

| Sound | Name in files | Method | Effects in order | Output |
|---|---|---|---|---|
| Tight pop kit | `drums-pop` | drum hits | even out (starts −10 dB, 2:1) | two-channel |
| Big 80s kit | `drums-80s` | drum hits | even out (starts −10 dB, 2:1) | two-channel |
| Club kit | `drums-house` | drum hits | even out (starts −10 dB, 2:1) | two-channel |
| Punchy kit | `drums-punchy` | drum hits | even out (starts −10 dB, 2:1) | two-channel |
| Soft kit | `drums-soft` | drum hits | even out (starts −10 dB, 2:1) | two-channel |
| Round synth bass | `bass-round` | layered synth | drive 0.35 → 4 tone filters | centre |
| Rubbery bass | `bass-rubber` | layered synth | drive 0.3 | centre |
| Gritty bass | `bass-gritty` | layered synth | drive 0.8 → 2 tone filters | centre |
| Deep smooth bass | `bass-deep` | layered synth | drive 0.8 | centre |
| Picked bass guitar | `bass-picked` | plucked string | even out (starts −22 dB, 3:1) → drive 0.35 → 3 tone filters | centre |
| Warm 80s synth | `syn-warm` | layered synth | 3 tone filters → chorus (80s two-voice) | two-channel |
| Bright wide synth | `syn-bright` | layered synth | 3 tone filters → chorus (slow wide) | two-channel |
| Plucky synth | `syn-pluck` | layered synth | 2 tone filters → chorus (80s two-voice) | two-channel |
| Soft dreamy pad | `syn-soft` | layered synth | 2 tone filters → chorus (string-machine three-voice) | two-channel |
| Hollow new wave synth | `syn-hollow` | layered synth | 2 tone filters → chorus (80s two-voice) | two-channel |
| Synth brass | `syn-brass` | layered synth | 1 tone filter → chorus (slow wide) | two-channel |
| Electric piano | `key-electric` | bell tone | 1 tone filter → chorus (slow wide) | two-channel |
| Glassy bells | `key-bell` | bell tone | chorus (80s two-voice) | two-channel |
| Pop organ | `key-organ` | organ | drive 0.2 → chorus (slow wide) | two-channel |
| 80s string machine | `str-machine` | layered synth | 4 tone filters → chorus (string-machine three-voice) | two-channel |
| Smooth strings | `str-smooth` | layered synth | 4 tone filters → chorus (slow wide) | two-channel |
| New wave guitar | `gtr-newwave` | plucked string | even out (starts −24 dB, 3.5:1) → 5 tone filters → chorus (guitar-pedal) | two-channel |
| Clean guitar | `gtr-clean` | plucked string | even out (starts −22 dB, 2.5:1) → 4 tone filters | two-channel |
| Muted guitar | `gtr-muted` | plucked string | even out (starts −22 dB, 3:1) → 2 tone filters → chorus (guitar-pedal) | two-channel |
| Crunchy guitar | `gtr-crunch` | plucked string | even out (starts −26 dB, 4:1) → drive 2.2 → 4 tone filters | two-channel |
| Guide voice (ooh) | `voice-guide` | layered synth (voice setting) | 1 tone filter → chorus (slow wide) | two-channel |

## I. Look

| No. | Ability |
|---|---|
| I1 | Yellow header, white or near-black page, one bright colour per role |
| I2 | Fonts Figtree and Unbounded, now loaded from the internet. They will be built in. Both are free to include (SIL Open Font License) |
| I3 | Sharp on high-resolution screens, and rearranges itself when the window is narrow |
| I4 | Short hints on sections and parts, and visible outlines when using the keyboard |
