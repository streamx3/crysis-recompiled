"""[port/client/gfx: client26.py + Microsoft d3dx9_34.dll (x86, June 2007) as the 27th module, configured as
port/client/d3dx/scripts/gen_config.py does (offsets checked there); base 0x12000000, free in this image (0x12000000-0x1236f000).
Its 87 msvcrt.dll imports are linked to the translated Wine msvcr80.dll (IMPORT_ALIASES, for this module only).
load='start': the runtime's LoadLibrary attaches only the named module, not its static imports, so a DLL that
CryRenderD3D9 imports must be started with the program (on Windows it is started when CryRenderD3D9 is loaded).]
Crysis 1.2.1 (6156, GOG) 32-bit CLIENT, DX9, LAUNCHER-PATCHED: Crysis.exe (C1-Launcher v7) + 22 game DLLs of the DX9
load list (CrySystem, CryGame, CryAction, CryNetwork, CryRenderD3D9 as patched by port/client/launcher/apply_patches.py,
port/client/launcher/game-patched/Bin32) + CryRenderNULL (game/Bin32, unpatched, moved) + Wine msvcr80/msvcp80: 26 modules.
Left out: CryRenderD3D10 (DX10 only; the launcher picks DX9 because the runtime reports Windows XP) and d3dx9_34.
Derived from port/client/translate/src/client25.py (layout and load modes); written for port/client/build."""
NAME = 'crysis-gog6156-client27-patched-d3dx'
MODULES = [
    dict(file='Crysis.exe', sha256='83a35740d21928f0130a47a2a5cee163fa24e1df129359395e5775a5f9884810'),
    # C runtime first (its DllMain must run before any other)
    dict(file='msvcr80.dll', sha256='8b75ad4c746de8d41bae4dc2ee52e44a341fd0f8905dbb1d5e3028f7c6b03adb', base=0x11000000, load='start'),
    dict(file='msvcp80.dll', sha256='bfcf8826f3b00f67612b0e98c5fd1b9dbe069ac89eb9815549f45fe30f7405eb', base=0x11200000, load='start'),
    dict(file='CrySystem.dll', sha256='3d6269529f4470c755f1b71457751a1a175012fa536f9fe280735a34add28752', load='lib'),
    dict(file='CryGame.dll', sha256='6d7ccca57cf0a5c0d01a6eb6785e3d8d0b62322aac476eba3be0b96348459bc6', load='lib'),
    dict(file='CryAction.dll', sha256='547c75b556085ccb4f4ed89eef0b923c35dc424d3970229b9fcc734b8a09b6ca', load='lib'),
    dict(file='CryNetwork.dll', sha256='ccf76dcd8ad011913e27a015b9f3d4f948fc227a9948a034f98ee7e721363e5e', load='lib'),
    dict(file='CryRenderD3D9.dll', sha256='032354aa989a869129beed7928a33e892d6b771b7dc16666e7dfa383200667af', load='lib'),
    dict(file='CryPhysics.dll', sha256='f0baca39236327f562b3c1d0b027ac0aed2d482821df1b323b15b56265370141', load='lib'),
    dict(file='CryMovie.dll', sha256='50f386b7d48491747dd98f4f651e4ad37a9d3586042f8a84bd107b9f5eda285a', load='lib'),
    dict(file='CryInput.dll', sha256='290afb81218e55ca95bfb7e1089fa886a0e64b4383593cb89bf58299b07ab5a0', load='lib'),
    dict(file='CrySoundSystem.dll', sha256='4042954fbc451f1ed889a5f67733e04f55b263a710d513897ec45d1c5ee0d841', load='lib'),
    dict(file='CryFont.dll', sha256='9cb8c15b4cc36fa7547e6dd08daeb23959b5bb3bdc187c52510cf140508377c5', load='lib'),
    dict(file='CryAISystem.dll', sha256='90857e438cd57528389aa019f973ac77d33217f96834f6651c019ac935449c10', load='lib'),
    dict(file='CryAnimation.dll', sha256='582e72847daaa26d5995cd4fe03100781a85a669b3c8be73413624eabfa1f14a', load='lib'),
    dict(file='Cry3DEngine.dll', sha256='a94ae844482c106bcf668c540e811248d727ad223cd395eadb049e65cebcc25d', load='lib'),
    dict(file='CryScriptSystem.dll', sha256='8d26ac2dd0199feefa692f0ba6050ddda9413c4d20d1d4f16601a1a195a42a98', load='lib'),
    dict(file='CryEntitySystem.dll', sha256='fb5ece8f15f7a40a3b7b4d43f428d51c189e18318daf49d2b254f26fb2eb723f', load='lib'),
    dict(file='IntelLaptopGaming.dll', sha256='8559883cef3207c2b7153e045fa2984e0756ba2aa04d1fa164826d68ba961df1', load='start'),
    dict(file='ijl15.dll', sha256='334aa12f7dee453d1c6cb1b661a3bb3494d3e4cc9c2ff3f9002064c78404e43a', load='start'),
    dict(file='fmodex.dll', sha256='2ac3e23c017c815651f331980eaacd855634cd8a842937d1169c276b23f2ce06', base=0x11400000, load='start'),
    dict(file='fmod_event.dll', sha256='d921ae6f02d3a84afd668677f019aff47092899947c39faad9ee353f348a1fc7', base=0x11600000, load='start'),
    dict(file='fmod_event_net.dll', sha256='a6c4023ece64ca9c0098e4faba00949eff710d1dbe3df0c2a155744c413a2cca', base=0x11700000, load='start'),
    # CryRenderNULL: loaded by CrySystem for r_Driver NULL / -dedicated (the launcher's documented switch); not loaded in
    # a normal DX9 start. Unpatched (the game launcher patches no CryRenderNULL); preferred base 0x38000000 clashes
    # with CryRenderD3D9, so it is moved.
    dict(file='CryRenderNULL.dll', sha256='e3e5a3e1bc0d3ec54d52d0ce77ab0277135ab63f34118dc3c2eb98452ebf865f', base=0x3a000000, load='lib'),
    dict(file='CompressATI2.dll', sha256='d64ec5254c57119b406d08c6f8f5c9c165c8fe77a5e78b099877bdb5c4af36e9', base=0x11800000, load='lib'),
    dict(file='atimgpud.dll', sha256='e65966807ec52c814a62aa911cc0223178d02cb29ca22276b96002a1085a4dbd', base=0x11900000, load='lib'),
    # Microsoft's D3DX (x86, June 2007, from downloads/directx-jun2010-dlls/x86): imported by CryRenderD3D9 (16 functions)
    dict(file='d3dx9_34.dll', sha256='b6f77f06518d35345fb61172b6a13159125ed60c469d28b1a2e07970e9ddf81d', base=0x12000000, load='start'),
]
# C1-Launcher v7: the 9 exe functions the launcher's patches jump or call into (port/client/launcher/exe-hook-targets.txt).
# The exe has no relocations; the toolkit finds them unaided too (checker of the launcher track), so this is a safeguard.
EXTRA_ENTRIES = [0x004010c0, 0x00401800, 0x00402140, 0x00402180, 0x004021e0, 0x00402240, 0x00402330, 0x00402530, 0x00407120]
NOT_ENTRIES = []
# [port/client/exitfix] Wine msvcr80's __dllonexit (its export, at base 0x11000000) gets Microsoft's growth rule: the
# runtime's hook crt_dllonexit (toolkit runtime/win32/crt_onexit.c) does the whole call. The only hooked function; no
# game module has a hook. Why: a VC8 DLL's detach walk reads its atexit table's bounds once, and Wine's grow-by-one
# moved CrySystem's table under that walk (port/client/level REPORT section 6).
HOOKS = {0x1100fd30: 'crt_dllonexit'}
NORETURN_IMPORTS = ['ExitProcess', 'ExitThread', 'TerminateProcess', 'exit', '_exit', 'abort',
                    '_CxxThrowException', 'RtlExitUserProcess', 'RtlRaiseStatus']
# d3dx9_34.dll settings (port/client/d3dx/scripts/gen_config.py, offsets from the DLL's start + 0x12000000)
IMPORT_ALIASES = {('d3dx9_34.dll', 'msvcrt.dll'): 'msvcr80.dll'}
JUMP_TABLES = {0x1211cf3f: (0x1211d05f, 9), 0x1220d5b6: (0x1220d78c, 5), 0x12254f58: (0x12255253, 14), 0x12319154: (0x1231aa29, 28)}
CODE_SECTION_POINTERS = ['d3dx9_34.dll']
CXX_FRAME_HANDLERS = [0x12065c25]
NONLOCAL_JUMPS = [0x122670f0]
