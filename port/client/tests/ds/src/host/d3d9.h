/* stand-in for DXVK's <d3d9.h> in the tests' build: the toolkit's d3d9_bridge.h includes it, and the test's
   fakebridge.c needs only that header's call macros (HOSTFN, METHOD), not Direct3D's types */
#pragma once
