import numpy as np, pretty_midi as pm, mir_eval, glob, os
SONGS=sorted(glob.glob('../songs/out/*/'))
def truth(song,k):
    m=pm.PrettyMIDI(song+k+'.truth.mid'); n=[(x.start,x.end,x.pitch,x.velocity) for i in m.instruments for x in i.notes]; n=np.array(sorted(n)); 
    # the same key from two instruments at the same moment counts once
    out=[]
    for a in n:
        if any(abs(a[0]-b[0])<.03 and a[2]==b[2] for b in out[-8:]): continue
        out.append(a)
    return np.array(out)
def load(song,k,n,w): return np.fromfile(song+k+'.'+n,np.float32).reshape(-1,w)
hz=lambda p:440*2**((np.asarray(p)-69)/12.)
def score(ref,est,tol=.05):
    if len(est)==0: return 0,0,0,0
    a=np.array([[x[0],max(x[1],x[0]+.02)] for x in est]); r=ref[:,:2]; p,rc,f,_=mir_eval.transcription.precision_recall_f1_overlap(r,hz(ref[:,2]),a,hz([x[2] for x in est]),onset_tolerance=tol,offset_ratio=None); f2=mir_eval.transcription.precision_recall_f1_overlap(r,hz(ref[:,2]),a,hz([x[2] for x in est]),onset_tolerance=tol,offset_ratio=.2,offset_min_tolerance=.08)[2]
    return p,rc,f,f2
FPS=22050/256
