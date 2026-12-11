import re,sys
def reclaw(path,name):
    off=None; x0=None; bm=None; c0=None; cm=None
    for l in open(path,errors='ignore'):
        m=re.search(r't=(\d+) step=40 > tpto',l)
        if m: off=int(m[1])-667
        m=re.search(r't=(\d+) step=\d+ watch \S*%s\S* pos=([-\d.]+)'%name,l)
        if m and off:
            t=int(m[1])-off; x=float(m[2])
            if t>700:
                x0=x if x0 is None else x0
                if bm is None and abs(x-x0)>20: bm=t
        m=re.search(r't=(\d+) log pos=([-\d.]+)',l)
        if m and off and int(m[1])-off>900:
            x=float(m[2]); c0=x if c0 is None else c0
            if cm is None and abs(x-c0)>3: cm=int(m[1])-off
    return bm,cm
for n,name,o in [('l2','LaRaux','16_boss_l2'),('l4','Katherine','17_boss_l4'),('l6','Wolvington','18_boss_l6'),('l10','Marrow','20_boss_l10'),('l13','RedTail','22_boss_l13'),('l14','Omar','23_boss_l14')]:
    bm,cm=reclaw('/tmp/bi/%s.txt.tiles5.log'%n,name)
    print(f"{n:4s} {name:11s} ReClaw: boss rusza {bm}  Claw rusza {cm}")

def orig(path):
    L=open(path,errors='ignore').read().splitlines()
    bf=None; ev={}; bx0=None; bm=None; cx0=None; cm=None; title=None
    for l in L:
        m=re.match(r't=(\d+) claw (-?\d+),\S+ .* bf=(-?\d+)',l)
        if m:
            tt=int(m[1])
            if int(m[3])!=bf: ev[int(m[3])]=tt; bf=int(m[3])
            if tt>900:
                x=int(m[2]); cx0=x if cx0 is None else cx0
                if cm is None and abs(x-cx0)>3: cm=tt
        m=re.match(r't=(\d+) obj \d+ (\S+) (-?\d+),\S+ .*img=(\S+)',l)
        if m:
            tt=int(m[1])
            if m[2]=='BossStager':
                if title is None and 'BOSSNAME' in m[4]: title=tt
            elif tt>700:
                x=int(m[3]); bx0=x if bx0 is None else bx0
                if bm is None and abs(x-bx0)>20: bm=tt
    return bm,cm,title,ev.get(2)
print()
print(f"{'':4s} {'boss':11s} | {'oryginał: boss rusza / Claw / tytuł / walka':45s} | ReClaw: boss rusza / Claw")
for n,name,o in [('l2','LaRaux','16_boss_l2'),('l4','Katherine','17_boss_l4'),('l6','Wolvington','18_boss_l6'),('l8','Gabriel','19_boss_l8'),('l10','Marrow','20_boss_l10'),('l12','Aquatis','21_boss_l12'),('l13','RedTail','22_boss_l13'),('l14','Omar','23_boss_l14')]:
    import os
    ob=orig('/tmp/orig/intro_%s.log'%o) if os.path.exists('/tmp/orig/intro_%s.log'%o) else None
    rb=reclaw('/tmp/bi/%s.txt.tiles5.log'%n,name)
    print(f"{n:4s} {name:11s} | {str(ob):45s} | {rb}")
