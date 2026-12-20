#!/usr/bin/env python3
"""antistatic_match.py API_LIST MISSING_OUT TSV_OUT: which of the traced Windows API functions
(API_LIST: one 'provider.Function' per line, e.g. the 229 functions of the headless-server trace in
docs/experiments/2026-12-baseline-and-lift.md section 5) AntiStatic-Recomp-Toolkit's runtime defines.
Reads $ANTISTATIC/runtime/win32/*.c as text; never imports, builds or runs anything.
Rules (map-antistatic, section 10 of the bake-off report):
 1. Implemented symbols: API(DLL, name / API_WEAK / API_CDECL -> w_DLL_name, HOSTFN(w_...), the expansions of
    SETJMP_DLL, WS2_ALIAS, XI_ALIAS and the gdi32 Set/Get field macro, and direct 'void w_X_Y(CPU *c) {'
    definitions; lines starting with #define are skipped; preprocessor conditionals are ignored.
 2. A trace line provider.Function maps to w_<PROVIDER>_<Function, [^A-Za-z0-9] -> _> (the translator's
    rule) and is 'strict' implemented when that symbol exists.
 3. Alias-tolerant: ws2_32 <-> wsock32, and six ntdll names to their kernel32 import names.
Prints a per-provider summary; writes the missing list and a per-function TSV.
Environment: ANTISTATIC (the toolkit checkout; the bake-off used commit d25ba47)."""
import re,glob,os,sys,collections
if len(sys.argv) != 4:
    sys.exit(__doc__)
AS=os.environ.get('ANTISTATIC') or sys.exit('error: set ANTISTATIC to the AntiStatic-Recomp-Toolkit checkout')
T=os.path.join(AS,'runtime','win32')+'/'
syms=collections.defaultdict(list)
for f in sorted(glob.glob(T+'*.c')):
    lines=open(f,encoding='latin-1').read().split('\n')
    for n,l in enumerate(lines,1):
        if l.lstrip().startswith('#define'): continue
        for m in re.finditer(r'\b(API|API_WEAK|API_CDECL)\(\s*([A-Za-z0-9_]+)\s*,\s*([A-Za-z0-9_]+)',l):
            if m.group(2) in ('dll','d'): continue
            syms['w_%s_%s'%(m.group(2),m.group(3))].append('%s:%d'%(f.split('/')[-1],n))
        for m in re.finditer(r'\bHOSTFN\(\s*(w_[A-Za-z0-9_]+)',l):
            syms[m.group(1)].append('%s:%d'%(f.split('/')[-1],n))
        for m in re.finditer(r'\bSETJMP_DLL\((\w+)\)',l):
            for nm in ('_setjmp','_setjmp3','longjmp'):
                syms['w_%s_%s'%(m.group(1),nm)].append('%s:%d (SETJMP_DLL)'%(f.split('/')[-1],n))
        for m in re.finditer(r'\bWS2_ALIAS\((\w+)\)',l):
            syms['w_WS2_32_%s'%m.group(1)].append('%s:%d (WS2_ALIAS)'%(f.split('/')[-1],n))
        for m in re.finditer(r'\bXI_ALIAS\((\w+),\s*(\w+),',l):
            syms['w_%s_%s'%(m.group(1),m.group(2))].append('%s:%d (XI_ALIAS)'%(f.split('/')[-1],n))
        # direct definitions
        for m in re.finditer(r'^\s*(?:__attribute__\(\(weak\)\)\s*)?void\s+(w_[A-Z0-9_]+_[A-Za-z0-9_]+)\s*\(CPU \*c\)\s*\{',l):
            syms[m.group(1)].append('%s:%d (direct)'%(f.split('/')[-1],n))
# gdi32 field macro: find its uses
src=open(T+'gdi32.c',encoding='latin-1').read()
mm=re.search(r'#define\s+(\w+)\(name, field\)',src)
if mm:
    for m in re.finditer(r'\b%s\((\w+),'%mm.group(1),src):
        ln=src[:m.start()].count('\n')+1
        if src.split('\n')[ln-1].lstrip().startswith('#define'): continue
        for p in ('Set','Get'): syms['w_GDI32_%s%s'%(p,m.group(1))].append('gdi32.c:%d (macro)'%ln)
def isym(dll,name):
    return 'w_%s_%s'%(dll.split('.')[0].upper(), re.sub(r'[^A-Za-z0-9]','_',name.lstrip('#')))
# secondary aliases: the DLL the game actually imports when the trace names Wine's forward target
NT2K={'RtlAllocateHeap':'HeapAlloc','RtlReAllocateHeap':'HeapReAlloc','RtlSizeHeap':'HeapSize',
      'RtlInitializeCriticalSection':'InitializeCriticalSection','RtlEncodePointer':'EncodePointer','RtlDecodePointer':'DecodePointer'}
rows=[l.strip() for l in open(sys.argv[1]) if l.strip()]
strict=collections.Counter(); alias=collections.Counter(); tot=collections.Counter()
missing=[]; out=[]
for r in rows:
    prov,fn=r.split('.',1)
    tot[prov]+=1
    s=isym(prov,fn)
    if s in syms:
        strict[prov]+=1; alias[prov]+=1; out.append((r,'IMPL',s,syms[s][0])); continue
    cands=[]
    if prov=='ws2_32': cands=[isym('wsock32',fn)]
    if prov=='wsock32': cands=[isym('ws2_32',fn)]
    if prov=='ntdll' and fn in NT2K: cands=[isym('kernel32',NT2K[fn])]
    hit=[c for c in cands if c in syms]
    if hit:
        alias[prov]+=1; out.append((r,'ALIAS',hit[0],syms[hit[0]][0])); continue
    missing.append(r); out.append((r,'MISSING',s,''))
for p in sorted(tot): print('%-10s total %3d strict %3d alias-tolerant %3d'%(p,tot[p],strict[p],alias[p]))
print('ALL total',sum(tot.values()),'strict',sum(strict.values()),'alias',sum(alias.values()),'missing',len(missing))
print('nsyms',len(syms))
open(sys.argv[2],'w').write('\n'.join(missing)+'\n')
open(sys.argv[3],'w').write('\n'.join('\t'.join(x) for x in out)+'\n')
