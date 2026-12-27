# gen.py first last kind : random clips with known notes, for teaching the note chooser
import sys, os; from parts import *; import parts
from scipy.signal import butter, sosfilt, fftconvolve
SFS=['/usr/share/sounds/sf2/FluidR3_GM.sf2']*2+['/usr/share/sounds/sf3/MuseScore_General_Full.sf3','/usr/share/sounds/sf2/TimGM6mb.sf2']
PROG=[[(0,'m'),(8,'M'),(3,'M'),(10,'M')],[(0,'M'),(9,'m'),(5,'M'),(7,'M')],[(0,'m'),(5,'m')],[(0,'m7'),(5,'7')],[(0,'M7'),(5,'M7'),(2,'m7'),(7,'7')],[(0,'m')],[(0,'M'),(10,'M'),(5,'M'),(0,'M')],[(0,'m'),(3,'M'),(7,'m'),(5,'M')]]
CH=[0,1,2,3,4,5,6,7,16,17,18,19,21,22,24,25,26,27,28,29,30,44,45,46,48,49,50,51,52,54,55,61,62,63,81,88,89,90,91,92,93,94,95]; LD=[0,4,9,10,11,12,13,22,24,26,29,30,40,41,42,56,57,60,64,65,66,68,69,71,72,73,74,75,79,80,81,82,83,84,86,87,104,105]; BA=[32,33,34,35,36,37,38,39,58,87]
def patch(r, bass=False):
    return dict(w=r.choice(['saw','sq','tri','fm']), n=int(r.choice([1,2,3,5,7])), det=r.uniform(3,22), cut=float(np.exp(r.uniform(np.log(250 if bass else 700),np.log(3000 if bass else 9000)))), env=r.uniform(0,3), dec=float(np.exp(r.uniform(np.log(.05),np.log(1.5)))), sus=float(r.choice([0,.3,.7,1])), att=float(r.choice([.002,.005,.02,.08])), rel=float(r.choice([.02,.08,.25])), dr=float(r.choice([0,0,1,3])), sub=float(r.choice([0,0,.5])))
def render(inst, P, end, r):
    n=int(end*SR); out=np.zeros((n,2))
    for q in inst.notes:
        a=max(0,int(q.start*SR)); L=min(n-a,int((q.end-q.start+P['rel']*3)*SR)); 
        if L<50: continue
        t=np.arange(L)/SR; x=np.zeros((L,2)); f=440*2**((q.pitch-69)/12)
        for u in range(P['n']):
            d=0 if P['n']==1 else (u/(P['n']-1)*2-1)*P['det']; ph=(f*2**(d/1200)*t+r.random())%1
            if P['w']=='saw': w=2*ph-1
            elif P['w']=='sq': w=np.where(ph<.5,1.,-1.)
            elif P['w']=='tri': w=4*np.abs(ph-.5)-1
            else: w=np.sin(2*np.pi*ph+2.5*np.exp(-t/P['dec'])*np.sin(2*np.pi*ph*2))
            x[:,0]+=w*(.5+.4*(u%2)); x[:,1]+=w*(.9-.4*(u%2))
        if P['sub']: x+=P['sub']*np.sin(np.pi*f*2*t)[:,None]*P['n']**.5
        x/=P['n']**.5; e=np.minimum(1,t/P['att'])*(P['sus']+(1-P['sus'])*np.exp(-t/P['dec'])); g=q.end-q.start; e*=np.where(t>g,np.exp(-(t-g)/P['rel']),1); 
        c=P['cut']*2**(P['env']*.5); y1=sosfilt(butter(2,min(c,SR*.44),fs=SR,output='sos'),x,axis=0); y2=sosfilt(butter(2,min(P['cut'],SR*.44),fs=SR,output='sos'),x,axis=0); k=np.exp(-t/P['dec'])[:,None]; x=y1*k+y2*(1-k)
        if P['dr']: x=np.tanh(x*(1+P['dr']))
        out[a:a+L]+=x*e[:,None]*(q.velocity/127)**1.5*.2
    return out
