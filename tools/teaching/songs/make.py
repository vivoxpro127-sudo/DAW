# Test songs with known notes, in the folder layout the notebook writes. Invented music only.
import sys, os, subprocess, numpy as np, pretty_midi as pm, soundfile as sf
SR=44100; SF='/usr/share/sounds/sf2/FluidR3_GM.sf2'
def fluid(inst_list, end, name, gain=.5):
    m=pm.PrettyMIDI(initial_tempo=120); m.instruments=inst_list; m.write(name+'.mid'); subprocess.run(['fluidsynth','-ni','-g',str(gain),'-F',name+'.tmp.wav','-r',str(SR),'-O','float','-T','wav',SF,name+'.mid'],check=True,capture_output=True)
    x,_=sf.read(name+'.tmp.wav',always_2d=True); os.remove(name+'.tmp.wav'); os.remove(name+'.mid'); n=int(end*SR); y=np.zeros((n,2)); y[:min(n,len(x))]=x[:n]; return y
def I(program, drum=False): return pm.Instrument(program, is_drum=drum)
def N(inst, v, p, a, b): inst.notes.append(pm.Note(int(np.clip(v,20,127)), int(p), float(a), float(b)))
class Song:
    def __init__(s, name, bpm, bars, key, prog, seed):
        s.name, s.bpm, s.bars, s.r = name, bpm, bars, np.random.default_rng(seed); s.q=60/bpm/4; s.end=(bars*16+8)*s.q; s.key=key; s.prog=prog
    def chord(s, bar): root,kind=s.prog[bar%len(s.prog)]; return s.key+root, {'m':(0,3,7),'M':(0,4,7),'m7':(0,3,7,10),'M7':(0,4,7,11),'7':(0,4,7,10)}[kind]
    def scale(s, bar): root,c=s.chord(bar); return sorted({(root+i)%12 for i in c}|{(s.key+i)%12 for i in ((0,3,5,7,10))})
def human(r,t,am=.006): return t+r.normal(0,am)
def drums(s, kit=0, pattern='pop', human_=.004):
    d=I(kit,True); r=s.r
    for bar in range(s.bars):
        for st in range(16):
            t=(bar*16+st)*s.q; h=lambda v,p: N(d,v+r.normal(0,5),p,max(0,human(r,t,human_)),max(0,t)+.1)
            if pattern=='pop':
                if st in (0,8) or (st==10 and bar%2): h(108,36)
                if st in (4,12): h(104,38)
                if st%2==0: h(88 if st%4==0 else 66, 46 if st==14 and bar%4==3 else 42)
            elif pattern=='rock':
                if st in (0,6,8): h(112,36)
                if st in (4,12): h(112,38)
                if st%2==0: h(85,51 if bar%8>=4 else 42)
            elif pattern=='funk':
                if st in (0,3,10): h(105,36)
                if st in (4,12): h(108,38)
                if st in (7,9,15): h(45,38)
                h(80 if st%4==0 else 55,42)
            elif pattern=='slow':
                if st in (0,10): h(95,36)
                if st in (4,12): h(90,37 if bar<8 else 38)
                if st%2==0: h(60,42)
            if bar%8==0 and st==0: h(100,49)
            if bar%8==7 and st>=12: h(95,[50,48,45,43][st-12])
    return d
def bassline(s, prog, style):
    b=I(prog); r=s.r
    for bar in range(s.bars):
        root,c=s.chord(bar); root=28+(root-28)%12
        pat={'eight':[(i,2,0) for i in range(0,16,2)],'long':[(0,8,0),(8,6,7),(14,2,12)],'funk':[(0,2,0),(3,1,12),(4,1,0),(6,2,10),(8,2,0),(10,1,7),(11,1,10),(14,2,12)],'pop':[(0,6,0),(6,2,0),(8,4,7),(12,4,c[1])]}[style]
        for st,l,iv in pat: t=(bar*16+st)*s.q; N(b,96+r.normal(0,8),root+iv,human(r,t),t+l*s.q*.92)
    return b
def chords(s, prog, style, base=55):
    i=I(prog); r=s.r
    for bar in range(s.bars):
        root,c=s.chord(bar); ps=sorted(base+(root+x-base)%12 for x in c)
        pat={'hold':[(0,16)],'half':[(0,7),(8,7)],'stab':[(2,1),(6,1),(10,1),(14,1)],'pop':[(0,3),(3,3),(6,2),(8,3),(11,3),(14,2)],'strum':[(0,4),(4,2),(6,2),(8,4),(12,2),(14,2)]}[style]
        for st,l in pat:
            t=(bar*16+st)*s.q; v=84+r.normal(0,7)
            for k,p in enumerate(ps): N(i,v+r.normal(0,3),p,human(r,t,.003)+(k*.012 if style=='strum' else 0),t+l*s.q*.95)
    return i
