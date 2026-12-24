#!/usr/bin/env python3
"""apply_patches_client.py: write the client module set for translation: copies of all modules the 32-bit Crysis
client loads, with the C1-Launcher v7 (Bin32/Crysis.exe) start-up patches for build 6156 applied to the engine DLLs.

usage: apply_patches_client.py <game Bin32 dir> <out dir> --crt-dir DIR [--tsv FILE] [--no-exe-hooks] [--splash]
                               [--keep-relocs] [--only-patched]
  --crt-dir   the folder with Wine's msvcr80.dll and msvcp80.dll (default: $CRYSIS_CRT)

- Never modifies the input; refuses if out dir == input dir, and refuses to write into an out dir that holds files
  other than the ones it writes.
- Patch list: patches-6156-x86-client.tsv next to this script (columns module, rva, length, old_sha256, new_hex,
  found_by, purpose, exe_target, source, condition; source is 'C1-Launcher v7, MemoryPatch::<module>::<function>', the
  name of the launcher function that writes the row, and --splash uses it). The list holds no original bytes, only
  their SHA-256. Each row:
  RVA -> file offset through the section table; the SHA-256 of the file's bytes there must equal old_sha256, else that
  module is NOT written and the exit status is 1.
- Base relocations: by default every HIGHLOW entry whose 4 bytes overlap a patched range AND whose 4 bytes are
  changed by the patch is turned into an ABSOLUTE (type 0, no-op) entry with the same offset (a 0x0000 word would
  make some parsers stop reading the block). Entries whose 4 bytes are unchanged are kept. --keep-relocs leaves
  .reloc untouched (gives the exact in-memory state the launcher produces at preferred bases).
- --no-exe-hooks leaves out the 13 rows that redirect engine code into the launcher exe (exe_target != '-').
- --splash leaves out the two CryGame::DisableIntros rows (what the launcher does when started with -splash).
- Both renderers are patched; the launcher patches only the one it loads, and each file's patches only matter when
  that file is loaded, so patching both is equivalent for either choice.
- Writes SHA256SUMS (all files written) and PATCHLOG.txt (what was done) into the out dir. Stdlib only; contains no
  game code.
"""
import sys, os, struct, hashlib, csv, argparse, shutil

# The 32-bit DX9 client's game-side modules (measured load list, port/client-plan/modules/REPORT.md section a),
# plus CryRenderD3D10.dll (DX10 alternative to CryRenderD3D9) and the Wine C runtime the port translates.
GAME_MODULES = ["Crysis.exe", "CrySystem.dll", "IntelLaptopGaming.dll", "CryGame.dll", "CryAction.dll",
                "CryNetwork.dll", "ijl15.dll", "CryRenderD3D9.dll", "fmodex.dll", "CryPhysics.dll", "CryMovie.dll",
                "CompressATI2.dll", "atimgpud.dll", "CryInput.dll", "fmod_event.dll", "fmod_event_net.dll",
                "CrySoundSystem.dll", "CryFont.dll", "CryAISystem.dll", "CryAnimation.dll", "Cry3DEngine.dll",
                "CryScriptSystem.dll", "CryEntitySystem.dll", "CryRenderD3D10.dll"]
CRT_MODULES = ["msvcr80.dll", "msvcp80.dll"]

here = os.path.dirname(os.path.abspath(__file__))
ap = argparse.ArgumentParser()
ap.add_argument("bin32"); ap.add_argument("out")
ap.add_argument("--crt-dir", default=os.environ.get("CRYSIS_CRT", ""))
ap.add_argument("--tsv", default=os.path.join(here, "patches-6156-x86-client.tsv"))
ap.add_argument("--no-exe-hooks", action="store_true")
ap.add_argument("--splash", action="store_true")
ap.add_argument("--keep-relocs", action="store_true")
ap.add_argument("--only-patched", action="store_true", help="write only the patched DLLs (for checks)")
a = ap.parse_args()
if not a.crt_dir:
    sys.exit("give the folder with Wine's msvcr80.dll and msvcp80.dll: --crt-dir DIR, or set CRYSIS_CRT")
if os.path.realpath(a.bin32) == os.path.realpath(a.out):
    sys.exit("refusing: out dir is the input dir")
allowed = set(GAME_MODULES + CRT_MODULES + ["SHA256SUMS", "PATCHLOG.txt"])
if os.path.isdir(a.out):
    extra = [f for f in os.listdir(a.out) if f not in allowed]
    if extra:
        sys.exit("refusing: out dir holds other files: %s" % extra[:5])
os.makedirs(a.out, exist_ok=True)
log = []
def say(s):
    print(s); log.append(s)

def sections(data):
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    assert data[pe:pe + 4] == b"PE\0\0", "not a PE file"
    nsec = struct.unpack_from("<H", data, pe + 6)[0]; optsz = struct.unpack_from("<H", data, pe + 20)[0]
    off = pe + 24 + optsz; out = []
    for i in range(nsec):
        name, vsize, va, rawsz, rawptr = struct.unpack_from("<8sIIII", data, off + 40 * i)
        out.append((name.rstrip(b"\0").decode(), va, vsize, rawptr, rawsz))
    return out

