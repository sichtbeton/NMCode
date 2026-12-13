import sys
NAMES='C Db D Eb E F Gb G Ab A Bb B'.split()
def nm(n): return NAMES[n%12]+str(n//12-1)
f,bpm=sys.argv[1],float(sys.argv[2]); bars=int(sys.argv[3]) if len(sys.argv)>3 else 99
step=60000/bpm/4
ev=[tuple(map(int,l.split(','))) for l in open(f)]
ons=[(t,n,v,L) for t,n,v,L in ev if v]
from collections import defaultdict
bybar=defaultdict(list)
for t,n,v,L in ons:
    s=t/step; bybar[int(s//16)].append((s%16,n,v,L))
for b in sorted(bybar):
    if b>=bars: break
    groups=defaultdict(list)
    for s,n,v,L in bybar[b]: groups[round(s*2)/2].append((n,v,L))
    line=' | '.join(f"{k:4.1f}:"+' '.join(f"{'RLCM'[L]}{nm(n)}" for n,v,L in sorted(g)) for k,g in sorted(groups.items()))
    print(f"bar {b:2d}: {line}")
