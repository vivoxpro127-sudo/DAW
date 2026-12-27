# How the program was taught

`project/src/Taught.cpp` holds plain numbers for two finders: which of the notes that the note model suggests are real, and which drum is hit when.
They were taught with **invented music only**. No song of the owner, and no recording of anyone else's song, was used. The program itself never runs anything in this folder.

| Folder | What it does |
|---|---|
| `notes` | `gen.py <seed> <count> <kind> <workers>` invents short clips (bass, or chords and melodies) with known notes. `choose2.py tune:other bass:bass` teaches the two rounds of decision trees and scores them on the test songs. |
| `drums` | `bank.py` collects single drum hits, `beats.py` invents beats with them, `teach.py <minutes> <start> <seed> <steps>` teaches the small network and prints how sure it must be for each drum. |
| `songs` | `make.py` invents six whole songs, laid out like the owner's stem folder, with known notes. They are only used for scoring, never for teaching. |
| `helpers` | Small programs the scripts call. Compile each with this program's `engine` and `songs` libraries, for example `g++ -std=c++20 -O2 clues.cpp -Iengine/src -Iproject/src libsongs.a libengine.a -o clues`. |

Then: `python write-taught.py notes/bass.trees notes/tune.trees drums/drums.now > ../../project/src/Taught.cpp`. `drums.now` is a pickled pair: the network, and the eight numbers `teach.py` prints.

Needs Python with numpy, scipy, soundfile, pretty_midi, mir_eval, lightgbm, jax and optax, plus `fluidsynth`, the sound sets `fluid-soundfont-gm`, `musescore-general-soundfont` and `timgm6mb-soundfont`, and Hydrogen's drum kits. All free. The sounds are only used to make teaching music; none of them is in the program.

Scores on the six test songs (1.00 is perfect; same key, start within 50 thousandths of a second): bass 0.80 to 1.00, chords and melodies 0.65 to 0.97. Kicks and snares 95 to 100 of 100 found, hats 97 to 100. Rare crashes, toms and rides are missed more often. Real recordings, and stems with leaks, will score lower.
