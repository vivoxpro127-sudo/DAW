# beats.py first last step split : invented beats with known hits
import sys, os, glob, pickle, subprocess, numpy as np, soundfile as sf
from scipy.signal import butter, sosfilt, fftconvolve
KINDS=['kick','snare','clap','hat','openhat','crash','ride','tom']; SR=44100; HELD={'HardElectro1','sf2/TimGM6mb.sf20','Millo_MultiLayered3','ColomboAcousticDrumkit','sf3/MuseScore_General_Full.sf325'}
def synth(kind,r):       # electronic drums, worked out
    d={'kick':r.uniform(.15,.7),'snare':.35,'clap':.35,'hat':.1,'openhat':.5,'crash':2.,'ride':1.2,'tom':.6}[kind]; n=int(d*SR); t=np.arange(n)/SR; ns=lambda: r.normal(0,1,n)
    f=lambda x,lo,hi: sosfilt(butter(2,[lo,min(hi,20000)],'band',fs=SR,output='sos'),x)
    if kind=='kick':
        lo=r.uniform(38,70); a=r.uniform(60,500); b=r.uniform(12,90); x=np.sin(2*np.pi*(lo*t+a/b*(1-np.exp(-b*t))))*np.exp(-np.maximum(0,t-r.uniform(0,.08))/r.uniform(.04,.25)); x=np.tanh(x*r.uniform(1,12)); x+=f(ns(),1000,9000)*np.exp(-t/.004)*r.uniform(0,.8)
    elif kind=='snare': p=r.uniform(150,260); x=np.sin(2*np.pi*(p*t+3*(1-np.exp(-60*t))))*np.exp(-t/r.uniform(.03,.1))*r.uniform(.3,1)+f(ns(),r.uniform(400,1800),r.uniform(6000,16000))*np.exp(-t/r.uniform(.04,.16))*r.uniform(.5,1.2)
    elif kind=='clap': e=np.exp(-t/r.uniform(.03,.12)); 
    if kind=='clap':
        g=r.uniform(.008,.013); b=np.zeros(n)
        for k in range(3): m=t>=k*g; b[m]=np.maximum(b[m],np.exp(-(t[m]-k*g)/.005))
        m=t>=3*g; b[m]=np.maximum(b[m],.8*np.exp(-(t[m]-3*g)/r.uniform(.04,.14))); x=f(ns(),r.uniform(500,1100),r.uniform(3000,9000))*b
    if kind in('hat','openhat','crash','ride'):
        fs=np.array([205.3,304.4,369.6,522.7,540,800])*r.uniform(1.5,5); sq=sum(np.sign(np.sin(2*np.pi*(q*t+r.random()))) for q in fs)/6; w=r.random(); x=sq*w+ns()*(1-w)*.6; dec={'hat':r.uniform(.008,.035),'openhat':r.uniform(.07,.25),'crash':r.uniform(.4,.9),'ride':r.uniform(.25,.5)}[kind]; lo={'hat':r.uniform(5000,9000),'openhat':r.uniform(5000,9000),'crash':r.uniform(2000,4500),'ride':r.uniform(3500,7000)}[kind]; x=sosfilt(butter(3,lo,'high',fs=SR,output='sos'),x)*np.exp(-t/dec)
        if kind=='ride': x+=.4*np.sin(2*np.pi*r.uniform(2500,5000)*t)*np.exp(-t/.3)*np.abs(x).max()
    if kind=='tom': p=r.uniform(75,240); x=np.tanh(1.6*np.sin(2*np.pi*(p*t+p*.03*(1-np.exp(-t/.035))))*np.exp(-t/r.uniform(.08,.25)))+ns()*.1*np.exp(-t/.02)
    if kind!='tom' and kind!='snare' and kind!='kick' and r.random()<.3: x=np.round(x/np.abs(x).max()*8)/8
    x=x/np.abs(x).max(); x[:int(.0004*SR)]*=np.linspace(0,1,int(.0004*SR)); x[-200:]*=np.linspace(1,0,200); return np.stack([x,x],1).astype(np.float32)
