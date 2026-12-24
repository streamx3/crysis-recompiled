/* pw.exe (port/client/merged2 tests/cipow): Wine msvcr80's _CIpow called as the game's modules call it, with normal
   arguments and with arguments that make pow fail (domain, overflow, pole, NaN), with and without a _matherr handler
   registered by __setusermatherr (as Crysis.exe's VC8 start-up does). Written for this test; no game code.
   Why: in three level runs the game stopped with "FATAL: call at 3953d4dc returned to 00000000" right after
   CryNetwork's call into _CIpow (0x3953cc90 -> thunk 0x395b47f0 -> jmp [_CIpow]) as the game reloaded the last save
   after the player drowned; the saved frame pointer had been overwritten (esp 400dba11, ebp 0).
   Each case: the caller's frame is built like CryNetwork's 0x3953cc3b (push ebp; mov ebp,esp; 8 bytes of locals),
   pow is called through an import thunk (call _CIpow -> jmp *__imp__CIpow, CryNetwork's pattern), and the test checks
   that esp, ebp and canaries on both sides of the frame are unchanged, and prints the result, errno and the handler's
   calls. Usage: pw.exe [handler 0|1|2] [p24] [deep] (0: none, 1: handler returns 0 as the CRT's default _matherr, 2: returns 1;
   p24: the x87 control word set to 24-bit precision first, as Direct3D 9 sets it without FPU_PRESERVE; deep: six more
   values on the x87 stack below the two arguments). */
#include "common.h"
volatile LONG g_checks, g_failed;
struct mexc { int type; char *name; double arg1, arg2, retval; };
extern void _CIpow(void);                         /* not dllimport: the call goes through the import thunk */
__declspec(dllimport) void __cdecl __setusermatherr(int (__cdecl *)(struct mexc *));
__declspec(dllimport) int *__cdecl _errno(void);

static volatile int h_calls, h_type, h_ret;
static int __cdecl handler(struct mexc *e) { h_calls++; h_type = e->type; return h_ret; }

static unsigned esp0, esp1, ebp0, ebp1;
static int deep;
static unsigned bits_hi(double d) { union { double d; unsigned u[2]; } v; v.d = d; return v.u[1]; }
static unsigned bits_lo(double d) { union { double d; unsigned u[2]; } v; v.d = d; return v.u[0]; }

/* x in st(1), y in st(0), as the compiler passes them to _CIpow; result st(0) stored as a float like CryNetwork */
static __attribute__((noinline)) float frame_like_crynetwork(double x, double y, unsigned *canary_out)
{
    volatile unsigned canary[4] = {0x11111111, 0x22222222, 0x33333333, 0x44444444};
    unsigned rbits, e0, e1, b1;
    /* the operands are passed by address in esi / edi before the frame changes; results come back in registers */
    __asm__ __volatile__(
        "pushl %%ebp\n\t"
        "movl %%esp, %%ebp\n\t"
        "pushl %%ecx\n\t"
        "pushl %%ecx\n\t"
        "testl %%eax, %%eax\n\t"
        "jz 1f\n\t"
        "fld1\n\tfld1\n\tfld1\n\tfld1\n\tfld1\n\tfld1\n\t"
        "1:\n\t"
        "fldl (%%esi)\n\t"
        "fldl (%%edi)\n\t"
        "movl %%esp, %%ebx\n\t"
        "call __CIpow\n\t"
        "movl %%esp, %%ecx\n\t"
        "movl %%ebp, %%edx\n\t"
        "fstps -4(%%ebp)\n\t"
        "movl -4(%%ebp), %%eax\n\t"
        "leave\n\t"
        : "=a"(rbits), "=b"(e0), "=c"(e1), "=d"(b1)
        : "S"(&x), "D"(&y), "a"(deep)
        : "memory");
    if (deep) __asm__ __volatile__("fstp %%st(0)\n\tfstp %%st(0)\n\tfstp %%st(0)\n\tfstp %%st(0)\n\tfstp %%st(0)\n\tfstp %%st(0)" ::: "memory");
    esp0 = e0; esp1 = e1; ebp0 = e0 + 8; ebp1 = b1;
    union { unsigned u; float f; } rv; rv.u = rbits;
    float r = rv.f;
    canary_out[0] = canary[0] ^ 0x11111111; canary_out[1] = canary[1] ^ 0x22222222;
    canary_out[2] = canary[2] ^ 0x33333333; canary_out[3] = canary[3] ^ 0x44444444;
    return r;
}

