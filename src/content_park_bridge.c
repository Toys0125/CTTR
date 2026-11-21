/* The park gate screen is a different class from the expanded LevelScreen.
 * Its 21 inline course records end exactly at its count/icon fields (+468).
 * Extra courses have no physical park gates and remain in the main menu.
 */
#include "recomp/gen/recomp_funcs.h"

extern void sub_00109750_gen(void);
extern void sub_001097E0_gen(void);

void sub_00109750(void)
{
    if (MEM32(g_ecx + 0x468) >= 21) {
        g_esp += 24; /* return address and five retail arguments */
        return;
    }
    sub_00109750_gen();
}

void sub_001097E0(void)
{
    if (MEM32(g_esp + 4) >= 21) {
        g_esp += 12; /* return address and two retail arguments */
        return;
    }
    sub_001097E0_gen();
}
