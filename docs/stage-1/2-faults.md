# 2. What is broken or unfinished

Please say **fix** or **copy as it is** for each. If you only say "use your suggestions", I will follow the last column.

"Tested" means I made it happen in the original page. "Read" means it is clear from the code but I did not run it.

## Sound

| No. | What happens | How I know | My suggestion |
|---|---|---|---|
| S1 | **Warm 80s synth and 80s string machine play only in the right speaker.** The left is completely silent. Both are in Highlighter's default style | Tested | Copy first to prove the match, then fix |
| S2 | Other sounds lean right for the same reason: Hollow new wave by 13 dB, Plucky by 7 dB, Smooth strings by 2 dB | Tested | Same as S1 |
| S3 | The saved finished song starts 0.012 seconds later than the separately saved parts, because of the browser's compressors | Tested | Fix: line them up |
| S4 | "Repeat section" is not seamless. The music dips, then restarts about 0.03 to 0.055 seconds late | Tested once: 0.031 s | Fix |
| S5 | A part saved on its own can overload with no warning if its volume is high. Highlighter's own settings are safe | Tested at full volume | Fix: warn, never change the level silently |
| S6 | Tom drums are tuned by playing one sound faster or slower. Highlighter has no toms | Read | Fix, as you asked. Higher toms will still be shorter, as now |
| S7 | The pump curve is worked out 8,000 times a second, then stretched by the browser: a hidden rate change | Tested | Fix: calculate it directly. Typical difference 0.2%, worst moment 6% |
| S8 | Adding or removing a note changes the random detail of every later note in that part. It sounds alike, but the waveform is different | Tested | Copy now. In stage 7, give each note its own starting number |
| S9 | The original band is not matched in loudness to the built-in band, so comparing favours the louder one | Read | Fix, with a switch to turn matching off |
| S10 | Soloing an instrument while hearing the original band gives silence | Read | Fix: solo wins |
| S11 | Clicking a note plays it at a fixed level, ignoring volume, tone and space | Read | Copy |

## Editing and controls

| No. | What happens | How I know | My suggestion |
|---|---|---|---|
| C1 | Ctrl+Z and Space do nothing just after you use a slider or list | Tested | Fix |
| C2 | Space just after pressing a button presses that button again instead of playing | Tested | Fix |
| C3 | Tabbing past a slider, or clicking the word box, adds an empty undo step and wipes redo | Tested (slider) | Fix |
| C4 | Undo within a quarter-second of a note edit brings the notes back but leaves the edited sound | Tested | Fix |
| C5 | Undo jumps the note editor back to the play position and forgets the chosen notes | Tested | Fix |
| C6 | Dragging a low or high tom sideways turns it into the middle tom | Tested | Fix |
| C7 | "Snap to beat" moves notes in whole steps but does not pull off-beat notes onto the grid | Read | Copy, and add a separate "Line up to beat" in stage 5 |
| C8 | While paused, the line in the note editor updates on every second click only | Read | Fix |
| C9 | With repeat on, jumping past the section snaps you straight back | Read | Fix: the repeat follows you |

## Songs and files

| No. | What happens | How I know | My suggestion |
|---|---|---|---|
| F1 | "Open a song" remembers the last song's name and vocals and **attaches them to the next song** | Tested | Fix |
| F2 | WAV files dropped on the page, or on the vocals box, are ignored without a message | Tested | Fix |
| F3 | A change is lost if you switch song within half a second | Tested | Fix |
| F4 | If one part fails to build, saving waits for ever | Tested | Fix: name the part, let you carry on |
| F5 | Two parts with the same name get the same file name in the zip, so one can overwrite the other | Tested | Fix: number them |
| F6 | Recordings longer than the notes are cut off, and the song's length cannot be changed | Read | Fix: length covers the longest item |
| F7 | A song opened from a song file can lose its recordings when the song they came from is removed | Read | Fix: each project holds its own copies |
| F8 | Note files: other beats to the bar, the sustain pedal, pitch slides and speed changes are ignored without a message | Tested, except slides | Warn in stage 2, full support in stages 3 and 5 |
| F9 | Saved note files can shift notes by up to 0.0006 seconds | Tested | Fix: finer timing |
| F10 | With 25 or more instrument parts, one is written as drums in the note file | Read | Fix |
| F11 | Saving works only inside Claude | Read | Fix, as you asked |

## Not there today

These are gaps, not faults. I will not add them in stage 2 unless you ask: left to right position, a light and dark switch, renaming or adding parts, editing sections or speed, copy and paste of notes, select all.