static void one(const char *name, double x, double y)
{
    unsigned cz[4];
    int c0 = h_calls;
    *_errno() = 0;
    float r = frame_like_crynetwork(x, y, cz);
    double rd = r;
    Line l; l.n = 0;
    l_s(&l, "CASE "); l_s(&l, name); l_s(&l, ": result bits 0x"); l_x(&l, bits_hi(rd)); l_x(&l, bits_lo(rd));
    l_s(&l, " errno "); l_i(&l, *_errno()); l_s(&l, " handler calls "); l_i(&l, h_calls - c0); l_s(&l, " type "); l_i(&l, h_type);
    l_s(&l, " esp "); l_x(&l, esp0); l_s(&l, "->"); l_x(&l, esp1); l_s(&l, " ebp "); l_x(&l, ebp0); l_s(&l, "->"); l_x(&l, ebp1);
    l_out(&l);
    CHECK2(esp0 == esp1, "esp kept across _CIpow", esp0, esp1);
    CHECK2(ebp0 == ebp1, "ebp kept across _CIpow", ebp0, ebp1);
    CHECK2((cz[0] | cz[1] | cz[2] | cz[3]) == 0, "canaries", cz[0] | cz[1], cz[2] | cz[3]);
}

void start(void)
{
    const char *c = GetCommandLineA();
    int mode = 0;
    int p24 = 0;
    while (*c) {
        if (*c >= '0' && *c <= '2' && (c[1] == 0 || c[1] == ' ') && c[-1] == ' ') mode = *c - '0';
        if (c[0] == 'p' && c[1] == '2' && c[2] == '4') p24 = 1;
        if (c[0] == 'd' && c[1] == 'e' && c[2] == 'e' && c[3] == 'p') deep = 1;
        c++;
    }
    if (p24) { unsigned short cw = 0x007f; __asm__ __volatile__("fldcw %0" :: "m"(cw)); }
    say_u("p24 ", (unsigned)p24); say_u("deep ", (unsigned)deep);
    if (mode) { h_ret = mode == 2; __setusermatherr(handler); }
    say_u("handler mode ", (unsigned)mode);
    union { unsigned u[2]; double d; } nan = {{0, 0x7ff80000}}, inf = {{0, 0x7ff00000}};
    one("pow(2,0.5)", 2.0, 0.5);
    one("pow(41,1)", 41.0, 1.0);
    one("pow(-1,0.5) domain", -1.0, 0.5);
    one("pow(10,400) overflow", 10.0, 400.0);
    one("pow(10,-400) underflow", 10.0, -400.0);
    one("pow(0,-1) pole", 0.0, -1.0);
    one("pow(nan,2)", nan.d, 2.0);
    one("pow(2,nan)", 2.0, nan.d);
    one("pow(inf,-1)", inf.d, -1.0);
    one("pow(-inf,0.5)", -inf.d, 0.5);
    one("pow(-8,1/3) domain", -8.0, 1.0 / 3.0);
    Line l; l.n = 0;
    l_s(&l, "RESULT cipow "); l_s(&l, g_failed ? "FAIL" : "PASS"); l_s(&l, " checks="); l_i(&l, g_checks); l_s(&l, " failed="); l_i(&l, g_failed);
    l_out(&l);
    ExitProcess(0);
}
