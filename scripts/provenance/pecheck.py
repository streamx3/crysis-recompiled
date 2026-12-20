#!/usr/bin/env python3
"""Read-only PE provenance fingerprints: checksum, SizeOfImage alignment, data dirs, signer, sha256.

Usage: python3 pecheck.py FILE.exe|FILE.dll [...]
  e.g. python3 pecheck.py "$CRYSIS_GAME"/Bin32/*.dll "$CRYSIS_GAME"/Bin64/*.dll
Prints one line per file plus its SHA-256; flags a checksum mismatch, a missing IAT or
relocation directory, an unaligned SizeOfImage, and known packer/protection marker strings.
Environment: none required (standard library only). Never writes to the files it reads."""
import hashlib
import re
import struct
import sys
from pathlib import Path

DIRS = ["export", "import", "resource", "exception", "security", "basereloc", "debug",
        "arch", "globalptr", "tls", "loadcfg", "boundimp", "iat", "delayimp", "clr", "rsvd"]
SUSPECT = [b"SecuROM", b"securom", b"SafeDisc", b"StarForce", b".securom", b"Sony DADC",
           b"UPX!", b"ASPack", b"Themida", b".vmp", b"RELOADED", b"MYTH", b"Razor1911", b"PROPHET"]


def pe_checksum(data: bytes, cs_off: int) -> int:
    buf = bytearray(data)
    buf[cs_off:cs_off + 4] = b"\0\0\0\0"
    if len(buf) % 2:
        buf.append(0)
    total = 0
    # sum 16-bit words with end-around carry
    words = struct.unpack("<%dH" % (len(buf) // 2), bytes(buf))
    total = sum(words)
    while total >> 16:
        total = (total & 0xFFFF) + (total >> 16)
    return (total + len(data)) & 0xFFFFFFFF


def analyse(path: Path) -> dict:
    data = path.read_bytes()
    e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
    assert data[e_lfanew:e_lfanew + 4] == b"PE\0\0", "not PE"
    machine, nsec, tds, _, _, opt_size, _ = struct.unpack_from("<HHIIIHH", data, e_lfanew + 4)
    opt = e_lfanew + 24
    magic = struct.unpack_from("<H", data, opt)[0]
    pe64 = magic == 0x20B
    sect_align, file_align = struct.unpack_from("<II", data, opt + 32)
    size_of_image = struct.unpack_from("<I", data, opt + 56)[0]
    cs_off = opt + 64
    stored_cs = struct.unpack_from("<I", data, cs_off)[0]
    dd_off = opt + (112 if pe64 else 96)
    ndirs = struct.unpack_from("<I", data, dd_off - 4)[0]
    dirs = {}
    for i in range(min(ndirs, 16)):
        rva, size = struct.unpack_from("<II", data, dd_off + i * 8)
        dirs[DIRS[i]] = (rva, size)
    sec_off = opt + opt_size
    sections = []
    raw_end = 0
    for i in range(nsec):
        name, vsize, va, rsize, rptr = struct.unpack_from("<8sIIII", data, sec_off + i * 40)
        chars = struct.unpack_from("<I", data, sec_off + i * 40 + 36)[0]
        sections.append((name.rstrip(b"\0").decode("latin1"), va, vsize, rsize, chars))
        raw_end = max(raw_end, rptr + rsize)
    last = sections[-1]
    expected_image = (last[1] + last[2] + sect_align - 1) // sect_align * sect_align
    sec_rva, sec_size = dirs.get("security", (0, 0))
    signers = []
    if sec_size:
        blob = data[sec_rva:sec_rva + sec_size]  # security dir uses a file offset
        for m in re.finditer(rb"[A-Za-z0-9 .,&'()-]{6,64}", blob):
            s = m.group().decode()
            if any(k in s for k in ("Crytek", "GOG", "Electronic Arts", "VeriSign", "DigiCert", "Thawte", "Sectigo", "COMODO", "GlobalSign")):
                if s not in signers:
                    signers.append(s)
    hits = sorted({s.decode() for s in SUSPECT if s in data})
    computed = pe_checksum(data, cs_off)
    return {
        "file": str(path.name),
        "bits": 64 if pe64 else 32,
        "size": len(data),
        "timestamp": tds,
        "sections": [s[0] for s in sections],
        "exec_bytes": sum(s[2] for s in sections if s[4] & 0x20000000),
        "size_of_image_aligned": size_of_image % sect_align == 0 and size_of_image == expected_image,
        "checksum": "zero" if stored_cs == 0 else ("ok" if stored_cs == computed else "MISMATCH"),
        "iat_dir": dirs.get("iat", (0, 0))[1] > 0,
        "import_dir": dirs.get("import", (0, 0))[1] > 0,
        "reloc_dir": dirs.get("basereloc", (0, 0))[1] > 0,
        "exception_dir": dirs.get("exception", (0, 0))[1],
        "tls_dir": dirs.get("tls", (0, 0))[1] > 0,
        "signed": sec_size > 0,
        "signers": signers[:6],
        "overlay": len(data) - raw_end,
        "suspect_strings": hits,
        "sha256": hashlib.sha256(data).hexdigest(),
    }


def main() -> None:
    import time
    for p in sys.argv[1:]:
        try:
            r = analyse(Path(p))
        except Exception as e:  # noqa: BLE001
            print(f"{p}: ERROR {e}")
            continue
        ts = time.strftime("%Y-%m-%d", time.gmtime(r["timestamp"]))
        flags = []
        if not r["size_of_image_aligned"]:
            flags.append("SizeOfImage-UNALIGNED")
        if r["checksum"] != "ok":
            flags.append("checksum-" + r["checksum"])
        if not r["iat_dir"]:
            flags.append("no-IAT-dir")
        if not r["reloc_dir"]:
            flags.append("no-relocs")
        if r["suspect_strings"]:
            flags.append("strings:" + ",".join(r["suspect_strings"]))
        print(f"{r['file']:28s} {r['bits']}b {r['size']:>9d} built {ts} code {r['exec_bytes']:>8d} "
              f"pdata {r['exception_dir']:>7d} tls {int(r['tls_dir'])} signed {int(r['signed'])} "
              f"[{'; '.join(r['signers'][:3])}] secs {','.join(r['sections'])} | {' '.join(flags) or 'clean'}")
        print(f"    sha256 {r['sha256']}")


if __name__ == "__main__":
    main()
