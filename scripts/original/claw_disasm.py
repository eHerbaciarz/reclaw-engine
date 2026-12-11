import pefile, capstone, sys
pe=pefile.PE((sys.argv[3] if len(sys.argv)>3 else '/tmp/orig/g/CLAW.exe')); base=pe.OPTIONAL_HEADER.ImageBase
img=pe.get_memory_mapped_image()
md=capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
a=int(sys.argv[1],16); n=int(sys.argv[2]) if len(sys.argv)>2 else 80
for i in md.disasm(img[a-base:a-base+n*8], a):
    print(hex(i.address), i.mnemonic, i.op_str); n-=1
    if n<=0: break
