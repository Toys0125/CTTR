#include "recomp/gen/recomp_funcs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

RECOMP_TLS uint32_t g_ecx, g_esp;
ptrdiff_t g_xbox_mem_offset;
static unsigned icon_calls;
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c); exit(1); } } while (0)

/* Model the pinned retail writes, including its missing capacity check. */
void sub_00109750_gen(void)
{
    uint32_t count = MEM32(g_ecx + 0x468);
    memcpy((void *)XBOX_PTR(g_ecx + 0x78 + count * 0x30), (const void *)XBOX_PTR(MEM32(g_esp + 4)), 32);
    MEM32(g_ecx + 0x468)++;
    g_esp += 24;
}
void sub_001097E0_gen(void)
{
    CHECK(MEM32(g_esp + 4) < 21);
    icon_calls++;
    g_esp += 12;
}

int main(void)
{
    void *memory = calloc(1, 0x5000);
    CHECK(memory);
    g_xbox_mem_offset = (ptrdiff_t)memory;
    const uint32_t screen = 0x1000, stack = 0x3000, name = 0x4000;
    memset((void *)XBOX_PTR(screen + 0x46C), 0xA5, 0x80);
    for (unsigned i = 0; i < 23; i++) {
        memset((void *)XBOX_PTR(name), 0, 32);
        snprintf((char *)XBOX_PTR(name), 32, "course%u", i);
        g_ecx = screen; g_esp = stack;
        MEM32(stack + 4) = name;
        sub_00109750();
        CHECK(g_ecx == screen && g_esp == stack + 24);
    }
    CHECK(MEM32(screen + 0x468) == 21);
    CHECK(!strcmp((char *)XBOX_PTR(screen + 0x78 + 20 * 0x30), "course20"));
    for (unsigned i = 0; i < 0x80; i++) CHECK(MEM8(screen + 0x46C + i) == 0xA5);
    for (unsigned i = 0; i < 23; i++) {
        g_ecx = screen; g_esp = stack; MEM32(stack + 4) = i;
        sub_001097E0();
        CHECK(g_ecx == screen && g_esp == stack + 12);
    }
    CHECK(icon_calls == 21);
    /* Rejected calls must not touch their unused resource/name pointers. */
    g_esp = stack; MEM32(stack + 4) = 0xFFFFFFFF;
    sub_00109750(); CHECK(g_esp == stack + 24);
    g_esp = stack; sub_001097E0(); CHECK(g_esp == stack + 12 && icon_calls == 21);
    free(memory);
    puts("Park race menu: 23-course input preserves 21 records and icon pointers; rejected-call ABI passed");
    return 0;
}
