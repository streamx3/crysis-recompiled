"""Build config (AntiStatic recomp.py) for the ijl15.dll bake-off test. Addresses and hashes only.
driver.exe: the placeholder program made by src/mkexe.py (entry 0x401000 is hooked by the harness).
ijl15.dll: Intel JPEG Library 1.5 from Crysis Bin32 (372,736 bytes), started with the program."""
NAME = 'ijl15-bakeoff'
MODULES = [
    dict(file='driver.exe', sha256='f673ed0375a4f0eca35a77a7186044f3cd1bfa55e00b8ba99d4dc3684b11679a'),
    dict(file='ijl15.dll', sha256='334aa12f7dee453d1c6cb1b661a3bb3494d3e4cc9c2ff3f9002064c78404e43a', load='start'),
]
# Targets of two register-indirect jumps in ijl15.dll (a bounded switch table with 257 entries, and a
# 14-slot jump ladder) that discovery did not make functions: AntiStatic translates a `jmp reg` as an
# indirect tail call (JUMP_TABLES only applies to `jmp [mem]`), so every target must be a function.
# Made by src/regjump_targets.py (18 addresses).
EXTRA_ENTRIES = [0x6002d1c7, 0x6002d1cf, 0x6002d1d7, 0x6002d1df, 0x6002d1e7, 0x6002d1ef, 0x6002d1f7, 0x6002d1ff,
                 0x6002d207, 0x6002d20f, 0x6002d217, 0x6002d21f, 0x6002d227, 0x6002d22f,
                 0x6002e0f2, 0x6002e370, 0x6002e392, 0x6002e3b7]
NOT_ENTRIES = []
JUMP_TABLES = {}
NORETURN_IMPORTS = ['ExitProcess', 'ExitThread', 'TerminateProcess']
HOOKS = {0x401000: 'harness'}
