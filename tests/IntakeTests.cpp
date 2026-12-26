// Recognising dropped files by their names, and turning them into a song.
#include "Check.h"
#include "Intake.h"

using namespace wb;

static std::string reading(const std::vector<std::string>& paths) {
    std::string s; for (auto& k : recognise(paths)) { static const char* const kinds[] = { "", "MIX", "BAND", "notes:", "SONG", "PROJECT", "ANALYSIS", "LOSSY", "-", "?" }; s += (s.empty() ? "" : ", ") + std::string(kinds[(int) k.what]) + (k.what == What::stem || k.what == What::notes ? k.name + "=" + startFor(k.role).id + (k.set ? "*" : "") : ""); } return s;
}

TEST("Dropped files: names from Suno, the notebook and other tools") {
    CHECK_SAME(reading({ "0 Lead Vocals.wav", "1 Backing Vocals.wav", "2 Drums.wav", "3 Bass.wav", "4 Guitar.wav", "5 Keyboard.wav", "6 Percussion.wav", "7 Strings.wav", "8 Synth.wav", "9 FX.wav", "10 Brass.wav", "11 Woodwinds.wav" }),
        "Lead vocals=voice, Backing vocals=backing, Drums=drums, Bass=bass, Guitar=guitar, Keyboard=keys, Percussion=percussion, Strings=strings, Synth=synth, FX=effects, Brass=brass, Woodwinds=woodwind");
    CHECK_SAME(reading({ "Bass Town (Vocals).wav", "Bass Town (Backing Vocals).wav", "Bass Town (Drums).wav", "Bass Town (Bass).wav", "Bass Town.wav", "Bass Town (Bass).mid", "Bass Town (Drums).mid", "Bass Town (Vocals).mp3" }), "Vocals=voice, Backing vocals=backing, Drums=drums, Bass=bass, MIX, notes:Bass=bass, notes:Drums=drums, LOSSY");
    CHECK_SAME(reading({ "stems/vocals.wav", "stems/drums.wav", "stems/bass.wav", "stems/other.wav", "stems/instrumental.wav", "stems/about.json", "stems finer/drums.wav", "stems finer/guitar.wav", "stems finer/piano.wav", "analysis.json", "original.flac", "notes.mid", "warped/vocals.wav", "__MACOSX/stems/._vocals.wav" }),
        "Vocals=voice, Drums=drums, Bass=bass, Other=other, BAND, -, Drums=drums*, Guitar=guitar*, Piano=keys*, ANALYSIS, MIX, notes:Notes=other, -, -");
    CHECK_SAME(reading({ "Drums - Voice of the Night.wav", "Vocals - Voice of the Night.wav", "Piano - Voice of the Night.wav", "Voice of the Night.flac" }), "Drums=drums, Vocals=voice, Piano=keys, MIX");
    CHECK_SAME(reading({ "track_(Vocals)_model_bs_roformer_ep_317_sdr_12.9755.wav", "track_(Instrumental)_model_bs_roformer_ep_317_sdr_12.9755.wav" }), "Vocals=voice, BAND");
    CHECK_SAME(reading({ "vocals.wav", "backing vocals.wav" }), "Vocals=voice, Backing vocals=backing"); CHECK_SAME(reading({ "Vocals.wav", "No Vocals.wav" }), "Vocals=voice, BAND"); CHECK_SAME(reading({ "Kick.wav", "Snare.wav", "HiHats.wav", "Bass Guitar.wav", "Lead Guitar.wav", "LeadSynth.wav" }), "Kick=drums, Snare=drums, Hi hats=drums, Bass guitar=bass, Lead guitar=guitar, Lead synth=lead");
    CHECK_SAME(reading({ "Song_01_Guitar.wav", "Song_02_Guitar.wav", "Song_03_Strange thing.wav" }), "Guitar=guitar, Guitar 2=guitar, Strange thing=other"); CHECK_SAME(reading({ "Drums.wav" }), "Drums=drums"); CHECK_SAME(reading({ "whatever.wav" }), "Whatever=other");
    CHECK_SAME(reading({ "\xd0\x9f\xd0\xb5\xd1\x81\xd0\xbd\xd1\x8f - vocals.wav", "\xd0\x9f\xd0\xb5\xd1\x81\xd0\xbd\xd1\x8f - bass.wav", "\xd0\x9f\xd0\xb5\xd1\x81\xd0\xbd\xd1\x8f.wav" }), "Vocals=voice, Bass=bass, MIX"); CHECK_SAME(reading({ "a/project.json", "a/Originals/Drums.wav", "a/Backups/2026-01-01 10.00.00.json" }), "PROJECT, Drums=drums, -"); CHECK(recognise({}).empty());
    CHECK_SAME(titleFrom("Night Drive Stems (1)"), "Night Drive"); CHECK_SAME(titleFrom("Night_Drive_stems"), "Night Drive"); CHECK_SAME(titleFrom("My Song (Live) (stems)"), "My Song (Live)"); CHECK_SAME(titleFrom("stems"), "");
    CHECK_SAME(titleFrom(std::vector<std::string> { "Night Drive (Vocals).wav", "Night Drive (Drums).wav", "Night Drive.wav" }), "Night Drive"); CHECK_SAME(titleFrom(std::vector<std::string> { "Bass.wav", "Bass 2.wav", "Drums.wav" }), ""); CHECK_SAME(titleFrom(std::vector<std::string> { "Song - drums.wav", "Song - drone.wav" }), "Song");
}
