#!/usr/bin/env python3
"""disasm.py <pe> <va_start> <count>: disassemble <count> instructions of a 32-bit PE file from the virtual address
<va_start> (hex), with capstone and pefile. For reading addresses named in the reports in your own copy of the
game. Host tool; contains no game code."""
import sys, pefile, capstone
pe = pefile.PE(sys.argv[1], fast_load=True)
base = pe.OPTIONAL_HEADER.ImageBase
va = int(sys.argv[2], 16); n = int(sys.argv[3])
data = pe.get_memory_mapped_image()
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
for k, i in enumerate(md.disasm(data[va - base: va - base + 16 * n], va)):
    if k >= n: break
    print('%08x  %-20s %s %s' % (i.address, i.bytes.hex(), i.mnemonic, i.op_str))
