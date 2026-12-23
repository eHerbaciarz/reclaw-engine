"""Runs CLAW.EXE's own movement code (0x403c30 integrate, 0x421f90/0x422000 whole pixels) in an emulator."""
import struct,sys
from unicorn import *
from unicorn.x86_const import *
s=open('CLAW.exe','rb').read()
class Mover:
    O=0x700000
    def __init__(o):
        u=o.u=Uc(UC_ARCH_X86,UC_MODE_32)
        u.mem_map(0x400000,0x1d6000); u.mem_write(0x400000,s[:0x133000])
        u.mem_map(0x700000,0x10000); u.mem_map(0x800000,0x10000)
    def call(o,f,args=b'',):
        u=o.u; sp=0x808000
        u.mem_write(sp,struct.pack('<I',0x80f000)+args); u.reg_write(UC_X86_REG_ESP,sp); u.reg_write(UC_X86_REG_ECX,o.O)
        u.emu_start(f,0x80f000); v=u.reg_read(UC_X86_REG_EAX); return v-(1<<32) if v>>31 else v
    def d(o,off,v=None):
        if v is None: return struct.unpack('<d',o.u.mem_read(o.O+off,8))[0]
        o.u.mem_write(o.O+off,struct.pack('<d',v))
def fresh(vx=0,vy=0,ay=0,vmax=1000.):
    m=Mover()
    for a in(0x70,0x78,0x80): m.d(a,-1e9)
    for a in(0x88,0x90,0x98): m.d(a,1e9)
    for a in(0xd8,0xe0,0xe8): m.d(a,1e9)
    for a in(0xf0,0xf8,0x100): m.d(a,1e9)
    m.d(0x28,vx);m.d(0x30,vy);m.d(0x18,ay);m.d(0xf8,vmax); return m
def dts(hz,T):
    t=0;p=0;i=0
    while p<T*1000:
        i+=1;t=int(i*1000/hz);d=t-p;p=t
        n=-(-d//18)
        for k in range(n): yield (d%18 or 18) if k==n-1 else 18
def speed(v,hz,axis='x',T=10):
    m=fresh(vx=v) if axis=='x' else fresh(vy=v)
    tot=0
    for dt in dts(hz,T):
        m.call(0x403c30,struct.pack('<d',dt*0.001)); tot+=m.call(0x421f90 if axis=='x' else 0x422000)
    return tot/T
if __name__=='__main__':
    print('px/s'.ljust(8),*(f'{h:>6}Hz' for h in(30,50,60,75,85,100,120,144)))
    for ax in'xy':
        for v in(225,285,300,200,250,120): print(ax,str(v).ljust(6),*(f'{speed(v,h,ax):8.1f}' for h in(30,50,60,75,85,100,120,144)))
