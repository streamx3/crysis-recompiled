#!/usr/bin/env python3
"""wine_crt_dlls.py [PROTON_DIR]: exports and imports of the C-runtime DLLs that Proton's Wine ships
(i386: msvcr80, msvcp80, msvcrt, ucrtbase; x86_64: msvcr80, msvcp80), to size a lifted-CRT route.
PROTON_DIR defaults to $CRYSIS_PROTON_BASE/proton/ProtonExperimental (see scripts/env.example.sh).
Reads only (pefile); prints one line per DLL plus its delay imports."""
import os, sys, pefile
P = sys.argv[1] if len(sys.argv) > 1 else (os.path.join(os.environ['CRYSIS_PROTON_BASE'], 'proton', 'ProtonExperimental')
                                            if os.environ.get('CRYSIS_PROTON_BASE') else sys.exit(__doc__))
L=os.path.join(P,'files','lib','wine','')
for arch,names in (('i386-windows',['msvcr80.dll','msvcp80.dll','msvcrt.dll','ucrtbase.dll']),('x86_64-windows',['msvcr80.dll','msvcp80.dll'])):
  for n in names:
    p=L+arch+'/'+n; pe=pefile.PE(p); pe.parse_data_directories()
    ex=len(pe.DIRECTORY_ENTRY_EXPORT.symbols) if hasattr(pe,'DIRECTORY_ENTRY_EXPORT') else 0
    imp=', '.join('%s: %d'%(e.dll.decode(),len(e.imports)) for e in getattr(pe,'DIRECTORY_ENTRY_IMPORT',[]))
    print(p, 'PE32' if pe.OPTIONAL_HEADER.Magic==0x10b else 'PE32+', hex(pe.FILE_HEADER.Machine),'exports',ex,'|',imp)
    # delay imports
    print('  delay:', ', '.join('%s: %d'%(e.dll.decode(),len(e.imports)) for e in getattr(pe,'DIRECTORY_ENTRY_DELAY_IMPORT',[])))
