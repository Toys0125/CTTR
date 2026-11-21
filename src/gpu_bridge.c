/* CTTR's XDK D3D device binding for command-driven GPU fence completion. */
#include "recomp/gen/recomp_funcs.h"
#include "nv2a_backend.h"
#include <stdio.h>

extern void sub_002550B0_gen(void);

void sub_002550B0(void)
{
    /* Original 0x255171 loads this device global. Its +0x30 field names
     * the semaphore word checked by the original fence-wait loop. Resolve
     * it before emitting releases; the executor then completes them in order. */
    uint32_t device = MEM32(0x0025E0B8);
    if (device) {
        uint32_t target = MEM32(device + 0x30);
        if (target) {
            static uint32_t last_target;
            nv2a_pb_set_semaphore_target(target);
            if (target != last_target) {
                fprintf(stderr, "[CTTR GPU] semaphore target=%08X device=%08X\n",
                        target, device);
                last_target = target;
            }
        }
    }
    sub_002550B0_gen();
}
