"""Write a manifest of every .exe and .dll in Bin32 and Bin64 of a Crysis install.

Outputs, in OUT_DIR:
  modules.sha256   "<sha256>  Bin32/Name.dll" lines (sha256sum -c format, relative to the game folder)
  pe-summary.tsv   file, bitness, size, timestamp (UTC date), imagebase, sizeofimage, has_relocs
has_relocs is "yes" only if the base-relocation directory is non-empty and the
IMAGE_FILE_RELOCS_STRIPPED flag is unset.

Usage: python3 make_manifest.py [OUT_DIR]      (default OUT_DIR: $CRYSIS_WORK/manifest)
Environment: CRYSIS_GAME (required, read-only), CRYSIS_WORK (only if OUT_DIR is omitted).
Requires pefile. The files in config/ were produced by this script.
"""
import os, sys, hashlib, datetime, pefile


def need_env(name):
    v = os.environ.get(name)
    if not v:
        sys.exit("error: environment variable %s is not set (see scripts/env.example.sh)" % name)
    return v


G = need_env("CRYSIS_GAME")
W = sys.argv[1] if len(sys.argv) > 1 else os.path.join(need_env("CRYSIS_WORK"), "manifest")
os.makedirs(W, exist_ok=True)
files = []
for d in ("Bin32", "Bin64"):
    for n in os.listdir(os.path.join(G, d)):
        if n.lower().endswith((".exe", ".dll")):
            files.append(d + "/" + n)
files.sort()
with open(W + "/modules.sha256", "w") as m, open(W + "/pe-summary.tsv", "w") as t:
    t.write("file\tbitness\tsize\ttimestamp\timagebase\tsizeofimage\thas_relocs\n")
    for f in files:
        p = os.path.join(G, f)
        h = hashlib.sha256()
        with open(p, "rb") as fh:
            for c in iter(lambda: fh.read(1 << 20), b""):
                h.update(c)
        m.write("%s  %s\n" % (h.hexdigest(), f))
        pe = pefile.PE(p, fast_load=True)
        oh = pe.OPTIONAL_HEADER
        bits = 64 if oh.Magic == 0x20B else 32
        ts = datetime.datetime.fromtimestamp(pe.FILE_HEADER.TimeDateStamp, datetime.timezone.utc).strftime("%Y-%m-%d")
        d5 = oh.DATA_DIRECTORY[5]
        reloc = "yes" if d5.VirtualAddress and d5.Size and not (pe.FILE_HEADER.Characteristics & 1) else "no"
        t.write("%s\t%d\t%d\t%s\t0x%x\t0x%x\t%s\n" % (f, bits, os.path.getsize(p), ts, oh.ImageBase, oh.SizeOfImage, reloc))
        pe.close()
