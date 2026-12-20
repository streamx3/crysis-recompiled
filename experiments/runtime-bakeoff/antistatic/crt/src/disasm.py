#!/usr/bin/env python3
"""dis.py DLL ADDR [N]: disassemble N instructions at ADDR (reads only)."""
import sys, pefile, capstone
pe = pefile.PE(sys.argv[1]); b = pe.OPTIONAL_HEADER.ImageBase; img = pe.get_memory_mapped_image()
a = int(sys.argv[2], 16); n = int(sys.argv[3]) if len(sys.argv) > 3 else 40
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
for k, i in enumerate(md.disasm(img[a-b:a-b+n*15], a)):
    if k >= n: break
    print('%08x  %-24s %s %s' % (i.address, i.bytes.hex(), i.mnemonic, i.op_str))
