# todo_where.py - where the RECOMP_TODO sites of a generate64 output lie: inside or outside
# any .pdata function range, and how many fall in 0x36598000-0x365A4000 (a range of
# data-like code in the 64-bit CrySystem.dll; adjust for other modules).
# Runtime guards (div/idiv 128-bit numerator) and whole-function 'lift error' bodies are excluded.
# usage: python3 todo_where.py <pe> <gen_dir>      Environment: none required. Requires pefile.
import re,os,sys,struct,collections,pefile
pe_path,gen=sys.argv[1:3]
pe=pefile.PE(pe_path); base=pe.OPTIONAL_HEADER.ImageBase; data=pe.__data__
pd=pe.OPTIONAL_HEADER.DATA_DIRECTORY[3]; o=pe.get_offset_from_rva(pd.VirtualAddress)
rng=[]
for i in range(pd.Size//12):
    b,e,u=struct.unpack_from('<III',data,o+12*i)
    if b: rng.append((base+b,base+e))
rng.sort()
import bisect
st=[r[0] for r in rng]
def inpd(a):
    i=bisect.bisect_right(st,a)-1
    return i>=0 and rng[i][0]<=a<rng[i][1]
T=re.compile(r'RECOMP_TODO\(0x([0-9A-Fa-f]+), "([^"]*)"\)')
sites=collections.Counter(); addrs={}
for fn in sorted(os.listdir(gen)):
    if fn.startswith('recomp_funcs_') and fn.endswith('.c'):
        for m in T.finditer(open(os.path.join(gen,fn)).read()):
            if '128-bit' in m.group(2) or m.group(2)=='lift error': continue
            a=int(m.group(1),16); addrs[a]=m.group(2)
inn=[a for a in addrs if inpd(a)]; out=[a for a in addrs if not inpd(a)]
print('distinct TODO addresses',len(addrs),'inside any .pdata range',len(inn),'outside',len(out))
reg=[a for a in addrs if 0x36598000<=a<0x365A4000]
print('in 0x36598000-0x365A4000',len(reg))
for a in sorted(inn): print(' in-pdata %#x %s'%(a,addrs[a]))
