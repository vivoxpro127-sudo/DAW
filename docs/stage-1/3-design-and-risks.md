# 3. Design and main risks

## Recommendations

| Choice | Recommendation | Why |
|---|---|---|
| Language and toolkit | C++ with JUCE 9, as you preferred | Handles both output methods you named, version 3 plug-ins, windows and sound in one kit. I know of nothing better suited |
| Screen | Drawn by the program itself from the start, copying today's layout and colours | Reusing the web page needs Microsoft's built-in browser part. It would be quicker now, but would have to be rebuilt for the timeline and mixer |
| Building it | GitHub's Windows machines build it. You download and run it | You need no programming tools. I will also give steps for building it yourself |

## The four pieces

| Piece | Job |
|---|---|
| Sound engine | Makes all sound. Knows nothing about the screen, so tests can run it alone |
| Project keeper | Files, automatic saving, undo, recovery, opening older versions |
| Screen | Shows and changes the project. Never makes sound |
| Plug-in helper (stage 4 on) | Runs third-party plug-ins in separate small programs, so a crash cannot take yours down |

**One kind of block for everything.** Every instrument, sample player, effect and sound generator connects in the same way. Each one must state:

- its controls, and how to save and restore them
- any delay it adds, and how long its tail lasts
- whether it is calculated, a recording, or unknown (used later for the "fully procedural" check)

**The sound part never waits.** File reading, building parts and drawing happen elsewhere and hand over finished results.

## How live playback will match the saved file

1. Each part is calculated in full in the background, set to −23 loudness and kept in memory, as now.
2. Tone, pump, volume, echo and compressors run while playing.
3. Saving runs exactly the same steps, only faster. There is no second version of the sound code.
4. After an edit, the old version plays until the new one is ready, then they swap with a short fade.
5. In stage 6, notes played from a keyboard use the loudness setting from the last full build.

The only planned difference is the final loudness step. I suggest a "Hear as finished song" switch so you can preview it.

## Sample rate

**At 48,000** the goal is to match the original so closely that subtracting one from the other leaves near silence.

**At other rates** it will sound the same but not be identical. The original simply does not work properly there, so timings and filters must be reworked. I measured this by changing only the rate in the original:

| Sound | At 48,000 | At 192,000 |
|---|---|---|
| Picked bass, lowest notes | plays | **silent** |
| Picked bass, share of high tones | −14.9 dB | −8.4 dB (much brighter) |
| Crunchy guitar, share of high tones | −12.6 dB | −6.0 dB (much brighter) |
| Pop drums, share of high tones | −11.5 dB | −16.5 dB (duller) |

Random detail, such as snare noise, can only be alike, not identical, because there are more random numbers per second. I will test tone and loudness at 44,100, 48,000, 88,200, 96,000 and 192,000.

**Guarding the rule.** Several ready-made JUCE parts change the rate quietly: its file player, sampler, echo loader and distortion helper. I will not use them, and an automatic check will stop the build if one appears.

**Where the rule costs something**

| Feature | Effect of the rule |
|---|---|
| Finding notes and chords, splitting mixes | The best ready-made detectors work only at fixed lower rates. Without them I write my own, and chords will be less accurate. **See question 6** |
| Distortion | Strong settings can sound harsher, because the usual cure is a higher internal rate. I will use formulas that reduce this without one |
| Overload warnings | The broadcast "true peak" measure needs a higher internal rate. I will show ordinary peaks and leave a safety margin |
| Nudging stems | Moves in whole measurements only: 1/48,000 of a second |

## Playing through the sound card

- Only the two methods you named. No silent fallback to normal Windows sound.
- The program asks the card for the project's rate. If refused, it says so and does not play.
- While it plays this way, other programs will usually be silent.
- If the card is unplugged, playback stops, your position is kept, and nothing is lost.
- Some general-purpose low-delay drivers pass sound through normal Windows sound. The program cannot detect every case, so it will warn about the known ones.

## A project folder

| Item | Contents |
|---|---|
| `project.json` | Readable settings, with a version number |
| `Originals` | Exact copies of your WAV files, each with a fingerprint to prove nothing changed |
| `Fixed audio` | Parts you turned into audio |
| `Backups` | Automatic saves for crash recovery |

## What is prepared now for later stages

| Later need | Built in from stage 2 |
|---|---|
| Drifting speed, other beats to a bar | A speed map, holding one steady speed at first |
| Several sources per part, section by section | Each part holds a list of sources, with one entry at first |
| One drum at a time | Drum hits kept as separate types |
| Lining up delayed effects | Every block reports its delay |
| Controls that change over time | Every control accepts a moving value |
| Splitting a mix into stems | A slot for "make stems from this file" |

## What changes outside a browser

