"""Runs CLAW.EXE's whole jump (0x41ca10) and fall (0x419c70) frame by frame on an empty level with a floor."""
import struct,sys
from unicorn import *
from unicorn.x86_const import *
from emu import s,dts
OBJ,V,P,INP,ST,END=0x710000,0x711000,0x712000,0x713000,0x808000,0x80f000
class Claw:
    def __init__(o,phase=0.0):
        u=o.u=Uc(UC_ARCH_X86,UC_MODE_32)
        u.mem_map(0x400000,0x1d6000); u.mem_write(0x400000,s[:0x133000])
        u.mem_map(0x710000,0x10000); u.mem_map(0x800000,0x10000)
        o.w(OBJ+0x7c,V); o.w(OBJ+0xc,OBJ+0x800); o.w(OBJ+0x824,0x714000); o.w(OBJ+0x828,0x715000)
        o.w(0x715030,1)          # sound off
        o.w(0x535918,INP); o.ended=False
        for f in(0x4cc7e0,0x418a00,0x4c8550,0x406390,0x421cd0,0x41d960): u.hook_add(UC_HOOK_CODE,o.hook,begin=f,end=f)
        o.M=0x532af0
        for a in(0x70,0x78,0x80,): o.d(o.M+a,-1e9)
        for a in(0x88,0x90,0x98,0xd8,0xe0,0xe8,0xf0,0x100): o.d(o.M+a,1e9)
        o.d(o.M+0xf8,1000.0); o.d(o.M+0x18,2250.0); o.d(o.M+0xc0,phase); o.d(o.M+0xc8,phase)
        o.w(OBJ+0x5c,1000); o.w(OBJ+0x60,1000); o.w(P,1); o.w(OBJ+0xe4,3)
    def r(o,a): return struct.unpack('<i',o.u.mem_read(a,4))[0]
    def w(o,a,v): o.u.mem_write(a,struct.pack('<I',v&0xffffffff))
    def d(o,a,v=None):
        if v is None: return struct.unpack('<d',o.u.mem_read(a,8))[0]
        o.u.mem_write(a,struct.pack('<d',v))
    def hook(o,u,addr,size,_):
        sp=u.reg_read(UC_X86_REG_ESP); ret=o.r(sp); pop=4
        if addr==0x4cc7e0:
            o.w(OBJ+0x5c,o.r(sp+8)); y=o.r(sp+12)
            if y>=1000 and o.falling: y=1000; o.w(OBJ+0xe4,1)
            o.w(OBJ+0x60,y); pop=4+20
        elif addr==0x418a00: o.ended=True
        elif addr==0x4c8550: pop=4+4
        u.reg_write(UC_X86_REG_ESP,sp+pop); u.reg_write(UC_X86_REG_EIP,ret)
    falling=False
    def call(o,f,args,ecx=0):
        o.u.mem_write(ST,struct.pack('<I',END)+args); o.u.reg_write(UC_X86_REG_ESP,ST); o.u.reg_write(UC_X86_REG_ECX,ecx)
        o.u.emu_start(f,END)
    def dt(o,ms): 
        for a in(0x535924,0x5aafd8): o.w(a,ms)
    def jump(o,hz,hold,right=True,run=False,catnip=False,dtl=None):
        if catnip: o.w(0x532d34,0x26bc)
        o.w(P+0x45*4,0 if run else 1500); o.d(o.M+0x30,-500. if run or catnip else -425.)
        o.w(P+0x46*4,250); o.w(P+0x18*4,1000); o.w(P+0x19*4,955); o.d(o.M+0x40,1000.); o.d(o.M+0x48,1000.)
        o.call(0x422070,struct.pack('<ddd',1000.,955.,0.),o.M)
        A=struct.pack('<III',OBJ,V,P); t=0; path=[]; held=True
        for ms in dtl or dts(hz,5):
            o.w(INP+8,(1 if t<hold else 0)|(0x2000000 if right else 0)); o.dt(ms); t+=ms
            if not o.falling:
                o.call(0x41ca10,A)
                if o.ended: o.falling=True; o.d(o.M+0x30,0.); o.top=t; o.w(OBJ+0xe4,4)
            else:
                try: o.call(0x419c70,A)
                except UcError: pass
            path.append((t,o.r(OBJ+0x5c)-1000,1000-o.r(OBJ+0x60)))
            if o.falling and path[-1][2]<=0: break
        return path
if __name__=='__main__':
    for n,kw in(('zwykly',{}),('po rozpedzie',dict(run=True)),('kocimietka',dict(catnip=True))):
        for hold in(50,150,250,400):
            out=[]
            for hz in(30,50,60,75,85,100,120,144):
                c=Claw(); p=c.jump(hz,hold,**kw); out.append(f'{max(x[2] for x in p)}px/{c.top}/{p[-1][0]}ms/{p[-1][1]}px')
            print(n,hold,'|',' | '.join(out))
    print(Claw().jump(60,400))