def beat(r,q,bars,style):
    g={k:np.zeros(16*bars) for k in KINDS}; P=lambda *a:[i for i in a]
    def loop(k,steps,v=1.): 
        for b in range(bars):
            for s in steps: g[k][b*16+s]=v*r.uniform(.8,1.15)
    if style=='club':
        loop('kick',[0,4,8,12]); 
        if r.random()<.8: loop(r.choice(['clap','snare']),[4,12],r.uniform(.4,1))
        if r.random()<.85: loop('openhat',[2,6,10,14],r.uniform(.3,.9))
        if r.random()<.7: loop('hat',[i for i in range(16) if i%4!=2] if r.random()<.6 else range(16),r.uniform(.2,.7))
        if r.random()<.2: loop('ride',range(0,16,2),r.uniform(.2,.6))
    elif style=='pop':
        loop('kick',sorted(set([0]+list(r.choice([3,6,7,8,10,11,14],r.integers(1,4),replace=False))))); loop('snare' if r.random()<.75 else 'clap',[4,12]); loop('ride' if r.random()<.2 else 'hat',range(0,16,int(r.choice([1,2,2,4]))),r.uniform(.25,.8))
        if r.random()<.5: loop('openhat',[int(r.choice([2,6,14]))],r.uniform(.3,.8))
        if r.random()<.25: loop('clap',[4,12],r.uniform(.3,.8))
    elif style=='trap': loop('kick',sorted(r.choice(16,3,replace=False))); loop(r.choice(['clap','snare']),[8]); loop('hat',range(16),r.uniform(.3,.7)); 
    else:
        for k,p in zip(KINDS,[.2,.15,.06,.35,.08,.02,.1,.08]): loop(k,np.where(r.random(16)<p)[0],r.uniform(.3,1))
    for b in range(bars):      # changes here and there
        if r.random()<.3:
            for k,p in zip(KINDS,[.08,.1,.05,.1,.05,.0,.0,.12]):
                for s in np.where(r.random(16)<p)[0]: g[k][b*16+s]=r.uniform(.2,1)
        if r.random()<.25: g['crash'][b*16]=r.uniform(.4,1)
        if r.random()<.12: g['tom'][b*16+12:b*16+16]=r.uniform(.4,1)
        if r.random()<.1: g[r.choice(['snare','clap'])][b*16+8:b*16+16]=np.linspace(.3,1,8)
        if r.random()<.1: g['kick'][b*16:b*16+16]=0
    return g
MUSIC=sorted(glob.glob('../train/tune/*.wav'))
def clip(seed,bank,held):
    r=np.random.default_rng(seed+(10**6 if held else 0)); bpm=r.uniform(75,178); q=60/bpm/4; bars=max(2,int(round(11/(16*q)))); n=int((bars*16*q+1)*SR); out=np.zeros((n,2),np.float32); g=beat(r,q,bars,r.choice(['club','club','pop','pop','trap','any']))
    kits=sorted({s for v in bank.values() for _,s in v}); kits=[k for k in kits if (k in HELD)==held]; kit=r.choice(kits); mixed=r.random(); swing=r.choice([0,0,0,.1,.2]); hum=r.choice([0,.002,.006]); lab=[]; lev={'kick':1,'snare':.8,'clap':.6,'hat':.3,'openhat':.35,'crash':.5,'ride':.3,'tom':.7}; last_open=None
    shots={}
    for k in KINDS:
        have=[x for x,s in bank[k] if s==kit] or [x for x,s in bank[k] if (s in HELD)==held]
        if mixed<.45 or (mixed<.7 and r.random()<.5): shots[k]=[synth(k,r)]
        elif mixed<.85: shots[k]=[have[r.integers(len(have))]]
        else: shots[k]=[have[i] for i in r.integers(len(have),size=4)]
    gain={k:lev[k]*r.uniform(.5,1.4) for k in KINDS}
    for k in KINDS:
        for i in np.where(g[k]>0)[0]:
            t=.05+(i+(swing if i%2 else 0))*q+(r.normal(0,hum) if hum else 0); a=int(max(0,t)*SR); x=shots[k][r.integers(len(shots[k]))]; m=min(len(x),n-a); v=g[k][i]*gain[k]
            if k=='openhat':     # the next hat closes it
                nx=[j for j in range(i+1,len(g['hat'])) if g['hat'][j]>0 or g['openhat'][j]>0]
                if nx: m=min(m,int((nx[0]-i)*q*SR))
            if m<200: continue
            y=x[:m]*v; y=y.copy(); y[-100:]*=np.linspace(1,0,100)[:,None]; out[a:a+m]+=y; lab.append((a/SR,KINDS.index(k),v))
    if r.random()<.5: out=np.tanh(out*r.uniform(1,4))
    if r.random()<.35: l=int(r.uniform(.2,1.2)*SR); out=out+fftconvolve(out,r.normal(0,1,(l,2))*np.exp(-np.arange(l)/l*5)[:,None],axes=0)[:n]*r.uniform(.002,.02)
    if r.random()<.3: out=sosfilt(butter(1,float(r.choice([5000,9000,14000])),fs=SR,output='sos'),out,axis=0)
    if r.random()<.2: out=sosfilt(butter(1,float(r.choice([60,120])),'high',fs=SR,output='sos'),out,axis=0)
    if MUSIC and r.random()<.6: y,_=sf.read(MUSIC[r.integers(len(MUSIC))],always_2d=True); y=np.resize(y,(n,2)); out=out+y/np.sqrt((y**2).mean())*np.sqrt((out**2).mean())*10**(-r.uniform(12,45)/20)
    out=out/(np.abs(out).max()+1e-9)*r.uniform(.2,.98); return out.astype(np.float32),np.array(lab)
if __name__=='__main__':
    a,b,step,split=int(sys.argv[1]),int(sys.argv[2]),int(sys.argv[3]),sys.argv[4]; os.makedirs(split,exist_ok=True); bank=pickle.load(open('bank.pkl','rb')); todo=[]
    for i in range(a,b,step):
        f=f'{split}/{i:05d}'
        if os.path.exists(f+'.pic'): continue
        x,l=clip(i,bank,split=='held'); sf.write(f+'.wav',x,SR,subtype='PCM_16'); np.save(f+'.npy',l); subprocess.run(['../helpers/drumpic',f+'.wav',f+'.pic'],check=True); os.remove(f+'.wav')
