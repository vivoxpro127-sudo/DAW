# Version 0.4.0: stems in, instruments out

Drop in the stems of a song. The program writes down the notes, makes an instrument for every stem, adds effects, and plays the song with them. You judge by ear.

| Word | Meaning |
|---|---|
| Stem | A recording of one part of a song, such as the drums |
| MIDI file | A file with notes instead of sound |
| dB | Unit of level. 3 dB is a small but clear difference |

## What happens when you drop stems

1. The files are copied. Yours are never changed. `instrumental.wav` is left out, because it is the other stems together.
2. The song opens at once and you can play it. A line shows what is being worked on, with a **Stop** button.
3. Each stem is turned into notes. Speed, bars, key and sections are worked out too.
4. Each stem gets its own instrument:
   - **Drums:** a drum kit made of the stem's own hits, with the other drums taken away from them.
   - **Bass and other stems:** an instrument calculated to have the same tone, loudness curve and tuning. It is not a recording of the stem.
   - **Vocals:** stay the recording, because no instrument can sing words. The melody is written down as notes, and any instrument can play it.
5. When everything is ready the instruments play. If they are too loud together, the whole song is turned down by itself.

## What you can change

- **Like the stems**, or a band style such as **Club night**: every instrument with one press.
- The list under a part's name: the instrument made for it, any of the 26 built-in ones, or the stem itself.
- **More** shows the instrument (follow the stem, octave, start and end of a note, thickness, overtones), the effects (left or right, drive, bass, middle, tone, punch, width, echo, space, pump) and the notes, which you can edit.
- **Hear the stems** switches to the stems and back while it plays.
- **Save files** gives the song as WAV, each part as WAV, and the notes as a MIDI file.

Songs made with 0.3 open too. Press **Turn the stems into instruments** there.

## How good it is

Measured with made-up songs whose notes are known, laid out like the notebook's folder. Real songs are harder, so expect less.

| What | Result |
|---|---|
| Bass | 80 to 100 of 100 notes right |
| Chords and melodies | 65 to 98 of 100. Slow, soft songs are the hardest |
| Kick, snare, hats | 95 to 100 of 100 found. In the fast club song only 78 of 100 closed hats: quiet ones right after a loud drum get lost |
| Crashes, toms, rides | A third may be missed |
| Loudness of the new parts | Within 0.1 to 2 dB of their stems |
| Tone of the new parts | On average 2 to 5 dB away from the stem in each range of tones |
| Speed | Exact in every test |
| Sections of a club song | All 12 true borders found, and 5 more that are not needed |
| Memory | About 2 GB at most, for a song of 7:45 |
| A song of 7:45 | About a minute and a half on the test machine (4 cores). Your laptop will need longer, probably a few minutes |

## Not finished, or not proven

- **It has not heard a real song yet.** Your track is too large for me to fetch, so everything was tuned on made-up songs.
- A stem with several instruments, such as `other.wav`, becomes **one** instrument that plays all their notes. Separate instruments for each are not there yet.
- Singing, spoken words, risers, noises and scratches cannot be turned into notes. They only stay if the part plays the stem itself.
- Clap and snare may be mixed up. You hear the right sound with **Like the stem**, but a built-in kit may play the other one.
- Your own plug-ins (VST3), presets and an installer are still to come.
- Making the program with Microsoft's own tools has not been tried.

## Outside component

| Name | What for | Cost | Licence |
|---|---|---|---|
| Basic Pitch, by Spotify | Hears which notes sound. Rewritten here so that it works at the song's own sample rate | Free | Apache 2.0: free for any use, also commercial |

Everything runs on your computer. Nothing is sent anywhere.
