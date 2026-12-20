#!/usr/bin/env python3
"""List a PE's imports as 'dll<TAB>name' lines. usage: list_imports.py <pe>"""
import sys, pefile
pe = pefile.PE(sys.argv[1], fast_load=False)
for d in pe.DIRECTORY_ENTRY_IMPORT:
    for i in d.imports:
        print('%s\t%s' % (d.dll.decode().lower(), i.name.decode() if i.name else '#%d' % i.ordinal))
