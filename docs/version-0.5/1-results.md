# Version 0.5.0: your four points

| Your point | What 0.5.0 does |
|---|---|
| 1. Drums and synths were wrong | They are worked out in a new way, described below. The bass, which was right, is untouched |
| 2. `instrumental.wav` | It is treated as the whole track without the vocals: a row of its own, muted, because the other stems are the same music. If you unmute it, it plays instead of the drums, bass and synths |
| 3. Notes that are not accurate | The stem stays the recording it is, and a line says so. See "When a stem is kept" |
| 4. No list of songs | The program opens empty: "Drop your stems here". The original mix can be dropped too. Your last song is one press away, but nothing opens by itself |

| Word | Meaning |
|---|---|
| Stem | A recording of one part of a song, such as the drums |
| MIDI file | A file with notes instead of sound |
| Loop | A few bars that are repeated |

## How drums and synths are worked out now

You explained how these tracks are built: main elements come in every 16 bars, smaller ones every 8 bars, and everything repeats. The program now relies on that.

1. It finds the loops of 1, 2 or 4 bars in every block of 8 bars.
2. It learns every sound that repeats, together with the places where it plays.
3. It fills in what is missing from a steady pattern, keeps the kick at one volume, and lets the other drums repeat their volume pattern.
4. It cuts each sound out of your stem and plays the notes with that very sound. No built-in instrument imitates it, so the brightness stays.
5. It plays the result against the stem and corrects what differs, four times.

You then get:

- **Drums:** one part, with a named row for every sound (kick, snare, hi-hat and so on).
- **Synths:** one part per synth, plus **Effects** for sounds without a pitch.
- **"..., the rest":** a quiet recording of what the notes do not explain. You can mute it.
- The stem itself, switched off, one press away.

Songs that are not built from loops use the method of version 0.4.

On the test machine (4 cores) your song of 7:45 took about a minute and a half. Your laptop will need longer.

## How good it is, on your own song

Likeness: how much of the sound two recordings have in common, from 0 to 1.

| | Version 0.4 | Version 0.5 | The stem against its own repeat, one loop later |
|---|---|---|---|
| Drums | 0.70 | 0.79 | 0.75 |
| Synths | 0.38 | 0.74 | 0.72 |

The last column shows how much a loop in your stem differs from its own repeat. The program now comes closer than that.

The main synth line, checked at 464 moments: is the right tone the loudest one?

| | Right tone |
|---|---|
| Your stem itself (other sounds cover the line at times) | 407 |
| Version 0.4 | 289 |
| Version 0.5 | 406 |

## When a stem is kept

The program plays its notes and compares them with the stem. The stem is kept if one of these is true:

- They have less than 60% of their sound in common (drums: 70%).
- They are less alike than the stem is to its own repeat, with 5% leeway. By this rule the drums of version 0.4 would have been refused.
- Too few clear notes can be heard.

Vocals always stay the recording. Notes that you supply yourself are always used.

## Not finished, or not proven

- Tried on one real song only, yours. The rules may need changes for the next one.
- Pressing Play could not be tried with the Windows program here, because there is no real sound card. What it would play was compared with the saved file instead, and they are the same. The part that talks to the sound card has not changed since version 0.4.
- A hi-hat that only ever plays together with a snare becomes part of that snare.
- The names of the drum sounds are a guess. The sounds themselves are not.
- A note that you add at a pitch that never occurs in the stem uses the nearest sound of that synth, moved in pitch. The further away, the less natural.
- "Synth 1", "Synth 2" and so on are sorted by when they play. Two synths that always play together share a row.
- Your own plug-ins (VST3), presets and an installer are still to come.

Nothing new from outside was added, and nothing costs money. Everything runs on your computer.
