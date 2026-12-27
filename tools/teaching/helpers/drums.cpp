// drums stem.wav [truth.mid] : finds hits, prints how many are right within 30 ms, and how exact the moments are
#include "DrumFinder.h"
#include "NoteFile.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
using namespace wb;
int main(int c,char**v){ auto a=readRecording(v[1]); auto t0=std::chrono::steady_clock::now(); auto h=findDrums(*a,0,(double)a->length()/a->rate); double s=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count(); if(c<3) return 0;
    std::ifstream f(v[2],std::ios::binary); std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)),{}); const auto nf=readNoteFile(b); const char* names[]{"kick","snare","clap","hat","open","crash","ride","tom"}; printf("%.1fs ",s);
    for(int k=0;k<8;k++){ std::vector<double> r; for(auto&t:nf.tracks) for(auto&n:t.notes) if(drumFor(n.pitch)==drumKinds[k]) r.push_back(nf.timing.seconds(n.start)); int ok=0,n=0; double e=0,ab=0; std::vector<bool> used(r.size()); for(auto&x:h) if(x.kind==k){ n++; int best=-1; for(size_t i=0;i<r.size();i++) if(!used[i]&&std::abs(r[i]-x.at)<.03&&(best<0||std::abs(r[i]-x.at)<std::abs(r[best]-x.at))) best=(int)i; if(best>=0){ used[best]=true; ok++; e+=x.at-r[best]; ab+=std::abs(x.at-r[best]); } }
        if(r.size()||n) printf("%s %d of %zu, %d extra, %+.1f/%.1f ms | ",names[k],ok,r.size(),n-ok,ok?e/ok*1000:0,ok?ab/ok*1000:0); } puts(""); }
