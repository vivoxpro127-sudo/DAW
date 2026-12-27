# Run it, or build it

## Run the supplied program

1. Right-click the supplied ZIP (`Song Workbench 0.5.0.zip`) and choose **Extract All**. Do not start it from inside the ZIP.
2. Open the folder and double-click **Song Workbench**.
3. If Windows says "Windows protected your PC", choose **More info**, then **Run anyway**. It appears because the program has no paid signature.
4. Press **Sound output** and choose your sound card. If your card has its own low-delay (ASIO) driver, choose that.
5. Drop the folder with the stems of a song onto the window, for example `AudioJobs\out\<your song>\stems`. You can drop the original song too, now or later. A ZIP works, and so do FLAC files.
6. Press **Play**. You hear the stems at first, and the notes as soon as they are ready. Other programs are silent while this one has the card.

**New song** puts the song away, so that you can drop the next one. You can delete the folder of an older version.

| Where | What |
|---|---|
| `Documents\Song Workbench` | Your songs, one folder each |
| `AppData\Roaming\Song Workbench` | Settings |

To remove the program, delete its folder. Your songs stay.

**If it says the sound card cannot be opened:** Windows Settings, System, Sound, choose the device, and allow programs to take exclusive control. Close other programs that are playing sound.

## Build it yourself

This has not been tried yet, because no Windows computer was available. If a step fails, send the message it shows.

1. Install [Visual Studio Community](https://visualstudio.microsoft.com/vs/community/) 2022 or newer (free for one person). Tick **Desktop development with C++**.
2. Unzip the source code. Open **Developer PowerShell for VS** from the Start menu and go to that folder.
3. Prepare. This fetches JUCE from its makers' page, so it needs the internet once:

   ```powershell
   cmake -S . -B build
   ```

4. Build:

   ```powershell
   cmake --build build --config Release
   ```

5. Run the tests. The last line should say `0 checks failed`:

   ```powershell
   .\build\Release\engine_tests.exe
   ```

   A second set presses the real buttons on a window you can watch:

   ```powershell
   .\build\screen_tests_artefacts\Release\screen_tests.exe
   ```

6. The program is `build\SongWorkbench_artefacts\Release\Song Workbench.exe`.
