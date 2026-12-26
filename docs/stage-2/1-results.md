# Stage 2: moved over

Every line of the [checklist](../stage-1/1-current-abilities.md) now has a working match in the Windows program. Nothing was removed.

**How it was checked.** 28 automatic tests, run both as Linux and as Windows code, plus the Windows program itself, used by mouse and keyboard in Wine (software that runs Windows programs on Linux). **Version 0.2.1 starts and plays on the owner's Windows 11 computer.** Which kind of sound output it used there, and the listening list below, are still to be confirmed.

**First try on Windows 11: version 0.2.0 did not start** ("The procedure entry point TaskDialogIndirect could not be located"). Windows holds two versions of one of its libraries, and the program must say which it needs. Microsoft's build tools add that note; the Linux build left it out, and Wine does not mind. Version 0.2.1 has the note. All its other Windows functions were then checked against Microsoft's own lists, and none is missing. That check now runs with every build.

| Word | Meaning |
|---|---|
| dB | Unit of level. A difference "80 dB below the music" is one ten-thousandth of its size |
| Sole use | The Windows mode that gives one program the sound card to itself |
| Low-delay driver | Steinberg's driver system (ASIO), supplied by the sound card's maker |

## Checklist

| Group | Result |
|---|---|
| A. Songs | Works. A5 with real dragging from Windows' file window is for you to check; the same steps were tested by opening files with the program |
| B. Playing | Works through a pretend low-delay driver. Sole use cannot be tested here (see below) |
| C. Parts | Works. "Megabytes loaded" (C10) has no counterpart, because nothing is downloaded |
| D. Note editor | Works |
| E. Keyboard and mouse | Works |
| F. Saving | Works. You can also choose 16, 24 or 32-bit, and a folder instead of a ZIP |
| G. Sound | Matches, with the measured differences below |
| H. The 26 sounds | All 26 match |
| I. Look | Works, except the lettering (I2): Windows' own Segoe UI is used for now |

## How close the sound is, at 48,000

| Compared | Difference |
|---|---|
| Each of the 26 sounds, against `engine.js` | None that the file can hold |
| Single parts mixed, against Chromium | 130 to 147 dB below the music |
| Whole mix, against Chromium | 80 dB below the music |
| **All of Highlighter with its real recordings**, saved by the web page in Chromium and by this program | See below |
| What you hear, against the file you save, in the Windows program | 128 dB below the music, which is 24-bit rounding |

**All of Highlighter, subtracted** (`tools/reference`, synths placed as on the web page, lined up in time)

| Saved file | Typical difference | Why |
|---|---|---|
| Vocals | None that the file can hold | |
| Drums | 133 dB below the music | 24-bit rounding |
| Bass, synth, guitar, strings | 61 to 68 dB below | Only the Pump fix you approved (S7). These are the parts that use Pump |
| Finished song | 68 dB below | The Pump fix again. With Pump at zero: 83 dB below, which is point 1 |

The web page's finished song also starts 0.012 seconds late, which is the approved fix S3. In the rows above this table, Pump was worked out the web page's way, so that everything else could be compared.

**Known differences, all explained**

1. **Whole mix, 80 dB below.** The browser rounds one sum inside its compressors differently. It cannot be heard.
2. **First 0.05 seconds of a saved song.** The browser starts its compressors unsettled, so its opening is quieter (peak about 6 dB lower). Here they start settled, so the saved song equals what you hear.
3. **End of a fading echo.** The browser drops the last thousandth of a second. This program does not.
4. **Synths are centred.** This was your decision. The old placement is a tick box under "Sound output".

## What is different on purpose

| Change | Why |
|---|---|
| The other approved faults are fixed | See [the list](../stage-1/2-faults.md) |
| New fault F12, fixed | The web page put notes in the wrong place when a MIDI file held certain extra messages from hardware |
| "Sound output" button | Choose the card. Also holds the two switches: match the original band's loudness, place synths as before |
| "Hear as finished song" button | Plays with the final loudness step, so it equals the saved file |
| Low-delay drivers are timed for about 1.3 seconds, in silence, the first time you press Play | Some accept a rate and run at another. If so, nothing is played and you are told |
| The top bar stays in view when you scroll | So Play is always there |
| The sound card is handed back 15 seconds after you stop | Other programs are silent while this one has sole use |

## Not finished or not proven

- **Only one of the two ways to play may have been proven.** The program played on the owner's computer, through either sole use or a real low-delay driver; which one is not yet known. Here, sole use could not be tested (Wine lacks it), and the low-delay path was tested with a pretend driver.
- **The full mix has not been compared with a song saved in your own browser**, only with one saved by the same web page in Chromium here.
- **Building with Microsoft's own tools is untried.** The supplied program was built on Linux. The makers of JUCE officially support only Microsoft's tools, so a lightly adjusted private copy was used.
- **The supplied program draws its window without the graphics card.** The other way could not be tested here. It looks the same, but may feel less smooth on a very large screen. A program built with Microsoft's tools uses the graphics card.
- **No installer yet.** It is a folder you copy. The installer comes at the end, as in your brief.

## Listen for these

1. Play Highlighter from the start. Any clicks, gaps or crackle?
2. Play the same section here and on the web page. The synths should sit in the middle here; everything else should sound the same.
3. "Repeat section": is the join smooth?
4. Change a sound while playing. Does it swap without a click?
5. Drag Volume, Tone, Space and Pump while playing. Smooth?
6. "Hear the original band" with your WAV: does it start together with the vocals, and is it equally loud?
7. "Hear as finished song", then save and play the saved WAV elsewhere. The same?
8. Unplug the sound card while playing. You should get a message, not a frozen program.

## Outside pieces and cost

Nothing was bought.

| Piece | Cost and terms |
|---|---|
| JUCE 9.0.7 (window and sound card) | Free while you earn under $20,000 a year from it, or if the source is public under AGPLv3 |
| ASIO parts, inside JUCE | Free under Steinberg's terms |
| Exact maths functions (Sun's `fdlibm`, as adapted for Chrome) | Free. Notice shown under About |
| Compressor method from Chrome | Free (BSD). Notice shown under About |
| Runtime parts of the Linux build (MinGW-w64, GCC) | Free. Notice shown under About |

## Needed from you

1. What "Now playing at" says under Sound output, for each sound output you use.
2. How the listening list went.
3. The ZIP saved from the web page, with all four boxes ticked.
4. GitHub access for the Claude app, so the work is stored safely.
