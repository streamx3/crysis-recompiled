#!/usr/bin/env python3
"""apply_patches.py: write patched COPIES of the engine DLLs, with the byte patches that the C1-Launcher
headless server (CrysisHeadlessServer.exe, GOG build 6156) applies in memory at start-up.

usage: apply_patches.py <game Bin32 folder> <output folder> [--tsv FILE] [--no-exe-hooks] [--neutralize-relocs]

The patch list (default: patches-6156-x86.tsv next to this script) holds, per patch site: module, rva, va,
length, old_sha256 (SHA-256 of the bytes the site must hold in the shipped DLL), new_hex (the bytes the
launcher writes), exe_target, launcher_function, builds, note. It does not contain the original bytes.

What the script does:
  1. Reads every DLL named in the list from the input folder (never writes there; refuses when the output
     folder is the input folder).
  2. Checks every site first: the RVA is mapped to a file offset through the section table and the SHA-256 of
     the `length` bytes there must equal old_sha256. If any site of any module does not match (another build,
     an already patched file, a damaged file), it prints every mismatch and stops with exit status 1 before
     writing anything.
  3. Writes new_hex at every site.
  4. With --neutralize-relocs: every HIGHLOW (type 3) base-relocation entry whose 4 bytes overlap a patch
     site is turned into an ABSOLUTE (type 0) entry with the same offset, unless the 4 new bytes are still an
     address inside the module image (the rewritten vtable). Such entries would otherwise make a relocating
     loader add the delta to NOP bytes or to an exe address, and they mislead the AntiStatic translator,
     which uses relocation sites to tell addresses from numbers. For build 6156 this is 26 entries
     (CryNetwork 2, CryRenderNULL 18, CrySystem 6). The type is cleared but the offset is kept, because a
     0x0000 word ends a block for some PE parsers.
  5. Writes each patched DLL to the output folder and prints its SHA-256 before and after.

--no-exe-hooks leaves out the rows whose exe_target is not '-' (they jump into the launcher exe at fixed
addresses and only make sense when the launcher exe runs as well). The server build uses all 27 rows and
--neutralize-relocs. The PE checksum field is not updated (Windows does not check it for user-mode DLLs).
Python standard library only. Contains no game code and no game bytes.
"""
import argparse
import csv
import hashlib
import os
import struct
import sys

COLUMNS = ['module', 'rva', 'va', 'length', 'old_sha256', 'new_hex', 'exe_target', 'launcher_function', 'builds',
           'note']


def pe_headers(data):
    if data[:2] != b'MZ':
        raise ValueError('not an MZ file')
    pe = struct.unpack_from('<I', data, 0x3C)[0]
    if data[pe:pe + 4] != b'PE\0\0':
        raise ValueError('not a PE file')
    nsec = struct.unpack_from('<H', data, pe + 6)[0]
    optsz = struct.unpack_from('<H', data, pe + 20)[0]
    opt = pe + 24
    if struct.unpack_from('<H', data, opt)[0] != 0x10B:
        raise ValueError('not a PE32 (32-bit) image')
    base = struct.unpack_from('<I', data, opt + 28)[0]
    size = struct.unpack_from('<I', data, opt + 56)[0]
    rel_rva, rel_size = struct.unpack_from('<II', data, opt + 96 + 5 * 8)
    secs = []
    for i in range(nsec):
        name, vsize, va, rawsz, rawptr = struct.unpack_from('<8sIIII', data, opt + optsz + 40 * i)
        secs.append((name.rstrip(b'\0').decode('latin-1'), va, vsize, rawptr, rawsz))
    return base, size, rel_rva, rel_size, secs


def rva2off(secs, rva, n):
    for name, va, vsize, rawptr, rawsz in secs:
        if va <= rva and rva + n <= va + min(max(vsize, rawsz), rawsz):
            return rawptr + (rva - va)
    raise ValueError('rva %#x len %d is not inside the raw data of any section' % (rva, n))


def neutralize(data, base, size, rel_rva, rel_size, secs, ranges):
    """Turn HIGHLOW relocation entries that overlap a patch into ABSOLUTE entries (in place); returns the count."""
    if not rel_size:
        return 0
    off0 = rva2off(secs, rel_rva, rel_size)
    pos = 0
    n = 0
    while pos + 8 <= rel_size:
        page, bsz = struct.unpack_from('<II', data, off0 + pos)
        if bsz < 8:
            break
        for k in range(8, bsz, 2):
            e = struct.unpack_from('<H', data, off0 + pos + k)[0]
            if e >> 12 != 3:
                continue
            x = page + (e & 0xFFF)
            if not any(lo < x + 4 and x < hi for lo, hi in ranges):
                continue
            v = struct.unpack_from('<I', data, rva2off(secs, x, 4))[0]
            if base <= v < base + size:
                continue  # still a valid address inside this module
            struct.pack_into('<H', data, off0 + pos + k, e & 0x0FFF)
            n += 1
            print('    relocation at rva %#x neutralised (new value %#010x)' % (x, v))
        pos += bsz
    return n


