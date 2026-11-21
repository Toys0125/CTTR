/* Test the real menu wrappers with CTTR's observed direction numbering and
 * guest ABI. Rendering and device calls are replaced by bounded test doubles. */
#include "pc_menu_bridge.c"
#include <stdlib.h>

RECOMP_TLS uint32_t g_eax,g_ebx,g_ecx,g_edx,g_esi,g_edi,g_ebp,g_esp,g_seh_ebp;
ptrdiff_t g_xbox_mem_offset;
static int saved[PC_SETTING_COUNT], saves, exits, device_updates, save_ok=1;
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#c); exit(1); } } while (0)
#define STUB(name) void name(void) { g_esp+=4; }
STUB(sub_00157600) STUB(sub_00135EC0) STUB(sub_001534A0) STUB(sub_001531F0)
STUB(sub_00158CA0) STUB(sub_00032CE0) STUB(sub_00032D00) STUB(sub_00157530)
STUB(sub_00157B70) STUB(sub_00157560) STUB(sub_00153170) STUB(sub_00158B40)
STUB(sub_000F32A0_gen) STUB(sub_0010E940_gen) STUB(sub_000F3270_gen) STUB(sub_0010E910_gen)
STUB(sub_000F31B0_gen)
void sub_0010EE40_gen(void) { g_esp+=12; }
void sub_0003E130_gen(void) { exits++; g_esp+=4; }
recomp_func_t recomp_lookup(uint32_t address) { (void)address; return sub_00032D00; }
int cttr_pc_settings_get(unsigned index) { return saved[index]; }
int cttr_pc_settings_save(const int *values)
{
    if (!save_ok) return 0;
    memcpy(saved,values,sizeof saved); saves++; return 1;
}
int xbox_FramebufferWindowApplySettings(int a,int b,int c,int d,int e,int f)
{
    (void)a;(void)b;(void)c;(void)d;(void)e;(void)f; device_updates++; return 1;
}
void xa2_configure_output(int volume,int background) { (void)volume;(void)background; device_updates++; }
void xbox_InputConfigure(int a,int b,int c,int d) { (void)a;(void)b;(void)c;(void)d; device_updates++; }
void cttr_frame_pacing_configure(int fps) { CHECK(fps==saved[PC_FRAME_RATE_LIMIT]); }

void sub_000F30C0_gen(void)
{
    unsigned direction=MEM32(g_esp+4), row=MEM32(g_ecx+0x78);
    if (direction<2) {
        do { row=(row+(direction==0 ? 6 : 1))%7; } while (!MEM8(g_ecx+0x89+row*16));
        MEM32(g_ecx+0x78)=row;
    }
    g_esp+=8;
}
void sub_0010E800_gen(void) { sub_000F30C0_gen(); }

static void direction(unsigned value, int pause)
{
    g_ecx=menus[pause].screen; g_esp=0x8000; MEM32(g_esp+4)=value;
    if (pause) sub_0010E800(); else sub_000F30C0();
    CHECK(g_esp==0x8008);
}
static void select_button(int back, int pause)
{
    g_ecx=menus[pause].screen; g_esp=0x8000;
    MEM8(g_ecx+0x60)=0x37 | (back ? 0x40 : 0);
    sub_0003E130();
    CHECK(g_esp==0x8004);
}

int main(void)
{
    void *memory=calloc(1,0x400000); CHECK(memory); g_xbox_mem_offset=(ptrdiff_t)memory;
    saved[PC_WINDOW_WIDTH]=960; saved[PC_WINDOW_HEIGHT]=540; saved[PC_MASTER_VOLUME]=50;
    for (int pause=0; pause<2; pause++) {
        PcMenu *menu=&menus[pause];
        menu->screen=0x1000+pause*0x1000; menu->entry=0x5000+pause*0x100;
        MEM32(menu->screen+0x30)=2;
        for (unsigned row=0; row<7; row++) MEM8(menu->screen+0x89+row*16)=1;
        MEM32(menu->screen+0x78)=0;
        direction(0,pause); CHECK(MEM32(menu->screen+0x78)==7); /* D-pad/left-stick up */
        direction(1,pause); CHECK(MEM32(menu->screen+0x78)==0);
        MEM8(menu->screen+0x89+6*16)=0; /* Last authored row can be disabled. */
        MEM32(menu->screen+0x78)=5;
        direction(1,pause); CHECK(MEM32(menu->screen+0x78)==7);
        select_button(0,pause); CHECK(menu->active && menu->selected==0);
        direction(3,pause); CHECK(menu->tab==1); /* right changes category */
        direction(1,pause); CHECK(menu->selected==1);
        direction(3,pause); CHECK(menu->pending[PC_MASTER_VOLUME]==55);
        direction(2,pause); CHECK(menu->pending[PC_MASTER_VOLUME]==50);
        direction(3,pause); select_button(1,pause);
        CHECK(!menu->active && saved[PC_MASTER_VOLUME]==50 && !exits);
        select_button(0,pause); CHECK(menu->active);
        direction(3,pause); direction(1,pause); direction(3,pause);
        direction(1,pause); direction(1,pause); CHECK(menu->selected==7);
        save_ok=0; select_button(0,pause); CHECK(menu->active && menu->save_failed);
        save_ok=1; select_button(0,pause); CHECK(!menu->active && saved[PC_MASTER_VOLUME]==55);
        CHECK(saves==pause+1 && device_updates==(pause+1)*2);
        saved[PC_MASTER_VOLUME]=50;
        select_button(0,pause);
        direction(2,pause); CHECK(menu->tab==3); /* Performance wraps left. */
        direction(1,pause); CHECK(menu->selected==1);
        direction(3,pause); CHECK(menu->pending[PC_FRAME_RATE_LIMIT]==30);
        direction(2,pause); CHECK(menu->pending[PC_FRAME_RATE_LIMIT]==0);
        direction(2,pause); CHECK(menu->pending[PC_FRAME_RATE_LIMIT]==1000);
        direction(3,pause); CHECK(menu->pending[PC_FRAME_RATE_LIMIT]==0);
        menu->pending[PC_FRAME_RATE_LIMIT]=143; /* custom saved cap */
        direction(3,pause); CHECK(menu->pending[PC_FRAME_RATE_LIMIT]==144);
        select_button(1,pause); CHECK(saved[PC_FRAME_RATE_LIMIT]==0);
    }
    free(memory);
    puts("PC menu controller navigation, guest stack, disabled rows, cancel, save failure and apply passed");
    return 0;
}
