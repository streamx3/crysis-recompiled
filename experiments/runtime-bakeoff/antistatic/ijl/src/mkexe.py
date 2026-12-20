#!/usr/bin/env python3
"""mkexe.py OUT.exe: writes a minimal PE32 console program (ImageBase 0x400000, one .text section,
no imports, no relocations) whose entry point is `xor eax, eax; ret`.

Why: AntiStatic's translator (recomp.py) takes the first .exe in MODULES as "the program" (image.h:
IMAGE_BASE / IMAGE_ENTRY / STACK_RESERVE) and the runtime's main() calls its entry after the
load='start' DLLs got DLL_PROCESS_ATTACH. To run a DLL on its own, this placeholder program is
translated with it; the harness hooks its entry (build config HOOKS) and runs the DLL tests there.
Contains no third-party code: every byte is written below."""
import struct, sys

BASE, SECT_ALIGN, FILE_ALIGN = 0x400000, 0x1000, 0x200
code = bytes([0x31, 0xC0, 0xC3])            # xor eax, eax ; ret
text = code + b'\xcc' * (16 - len(code))

dos = bytearray(0x40)
dos[0:2] = b'MZ'
struct.pack_into('<I', dos, 0x3c, 0x40)
coff = struct.pack('<4sHHIIIHH', b'PE\0\0', 0x14c, 1, 0, 0, 0, 0xE0, 0x0103)
opt = struct.pack('<HBBIIIIIIIIIHHHHHHIIIIHHIIIIII',
                  0x10b, 1, 0, FILE_ALIGN, 0, 0, 0x1000, 0x1000, 0x2000,
                  BASE, SECT_ALIGN, FILE_ALIGN, 4, 0, 0, 0, 4, 0, 0,
                  0x2000, FILE_ALIGN, 0, 3, 0,
                  0x100000, 0x1000, 0x100000, 0x1000, 0, 16)
opt += b'\0' * (16 * 8)
assert len(opt) == 0xE0
sect = struct.pack('<8sIIIIIIHHI', b'.text', len(text), 0x1000, FILE_ALIGN, FILE_ALIGN, 0, 0, 0, 0, 0x60000020)
hdr = bytes(dos) + coff + opt + sect
hdr += b'\0' * (FILE_ALIGN - len(hdr))
body = text + b'\0' * (FILE_ALIGN - len(text))
open(sys.argv[1], 'wb').write(hdr + body)
