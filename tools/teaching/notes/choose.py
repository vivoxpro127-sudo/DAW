# teaches the note chooser: many small decision trees
import sys, glob, os, numpy as np, pretty_midi as pm, lightgbm as lgb, pickle; sys.path.insert(0,'../songs')
import score as sc; from cand import cands
C=31; import cand; cand.C=C; FPS=sc.FPS
def truth(f):
    m=pm.PrettyMIDI(f); n=np.array(sorted((x.start,x.end,x.pitch,x.velocity) for i in m.instruments for x in i.notes)); out=[]
    for a in n:
        if any(abs(a[0]-b[0])<.03 and a[2]==b[2] for b in out[-8:]): continue
        out.append(a)
    return np.array(out)
def run(kind,test):
    X=[];Y=[];G=[];refs={}
    for g,f in enumerate(sorted(glob.glob(kind+'/*.clues'))):
        x=cands(f); r=truth(f[:-6]+'.truth.mid'); y=cand.label(r,x); X.append(x);Y.append(y);G.append(np.full(len(x),g)); refs[g]=(r,len(r))
    n=len(X); X=np.concatenate(X);Y=np.concatenate(Y);G=np.concatenate(G); print(kind,n,'clips',len(X),'maybe',Y.sum(),'true, recall %.3f'%(Y.sum()/sum(v[1] for v in refs.values())))
    P=dict(objective='binary',num_leaves=15,learning_rate=.08,min_child_samples=40,feature_fraction=.6,bagging_fraction=.7,bagging_freq=1,verbose=-1,lambda_l2=5,num_threads=3); oof=np.zeros(len(X))
    for k in range(4):
        tr=G%4!=k; m=lgb.train(P,lgb.Dataset(X[tr][:,3:],Y[tr]),160); oof[~tr]=m.predict(X[~tr][:,3:])
    for t in (.3,.4,.5,.6):
        F=[]
        for g in range(n):
            i=G==g; q=oof[i]>t; tp=(Y[i]&q).sum(); F.append(2*tp/max(1,q.sum()+refs[g][1]))
        print('  over unseen clips at',t,'mean F %.3f  lowest fifth %.3f'%(np.mean(F),np.quantile(F,.2)))
    m=lgb.train(P,lgb.Dataset(X[:,3:],Y),160); pickle.dump(m.dump_model(),open(kind+'.trees','wb')); print('  most useful clues',np.argsort(-m.feature_importance('gain'))[:12]); return m
if __name__=='__main__':
    for kind,k in (('bass','bass'),('tune','other')):
        m=run(kind,k)
        for s in sc.SONGS:
            ref=sc.truth(s,k); x=cands(s+k+'.clues'); p=m.predict(x[:,3:]); row=[]
            for t in (.35,.5): q=x[p>t]; row.append('P%.2f R%.2f F%.3f off%.3f'%sc.score(ref,[(a/FPS,b/FPS,c+21) for a,b,c in q[:,:3]]))
            print('   ',k,os.path.basename(s[:-1])[:14].ljust(15),' | '.join(row),flush=True)
