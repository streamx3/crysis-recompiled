#!/usr/bin/env python3
"""mkexe.py OUT.exe: writes a minimal PE32 console program (ImageBase 0x400000, one .text section,
no imports, no relocations) whose entry point is `xor eax, eax; ret`, plus two hand-written guest helpers
(0x401010 cmp_int, 0x401030 set_flag, 0x401040 once_fn, 0x401060 fls_cb; see below) that are lifted with it.

Why: AntiStatic's translator (recomp.py) takes the first .exe in MODULES as "the program" (image.h:
IMAGE_BASE / IMAGE_ENTRY / STACK_RESERVE) and the runtime's main() calls its entry after the
load='start' DLLs got DLL_PROCESS_ATTACH. To run a DLL on its own, this placeholder program is
translated with it; the harness hooks its entry (build config HOOKS) and runs the DLL tests there.
Contains no third-party code: every byte is written below."""
import struct, sys

BASE, SECT_ALIGN, FILE_ALIGN = 0x400000, 0x1000, 0x200
code = bytes([0x31, 0xC0, 0xC3])            # 0x401000: xor eax, eax ; ret   (entry, hooked by the harness)
text = code + b'\xcc' * (16 - len(code))
# 0x401010: int __cdecl cmp_int(const int *a, const int *b) -> (a > b) - (a < b)   (guest qsort comparator, T11)
cmp = bytes.fromhex('8b442404' '8b00' '8b4c2408' '8b09' '31d2' '39c8' '0f9fc2' '0f9cc0' '0fb6c0' '29c2' '89d0' 'c3')
text += cmp + b'\xcc' * (32 - len(cmp))
# 0x401030: void __cdecl set_flag(int *p) { *p = 1; }   (guest thread body, T18)
flag = bytes.fromhex('8b442404' 'c70001000000' 'c3')
text += flag + b'\xcc' * (16 - len(flag))
# 0x401040: BOOL __stdcall once_fn(void *once, int *param, void **ctx) { ++*param; *ctx = (void*)0x1234; return TRUE; }
once = bytes.fromhex('8b442408' 'ff00' '8b44240c' 'c70034120000' 'b801000000' 'c20c00')
text += once + b'\xcc' * (32 - len(once))
# 0x401060: void __stdcall fls_cb(int *p) { ++*p; }   (FLS callback)
fcb = bytes.fromhex('8b442404' 'ff00' 'c20400')
text += fcb + b'\xcc' * (16 - len(fcb))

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