def lead(s, prog, base=72, dens=.55, long_=False):
    i=I(prog); r=s.r; p=base+s.key%12
    for bar in range(s.bars):
        if bar%4==3 and r.random()<.5: continue
        st=0
        while st<16:
            l=int(r.choice([2,2,4,1,3] if not long_ else [4,8,6]))
            if r.random()<dens:
                sc=s.scale(bar); cand=[q for q in range(base-4,base+15) if q%12 in sc]; w=np.exp(-np.abs(np.array(cand)-p)/3.); p=int(r.choice(cand,p=w/w.sum())); t=(bar*16+st)*s.q; N(i,92+r.normal(0,8),p,human(r,t,.004),t+min(l,16-st)*s.q*.9)
            st+=l
    return i
def arp(s, prog, base=60):
    i=I(prog)
    for bar in range(s.bars):
        root,c=s.chord(bar); ps=sorted(base+(root+x-base)%12 for x in c); ps=ps+[ps[0]+12]
        for st in range(16): t=(bar*16+st)*s.q; N(i,80+(12 if st%4==0 else 0),ps[st%len(ps)],t,t+s.q*.8)
    return i
def cut(i,s,a,b):    # keeps only bars a..b
    i.notes=[n for n in i.notes if a*16*s.q-.05<=n.start<b*16*s.q-.05]; return i

# ---- a club track, its sounds worked out here and not by the program under test
def saw(ph): return 2*(ph%1)-1
def onepole(x,fc):
    from scipy.signal import butter,sosfilt; return sosfilt(butter(2,min(fc,SR*.45),fs=SR,output='sos'),x,axis=0)
def club(s):
    from scipy.signal import butter,sosfilt
    n=int(s.end*SR); D=np.zeros((n,2)); B=np.zeros((n,2)); O=np.zeros((n,2)); q=s.q; r=s.r; T={'drums':[], 'bass':I(38), 'other':[I(81),I(80),I(89)]}
    def put(buf,t,x,g=1,pan=0):
        a=int(round(t*SR)); m=min(len(x),n-a)
        if m>0: x=x if x.ndim==2 else np.stack([x*(1-pan),x*(1+pan)],1); buf[a:a+m]+=x[:m]*g
    t=np.arange(int(.35*SR))/SR; kick=np.tanh(3*np.sin(2*np.pi*(52*t+ (210/28)*(1-np.exp(-28*t))+3*(1-np.exp(-300*t))))*np.exp(-t/.13)); kick[:20]*=np.arange(20)/20
    ns=lambda d: r.normal(0,1,int(d*SR)); hp=lambda x,f: sosfilt(butter(3,f,'high',fs=SR,output='sos'),x)
    tt=np.arange(int(.25*SR))/SR; clap=sosfilt(butter(2,[800,4500],'band',fs=SR,output='sos'),ns(.25))*(np.exp(-tt/.07)+ (tt%.011<.004)*(tt<.033)*2); clap/=np.abs(clap).max()
    oh=hp(ns(.18),7000)*np.exp(-np.arange(int(.18*SR))/SR/.06); oh/=np.abs(oh).max(); ch=hp(ns(.05),8000)*np.exp(-np.arange(int(.05*SR))/SR/.012); ch/=np.abs(ch).max()
    dn=I(0,True)
    for bar in range(s.bars):
        quiet=16<=bar<24
        for st in range(16):
            at=(bar*16+st)*q
            if not quiet and st%4==0: put(D,at,kick,.8); N(dn,115,36,at,at+.1)
            if not quiet and bar>=4 and st in(4,12): put(D,at,clap,.4); N(dn,100,39,at,at+.1)
            if bar>=2 and not quiet and st%4==2: put(D,at,oh,.3); N(dn,95,46,at,at+.1)
            if bar>=8 and not quiet and st%4!=2: put(D,at,ch,.12); N(dn,60,42,at,at+.05)
            root,c=s.chord(bar); root=33+(root-33)%12
            if not quiet and st%4==2:
                l=int(1.7*q*SR); e=np.arange(l)/SR; f=440*2**((root-69)/12); x=onepole(saw(f*e)+.6*saw(f*1.004*e),900)*np.exp(-e/.25); x[-200:]*=np.linspace(1,0,200); x[:60]*=np.linspace(0,1,60); put(B,at,np.tanh(x*1.5),.5); N(T['bass'],100,root,at,at+1.7*q)
            if not quiet and bar>=8 and st in (0,3,6,10,13):      # hoover-like stab
                l=int(1.6*q*SR); e=np.arange(l)/SR; ps=[57+(root+x-57)%12 for x in c]; L=np.zeros((l,2))
                for p in ps:
                    f=440*2**((p-69)/12)
                    for d in (-14,-6,0,7,15): ph=r.random(); w=saw(f*2**(d/1200)*e+ph); L[:,0]+=w*(.5+d/40); L[:,1]+=w*(.5-d/40)
                    N(T['other'][0],95,p,at,at+1.6*q)
                L=onepole(L,3500)/6; env=np.minimum(1,np.arange(l)/80)*np.minimum(1,(l-np.arange(l))/400); put(O,at,L*env[:,None],.3)
            if bar>=12 and not quiet:   # arpeggio
                ps=[69+(root+x-69)%12 for x in c]; ps=sorted(ps); ps.append(ps[0]+12); p=ps[(st*3)%4]; l=int(.9*q*SR); e=np.arange(l)/SR; f=440*2**((p-69)/12); x=onepole(np.sign(np.sin(2*np.pi*f*e))+saw(f*e),5000)*np.exp(-e/.08); x[-200:]*=np.linspace(1,0,200); put(O,at,x,.16,(-.4 if st%2 else .4)); N(T['other'][1],85,p,at,at+.9*q)
            if quiet and st==0:         # pad that opens up
                l=int(15.5*q*SR); e=np.arange(l)/SR
                for p in [57+(root+x-57)%12 for x in c]:
                    f=440*2**((p-69)/12); x=sum(saw(f*2**(d/1200)*e+r.random()) for d in(-9,0,8))/3; x=onepole(x,600+400*(bar-16)); x*=np.minimum(1,e/.15)*np.minimum(1,(e[-1]-e)/.1); put(O,at,x,.14); N(T['other'][2],80,p,at,at+15.5*q)
    # a short room on the synths
    room=(r.normal(0,1,(int(.9*SR),2))*np.exp(-np.arange(int(.9*SR))/SR/.22)[:,None]); from scipy.signal import fftconvolve; O=O+fftconvolve(O,room,axes=0)[:n]*.012
    T['drums']=[dn]; T['bass']=[T['bass']]; return {'drums':D,'bass':B,'other':O},T
