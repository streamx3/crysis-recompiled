#!/usr/bin/env python3
"""target_modules.py BIN32_DIR OUT_DIR: header facts of the 15 modules the headless server loads
(CrysisHeadlessServer.exe, 12 Cry*.dll, IntelLaptopGaming.dll, ijl15.dll): size, image base and size,
executable bytes, relocations, TLS directory and callbacks, exports, imports per CRT DLL, subsystem,
linker version, load config, PDB path, entry RVA. Writes OUT_DIR/target-modules.tsv and
OUT_DIR/target-modules.json, then prints any two images that overlap at their preferred bases.
Reads only (pefile). Header values only, no code."""
import pefile, os, struct, json, sys
if len(sys.argv) != 3:
    sys.exit(__doc__)
B=os.path.join(sys.argv[1], '')
OUTD=sys.argv[2]
os.makedirs(OUTD, exist_ok=True)
names='CrysisHeadlessServer.exe CrySystem.dll CryGame.dll CryAction.dll CryNetwork.dll CryRenderNULL.dll CryPhysics.dll CryFont.dll CryAISystem.dll CryAnimation.dll Cry3DEngine.dll CryScriptSystem.dll CryEntitySystem.dll IntelLaptopGaming.dll ijl15.dll'.split()
cols='name size image_base size_of_image exec_raw has_reloc reloc_entries has_tls tls_callbacks exports total_imports msvcr80_imports msvcp80_imports imported_dlls subsystem linker_ver loadcfg safeseh_handlers pdb entry_rva'.split()
out=['\t'.join(cols)]; js=[]
for n in names:
    p=B+n; pe=pefile.PE(p)
    pe.parse_data_directories()
    oh=pe.OPTIONAL_HEADER
    ex=sum(s.SizeOfRawData for s in pe.sections if s.Characteristics&0x20000000)
    rel=0; hasrel=False
    d=oh.DATA_DIRECTORY[5]
    if d.VirtualAddress and d.Size:
        hasrel=True
        rel=sum(len(b.entries) for b in pe.DIRECTORY_ENTRY_BASERELOC) if hasattr(pe,'DIRECTORY_ENTRY_BASERELOC') else 0
    tls=oh.DATA_DIRECTORY[9].VirtualAddress!=0
    cb=0
    if tls and hasattr(pe,'DIRECTORY_ENTRY_TLS'):
        a=pe.DIRECTORY_ENTRY_TLS.struct.AddressOfCallBacks
        if a:
            off=pe.get_offset_from_rva(a-oh.ImageBase)
            while True:
                v=struct.unpack('<I',pe.__data__[off:off+4])[0]
                if v==0:break
                cb+=1; off+=4
    exps=len(pe.DIRECTORY_ENTRY_EXPORT.symbols) if hasattr(pe,'DIRECTORY_ENTRY_EXPORT') else 0
    tot=0;c={};dlls=[]
    for e in getattr(pe,'DIRECTORY_ENTRY_IMPORT',[]):
        dn=e.dll.decode(); dlls.append(dn); c[dn.lower()]=len(e.imports); tot+=len(e.imports)
    sub={2:'GUI',3:'console'}.get(oh.Subsystem,str(oh.Subsystem))
    lc=oh.DATA_DIRECTORY[10]; lcs='none'; sh=0
    if lc.VirtualAddress:
        off=pe.get_offset_from_rva(lc.VirtualAddress)
        sz=struct.unpack('<I',pe.__data__[off:off+4])[0]
        if sz>=0x48:
            tbl,cnt=struct.unpack('<II',pe.__data__[off+0x40:off+0x48]); sh=cnt
        lcs='loadcfg(size=%d)'%sz
    pdb=[]
    for de in getattr(pe,'DIRECTORY_ENTRY_DEBUG',[]):
        if de.struct.Type==2:
            raw=pe.__data__[de.struct.PointerToRawData:de.struct.PointerToRawData+de.struct.SizeOfData]
            if raw[:4]==b'RSDS': pdb.append(raw[24:].split(b'\0')[0].decode(errors='replace'))
    row=[n,os.path.getsize(p),hex(oh.ImageBase),hex(oh.SizeOfImage),ex,hasrel,rel,tls,cb,exps,tot,c.get('msvcr80.dll',0),c.get('msvcp80.dll',0),','.join(dlls),sub,'%d.%d'%(oh.MajorLinkerVersion,oh.MinorLinkerVersion),lcs,sh,';'.join(pdb) or 'none',hex(oh.AddressOfEntryPoint)]
    out.append('\t'.join(map(str,row)))
    js.append(dict(name=n,size_bytes=os.path.getsize(p),image_base=hex(oh.ImageBase),size_of_image=hex(oh.SizeOfImage),text_bytes=ex,has_relocs=hasrel,reloc=rel,has_tls_dir=tls,tls_cb=cb,exports=exps,total_imports=tot,crt_imports=c.get('msvcr80.dll',0)+c.get('msvcp80.dll',0),machine=hex(pe.FILE_HEADER.Machine),magic=hex(oh.Magic)))
open(os.path.join(OUTD,'target-modules.tsv'),'w').write('\n'.join(out)+'\n')
json.dump(js,open(os.path.join(OUTD,'target-modules.json'),'w'),indent=1)
# B
iv=[(j['name'],int(j['image_base'],16),int(j['image_base'],16)+int(j['size_of_image'],16)) for j in js]
for i in range(len(iv)):
    for k in range(i+1,len(iv)):
        if iv[i][1]<iv[k][2] and iv[k][1]<iv[i][2]: print('OVERLAP',iv[i],iv[k])
