// make kind truth.mid stem.wav out.wav [follow] : builds a part from the true notes, to try the instruments apart from the note finder
#include "Learn.h"
#include "NoteFile.h"
#include "PartBuilder.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
using namespace wb; using Clock=std::chrono::steady_clock;
static double since(Clock::time_point t){return std::chrono::duration<double>(Clock::now()-t).count();}
int main(int c,char**v){
    std::string kind=v[1]; std::ifstream f(v[2],std::ios::binary); std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)),{}); const auto nf=readNoteFile(b); auto a=readRecording(v[3]); const double sec=(double)a->length()/a->rate; const double fol=c>5?atof(v[5]):.6;
    PartRequest q; q.rate={a->rate}; q.seconds=sec; q.bpm=60; std::vector<Note> notes; const double st=60/q.bpm/4;
    std::vector<std::array<double,4>> all; for(auto&t:nf.tracks) for(auto&n:t.notes){ all.push_back({nf.timing.seconds(n.start),nf.timing.seconds(n.start+n.length),n.pitch,n.strength}); } std::sort(all.begin(),all.end());
    auto t0=Clock::now();
    if(kind=="drums"){ std::vector<DrumHit> h; for(auto&x:all){ int k=-1; for(int i=0;i<kDrumKinds;i++) if(drumKinds[i]==drumFor(x[2])) k=i; if(k<0||x[0]>=sec) continue; h.push_back({x[0]+((int)(x[0]*7919)%9-4)*.001,k,std::pow(x[3]/110,1.5),1}); }
        auto L=learnKit(*a,0,h); printf("kit %.1fs, alike %.2f:",since(t0),L.same); for(auto&[d,s]:L.kit.shots) printf(" %d:%zu(%.2fs)",(int)d,s.size(),s[0].left.size()/a->rate); double e=0;int n=0; for(size_t i=0;i<h.size();i++){ } puts("");
        const double pitch[8]{36,38,39,42,46,49,51,45}; for(auto&x:L.hits) notes.push_back({x.at/st,1,pitch[x.kind],110*std::pow(x.level,2/3.)}); std::sort(notes.begin(),notes.end(),[](auto&a,auto&b){return a.start<b.start;}); q.kit=std::make_shared<const OwnKit>(L.kit); q.sound="own-kit"; }
    else { std::vector<FoundNote> h; for(auto&x:all) if(x[0]<sec) h.push_back({x[0],std::min(sec,x[1]),(int)x[2],26*std::log10(x[3]/100),1}); const double tun=tuningOf(*a,0,h); double tt=since(t0); auto T=learnTone(*a,0,h,tun); printf("tuning %.1f cents (%.1fs), tone %.1fs: release %.3f voices %d detune %.0f width %.2f\n",tun,tt,since(t0)-tt,T.release,T.voices,T.detune,T.width);
        for(int i:{0,1,2,3,4,7,11,15,18,21,24}){ printf("  x%-3d",OwnTone::overtone[i]); for(float x:T.level[i]) printf("%7.1f",x); puts(""); }
        for(auto&x:h) notes.push_back({x.start/st,(x.end-x.start)/st,(double)x.key,100*std::pow(10,x.level/26)}); q.tone=std::make_shared<const OwnTone>(T); q.sound="own-tone"; q.tuning=tun; }
    if(kind!="drums"&&c>6){ q.tone=nullptr; q.sound=v[6]; }
    q.notes=std::make_shared<const std::vector<Note>>(notes); q.follow=fol; auto t1=Clock::now(); q.course=std::make_shared<const Course>(courseOf(*a,0,sec)); double tc=since(t1); t1=Clock::now(); auto r=buildPart(q); printf("course %.1fs, build %.1fs, before %.1f LUFS\n",tc,since(t1),r->loudnessBefore);
    const double g=std::pow(10,(loudness(*a)+23)/20); for(auto&x:r->left)x*=g; for(auto&x:r->right)x*=g; WavWriter w(v[4],a->rate,Depth::bits24,r->left.size()); w.write(r->left.data(),r->right.empty()?r->left.data():r->right.data(),(int)r->left.size()); w.close(); }
