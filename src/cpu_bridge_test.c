/* Standalone: link ONLY cpu_bridge.c and this test (no game/runtime objects).
 * From a VS Developer PowerShell, project root:
 * cl /nologo /std:c11 /W4 /I src src/cpu_bridge.c src/cpu_bridge_test.c /Fe:build/cpu_bridge_test.exe
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "recomp/gen/recomp_types.h"

ptrdiff_t g_xbox_mem_offset;
RECOMP_TLS uint32_t g_eax, g_esp, g_ebx, g_esi, g_edi, g_ebp, g_seh_ebp;

void sub_0020CAB0(void);

enum { CACHE = 0x00331388u, ENABLED = 0x00370BF0u,
       TEST_STACK = 0x00338000u };
static unsigned s_cases;

static void require(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "CPU bridge test FAILED case %u: %s\n", s_cases, message);
        exit(1);
    }
}

static void check_probe(uint32_t cache, uint32_t flags,
                        uint32_t expected_cache, uint32_t expected_enabled)
{
    ++s_cases;
    MEM32(CACHE) = cache;
    MEM32(ENABLED) = 0xDEADBEEFu;
    MEM32(TEST_STACK - 4) = 0xA1234567u;
    MEM32(TEST_STACK) = 0x002A58ABu;
    MEM32(TEST_STACK + 4) = flags;
    MEM32(TEST_STACK + 8) = 0xB7654321u;
    g_eax = 0xBAD0BAD0u;
    g_esp = TEST_STACK;
    g_ebx = 0x11223344u; g_esi = 0x55667788u; g_edi = 0x99AABBCCu;
    g_ebp = 0xC0012345u; g_seh_ebp = 0xD0054321u;
    sub_0020CAB0();
    require(MEM32(CACHE) == expected_cache && g_eax == expected_cache,
            "cached feature result and EAX");
    require(MEM32(ENABLED) == expected_enabled, "MMX enabled/disabled result");
    require(g_esp == TEST_STACK + 4, "cdecl ret preserves caller argument");
    require(MEM32(TEST_STACK - 4) == 0xA1234567u &&
            MEM32(TEST_STACK) == 0x002A58ABu && MEM32(TEST_STACK + 4) == flags &&
            MEM32(TEST_STACK + 8) == 0xB7654321u,
            "guest call frame and adjacent stack untouched");
    require(g_ebx == 0x11223344u && g_esi == 0x55667788u && g_edi == 0x99AABBCCu,
            "nonvolatile guest registers preserved");
    require(g_ebp == 0xC0012345u && g_seh_ebp == 0xD0054321u,
            "distinct caller frame bridges preserved");
}

int main(void)
{
    void *memory = VirtualAlloc(NULL, 0x380000u, MEM_RESERVE | MEM_COMMIT,
                               PAGE_READWRITE);
    require(memory != NULL, "isolated guest memory allocated");
    g_xbox_mem_offset = (ptrdiff_t)memory;
    check_probe(UINT32_MAX, 0, 1, 1);            /* initial Xbox hardware probe */
    check_probe(0xFFFFFFFEu, 0, 1, 1);           /* original signed-cache rule */
    check_probe(0, 0, 0, 0);                    /* authoritative cached no-MMX */
    check_probe(1, 0x40000u, 1, 0);              /* disable does not poison cache */
    check_probe(MEM32(CACHE), 0, 1, 1);          /* next call re-enables */
    check_probe(UINT32_MAX, 0x40000u, 1, 0);      /* initialize while disabled */
    check_probe(1, 0x70030000u, 1, 1);           /* other Bink flags do not disable */
    check_probe(0, 0x40000u, 0, 0);
    check_probe(2, 0, 2, 1);                    /* existing nonzero cache honored */
    VirtualFree(memory, 0, MEM_RELEASE);
    printf("CPU bridge test passed: %u cache/flag/ABI cases\n", s_cases);
    return 0;
}
