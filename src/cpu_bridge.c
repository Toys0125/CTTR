/*
 * Original 0x0020CAB0..0x0020CB1E (110 bytes) probes the EFLAGS ID bit,
 * invokes CPUID leaf 1, and tests EDX.MMX before selecting Bink converters.
 * PUSHFD, POPFD, and CPUID are currently unimplemented by the lifter; the
 * translated probe loses stack operations and caches "no MMX", leaving the
 * converter slots uninitialized. Answer for the original Xbox's Pentium III:
 * CPUID and MMX are supported. Preserve the game's cached/disabled behavior.
 * This overrides only the hardware probe; decoding and conversion remain guest
 * code. No host CPU probing is needed because translated MMX is software state.
 */
#include "recomp/gen/recomp_types.h"

void sub_0020CAB0(void)
{
    uint32_t cached = MEM32(0x00331388u);
    uint32_t flags = MEM32(g_esp + 4);

    /* Original code probes when its signed cached result is negative. Cache
     * zero remains authoritative, including a caller explicitly disabling it. */
    if ((int32_t)cached < 0) {
        cached = 1;
        MEM32(0x00331388u) = cached;
    }
    MEM32(0x00370BF0u) = cached != 0 && !(flags & 0x00040000u);
    g_eax = cached;
    /* cdecl: RET removes only the return address, leaving the argument for
     * the caller's ADD ESP,4. No guest prologue or frame bridge is required. */
    g_esp += 4;
}