def rms(x): return np.sqrt((x**2).mean()+1e-12)
def clip(seed, kind):
    r=np.random.default_rng(seed*7+(1 if kind=='bass' else 0)); bpm=float(r.uniform(70,175)); bars=max(4,int(24/(240/bpm))); s=Song(f'{kind}-{seed}',bpm,bars,int(r.integers(40,52)),PROG[r.integers(len(PROG))],seed+1000); parts.SF=SFS[r.integers(len(SFS))]
    hum=r.choice([0,.004,.01]); parts.human=lambda rr,t,am=.006: t+rr.normal(0,hum) if hum else t
    def snd(i,bass=False,p=.4):
        if r.random()<p: return render(i,patch(r,bass),s.end,r)
        x=fluid([i],s.end,f'g{kind}{seed}',.5); return x
    def shape(x):
        x=x/ (rms(x)+1e-9)*.1
        if r.random()<.5: x=x+fftconvolve(x,r.normal(0,1,(int(1.2*SR),2))*np.exp(-np.arange(int(1.2*SR))/SR/r.uniform(.1,.4))[:,None],axes=0)[:len(x)]*r.uniform(.002,.015)
        if r.random()<.3: d=int(60/bpm*r.choice([.5,.75])*SR); y=np.zeros_like(x); y[d:]=x[:-d]; x=x+y*r.uniform(.15,.4)
        return x
    b=bassline(s,int(r.choice(BA)),r.choice(['eight','long','funk','pop']))
    if r.random()<.4:
        for q in b.notes: q.end=q.start+max(.06,(q.end-q.start)*.5)
    others=[]
    for j in range(int(r.choice([1,2,2,3]))):
        t=r.choice(['ch','ch','arp','lead','lead'])
        i=chords(s,int(r.choice(CH)),r.choice(['hold','half','stab','pop','strum']),int(r.integers(46,66))) if t=='ch' else arp(s,int(r.choice(CH+LD)),int(r.integers(54,74))) if t=='arp' else lead(s,int(r.choice(LD)),int(r.integers(62,80)),float(r.uniform(.4,.9)),bool(r.random()<.3))
        if t=='ch' and r.random()<.25: i.notes+=[pm.Note(q.velocity,q.pitch+12,q.start,q.end) for q in i.notes if q.pitch<76]
        others.append(i)
    B=shape(snd(b,True)); O=sum(shape(snd(i))*10**(-r.uniform(0,9)/20) for i in others); D=fluid([drums(s,int(r.choice([0,8,16,24,25,40])),r.choice(['pop','rock','funk','slow']))],s.end,f'd{kind}{seed}'); D=D/rms(D)*.12
    x,o,T=(B,O,[b]) if kind=='bass' else (O,B,others); am=r.uniform(24,45); x=x+o*10**(-am/20)+D*10**(-r.uniform(20,45)/20)
    if r.random()<.4: x=sosfilt(butter(1,float(r.choice([3000,6000,12000])),fs=SR,output='sos'),x,axis=0)
    x=x/np.abs(x).max()*r.uniform(.2,.95); f=f'{kind}/{seed:04d}'; sf.write(f+'.wav',x,SR,subtype='PCM_16'); m=pm.PrettyMIDI(initial_tempo=bpm); m.instruments=T; m.write(f+'.truth.mid')
    subprocess.run(['../helpers/clues',kind,f+'.wav',f+'.clues'],check=True)
if __name__=='__main__':
    a,b,k,step=int(sys.argv[1]),int(sys.argv[2]),sys.argv[3],int(sys.argv[4]); os.makedirs(k,exist_ok=True)
    for i in range(a,b,step):
        if os.path.exists(f'{k}/{i:04d}.clues'): continue
        try: clip(i,k)
        except Exception as e: print(k,i,repr(e),flush=True)
