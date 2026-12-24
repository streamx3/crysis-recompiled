/* propvariant.c: ole32 PropVariantClear (fmodex's WASAPI output frees the device's friendly name with
   it). Host code only; written for this port from the documented PROPVARIANT rules.

   PropVariantClear(PROPVARIANT *): frees what the value owns and sets the 16 bytes to VT_EMPTY (zero):
   - no owned memory (VT_EMPTY, VT_NULL, numbers, VT_BOOL, VT_ERROR, VT_CY, VT_DATE, VT_FILETIME,
     VT_DECIMAL, VT_BYREF combinations): zeroed only
   - VT_BSTR: the runtime's SysFreeString (oleaut32 #6); VT_LPSTR, VT_LPWSTR, VT_CLSID: CoTaskMemFree;
     VT_BLOB, VT_BLOB_OBJECT: CoTaskMemFree of the data; VT_CF: the CLIPDATA's data, then the CLIPDATA
   - VT_UNKNOWN, VT_DISPATCH, VT_STREAM, VT_STORAGE, VT_STREAMED_OBJECT, VT_STORED_OBJECT: Release
   - VT_VECTOR of the above: each element as above, then the array (CoTaskMemFree)
   - NULL: S_OK; any other type (VT_VARIANT alone, VT_ARRAY, flag combinations, unknown numbers):
     STG_E_INVALIDPARAMETER (the documented failure of PropVariantClear), the value cleared all the same
     [the clearing is inferred: it is what Wine's conformance test of this function expects of Windows].
   SIMPLIFIED: VT_VECTOR | VT_VARIANT (vectors of PROPVARIANTs) and VT_VERSIONED_STREAM are refused with
   STG_E_INVALIDPARAMETER instead of being freed. */
#include <string.h>
#include "cw.h"

#define S_OK 0u
#define STG_E_INVALIDPARAMETER 0x80030057u

enum { VT_EMPTY = 0, VT_NULL = 1, VT_I2 = 2, VT_I4 = 3, VT_R4 = 4, VT_R8 = 5, VT_CY = 6, VT_DATE = 7, VT_BSTR = 8,
       VT_DISPATCH = 9, VT_ERROR = 10, VT_BOOL = 11, VT_UNKNOWN = 13, VT_DECIMAL = 14, VT_I1 = 16, VT_UI1 = 17,
       VT_UI2 = 18, VT_UI4 = 19, VT_I8 = 20, VT_UI8 = 21, VT_INT = 22, VT_UINT = 23, VT_LPSTR = 30, VT_LPWSTR = 31,
       VT_FILETIME = 64, VT_BLOB = 65, VT_STREAM = 66, VT_STORAGE = 67, VT_STREAMED_OBJECT = 68,
       VT_STORED_OBJECT = 69, VT_BLOB_OBJECT = 70, VT_CF = 71, VT_CLSID = 72 };

static int plain(unsigned t)
{
    switch (t) {
    case VT_I2: case VT_I4: case VT_R4: case VT_R8: case VT_CY: case VT_DATE: case VT_ERROR: case VT_BOOL:
    case VT_I1: case VT_UI1: case VT_UI2: case VT_UI4: case VT_I8: case VT_UI8: case VT_INT: case VT_UINT:
    case VT_FILETIME: case VT_DECIMAL:
        return 1;
    }
    return 0;
}
static int iface(unsigned t)
{
    return t == VT_UNKNOWN || t == VT_DISPATCH || t == VT_STREAM || t == VT_STORAGE || t == VT_STREAMED_OBJECT ||
           t == VT_STORED_OBJECT;
}

static void task_free(CPU *c, uint32_t p) { if (p) WA_CALL(c, w_OLE32_CoTaskMemFree, p); }
static void release(CPU *c, uint32_t unk) { if (unk) guest_call(c, R32(R32(unk) + 8), 1, unk); }

/* frees one scalar element of type t whose value is at a (the value's own address) */
static void free_one(CPU *c, unsigned t, uint32_t a)
{
    uint32_t p = R32(a);
    if (t == VT_BSTR) { if (p) WA_CALL(c, w_OLEAUT32_6, p); }
    else if (t == VT_LPSTR || t == VT_LPWSTR || t == VT_CLSID) task_free(c, p);
    else if (iface(t)) release(c, p);
    else if (t == VT_CF) { if (p) { task_free(c, R32(p + 8)); task_free(c, p); } }   /* CLIPDATA {cbSize, ulClipFmt, pClipData} */
}
static uint32_t elem_size(unsigned t)
{
    switch (t) {
    case VT_I1: case VT_UI1: return 1;
    case VT_I2: case VT_UI2: case VT_BOOL: return 2;
    case VT_R8: case VT_CY: case VT_DATE: case VT_I8: case VT_UI8: case VT_FILETIME: return 8;
    case VT_CLSID: return 16;
    default: return 4;
    }
}

/* an unknown type: the value is cleared, the answer is STG_E_INVALIDPARAMETER */
static uint32_t unknown_type(uint32_t pv)
{
    memset(gptr(pv), 0, 16);
    return STG_E_INVALIDPARAMETER;
}

API(OLE32, PropVariantClear, 1)
{
    uint32_t pv = ARG(0);
    if (!pv) return S_OK;
    unsigned vt = R16(pv), t = vt & 0x0fffu, kind = vt & 0xf000u;
    int known = plain(t) || t == VT_BSTR || t == VT_LPSTR || t == VT_LPWSTR || t == VT_CLSID || t == VT_CF ||
                t == VT_UNKNOWN || t == VT_DISPATCH;
    if (kind == 0x4000u) {                              /* VT_BYREF: owns nothing */
        if (!known && t != 12) return unknown_type(pv);    /* (VT_BYREF | VT_VARIANT is valid) */
        memset(gptr(pv), 0, 16);
        return S_OK;
    }
    if (kind && kind != 0x1000u) return unknown_type(pv);    /* VT_ARRAY, combinations, reserved bits */
    if (kind == 0x1000u) {                              /* VT_VECTOR: {cElems, pElems} */
        if (!known) return unknown_type(pv);
        uint32_t n = R32(pv + 8), arr = R32(pv + 12);
        if (arr && t == VT_CF)                          /* CACLIPDATA: the CLIPDATA structures (12 bytes) are IN the array */
            for (uint32_t i = 0; i < n; i++) task_free(c, R32(arr + 12 * i + 8));
        else if (arr && t != VT_CLSID && !plain(t))
            for (uint32_t i = 0; i < n; i++) free_one(c, t, arr + i * elem_size(t));
        task_free(c, arr);
        memset(gptr(pv), 0, 16);
        return S_OK;
    }
    if (vt == VT_EMPTY || vt == VT_NULL || plain(vt)) {
        memset(gptr(pv), 0, 16);
        return S_OK;
    }
    if (vt == VT_BLOB || vt == VT_BLOB_OBJECT) task_free(c, R32(pv + 12));   /* BLOB {cbSize, pBlobData} */
    else if (vt == VT_BSTR || vt == VT_LPSTR || vt == VT_LPWSTR || vt == VT_CLSID || vt == VT_CF || iface(vt))
        free_one(c, vt, pv + 8);
    else
        return unknown_type(pv);
    memset(gptr(pv), 0, 16);
    return S_OK;
}