def spill(st, amount, r):      # what splitting programs leave behind: a little of the other stems, and slightly blurred highs
    out={}
    for k,x in st.items(): o=sum(v for j,v in st.items() if j!=k); out[k]=x+o*10**(-amount/20)*(.7+.3*r.random())
    return out
def save(s,stems,truth):
    d=f'out/{s.name}/stems'; os.makedirs(d,exist_ok=True); stems=spill(stems,32,s.r); vo=vocal(s); peak=max(np.abs(x).max() for x in stems.values()); tot=sum(stems.values())+vo; g=.9/np.abs(tot).max()
    for k,x in stems.items(): sf.write(f'{d}/{k}.wav',x*g,SR,subtype='PCM_16')
    sf.write(f'{d}/vocals.wav',vo*g,SR,subtype='PCM_16'); sf.write(f'{d}/instrumental.wav',sum(stems.values())*g,SR,subtype='PCM_16')
    for k,v in truth.items():
        m=pm.PrettyMIDI(initial_tempo=s.bpm); m.instruments=v; m.write(f'out/{s.name}/{k}.truth.mid')
def vocal(s):                   # a hummed tune, so that the vocals stem is not empty
    i=lead(s,53,60,.5,True); x=fluid([i],s.end,'v'); return x*.8
def gm(s, kit, dpat, bass, others): return {'drums':fluid([drums(s,kit,dpat)],s.end,'d'), 'bass':fluid([bass],s.end,'b'), 'other':fluid(others,s.end,'o')}
def two(s,kit,dpat,bass,others):
    d=drums(s,kit,dpat); st={'drums':fluid([d],s.end,'d'),'bass':fluid([bass],s.end,'b'),'other':fluid(others,s.end,'o')}; save(s,st,{'drums':[d],'bass':[bass],'other':others})
which=sys.argv[1] if len(sys.argv)>1 else 'all'
def want(n): return which in('all',n)
if want('club'): s=Song('Night Tram (Original Mix)',150,40,45,[(0,'m'),(0,'m'),(8,'M'),(10,'M')],1); a,t=club(s); save(s,a,t)
if want('pop'): s=Song('Glass Umbrella',112,24,48,[(0,'M'),(9,'m'),(5,'M'),(7,'M')],2); two(s,0,'pop',bassline(s,33,'pop'),[chords(s,0,'pop'),cut(chords(s,48,'hold',60),s,8,24),cut(lead(s,73),s,4,24)])
if want('rock'): s=Song('Gravel Season',132,24,40,[(0,'m'),(8,'M'),(3,'M'),(10,'M')],3); two(s,16,'rock',bassline(s,34,'eight'),[chords(s,30,'strum',52),cut(lead(s,29,72,.6),s,8,24)])
if want('ballad'): s=Song('Lantern Ferry',72,16,50,[(0,'M'),(7,'M'),(9,'m'),(5,'M')],4); two(s,40,'slow',bassline(s,32,'long'),[arp(s,0),cut(chords(s,49,'hold',55),s,4,16),cut(lead(s,40,74,.5,True),s,4,16)])
if want('funk'): s=Song('Copper Elbow',104,24,45,[(0,'m7'),(5,'7')],5); two(s,8,'funk',bassline(s,36,'funk'),[chords(s,4,'pop',57),cut(chords(s,61,'stab',62),s,8,24),cut(lead(s,66,69,.5),s,12,24)])
if want('synth'): s=Song('Paper Comet',124,32,42,[(0,'m'),(5,'m'),(8,'M'),(7,'m')],6); two(s,25,'pop',bassline(s,38,'eight'),[arp(s,81,66),cut(chords(s,90,'hold',54),s,8,32),cut(lead(s,80,74),s,16,32)])