def load_rows(path, no_exe_hooks):
    with open(path, newline='') as f:
        rd = csv.DictReader(f, delimiter='\t')
        missing = [c for c in COLUMNS if c not in (rd.fieldnames or [])]
        if missing:
            sys.exit('%s: missing columns %s' % (path, ', '.join(missing)))
        rows = []
        for r in rd:
            if no_exe_hooks and r['exe_target'] not in ('-', ''):
                continue
            n = int(r['length'])
            new = bytes.fromhex(r['new_hex'])
            if len(new) != n or len(r['old_sha256']) != 64:
                sys.exit('%s: bad row %s %s (length, new_hex or old_sha256)' % (path, r['module'], r['rva']))
            rows.append(dict(module=r['module'], rva=int(r['rva'], 16), length=n, old_sha256=r['old_sha256'].lower(),
                             new=new))
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('bin32', help='the game Bin32 folder (read only)')
    ap.add_argument('out', help='output folder for the patched DLLs')
    ap.add_argument('--tsv', default=os.path.join(os.path.dirname(os.path.abspath(__file__)), 'patches-6156-x86.tsv'))
    ap.add_argument('--no-exe-hooks', action='store_true', help="leave out rows whose exe_target is not '-'")
    ap.add_argument('--neutralize-relocs', action='store_true',
                    help='turn HIGHLOW relocation entries overlapping a patch into ABSOLUTE entries (see above)')
    a = ap.parse_args()
    if os.path.realpath(a.bin32) == os.path.realpath(a.out):
        sys.exit('refusing: the output folder is the input folder')

    rows = load_rows(a.tsv, a.no_exe_hooks)
    by_mod = {}
    for r in rows:
        by_mod.setdefault(r['module'], []).append(r)

    # pass 1: read and check every site of every module; nothing is written unless all match
    work = {}
    bad = 0
    for mod in sorted(by_mod):
        src = os.path.join(a.bin32, mod)
        try:
            data = bytearray(open(src, 'rb').read())
            hdr = pe_headers(data)
        except (OSError, ValueError) as e:
            print('ERROR %s: %s' % (mod, e))
            bad += 1
            continue
        ps = sorted(by_mod[mod], key=lambda r: r['rva'])
        for p, q in zip(ps, ps[1:]):
            if p['rva'] + p['length'] > q['rva']:
                sys.exit('%s: rows %#x and %#x overlap' % (a.tsv, p['rva'], q['rva']))
        for p in ps:
            try:
                p['off'] = rva2off(hdr[4], p['rva'], p['length'])
            except ValueError as e:
                print('ERROR %s: %s' % (mod, e))
                bad += 1
                continue
            got = hashlib.sha256(data[p['off']:p['off'] + p['length']]).hexdigest()
            if got != p['old_sha256']:
                print('MISMATCH %s rva=%#x len=%d: sha256 of the file bytes %s, expected %s'
                      % (mod, p['rva'], p['length'], got, p['old_sha256']))
                bad += 1
        work[mod] = (src, data, hdr, ps)
    if bad:
        print('REFUSED: %d site(s) do not hold the expected bytes; nothing was written' % bad)
        sys.exit(1)

    # pass 2: patch, optionally neutralise relocations, write
    os.makedirs(a.out, exist_ok=True)
    total = 0
    nrel = 0
    for mod in sorted(work):
        src, data, hdr, ps = work[mod]
        base, size, rel_rva, rel_size, secs = hdr
        before = hashlib.sha256(data).hexdigest()
        for p in ps:
            data[p['off']:p['off'] + p['length']] = p['new']
            print('  %s rva=%#x off=%#x len=%d applied' % (mod, p['rva'], p['off'], p['length']))
        total += len(ps)
        if a.neutralize_relocs:
            k = neutralize(data, base, size, rel_rva, rel_size, secs,
                           [(p['rva'], p['rva'] + p['length']) for p in ps])
            nrel += k
            print('  %s: %d relocation entries neutralised' % (mod, k))
        dst = os.path.join(a.out, mod)
        if os.path.exists(dst) and os.path.samefile(dst, src):
            sys.exit('refusing: %s is the input file' % dst)
        with open(dst, 'wb') as f:
            f.write(data)
        print('%s  sha256 before %s' % (mod, before))
        print('%s  sha256 after  %s  (%d patches) -> %s' % (mod, hashlib.sha256(data).hexdigest(), len(ps), dst))
    print('done: %d patches in %d modules%s' % (total, len(work),
          ', %d relocation entries neutralised' % nrel if a.neutralize_relocs else ''))


if __name__ == '__main__':
    main()
