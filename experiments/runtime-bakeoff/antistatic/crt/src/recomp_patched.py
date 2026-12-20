#!/usr/bin/env python3
"""recomp_patched.py AS_TRANSLATOR_DIR GAME CONFIG OUT: runs the toolkit's own recomp.py unchanged, but
with src/translator_patched/ (codegen.py, simd.py: fisttp m16/m32/m64 and movddup, see patches/) imported
first (recomp.py puts its own folder first on sys.path, so they are loaded into sys.modules before it runs); every other module is the toolkit's."""
import sys, os, runpy
here = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'translator_patched')
tdir = sys.argv[1]
sys.path[:0] = [here, tdir]
import simd, codegen                    # the patched copies, cached in sys.modules before recomp.py
assert os.path.dirname(os.path.abspath(codegen.__file__)) == here and os.path.dirname(os.path.abspath(simd.__file__)) == here
print('recomp_patched: codegen/simd from %s' % here)
sys.argv = [os.path.join(tdir, 'recomp.py')] + sys.argv[2:]
runpy.run_path(sys.argv[0], run_name='__main__')
