#!/usr/bin/env python3
"""exports.py DLL: export name, RVA and section of each export (reads only)."""
import sys, pefile
pe = pefile.PE(sys.argv[1])
for e in pe.DIRECTORY_ENTRY_EXPORT.symbols:
    s = pe.get_section_by_rva(e.address)
    print('%s\t%08x\t%s' % ((e.name or b'#%d' % e.ordinal).decode(), e.address, s.Name.rstrip(b'\0').decode() if s else '?'))
