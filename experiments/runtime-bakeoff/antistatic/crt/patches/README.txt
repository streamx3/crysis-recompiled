Changes to AntiStatic-Recomp-Toolkit files (commit d25ba47), as unified diffs against the toolkit root.
apply_patches.sh copies the two originals into src/translator_patched/ and applies the diffs there; the
toolkit checkout is not changed. src/recomp_patched.py loads the patched copies before running the
toolkit's own translator/recomp.py.

translator_codegen.py.diff  translator/codegen.py: add the x87 memory forms fisttp m16/m32/m64 (SSE3,
                            df/1 db/1 dd/1), which Wine's mingw-built pow() uses (run-time "instruction
                            not translated" otherwise).
translator_simd.py.diff     translator/simd.py: add movddup (SSE3), used 3 times in the DLL (not reached
                            by the tests).

Not file patches, but runtime behaviour changed at link time (host code in src/port/, see build.sh):
-Wl,--wrap=tls_thread_init                                    teb_peb.c: PEB pointer (TEB+0x30) and process
                                                              id (TEB+0x20) in every TEB.
-Wl,--wrap=w_KERNEL32_{Enter,TryEnter,Leave}CriticalSection   static_cs.c: statically initialised critical
                                                              sections.
