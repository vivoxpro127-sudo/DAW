# first and second look, taught on clips; scored on the six songs, which were never used for teaching
import subprocess, sys, glob, os, pickle, numpy as np, lightgbm as lgb; sys.path.insert(0,'../songs')
import score as sc, cand; from cand import cands; from choose import truth
cand.C=31; FPS=sc.FPS; NS=14; SEC='../helpers/second'
P=dict(objective='binary',learning_rate=.08,min_child_samples=40,feature_fraction=.6,bagging_fraction=.7,bagging_freq=1,verbose=-1,lambda_l2=5,num_threads=1)
def second(f,p): p.astype(np.float32).tofile(f+'.p1'); subprocess.run([SEC,f+'.clues',f+'.p1',f+'.second'],check=True); return np.fromfile(f+'.second',np.float32).reshape(-1,NS)
def run(kind,k,n1=200,n2=160):
    fs=sorted(glob.glob(kind+'/*.clues')); X=[];Y=[];G=[];N=[]
    for g,f in enumerate(fs): x=cands(f); r=truth(f[:-6]+'.truth.mid'); X.append(x); Y.append(cand.label(r,x,.08)); G.append(np.full(len(x),g)); N.append(len(r))
    n=len(fs); Xa=np.concatenate(X);Ya=np.concatenate(Y);Ga=np.concatenate(G); print(kind,n,'clips, recall %.3f'%(Ya.sum()/sum(N))); wt=np.concatenate([np.full(len(x),1/np.sqrt(max(20,m))) for x,m in zip(X,N)])
    oof=np.zeros(len(Xa)); q1=dict(P,num_leaves=15)
    for c in range(4): t=Ga%4!=c; m=lgb.train(q1,lgb.Dataset(Xa[t][:,3:],Ya[t],weight=wt[t]),n1); oof[~t]=m.predict(Xa[~t][:,3:])
    m1=lgb.train(q1,lgb.Dataset(Xa[:,3:],Ya,weight=wt),n1); S=np.concatenate([second(f[:-6],oof[Ga==g]) for g,f in enumerate(fs)]); Z=np.concatenate([S,Xa[:,3:]],1); o2=np.zeros(len(Xa))
    for c in range(4): t=Ga%4!=c; m=lgb.train(q1,lgb.Dataset(Z[t],Ya[t],weight=wt[t]),n2); o2[~t]=m.predict(Z[~t])
    m2=lgb.train(q1,lgb.Dataset(Z,Ya,weight=wt),n2)
    for name,o in (('first',oof),('second',o2)):
        for t in (.35,.45,.55): F=[2*(Ya[Ga==g]&(o[Ga==g]>t)).sum()/max(1,(o[Ga==g]>t).sum()+N[g]) for g in range(n)]; print('  ',name,t,'mean F %.3f  lowest fifth %.3f'%(np.mean(F),np.quantile(F,.2)))
    pickle.dump((m1.dump_model(),m2.dump_model()),open(kind+'.trees','wb'))
    for s in sc.SONGS:
        ref=sc.truth(s,k); x=cands(s+k+'.clues'); p1=m1.predict(x[:,3:]); z=np.concatenate([second(s+k,p1),x[:,3:]],1); p=m2.predict(z); row=[]
        for t in (.35,.45,.55): q=x[p>t]; row.append('P%.2f R%.2f F%.3f off%.3f'%sc.score(ref,[(a/FPS,b/FPS,c+21) for a,b,c in q[:,:3]]))
        print('   ',k,os.path.basename(s[:-1])[:14].ljust(15),' | '.join(row),flush=True)
if __name__=='__main__':
    for a in sys.argv[1:]: run(*a.split(':'))
