/* xd.exe (port/client/deathfix tests/x87delta): the construct that stopped Crysis after the player's death, in a small
   guest. Written for this test; no game code. Three functions in assembly, shaped like CryAISystem's:
   - getf: float getf(void), the float returned in ST0 (as IPhysicalWorld's method at vtable+0xbc returns its result);
   - b_cmp (like 0x31014df0): calls getf THROUGH A POINTER, then compares the float with 0 as MSVC does
     (fldz; fxch st(1); fucomip st(1); fstp st(0)): on the CPU the x87 stack is as before (one pushed, two popped);
   - a_outer (like 0x3114ae40): one x87 value of its own (fld; fstp to its stack), then a DIRECT call of b_cmp.
   After a_outer the x87 top must be 0 (empty, as before) - checked by fnstsw. Then _CIpow (Wine msvcr80, through the
   import thunk, CryNetwork's frame) must keep esp and ebp: with the top one below empty, _CIpow's fxam loop spills 7
   "values" into its 0x44-byte frame and overwrites the saved ebp (the game's FATAL at 0x3953d4dc).
   The translator before port/client/deathfix's fix: b_cmp reads below its entry depth after the pointer call (kept in
   the CPU record) but its effect was counted as -1; a_outer keeps its stack in C locals and sets the top to its entry
   top + 1 at its return. Usage: xd.exe [n] (n rounds, default 3). */
#include "common.h"
volatile LONG g_checks, g_failed;
extern void _CIpow(void);                         /* not dllimport: the call goes through the import thunk */

int __cdecl a_outer(void *fn);
float __cdecl getf(void);
__asm__(
    ".text\n"
    ".globl _getf\n_getf:\n"
    "  fld1\n"
    "  ret\n"
    ".globl _b_cmp\n_b_cmp:\n"
    "  pushl %ebp\n  movl %esp, %ebp\n"
    "  movl 8(%ebp), %eax\n"
    "  call *%eax\n"                      /* the float in ST0 */
    "  fldz\n"
    "  fxch %st(1)\n"
    "  fucomip %st(1), %st\n"
    "  fstp %st(0)\n"
    "  movl $0, %eax\n"
    "  seta %al\n"                        /* 1.0 > 0: 1 */
    "  movl %ebp, %esp\n  popl %ebp\n"
    "  ret\n"
    ".globl _a_outer\n_a_outer:\n"
    "  subl $8, %esp\n"
    "  flds one_f\n"
    "  fstps 4(%esp)\n"                   /* a value of its own, kept in C locals by the translator */
    "  movl 12(%esp), %eax\n"
    "  movl %eax, (%esp)\n"
    "  call _b_cmp\n"
    "  addl $8, %esp\n"
    "  ret\n"
    ".data\none_f: .float 1.0\n.text\n");

static unsigned esp0, esp1, ebp0, ebp1;
static unsigned bits_hi(double d) { union { double d; unsigned u[2]; } v; v.d = d; return v.u[1]; }
static unsigned bits_lo(double d) { union { double d; unsigned u[2]; } v; v.d = d; return v.u[0]; }

/* the cipow test's frame (CryNetwork 0x3953cc3b): x in st(1), y in st(0); the result stored as a float */
static __attribute__((noinline)) float frame_like_crynetwork(double x, double y)
{
    unsigned rbits, e0, e1, b1;
    __asm__ __volatile__(
        "pushl %%ebp\n\tmovl %%esp, %%ebp\n\tpushl %%ecx\n\tpushl %%ecx\n\t"
        "fldl (%%esi)\n\tfldl (%%edi)\n\t"
        "movl %%esp, %%ebx\n\t"
        "call __CIpow\n\t"
        "movl %%esp, %%ecx\n\tmovl %%ebp, %%edx\n\t"
        "fstps -4(%%ebp)\n\tmovl -4(%%ebp), %%eax\n\t"
        "leave\n\t"
        : "=a"(rbits), "=b"(e0), "=c"(e1), "=d"(b1)
        : "S"(&x), "D"(&y)
        : "memory");
    esp0 = e0; esp1 = e1; ebp0 = e0 + 8; ebp1 = b1;
    union { unsigned u; float f; } rv; rv.u = rbits;
    return rv.f;
}

static unsigned x87_top(void) { unsigned short sw; __asm__ __volatile__("fnstsw %0" : "=a"(sw)); return (sw >> 11) & 7; }

void start(void)
{
    const char *c = GetCommandLineA();
    unsigned rounds = 3;
    for (; *c; c++) if (*c == ' ' && c[1] >= '1' && c[1] <= '9') rounds = arg_num(c + 1);
    say_u("rounds ", rounds);
    for (unsigned i = 0; i < rounds; i++) {
        unsigned t0 = x87_top();
        int r = a_outer((void *)getf);
        unsigned t1 = x87_top();
        Line l; l.n = 0;
        l_s(&l, "ROUND "); l_u(&l, i); l_s(&l, ": a_outer "); l_i(&l, r); l_s(&l, ", x87 top "); l_u(&l, t0);
        l_s(&l, " -> "); l_u(&l, t1); l_out(&l);
        CHECK2(r == 1, "b_cmp's compare (1.0 > 0)", r, 1);
        CHECK2(t1 == t0, "x87 top kept across a_outer", t0, t1);
        float p = frame_like_crynetwork(2.0, 10.0);
        double pd = p;
        l.n = 0;
        l_s(&l, "ROUND "); l_u(&l, i); l_s(&l, ": pow(2,10) bits 0x"); l_x(&l, bits_hi(pd)); l_x(&l, bits_lo(pd));
        l_s(&l, " esp "); l_x(&l, esp0); l_s(&l, "->"); l_x(&l, esp1); l_s(&l, " ebp "); l_x(&l, ebp0); l_s(&l, "->"); l_x(&l, ebp1);
        l_s(&l, " top "); l_u(&l, x87_top()); l_out(&l);
        CHECK2(esp0 == esp1, "esp kept across _CIpow", esp0, esp1);
        CHECK2(ebp0 == ebp1, "ebp kept across _CIpow", ebp0, ebp1);
        CHECK2(p == 1024.0f, "pow(2,10) = 1024", bits_hi(pd), bits_lo(pd));
    }
    Line l; l.n = 0;
    l_s(&l, "RESULT x87delta "); l_s(&l, g_failed ? "FAIL" : "PASS"); l_s(&l, " checks="); l_i(&l, g_checks); l_s(&l, " failed="); l_i(&l, g_failed);
    l_out(&l);
    ExitProcess(g_failed ? 1 : 0);
}
