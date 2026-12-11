import re,sys
# side.py ORIG_LOG RECLAW_LOG BOSSNAME_RECLAW [step_ms]
orig,rc,bn=sys.argv[1],sys.argv[2],sys.argv[3]
step=int(sys.argv[4]) if len(sys.argv)>4 else 500
O={}; claw=None
for l in open(orig,errors='ignore'):
    m=re.match(r't=(\d+) (claw|obj) (.*)',l)
    if not m: continue
    t=int(m[1])
    if m[2]=='claw': claw=m[3]
    else:
        mm=re.search(r' (\d+),(\d+) hp=(-?\d+) img=(\S+)(?: i=(\d+))?',m[3]); 
        O[t]=(int(mm[1]),int(mm[2]),int(mm[3]),mm[5],claw.split()[0])
R={}; RC={}; off=None
for l in open(rc,errors='ignore'):
    m=re.search(r't=(\d+) step=40 > tpto',l)
    if m: off=int(m[1])-667
    m=re.search(r't=(\d+) step=\d+ watch \S*%s\S* pos=([-\d.]+),([-\d.]+).*anim=(\S+)'%bn,l)
    if m and off is not None: R[int(m[1])-off]=(float(m[2]),float(m[3]),m[4])
    m=re.search(r't=(\d+) log pos=([-\d.]+),([-\d.]+).*hp=(\d+)',l)
    if m and off is not None: RC[int(m[1])-off]=(float(m[2]),float(m[3]))
def near(d,t):
    if not d: return None
    k=min(d,key=lambda x:abs(x-t)); return d[k] if abs(k-t)<300 else None
print(f"{'t':>6} | {'oryginał boss':24s} claw            | {'ReClaw boss':30s} claw")
for t in range(0,41000,step):
    o=near(O,t); r=near(R,t); c=near(RC,t)
    os_=f"{o[0]},{o[1]} hp{o[2]} f{o[3]}" if o else "-"
    oc=o[4] if o else ""
    rs=f"{r[0]:.0f},{r[1]:.0f} {r[2]}" if r else "-"
    rcs=f"{c[0]:.0f},{c[1]:.0f}" if c else ""
    print(f"{t:6d} | {os_:24s} {oc:15s} | {rs:30s} {rcs}")
