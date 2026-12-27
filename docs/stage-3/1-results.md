# Stage 3: stems

Drop in the stems of any song, in any style, and the program fills itself: a row per part, speed, bars, key and sections. Highlighter was only the example.

| Word | Meaning |
|---|---|
| Stem | A recording of one part of a song, such as the drums |
| Original mix | The finished song as one recording |
| dB | Unit of level. 40 dB below the music is one hundredth of its size, 60 dB one thousandth |
| MIDI file | A file with notes instead of sound |

## What you asked for

| Asked for | Result |
|---|---|
| Drop several files at once | Works: a ZIP, a folder, or loose WAV and FLAC files. You see what each file was taken for, and can correct it, before anything is made |
| Your notebook's stems and Suno's stems | Both kinds of name are recognised, and names from other tools. Tested with ZIPs made here in those shapes. **Not yet with a real one from you** |
| Any bit depth, different lengths | Works |
| One sample rate per song | A file at another rate is refused, with the reason. MP3 and the like are refused too |
| Stems lined up, warning, nudging | Works, by comparing each stem with the original mix. **Line it up** corrects a stem. You can also move it by hand, down to the smallest step there is |
| Name, colour, label | Works, plus a note to yourself for each part |
| Speed, bars, key, sections | Worked out from the sound, and marked with **?** until you say they are right |
| Speed that drifts, other bars than 4/4 | Works. The bar lines follow the music |
| Correct everything by hand | Works. **Tap along** and a **Click** help |
| Compare with the original mix | Works, at the same place in the song. It can come with the stems or later. If it was taken for a stem, **Check the stems** notices and puts it right with one press (since 0.3.1) |
| What the stems are missing | **Check the stems** says how much, and where. **Hear what is missing** plays it. **Add what is missing as a part** keeps it |
| Originals never changed | They are copied into the song's folder exactly, and compared by fingerprint |
| Volume, left to right, mute, solo, repeat a section | Works |
| Export | The whole song, each part, notes and song file, for the whole song, one section or any bars. 16, 24 or 32 bits, ZIP or folder, with a report of the sources |
| Pack a song for another computer | In **Save files** |
| Room for splitting a mix into stems later | Yes. Each part can hold several versions of its recording |

## Changed in 0.3.1

You had loaded the original mix, and the program said it had none. Two faults could cause that:

- **A mix named only after its song was taken for one more stem.** It then played on top of the others. The program now knows it by the song's title, and otherwise by its sound: a file that holds what all the stems hold together is the finished song.
- **A mix that could not be used was forgotten too soon.** If its sample rate differed from the stems, or it was an MP3, the message about it disappeared after some seconds. It now stays, and **Check the stems** repeats the reason.

New buttons: **Choose the original mix** and **Use it as the original mix** in **Check the stems**, and **Use as the original mix** under **More** of each stem. Nothing about the sound of a song has changed.

## Extras, because you use stems from two places

- **Versions.** A part can hold two recordings, for example from Suno and from your notebook. Choose per section which one plays.
- **Leaks.** The check says in which stems the other parts can still be heard.
- **Doubles.** It also says when two stems hold nearly the same sound.
- **MIDI in the ZIP.** The notes are attached to the stem they belong to, shown over its waveform, and can be edited and played with a built-in sound.

## How stems are treated

- A stem at volume 0 is **not touched**. Saved at its own bit depth, it comes out bit for bit the same.
- The parts add up to exactly their sum. That is why the whole-song compressors and the even loudness step start **off** for songs made of stems. You can switch them on.
- A recording that holds the same music as others, such as `instrumental`, starts muted, so nothing sounds twice.
- `warped` copies from the notebook are never used, because they were stretched.

## How well it listens

Measured on 36 songs made here, whose right answers are known, and on Highlighter. Real recordings are harder.

| Found | Right |
|---|---|
| Speed and bar lines | 34 of 36 |
| Key | about 30 of 36 |
| Places where a section starts | 134 of 144 |
| Highlighter | 131.00 beats a minute, C minor |

Names of sections, such as Verse and Chorus, are guesses. Without vocals they are called Part A, Part B and so on. If the ZIP holds a MIDI file or your notebook's `analysis.json`, those are used instead of guessing.

## The largest song: 24 stems of ten minutes

Tried here on a faster computer than yours, with a 4.3 GB ZIP.

| Step | Result |
|---|---|
| Opening the ZIP | Under 30 seconds |
| Listening to it | About 25 seconds more. You can already play |
| Memory | 4.5 GB |
| Playing | 9% of one processor core, screen included |
| Saving the song and all 24 parts | 46 seconds |

Expect your laptop to need roughly two to four times as long. This is an estimate. A usual song (12 stems, 4 minutes) is a fifth of this size.

## How it was checked

- 55 automatic tests of the sound and the files, as Linux and as Windows code.
- 10 automatic tests that press the real buttons on the real screen, as Linux and as Windows code.
- The Windows program itself, in Wine (software that runs Windows programs on Linux): a ZIP dropped in, played, one late stem lined up, everything saved. **Each saved part equals the original stem in every sample, and the saved song is exactly their sum.**
- Highlighter with its real recordings, saved by 0.2.1 and by this version: all seven files are the same in every sample.

## Not finished or not proven

- **No real ZIP from Suno or from your corrected notebook has been tried.**
- **Notes from the sound itself come in stage 5.** Until then, a stem without a MIDI file has no notes. Stage 5 will work them out without Suno, and save them as a MIDI file.
- **Presets and templates come in stage 4**, together with the effects they will hold.
- Still open from stage 2: no real low-delay (ASIO) driver has been tried, building with Microsoft's own tools is untried, and there is no installer yet.

## Listen for these

Use a ZIP of a real song, best one that is very different from Highlighter.

1. Drop the ZIP on the window. Is each file taken for the right part?
2. **Speed, bars and key**, then **Click**, then Play. Is the click on the beat, and the high click on the first beat of each bar? Also near the end of the song?
3. **Hear the original mix**, on and off while playing. Same place, same loudness, no jump?
4. **Check the stems**, then **Hear what is missing**. Does it make sense? Is any stem wrongly called late or early?
5. Mute, solo and drag volume while playing. Smooth, without clicks?
6. Save one section as WAV and play it elsewhere. The same as here?
7. Open Highlighter. Does it still sound as before?

## Outside pieces and cost

Nothing was added and nothing was bought. The part that reads FLAC was written for this program.

## Needed from you

1. Your approval, or what should change.
2. How the listening list went. One ZIP of a real song is worth more than any test made here.
