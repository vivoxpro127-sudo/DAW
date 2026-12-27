import glob, time, sys, pickle, numpy as np, jax, jax.numpy as jnp, optax
B=40; K=8
def load(split,lim=None):
    X=[];Y=[]
    for f in sorted(glob.glob(split+'/*.pic'))[:lim]:
        x=np.fromfile(f,np.float32).reshape(-1,2,B); l=np.load(f[:-4]+'.npy'); y=np.zeros((len(x),K),np.float32)
        for t,k,v in l:
            if v<.02: continue
            i=int(round(t*100)); 
            if i<len(y): y[i,int(k)]=1
        X.append(x); Y.append(y)
    return X,Y
def init(key):
    p={}; ks=jax.random.split(key,8); g=lambda k,s,fan: jax.random.normal(k,s)*np.sqrt(2/fan)
    # (out, in, bands, time)
    for i,(o,n,h,w) in enumerate([(12,2,5,3),(20,12,5,3),(24,20,3,3)]): p[f'c{i}']=(g(ks[i],(o,n,h,w),n*h*w),jnp.zeros(o))
    p['d']=(g(ks[3],(40,240,1),240),jnp.zeros(40)); p['t0']=(g(ks[4],(40,40,7),280),jnp.zeros(40)); p['t1']=(g(ks[5],(40,40,7),280),jnp.zeros(40)); p['o']=(g(ks[6],(K,40,1),160),jnp.full(K,-4.)); return p
def net(p,x,drop=None):      # x: batch, 2, 40, time
    for i in range(3):
        w,b=p[f'c{i}']; h=w.shape[2]//2; x=jax.nn.relu(jax.lax.conv(x,w,(1,1),((h,h),(1,1)))+b[None,:,None,None])
        if i<2: x=jnp.maximum(x[:,:,0::2],x[:,:,1::2])
    x=x.reshape(x.shape[0],-1,x.shape[-1])
    if drop is not None: x=x*jax.random.bernoulli(drop,.85,x.shape[:2]+(1,))/.85
    for k in('d','t0','t1','o'):
        w,b=p[k]; q=w.shape[2]//2; y=jax.lax.conv_general_dilated(x,w,(1,),((q,q),),dimension_numbers=('NCH','OIH','NCH'))+b[None,:,None]; x=jax.nn.relu(y) if k!='o' else y
        if k in('t0',) : x=x
    return x
def loss(p,x,y,drop):
    z=net(p,x,drop); near=jnp.maximum(jnp.roll(y,1,-1),jnp.roll(y,-1,-1))*(1-y); w=jnp.where(y>0,3.,jnp.where(near>0,0.,1.)); return (w*optax.sigmoid_binary_cross_entropy(z,y)).mean()*20
def peaks(s,thr):
    out=[]
    for k in range(K):
        v=s[k]; i=np.where((v>=thr[k])&(v>=np.roll(v,1))&(v>np.roll(v,-1)))[0]; last=-9; best=[]
        for j in i:
            if j-last<=3 and best: 
                if v[j]>v[best[-1]]: best[-1]=j; last=j
                continue
            best.append(j); last=j
        out.append(np.array(best,int))
    return out
def f1(p,X,Y,thr=None,run=None):
    run=run or jax.jit(net); S=[]
    for x in X:
        T=x.shape[0]; q=int(np.ceil(T/200)*200); xx=np.zeros((q,2,B),np.float32); xx[:T]=x; S.append(np.asarray(jax.nn.sigmoid(run(p,jnp.asarray(xx.transpose(1,2,0)[None])))[0])[:,:T])
    res=[];best=[]
    for k in range(K):
        top=(0,.5,0,0)
        for t in ([thr[k]] if thr is not None else np.arange(.15,.9,.05)):
            tp=fp=fn=0
            for s,y in zip(S,Y):
                e=peaks(s[k:k+1].repeat(1,0),[t]*1) if False else None
                v=s[k]; i=np.where((v>=t)&(v>=np.roll(v,1))&(v>np.roll(v,-1)))[0]; r=np.where(y[:,k]>0)[0]; used=set()
                for a in r:
                    m=[j for j in i if abs(j-a)<=3 and j not in used]
                    if m: used.add(min(m,key=lambda j:abs(j-a))); tp+=1
                    else: fn+=1
                fp+=len(i)-len(used)
            f=2*tp/max(1,2*tp+fp+fn)
            if f>=top[0]: top=(f,t,tp/max(1,tp+fp),tp/max(1,tp+fn))
        res.append(top)
    return res
if __name__=='__main__':
    mins=float(sys.argv[1]); X,Y=load('train'); HX,HY=load('held',60); print(len(X),'beats'); r=np.random.default_rng(0); L=300; key=jax.random.PRNGKey(int(sys.argv[3]) if len(sys.argv)>3 else 0); p=init(key)
    if len(sys.argv)>2 and sys.argv[2]!='-': p=jax.tree.map(jnp.asarray,pickle.load(open(sys.argv[2],'rb')))
    total=int(float(sys.argv[4])) if len(sys.argv)>4 else 3000; sched=optax.cosine_onecycle_schedule(total,3e-3,.1) if sys.argv[2]=="-" else optax.cosine_decay_schedule(1.6e-3,total,.02); opt=optax.chain(optax.clip_by_global_norm(1.),optax.adamw(sched,weight_decay=1e-3)); s=opt.init(p)
    @jax.jit
    def step(p,s,x,y,k): l,g=jax.value_and_grad(loss)(p,x,y,k); u,s=opt.update(g,s,p); return optax.apply_updates(p,u),s,l
    t0=time.time(); av=0
    for n in range(total):
        xs=[];ys=[]
        for _ in range(24):
            i=r.integers(len(X)); a=r.integers(0,max(1,len(X[i])-L)); x=X[i][a:a+L].copy(); y=Y[i][a:a+L]
            if len(x)<L: x=np.pad(x,((0,L-len(x)),(0,0),(0,0))); y=np.pad(y,((0,L-len(y)),(0,0)))
            m=x>0; x=x+(r.normal(0,.05)+r.normal(0,.05)*np.linspace(-1,1,B)+r.normal(0,.02,x.shape)); x=np.where(m,x,0); xs.append(x.transpose(1,2,0)); ys.append(y.T)
        key,k=jax.random.split(key); p,s,l=step(p,s,jnp.asarray(np.stack(xs),jnp.float32),jnp.asarray(np.stack(ys)),k); av=.98*av+.02*float(l) if n else float(l)
        if n%300==0: print(n,'%.3f'%av,'%.0fs'%(time.time()-t0),flush=True)
        if time.time()-t0>mins*60: break
    pickle.dump(jax.tree.map(np.asarray,p),open('model.pkl','wb')); run=jax.jit(net)
    from beats import KINDS
    for k,(f,t,pr,rc) in zip(KINDS,f1(p,HX,HY)): print('%-8s F %.3f at %.2f  P %.2f R %.2f'%(k,f,t,pr,rc))
