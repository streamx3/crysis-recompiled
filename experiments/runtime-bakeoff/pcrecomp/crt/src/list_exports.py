#!/usr/bin/env python3
"""List a PE's exports: 'ordinal<TAB>rva<TAB>name<TAB>forwarder'. usage: list_exports.py <pe>"""
import sys, pefile
pe = pefile.PE(sys.argv[1])
for e in pe.DIRECTORY_ENTRY_EXPORT.symbols:
    print('%d\t0x%08X\t%s\t%s' % (e.ordinal, e.address, e.name.decode() if e.name else '', e.forwarder.decode() if e.forwarder else ''))