| Today | New program |
|---|---|
| Any audio type, silently changed to 48,000 | WAV only, never changed |
| Songs hidden inside the browser, lost if its data is cleared | Ordinary folders you can see and back up |
| Saving needs Claude | Saves straight to a folder or a zip |
| Shares the speakers with other programs | Has the sound card to itself |
| Uses at most three processor cores | Uses what your computer has |
| Works on phones and tablets | Windows 11 only |

## Bringing your songs across

This works today:

1. Open the workbench on claude.ai and choose a song from the list.
2. Press **Save files** and make sure **Song file** is ticked.
3. Repeat for every song, and keep the zips.

The new program will open those zips or the song files inside. It then asks for the WAV recordings, since song files never contain them. Your edits, words, sections and settings all come across. Undo history does not.

If you added recordings in the browser and no longer have the files, tell me. The browser still holds exact copies, and I can make a one-off way to save them.

## Testing

- **Automatic tests** on every change: each of the 26 sounds against the original, the full mix, note files, saving and undo.
- **Subtracting:** your finished song from the current version against the new one, with any remainder explained.
- **Limits:** I work on a machine with no Windows, no sound card and no ears. I can prove the numbers. Only you can check real playback, and each stage will have a short listening list.

## Costs and licences

Nothing is needed yet, and I will ask before adding anything.

| Component | Cost | Terms |
|---|---|---|
| JUCE 9 | Free up to $20,000 a year in revenue or funding. Then $40 a month or $800 once, per person | Private code allowed. Or free without limit if your code is published under the AGPLv3 licence |
| Low-delay driver kit (ASIO) | Free | Comes with JUCE under the GPLv3 licence. Sharing a closed program needs a free signed agreement with Steinberg |
| Version 3 plug-in kit | Free | MIT licence: any use, keep the notice |
| Compressor method from the Chrome browser | Free | Keep its notice in the "About" window. I will confirm the exact text in stage 2 |
| Two fonts | Free | SIL Open Font License |
| Building on GitHub's Windows machines | Free for a public repository. A private one gets a limited free monthly allowance | Past the allowance GitHub charges. I will tell you before that point. If the allowance is tight, you can build on your own computer instead |
| Certificate that stops Windows' "unknown program" warning | Paid, yearly | Optional. Only useful if you share the program |

Prices come from web searches in December 2026. My network blocks juce.com and steinberg.net, so please check there before relying on them: [JUCE 9 licence](https://juce.com/legal/juce-9-licence/), [JUCE 9 pricing unchanged](https://forum.juce.com/t/juce-9-no-pricing-or-eula-changes/69000), [Steinberg's ASIO questions and answers](https://forums.steinberg.net/t/asio-sdk-proprietary-licensing-faq/1044024), [plug-in kit licence](https://steinbergmedia.github.io/vst3_dev_portal/pages/VST+3+Licensing/VST3+License), [GitHub build allowance](https://docs.github.com/en/billing/concepts/product-billing/github-actions).

## Main risks

| Risk | Plan |
|---|---|
| The browser's compressors are not fully described in the workbench or the public standard | Follow Chrome's published code and compare against the real browser, which I can run here |
| Note detection makes mistakes, more so under the strict rate rule | Mark doubtful notes, make correcting quick, use your note files first |
| A plug-in crashes, or changes the rate inside itself | Separate helper programs, and a clear warning |
| Your sound card cannot run at the project's rate | The program reports which rates the card accepts |
| Windows blocks or warns about a program with no certificate | Steps to allow it, or build it on your own computer |
| The whole plan is very large | Each stage ends with something you can use |

## Questions

| No. | Question | If you have no preference |
|---|---|---|
| 1 | Is the program only for you, or will it be shared or sold? | Only for you |
| 2 | Your processor, memory and sound card? How many stems, and how long? | I design for 24 stems of 10 minutes |
| 3 | Where do your stems come from, and at what sample rate? Do you have note files for them? | 48,000, no note files |
| 4 | The project repository is **public**. Can you make it private? | I keep your song and the original files out of it |
| 5 | Screen drawn by the program, or the web page reused at first? | Drawn by the program |
| 6 | May a detector make a lower-rate copy that is only analysed, never heard or saved? | No. The rule stays strict |
| 7 | Chorus bends pitch by up to about a third of a semitone, using a delay that wobbles. The current sounds use it. Is it allowed on recordings too? | Yes, since you listed chorus |
| 8 | Which rate should a song use when it has no WAV yet? | 48,000 until the first WAV, then that file's rate |
| 9 | Which browser do you use for the workbench? | Chrome or Edge |

## What I need for stage 2

1. The vocals and original band as WAV. The current recordings are labelled 48,000, two-channel, 200.5 seconds, at 24 bits (vocals) and 16 bits (band). The WAVs must hold the same audio, or subtracting will not work.
2. A zip saved from the current workbench, with Highlighter unchanged and all four boxes ticked.