def reloc_dir(data):
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    assert struct.unpack_from("<H", data, pe + 24)[0] == 0x10B, "not PE32"
    return struct.unpack_from("<II", data, pe + 24 + 96 + 5 * 8)

def rva2off(secs, rva, n):
    for name, va, vsize, rawptr, rawsz in secs:
        if va <= rva and rva + n <= va + rawsz:
            return rawptr + (rva - va)
    raise ValueError("rva %#x len %d is not inside the raw data of any section" % (rva, n))

def relocs(data, secs):
    """yields (file offset of the entry word, entry word, target rva)"""
    rel_rva, rel_size = reloc_dir(data)
    if not rel_size: return
    off0 = rva2off(secs, rel_rva, rel_size); pos = 0
    while pos + 8 <= rel_size:
        page, bsz = struct.unpack_from("<II", data, off0 + pos)
        if bsz < 8: break
        for k in range(8, bsz, 2):
            e = struct.unpack_from("<H", data, off0 + pos + k)[0]
            yield off0 + pos + k, e, page + (e & 0xFFF)
        pos += bsz

def neutralize(orig, data, secs, ranges, mod):
    n = 0; kept = 0
    for eoff, e, x in list(relocs(orig, secs)):
        if e >> 12 != 3: continue
        if not any(lo < x + 4 and x < hi for lo, hi in ranges): continue
        fo = rva2off(secs, x, 4)
        straddle = not any(lo <= x and x + 4 <= hi for lo, hi in ranges)
        if orig[fo:fo + 4] == data[fo:fo + 4]:
            kept += 1; say("    %s reloc at rva %#x kept (its 4 bytes are not changed by the patch)%s" % (
                mod, x, " [straddles a patch edge]" if straddle else "")); continue
        struct.pack_into("<H", data, eoff, e & 0x0FFF); n += 1
        say("    %s reloc at rva %#x neutralized (old value %#010x, new bytes %s)%s" % (
            mod, x, struct.unpack_from("<I", orig, fo)[0], data[fo:fo + 4].hex(),
            " [straddles a patch edge]" if straddle else ""))
    return n, kept

rows = []
with open(a.tsv, newline="") as f:
    for r in csv.DictReader(f, delimiter="\t"):
        if a.no_exe_hooks and r["exe_target"] not in ("-", ""): continue
        if a.splash and "CryGame::DisableIntros" in r["source"]: continue
        rows.append(r)
by_mod = {}
for r in rows:
    by_mod.setdefault(r["module"], []).append(r)
say("patch table %s: %d rows used (options: no_exe_hooks=%s splash=%s keep_relocs=%s)" % (
    os.path.basename(a.tsv), len(rows), a.no_exe_hooks, a.splash, a.keep_relocs))
rc = 0; sums = {}
mods = list(by_mod) if a.only_patched else GAME_MODULES + CRT_MODULES
for mod in mods:
    src = os.path.join(a.crt_dir if mod in CRT_MODULES else a.bin32, mod)
    orig = open(src, "rb").read(); data = bytearray(orig)
    before = hashlib.sha256(orig).hexdigest()
    ps = by_mod.get(mod, [])
    if ps:
        secs = sections(data); ok = True; ranges = []
        for p in ps:
            rva = int(p["rva"], 16); n = int(p["length"]); new = bytes.fromhex(p["new_hex"])
            assert n == len(new), "length mismatch at %s %s" % (mod, p["rva"])
            off = rva2off(secs, rva, n)
            if hashlib.sha256(bytes(data[off:off + n])).hexdigest() != p["old_sha256"]:
                say("ERROR %s rva=%#x: the %d bytes there do not have the expected SHA-256 (another build, or already patched)" % (mod, rva, n))
                ok = False; continue
            if any(lo < rva + n and rva < hi for lo, hi in ranges):
                say("ERROR %s rva=%#x overlaps another row" % (mod, rva)); ok = False; continue
            data[off:off + n] = new; ranges.append((rva, rva + n))
            say("  %s rva=%#x off=%#x len=%d applied" % (mod, rva, off, n))
        if not ok:
            rc = 1; say("NOT WRITTEN: %s (old-byte check failed)" % mod); continue
        if not a.keep_relocs:
            n, kept = neutralize(orig, data, secs, ranges, mod)
            say("  %s: %d relocation entries neutralized, %d kept" % (mod, n, kept))
    dst = os.path.join(a.out, mod)
    with open(dst, "wb") as f:
        f.write(data)
    after = hashlib.sha256(data).hexdigest(); sums[mod] = after
    say("%-22s %s -> %s%s" % (mod, before[:16], after[:16], "  (%d patch rows)" % len(ps) if ps else "  (copy)"))
with open(os.path.join(a.out, "SHA256SUMS"), "w") as f:
    for mod in mods:
        if mod in sums: f.write("%s  %s\n" % (sums[mod], mod))
with open(os.path.join(a.out, "PATCHLOG.txt"), "w") as f:
    f.write("\n".join(log) + "\n")
sys.exit(rc)
