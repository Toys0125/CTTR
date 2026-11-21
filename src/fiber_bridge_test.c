/* Standalone regression test. Link ONLY this file and fiber_bridge.c; it
 * provides its own translated register globals and dispatch implementation.
 * Example (Developer PowerShell, project root):
 * cl /nologo /std:c11 /W4 /I src src/fiber_bridge.c src/fiber_bridge_test.c /Fe:build/fiber_bridge_test.exe
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "recomp/gen/recomp_types.h"

ptrdiff_t g_xbox_mem_offset;
RECOMP_TLS uint32_t g_eax, g_ecx, g_edx, g_esp;
RECOMP_TLS uint32_t g_ebx, g_esi, g_edi, g_ebp, g_seh_ebp, g_fs_base;
RECOMP_TLS double g_fp_stack[8];
RECOMP_TLS int g_fp_top, g_fp_cmp, g_df;
RECOMP_TLS uint16_t g_fp_control_word, g_fp_cc;
RECOMP_TLS uint32_t g_mxcsr;
RECOMP_TLS RecompXmm g_xmm0, g_xmm1, g_xmm2, g_xmm3;
RECOMP_TLS RecompXmm g_xmm4, g_xmm5, g_xmm6, g_xmm7;

void sub_002063EA(void);
void sub_002063D7(void);

enum {
    TEST_BASE = 0x10000000u,
    SOURCE = TEST_BASE + 0x100,
    TARGET = TEST_BASE + 0x200,
    TLS_BLOCK = TEST_BASE + 0x300,
    TLS_SLOTS = TEST_BASE + 0x400,
    FS_BLOCK = TEST_BASE + 0x500,
    SOURCE_STACK = TEST_BASE + 0x2000,
    INITIAL_FRAME = TEST_BASE + 0x3000,
    TARGET_STACK = TEST_BASE + 0x4000,
    TEST_ENTRY = 0x00F00100u
};
static unsigned s_stage, s_delete_calls;

static void require(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "fiber bridge test FAILED: %s (stage %u)\n", message, s_stage);
        exit(1);
    }
}

static void seed_state(uint32_t seed)
{
    unsigned index;
    RecompXmm *vectors[8] = {
        &g_xmm0, &g_xmm1, &g_xmm2, &g_xmm3,
        &g_xmm4, &g_xmm5, &g_xmm6, &g_xmm7
    };
    g_eax = seed + 1; g_ecx = seed + 2; g_edx = seed + 3;
    g_ebx = seed + 4; g_esi = seed + 5; g_edi = seed + 6;
    g_ebp = seed + 7; g_seh_ebp = seed + 8;
    MEM32(FS_BLOCK) = seed + 9;
    g_df = (int)(seed & 1); g_fp_top = (int)(seed & 7);
    g_fp_cmp = (int)(seed & 3); g_fp_cc = (uint16_t)(seed + 10);
    g_fp_control_word = (uint16_t)(seed + 11); g_mxcsr = seed + 12;
    for (index = 0; index < 8; ++index) {
        unsigned lane;
        g_fp_stack[index] = (double)(seed + index) + 0.125;
        for (lane = 0; lane < 4; ++lane)
            vectors[index]->u[lane] = seed + index * 4 + lane;
    }
}

static void check_state(uint32_t seed, uint32_t stack)
{
    unsigned index;
    const RecompXmm *vectors[8] = {
        &g_xmm0, &g_xmm1, &g_xmm2, &g_xmm3,
        &g_xmm4, &g_xmm5, &g_xmm6, &g_xmm7
    };
    require(g_eax == seed + 1 && g_ecx == seed + 2 && g_edx == seed + 3,
            "volatile translated registers restored");
    require(g_ebx == seed + 4 && g_esi == seed + 5 && g_edi == seed + 6,
            "nonvolatile translated registers restored");
    require(g_ebp == seed + 7 && g_seh_ebp == seed + 8,
            "distinct frame bridges restored");
    require(g_esp == stack && g_fs_base == FS_BLOCK && MEM32(FS_BLOCK) == seed + 9,
            "guest ESP/FS base/SEH head restored");
    require(g_df == (int)(seed & 1) && g_fp_top == (int)(seed & 7) &&
            g_fp_cmp == (int)(seed & 3) && g_fp_cc == (uint16_t)(seed + 10) &&
            g_fp_control_word == (uint16_t)(seed + 11) && g_mxcsr == seed + 12,
            "translated floating-point control state restored");
    for (index = 0; index < 8; ++index) {
        unsigned lane;
        require(g_fp_stack[index] == (double)(seed + index) + 0.125,
                "translated x87 stack restored");
        for (lane = 0; lane < 4; ++lane)
            require(vectors[index]->u[lane] == seed + index * 4 + lane,
                    "all translated XMM lanes restored");
    }
}

static void prepare_call(uint32_t stack, uint32_t target)
{
    g_esp = stack;
    MEM32(stack) = 0x00F00200u; /* diagnostic guest return PC */
    MEM32(stack + 4) = target;
}

