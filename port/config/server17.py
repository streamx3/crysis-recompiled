"""Crysis 1.2.1 (6156, GOG) 32-bit headless server: exe + 14 DLLs (5 of them launcher-patched with
launcher/apply_patches.py --neutralize-relocs) plus Wine msvcr80/msvcp80, one image. AntiStatic build config
(the toolkit's docs/BUILD-CONFIG.md). Addresses and hashes only. Written by hand (see port/README.md).
The sha256 values are those of the files in build/modules: the 10 unpatched modules as shipped in GOG build
6156 Bin32, the 5 patched DLLs as written by apply_patches.py, and Wine's DLLs from Proton Experimental
experimental-11.0-20261209 (scripts/prepare_modules.sh checks all 17)."""
NAME = 'crysis-gog6156-server17'
MODULES = [
    dict(file='CrysisHeadlessServer.exe', sha256='efa80975d4b1428a253720b3a8f3230e8f7e8110ca16f0f1b67fc74546c8d2b4'),
    # C runtime first (its DllMain must run before any other). Both CRTs are linked at 0x10000000, like
    # IntelLaptopGaming.dll: they are placed elsewhere with base= (translator applies their relocations,
    # the loader applies them to the mapped image, main.c load_module).
    dict(file='msvcr80.dll', sha256='8b75ad4c746de8d41bae4dc2ee52e44a341fd0f8905dbb1d5e3028f7c6b03adb', base=0x11000000, load='start'),
    dict(file='msvcp80.dll', sha256='bfcf8826f3b00f67612b0e98c5fd1b9dbe069ac89eb9815549f45fe30f7405eb', base=0x11200000, load='start'),
    dict(file='CrySystem.dll', sha256='50f17f074a3f0287e96572937bc79a958ea73aa7cb9c510d40ff9cd8f56ce7d9', load='lib'),
    dict(file='CryGame.dll', sha256='90cfeb920b00d05fffcfdbb89f3e1851198f2650b9a89c21147e241166ff3deb', load='lib'),
    dict(file='CryAction.dll', sha256='1e7b61dd47b1a14fe36cdd11bfac12a4d26cf97056763e02c02325221c037e51', load='lib'),
    dict(file='CryNetwork.dll', sha256='38f9bc257b9f929344da39c9447d140f997457d3aed75ab3215ae668a2655ee4', load='lib'),
    dict(file='CryRenderNULL.dll', sha256='3931812758787ca7dc7ab489812c3eaf2b9aff68f5833b2d4085e47ed064bbcb', load='lib'),
    dict(file='CryPhysics.dll', sha256='f0baca39236327f562b3c1d0b027ac0aed2d482821df1b323b15b56265370141', load='lib'),
    dict(file='CryFont.dll', sha256='9cb8c15b4cc36fa7547e6dd08daeb23959b5bb3bdc187c52510cf140508377c5', load='lib'),
    dict(file='CryAISystem.dll', sha256='90857e438cd57528389aa019f973ac77d33217f96834f6651c019ac935449c10', load='lib'),
    dict(file='CryAnimation.dll', sha256='582e72847daaa26d5995cd4fe03100781a85a669b3c8be73413624eabfa1f14a', load='lib'),
    dict(file='Cry3DEngine.dll', sha256='a94ae844482c106bcf668c540e811248d727ad223cd395eadb049e65cebcc25d', load='lib'),
    dict(file='CryScriptSystem.dll', sha256='8d26ac2dd0199feefa692f0ba6050ddda9413c4d20d1d4f16601a1a195a42a98', load='lib'),
    dict(file='CryEntitySystem.dll', sha256='fb5ece8f15f7a40a3b7b4d43f428d51c189e18318daf49d2b254f26fb2eb723f', load='lib'),
    dict(file='IntelLaptopGaming.dll', sha256='8559883cef3207c2b7153e045fa2984e0756ba2aa04d1fa164826d68ba961df1', load='start'),
    dict(file='ijl15.dll', sha256='334aa12f7dee453d1c6cb1b661a3bb3494d3e4cc9c2ff3f9002064c78404e43a', load='start'),
]
# the launcher functions the exe-hook patches jump to (9 patch rows of the launcher's table, 5 distinct
# targets; mov eax, imm; jmp/call eax): the exe has no relocations, so make sure discovery treats them
# as functions
EXTRA_ENTRIES = [0x004043b0, 0x00404410, 0x00401040, 0x004078f0, 0x004045d0]
NOT_ENTRIES = []
JUMP_TABLES = {}
NORETURN_IMPORTS = ['ExitProcess', 'ExitThread', 'TerminateProcess', 'exit', '_exit', 'abort',
                    '_CxxThrowException', 'RtlExitUserProcess', 'RtlRaiseStatus']
