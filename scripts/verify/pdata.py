# pdata.py - parse .pdata of a PE32+ with pefile and compare primary entries with the
# L_XXXXXXXXXXXX functions defined in a generate64 gen/ directory.
# Chained entries: UnwindData with the low bit set, or UNW_FLAG_CHAININFO in the unwind header.
# usage: python3 pdata.py <pe> <gen_dir>      Environment: none required. Requires pefile.
import sys,struct,re,glob,pefile
pe_path,gen=sys.argv[1],sys.argv[2]
pe=pefile.PE(pe_path,fast_load=True)
base=pe.OPTIONAL_HEADER.ImageBase
d=pe.OPTIONAL_HEADER.DATA_DIRECTORY[3]
raw=pe.get_data(d.VirtualAddress,d.Size)
ents=[struct.unpack_from('<III',raw,i) for i in range(0,len(raw)-11,12)]
ents=[e for e in ents if e[0]]
prim=set(); chained=0
for b,e,u in ents:
    if u&1: chained+=1; continue
    hdr=pe.get_data(u,4); flags=hdr[0]>>3
    if flags&4: chained+=1; continue
    prim.add(base+b)
funcs=set()
for f in glob.glob(gen+'/*.c'):
    for l in open(f,errors='replace'):
        m=re.match(r'^void L_([0-9A-F]+)\(CPU',l)
        if m: funcs.add(int(m.group(1),16))
print('pdata entries',len(ents),'primary',len(prim),'chained',chained,'lifted funcs',len(funcs),'primary missing from lift',len(prim-funcs),'lifted not primary',len(funcs-prim))
