# collects single hits by kind, only for teaching
import glob, os, re, numpy as np, soundfile as sf, subprocess, pretty_midi as pm, soxr, pickle
KINDS=['kick','snare','clap','hat','openhat','crash','ride','tom']; SR=44100; bank={k:[] for k in KINDS}
def add(kind,x,src):
    x=np.asarray(x,np.float32); x=x if x.ndim==2 else np.stack([x,x],1); x=x[:,:2]; p=np.abs(x).max()
    if p<1e-3: return
    x=x/p; on=np.argmax(np.abs(x).max(1)>.05); x=x[max(0,on-20):]; e=np.where(np.abs(x).max(1)>.002)[0]; x=x[:min(len(x),e[-1]+1,int(3*SR))].copy()
    if len(x)<200: return
    f=min(400,len(x)//4); x[-f:]*=np.linspace(1,0,f)[:,None]; bank[kind].append((x,src))
RULE=[('openhat',r'open|_op_|ohh|\bop\b|hho|^ho_| op\.'),('hat',r'hat|hh|hihat|chh'),('clap',r'clap'),('kick',r'kick|bassdrum|^bd|_bd_|_k_|bass\.wav'),('tom',r'tom|^ft_|^t[12]_|vp drum|ee_drum'),('snare',r'snare|^sd_|_sn_|^sr_|rimshot'),('ride',r'ride|^rc_'),('crash',r'crash|^cc_|china|splash|^cra_')]
SKIP=r'loop|empty|demo|cowbell|bell|stick|agogo|whistle|click|fx|noise|choke|foot|pedal|_p\.|flink|off|8bit|djembe|rim_|rs_'
for f in sorted(glob.glob('/usr/share/hydrogen/data/drumkits/*/*.*')):
    kit=f.split('/')[-2]; n=os.path.basename(f).lower()
    if kit in('rumpf_kit_z01_h2','circAfrique v4') or not re.search(r'\.(wav|flac)$',n) or (re.search(SKIP,n) and 'fx_chh' not in n): continue
    k=next((k for k,r in RULE if re.search(r,n)),None)
    if not k: continue
    x,r=sf.read(f,always_2d=True)
    if r!=SR: x=soxr.resample(x,r,SR)
    add(k,x,kit)
GM={'kick':[35,36],'snare':[38,40],'clap':[39],'hat':[42,44],'openhat':[46],'crash':[49,57,52,55],'ride':[51,59,53],'tom':[41,43,45,47,48,50]}
for sfn in ['sf2/FluidR3_GM.sf2','sf3/MuseScore_General_Full.sf3','sf2/TimGM6mb.sf2']:
    for prog in (0,8,16,24,25,32,40):
        i=pm.Instrument(prog,True); at=[]; t=0
        for k,ns in GM.items():
            for n in ns:
                for v in (70,120): i.notes.append(pm.Note(v,n,t,t+.2)); at.append((k,t)); t+=3
        m=pm.PrettyMIDI(); m.instruments=[i]; m.write('b.mid'); subprocess.run(['fluidsynth','-ni','-R','0','-C','0','-F','b.wav','-r','44100','-O','float','-T','wav','/usr/share/sounds/'+sfn,'b.mid'],capture_output=True,check=True); x,_=sf.read('b.wav',always_2d=True)
        for k,t in at: add(k,x[int(t*SR):int((t+2.95)*SR)],sfn+str(prog))
for k in KINDS: print(k,len(bank[k]),len({s for _,s in bank[k]}))
pickle.dump(bank,open('bank.pkl','wb'))
