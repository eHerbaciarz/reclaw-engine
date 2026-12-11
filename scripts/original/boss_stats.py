import re,sys
def orig(path):
    boss=None; title=None; first=None; f0=None; tp=None; xs=[]; hp=[]; clawhit=0; claw_first=None; cx0=None
    for l in open(path,errors='ignore'):
        m=re.match(r't=(\d+) > tp',l)
        if m: tp=int(m[1])
        m=re.match(r't=(\d+) obj \d+ (\S+) (-?\d+),(-?\d+) hp=(-?\d+) img=(\S+) i=(-?\d+)',l)
        if m:
            t=int(m[1]); n=m[2]
            if n=='BossStager':
                if title is None and 'BOSSNAME' in m[6]: title=t
                continue
            boss=n; x=int(m[3]); h=int(m[5]); i=int(m[7])
            if tp and t>tp:
                if f0 is None: f0=(x,i)
                elif first is None and (abs(x-f0[0])>2): first=t
                xs.append(x); hp.append(h)
        m=re.match(r't=(\d+) claw (-?\d+),(-?\d+) hp=(\d+)',l)
        if m and tp and int(m[1])>tp+200:
            t=int(m[1]); x=int(m[2])
            if cx0 is None: cx0=x
            if claw_first is None and abs(x-cx0)>3: claw_first=t
            if int(m[4])<100: clawhit+=1
    hits=sum(1 for a,b in zip(hp,hp[1:]) if b<a)
    return dict(boss=boss,start=first-tp if first else None,title=title-tp if title else None,claw=claw_first-tp if claw_first else None,
                hp=(hp[0],hp[-1]) if hp else None,hits=hits,xr=(min(xs),max(xs)) if xs else None)
def reclaw(path,name):
    off=None; xs=[]; first=None; x0=None; anim0=None; claw_first=None; cx0=None; end=None
    for l in open(path,errors='ignore'):
        m=re.search(r't=(\d+) step=40 > tpto',l)
        if m: off=int(m[1])
        m=re.search(r't=(\d+) step=\d+ watch \S*%s\S* pos=([-\d.]+),([-\d.]+).*anim=(\S+)'%name,l)
        if m and off:
            t=int(m[1])-off; x=float(m[2]); xs.append(x)
            if x0 is None: x0=x; anim0=m[4]
            elif first is None and (abs(x-x0)>2 or m[4]!=anim0): first=t
        m=re.search(r't=(\d+) log pos=([-\d.]+),.*hp=(\d+)',l)
        if m and off and int(m[1])-off>200:
            x=float(m[2])
            if cx0 is None: cx0=x
            if claw_first is None and abs(x-cx0)>3: claw_first=int(m[1])-off
        m=re.search(r'summary: .*',l)
        if m: end=m[0]
    return dict(start=first,claw=claw_first,xr=(min(xs),max(xs)) if xs else None,end=end)
