Changes to pcrecomp files (commit 5c61db4), as unified diffs against the pcrecomp root.
apply_patches.sh copies the two originals into src/lift/patched/ and applies the diffs there; the pcrecomp
checkout is not changed. lift_patched.sh sets LIFT_OVERRIDE=src/lift/patched, which
scripts/lift/pcrecomp32/lift_driver.py puts first on sys.path.

lift32.py.diff      tools/lift/lift32.py: translate fisttp m16/m32/m64 (pop, truncate toward zero,
                    integer-indefinite when out of range). Without it SSE3 fisttp was left untranslated
                    and every pow() result was wrong, silently.
lift32_sse.py.diff  tools/lift/lift32_sse.py: translate movddup xmm, xmm/m64 (SSE3; 3 sites in libm
                    code, not reached by the tests).
