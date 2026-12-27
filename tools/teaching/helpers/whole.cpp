// whole <folder with stems> <projects folder> <title> : the complete way, as the program goes it. Saves mix.wav and each part beside the project
#include "Convert.h"
#include "Export.h"
#include "Import.h"
#include <chrono>
#include <cstdio>
using namespace wb; using Clock=std::chrono::steady_clock;
int main(int c,char**v){ try { const Library lib(v[2],{}); fs::create_directories(v[2]); auto d=lookAt({fs::path(v[1])}); auto t0=Clock::now(); const auto now=[&]{return std::chrono::duration<double>(Clock::now()-t0).count();}; const Say say=[&](const std::string&s){ printf("%6.1fs  %s\n",now(),s.c_str()); };
    auto o=importSong(lib,d,v[3],{}); auto r=convert(o.folder,o.song,{},say); lib.save(o.folder,r.song); printf("%6.1fs  done\n",now()); for(auto&m:r.messages) puts(("   "+m).c_str());
    const Song&s=r.song; printf("speed %.4f start %.4f steady %d, %s, %zu sections, %.1f s at %.0f\n",s.bpm(),s.timing.start(),s.timing.steady(),s.key.name().c_str(),s.sections.size(),s.seconds,s.rate);
    for(auto&p:s.parts) printf("  %-14s %-9s notes %-5zu sound %-9s follow %.2f tuning %+.1f space %.2f pump %.1f loud %.1f\n",p.name.c_str(),startFor(p.role).id,p.notes?p.notes->size():0,p.isRecording()?"recording":p.source().sound.c_str(),p.playing.follow,p.playing.tuning,p.space,p.pump,p.source().loudness);
    if(c>4){ Studio st; SaveChoices ch; ch.parts=true; ch.zip=false; ch.finish=false; const auto rep=saveFiles(s,o.folder,st,ch,v[4]); printf("%6.1fs  saved in %s\n",now(),textFrom(rep.where).c_str()); for(auto&w:rep.warnings) puts(w.c_str()); } } catch(const std::exception&x){ puts(x.what()); return 1; } }
