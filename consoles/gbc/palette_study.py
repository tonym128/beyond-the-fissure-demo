"""How well do 8 sets of 4 colours a scene do? From the pictures of the Game Gear playthrough (check.py gamegear --only play), which have the game's own 16 at 160x100.
usage, from the project folder: palette_study.py OUT_DIR"""
import sys,itertools,struct; from pathlib import Path; sys.path[:0]=['consoles','video','tools']; G0=sys.argv[1]; sys.argv=['x']
import numpy as np, check as K; from PIL import Image; from concurrent.futures import ProcessPoolExecutor
SUB=np.array(list(itertools.combinations(range(16),4)))
def solve(a):
    pal,hist,sets=a # hist: tiles x 16
    p=pal.astype(float); d=((p[:,None]-p[None])**2*[.3,.59,.11]).sum(2)
    near=d[:,SUB].min(2)                      # 16 x 1820
    u,inv,n=np.unique(hist,axis=0,return_inverse=True,return_counts=True)
    E=(u@near)*n[:,None]                     # tiles x subsets
    best=np.full(len(u),1e18); pick=[]
    for _ in range(sets): k=int(np.minimum(E,best[:,None]).sum(0).argmin()); pick.append(k); best=np.minimum(best,E[:,k])
    for _ in range(4):
        old=list(pick)
        for i in range(sets):
            o=E[:,[pick[j] for j in range(sets) if j!=i]].min(1); pick[i]=int(np.minimum(E,o[:,None]).sum(0).argmin())
        if old==pick: break
    return pick
def main():
    e=K.B.LIST['gamegear']['emulators']['Genesis Plus GX']; D=K.TEST/'gamegear-genesis_plus_gx-play'; fs=sorted(D.glob('[0-9]*.png')); parts,_,pics=K.reference()
    im=[K.crop(Image.open(f).convert('RGB'),e['box']) for f in fs]; m=np.stack([np.asarray(i.resize((80,50),Image.BOX)) for i in im]); path=K.align(m,pics,31,1.0)
    import importlib.util; sys.argv=['x','dist/original',G0]; s=importlib.util.spec_from_file_location('o','consoles/megadrive/pack.py'); O=importlib.util.module_from_spec(s); s.loader.exec_module(O); res=O.resources()
    P={}
    for i,p in enumerate(O.PARTS):
        c=np.array(struct.unpack('>512H',res[p[0]][:1024])).reshape(32,16); P[i]=np.stack([c>>8&15,c>>4&15,c&15],2)
    groups={}
    for n,at in path:
        a=np.asarray(im[n]).astype(int); q=(a+8)//17; have={tuple(x) for x in q.reshape(-1,3)[::3]}; k=int(parts[at])
        if len(have)<3: continue
        c=[j for j in range(32) if have<={tuple(x) for x in P[k][j]}]
        if not c: groups.setdefault('none',[]).append(n); continue
        groups.setdefault((k,c[0]),[]).append((n,at))
    print(len(path),'pictures',len(groups),'palettes; unmatched',len(groups.pop('none',[])))
    jobs=[];idx={}
    for g,l in groups.items():
        pal=P[g[0]][g[1]]; code={tuple(c):i for i,c in reversed(list(enumerate(pal)))}; H=[]
        for n,at in l:
            q=(np.asarray(im[n]).astype(int)+8)//17; ix=np.zeros((104,160),int)
            t=np.zeros((16,16,16),int)
            for c,i in code.items(): t[c]=i
            ix[:100]=t[q[...,0],q[...,1],q[...,2]]; ix[100:]=-1; idx[n]=ix
            b=ix.reshape(13,8,20,8).transpose(0,2,1,3).reshape(260,64); H.append(np.stack([(b==c).sum(1) for c in range(16)],1))
        jobs.append((pal*17,np.concatenate(H),8))
    with ProcessPoolExecutor(12) as x: sol=list(x.map(solve,jobs))
    off=[];base=[];show=[];wide=lambda a:a.reshape(25,2,40,2,3).mean((1,3))
    for (g,l),(pal,H,_),pk in zip(groups.items(),jobs,sol):
        d=((pal[:,None]-pal[None]).astype(float)**2*[.3,.59,.11]).sum(2); S=SUB[pk]; near=d[:,S]; to=S[np.arange(8)[None],near.argmin(2)]; E=H@near.min(2); ch=E.argmin(1).reshape(-1,13,20)
        for j,(n,at) in enumerate(l):
            ix=idx[n].copy(); ix[ix<0]=0; b=ch[j].repeat(8,0).repeat(8,1); out=pal[to[ix,b]].astype(np.uint8)[:100]
            for a,L in ((out,off),(np.asarray(im[n]),base)):
                t=np.asarray(Image.fromarray(a).resize((80,50),Image.BOX)).astype(np.int16); L.append(min((np.abs(wide(pics[i].astype(np.int16))-wide(t)).max(2)>40).mean()*100 for i in range(max(0,at-6),min(len(pics),at+7))))
            show.append((off[-1],n,g,out))
    off=np.array(off); print('Game Gear off',np.mean(base).round(2),'with 8x4 colours',off.mean().round(2),'percentiles 50 75 90 97',np.percentile(off,[50,75,90,97]).round(1),'over 12:',(off>12).sum(),'of',len(off))
    O=Image.new('RGB',(6*326,6*104)); show.sort(key=lambda s:s[1])
    for j,s in enumerate(show[::len(show)//36][:36]): O.paste(im[s[1]],(j%6*326,j//6*104)); O.paste(Image.fromarray(s[3]),(j%6*326+162,j//6*104))
    O.save(G0+'/pal.png')
if __name__=='__main__': main()
