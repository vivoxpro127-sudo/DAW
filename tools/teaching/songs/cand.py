from score import *
C=31
def cands(f): return np.fromfile(f,np.float32).reshape(-1,C)
def label(ref,x,tol=.05):
    y=np.zeros(len(x),bool); used=np.zeros(len(ref),bool); order=np.argsort(-x[:,4])
    for i in order:
        t=x[i,0]/FPS; ok=np.where((~used)&(ref[:,2]==x[i,2]+21)&(np.abs(ref[:,0]-t)<tol))[0]
        if len(ok): j=ok[np.argmin(np.abs(ref[ok,0]-t))]; used[j]=True; y[i]=True
    return y
if __name__=='__main__':
    for k in ('bass','other'):
        for s in SONGS: ref=truth(s,k); x=cands(s+k+'.clues'); y=label(ref,x); print(k,os.path.basename(s[:-1])[:14].ljust(15),'true',len(ref),'candidates',len(x),'recall %.3f'%(y.sum()/len(ref)))
