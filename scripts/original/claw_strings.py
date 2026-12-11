import pefile,capstone,sys,re
pe=pefile.PE(__import__('os').environ.get('CLAW_EXE','/tmp/orig/g/CLAW.exe')); base=pe.OPTIONAL_HEADER.ImageBase; img=pe.get_memory_mapped_image()
md=capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
def s(a):
    b=img[a-base:a-base+48].split(b'\0')[0]
    return b.decode('latin1') if b and all(32<=c<127 for c in b) else None
for a0 in sys.argv[1:]:
    a=int(a0,16); out=[]; n=0
    for i in md.disasm(img[a-base:a-base+4000], a):
        for m in re.findall(r'0x5[0-9a-f]{5}', i.op_str):
            t=s(int(m,16))
            if t: out.append(t)
        n+=1
        if i.mnemonic=='ret': break
    print(a0, out)
