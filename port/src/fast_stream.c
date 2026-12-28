#include "recomp/gen/recomp_types.h"

/* The game's file stream, Read(this, buffer, bytes, *got). It reads its archives four
 * bytes at a time, and hands each read to a second thread and polls until that is done:
 * most of the loading time. In that plain mode (no callback, not asynchronous) it is
 * answered here, with the fields its completion callback (0x265910) would have set. */
int xbox_BridgeReadAhead(uint32_t token, int64_t at, uint32_t to_va, uint32_t n);
void sub_00265AD0_original(void);
void sub_00265AD0(void)
{
    uint32_t s = g_esp, self = MEM32(s + 4), buf = MEM32(s + 8), n = MEM32(s + 12), got = MEM32(s + 16);

    if (self && buf && n && n <= 8192u && !MEM8(self + 4) && !MEM8(self + 5) && !MEM32(self + 0x134)) {
        uint32_t at = MEM32(self + 0x118);
        if (xbox_BridgeReadAhead(MEM32(self + 0x10C), (int64_t)((uint64_t)MEM32(self + 0x11C) << 32 | at), buf, n)) {
            at += n;
            MEM32(self + 0x110) = 0;
            MEM32(self + 0x114) = n;
            MEM32(self + 0x118) = at;
            if (MEM32(self + 0x124) < at)
                MEM32(self + 0x124) = at;
            MEM32(self + 0x12C) = 0;
            MEM32(self + 0x130) = n;
            if (got)
                MEM32(got) = n;
            g_eax = 0;
            g_esp = s + 4u + 16u;
            return;
        }
    }
    sub_00265AD0_original();
}


/* Indirect calls of the fast build (fastgen.py): where a guest address goes,
 * one word an entry so that threads cannot see half of one. What the kernel
 * lookup finds may depend on the call and is asked for every time. */
extern char __ImageBase;
volatile uint64_t g_ic[4096];

recomp_func_t recomp_ic_find(uint32_t va)
{
    recomp_func_t fn;

    if (!RECOMP_ICALL_IS_CODE(va))
        return NULL;
    fn = recomp_lookup_manual(va);
    if (!fn)
        fn = recomp_lookup(va);
    if (fn && va)
        g_ic[(va ^ (va >> 12)) & 4095u] = (uint64_t)va << 32 | (uint32_t)((uintptr_t)fn - (uintptr_t)&__ImageBase);
    return fn ? fn : recomp_lookup_kernel(va);
}

void recomp_ic_none(uint32_t va, uint32_t saved_esp, int form)
{
    if (!RECOMP_ICALL_IS_CODE(va)) {
        recomp_icall_not_code_log(va, saved_esp);
    } else {
        g_icall_saved_esp = g_esp;
        g_icall_dispatch_form = form;
        recomp_icall_fail_log(va);
    }
    g_esp = saved_esp;
    g_eax = 0;
}
