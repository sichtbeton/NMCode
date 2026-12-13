import sys,glob
for f in sorted(glob.glob('*.csv')):
    ev=[tuple(map(int,l.split(','))) for l in open(f)]
    on={}; notes=[]
    for t,n,v,L in ev:
        if v: on[n]=(t,L)
        elif n in on: t0,L0=on.pop(n); notes.append((t0,t,n,L0))
    mel=[x for x in notes if x[3] in (2,3) and x[1]-x[0]>120]
    comp=[x for x in notes if x[3] in (0,1)]
    bad=0; ex=[]
    for t0,t1,n,L in mel:
        mid=t0+60
        snd=[c for c in comp if c[0]<=mid<c[1]]
        for c in snd:
            d=(n-c[2])%12
            if d==1 and abs(n-c[2])<=13:
                bad+=1; ex.append((t0,n,c[2])); break
    print(f"{f:28s} melody notes {len(mel):4d}  half-step rubs {bad:3d}", ex[:4])