static void target_entry(void)
{
    volatile uint32_t native_local = 0xC001CAFEu;
    require(s_stage == 0, "new target entered once");
    require(MEM32(TLS_BLOCK + 0x10) == TARGET, "target TLS slot installed");
    require(g_esp == INITIAL_FRAME + 28, "initial ret 4 consumed exactly 28 bytes");
    require(MEM32(FS_BLOCK) == 0xFFFFFFFFu && g_ebx == 0xB001 &&
            g_edi == 0xB002 && g_esi == 0xB003 &&
            g_ebp == 0xB004 && g_seh_ebp == 0xB004,
            "initial guest save frame restored");
    seed_state(0x2001);
    s_stage = 1;
    prepare_call(TARGET_STACK, SOURCE);
    sub_002063EA();

    require(s_stage == 2, "target resumes its native continuation");
    require(native_local == 0xC001CAFEu, "target native stack local survived suspension");
    require(MEM32(TLS_BLOCK + 0x10) == TARGET, "resumed target TLS slot installed");
    check_state(0x2001, TARGET_STACK + 8);
    s_stage = 3;
    prepare_call(TARGET_STACK, SOURCE);
    sub_002063EA();
    require(0, "deleted target must never resume");
}

recomp_func_t recomp_lookup_manual(uint32_t va)
{
    return va == TEST_ENTRY ? target_entry : NULL;
}
recomp_func_t recomp_lookup(uint32_t va) { (void)va; return NULL; }
recomp_func_t recomp_lookup_kernel(uint32_t va) { (void)va; return NULL; }

/* Check that native deletion still delegates guest freeing/ret 4 exactly once. */
void sub_002063D7_gen(void)
{
    require(MEM32(g_esp + 4) == TARGET, "delete retains guest argument");
    ++s_delete_calls;
    g_esp += 8;
}

int main(void)
{
    volatile uint32_t native_local = 0xABCD4321u;
    void *guest, *index_page;
    guest = VirtualAlloc((void *)(uintptr_t)TEST_BASE, 0x10000,
                         MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    index_page = VirtualAlloc((void *)(uintptr_t)0x340000u, 0x10000,
                              MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    require(guest == (void *)(uintptr_t)TEST_BASE &&
            index_page == (void *)(uintptr_t)0x340000u,
            "test guest address ranges mapped");
    g_fs_base = FS_BLOCK;
    MEM32(FS_BLOCK + 4) = TLS_SLOTS + 45u * 4u;
    MEM32(0x34F2A0u) = 0xFFFFFFD3u; /* title's real TLS index: -45 */
    MEM32(TLS_SLOTS) = TLS_BLOCK;
    MEM32(TLS_BLOCK + 0x10) = SOURCE;
    MEM32(TARGET + 0xC) = INITIAL_FRAME;
    MEM32(INITIAL_FRAME) = 0xFFFFFFFFu;
    MEM32(INITIAL_FRAME + 4) = 0xB001;
    MEM32(INITIAL_FRAME + 8) = 0xB002;
    MEM32(INITIAL_FRAME + 12) = 0xB003;
    MEM32(INITIAL_FRAME + 16) = 0xB004;
    MEM32(INITIAL_FRAME + 20) = TEST_ENTRY;
    MEM32(INITIAL_FRAME + 24) = 0;

    seed_state(0x1001);
    prepare_call(SOURCE_STACK, TARGET);
    sub_002063EA();
    require(s_stage == 1 && native_local == 0xABCD4321u,
            "first source native continuation restored");
    require(MEM32(TLS_BLOCK + 0x10) == SOURCE, "source TLS slot restored");
    check_state(0x1001, SOURCE_STACK + 8);
    require(MEM32(SOURCE + 0xC) == SOURCE_STACK - 20,
            "original guest save-frame pointer published");

    seed_state(0x3002);
    s_stage = 2;
    prepare_call(SOURCE_STACK, TARGET);
    sub_002063EA();
    require(s_stage == 3 && native_local == 0xABCD4321u,
            "second source native continuation restored");
    check_state(0x3002, SOURCE_STACK + 8);
    prepare_call(SOURCE_STACK, TARGET);
    sub_002063D7();
    require(s_delete_calls == 1 && g_esp == SOURCE_STACK + 8,
            "guest delete delegated with ret 4 cleanup");
    puts("fiber bridge test passed: native continuations, guest frames, TLS, GPR, x87, XMM, deletion");
    return 0;
}
