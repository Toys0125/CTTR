/* Exercise the projection bridge at its guest ABI boundary. The original
 * projection builder is represented by known matrices, and the real bridge
 * must fit their visible bounds, preserve world matrices and restore inputs. */
#include "recomp/gen/recomp_funcs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

RECOMP_TLS uint32_t g_ecx, g_esp, g_esi;
ptrdiff_t g_xbox_mem_offset;
static float captured[16];
static float viewport[4];
static float preview_center,preview_y;
static uint16_t preview_width;
static float letterbox_x[8], letterbox_y[8];
static const uint32_t letterbox_addresses[]={
    0x3343F0,0x334400,0x33440C,0x334418,0x334424,0x334430,0x33443C,0x334448
};
extern void sub_00034650(void);
void sub_00034650_gen(void)
{
    /* The original renderer animates the inner edges while submitting
     * the authored vertices; the wrapper must preserve those writes. */
    MEMF(0x334440)=54; MEMF(0x33444C)=54;
    MEMF(0x334428)=426; MEMF(0x334434)=426;
    for(unsigned i=0;i<8;i++) {
        letterbox_x[i]=MEMF(letterbox_addresses[i]);
        letterbox_y[i]=MEMF(letterbox_addresses[i]+4);
    }
    g_esp+=4;
}
extern void sub_00159590(void);
extern void sub_00156EE0(void);
extern void sub_00101900(void);
static float hud_translation[5];
static unsigned hud_flags[5];
extern void sub_001542E0(void);
static const uint32_t context=0x1000,camera=0x2000,matrix=0x3000,stack=0x4000;
#define CHECK(c) do{if(!(c)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#c);exit(1);}}while(0)
void sub_0014FDB0_gen(void) {}
void sub_00101900_gen(void) { g_esp+=24; }
void sub_00156EE0_gen(void)
{
    if(g_ecx==0x9000) {
        for(unsigned i=0;i<5;i++) {
            g_ecx=0x9200+i*0x200; g_esp-=4;
            sub_00156EE0();
        }
    } else if(g_ecx>=0x9200 && g_ecx<=0x9A00) {
        unsigned i=(g_ecx-0x9200)/0x200;
        hud_translation[i]=MEMF(g_ecx+0x40); hud_flags[i]=MEM8(g_ecx+0x6E);
    }
    g_esp+=4;
}
void sub_00159590_gen(void)
{
    preview_center=MEMF(g_ecx+0x5C)+MEMF(g_ecx+0x84)+(float)SMEM16(g_ecx+0x58)/1280.0f;
    preview_y=MEMF(g_ecx+0x60);
    preview_width=MEM16(g_ecx+0x58);
    g_esp+=4;
}
void sub_001542E0_gen(void)
{
    for(unsigned i=0;i<4;i++)viewport[i]=MEMF(g_esp+4+i*4);
    g_esp+=20;
}
void sub_0024CB10_gen(void)
{
    for(unsigned i=0;i<16;i++)captured[i]=MEMF(MEM32(g_esp+8)+i*4);
    g_esp+=12;
}
void sub_001A4DB0_gen(void)
{
    g_esp=stack;
    MEM32(stack+4)=1; MEM32(stack+8)=matrix;
    sub_0024CB10();
}
static void run(unsigned kind,float aspect,float fov,float x,float y,float w)
{
    memset((void *)(g_xbox_mem_offset+matrix),0,64);
    MEM32(context+0x48)=camera;
    MEM32(camera+0x10)=kind;MEMF(camera+0x2C)=fov;MEMF(camera+0x30)=aspect;
    MEMF(matrix)=x;MEMF(matrix+20)=y;MEMF(matrix+40)=1;MEMF(matrix+60)=w;
    if(kind==2){MEMF(matrix+48)=-1;MEMF(matrix+52)=1;}
    unsigned char original[64];memcpy(original,(void *)(g_xbox_mem_offset+matrix),64);
    g_ecx=context;sub_001A4DB0();
    CHECK(memcmp(original,(void *)(g_xbox_mem_offset+matrix),64)==0);
}
int main(void)
{
    extern void cttr_camera_configure(void);
    void *memory=calloc(1,0x360000);CHECK(memory);g_xbox_mem_offset=(ptrdiff_t)memory;
    _putenv_s("RECOMP_WIDESCREEN","1");
    cttr_camera_configure();
    for(unsigned player=0;player<4;player++) {
        float center=0.2f+player*0.2f;
        g_ecx=0x8000; g_esp=stack;
        MEM16(g_ecx+0x58)=100;
        MEMF(g_ecx+0x84)=0.02f;
        MEMF(g_ecx+0x5C)=center-0.02f-100.0f/1280;
        MEMF(g_ecx+0x60)=0.4f;
        uint32_t original_x=MEM32(g_ecx+0x5C);
        sub_00159590();
        CHECK(g_esp==stack+4 && MEM32(0x805C)==original_x);
        CHECK(fabsf(preview_center-(0.5f+(center-0.5f)*0.75f))<0.0001f);
        CHECK(preview_width==100 && preview_y==0.4f);
    }
    /* Render a real page/group traversal shape. Only the four-player page
     * receives quarter-local anchoring; its shared map stays centered. */
    MEM32(0x9008)=0xB935A807; MEM32(0x900C)=0xE25F035B; /* fourplayer */
    const uint32_t player_ids[]={0x5D42E179,0x5D42E178,0x5D42E17B,0x5D42E17A};
    for(unsigned i=0;i<5;i++) {
        unsigned node=0x9200+i*0x200;
        MEM32(node+8)=i<4 ? player_ids[i] : 0xA5F4D2B3;
        MEM32(node+12)=i<4 ? 0x89038003 : 0x5F40C402;
        MEM8(node+0x6E)=1;
    }
    g_ecx=0x9000; g_esp=stack; sub_00156EE0(); CHECK(g_esp==stack+4);
    for(unsigned i=0;i<4;i++) {
        CHECK(fabsf(hud_translation[i]-(i<2 ? -1.0f/6 : 1.0f/6))<0.0001f);
        CHECK(hud_flags[i]==3);
        CHECK(MEMF(0x9240+i*0x200)==0 && MEM8(0x926E + i*0x200)==1);
    }
    CHECK(hud_translation[4]==0 && hud_flags[4]==1);
    MEM32(0x9008)=0xE682357B; MEM32(0x900C)=0xB9C9A919; /* oneplayer */
    g_ecx=0x9000; g_esp=stack; sub_00156EE0();
    CHECK(fabsf(hud_translation[0]+1.0f/6)<0.0001f);
    for(unsigned i=1;i<5;i++) CHECK(hud_translation[i]==0);
    MEM32(0x9008)=0x99207F3D; MEM32(0x900C)=0x825F4B6F; /* twoplayer */
    g_ecx=0x9000; g_esp=stack; sub_00156EE0();
    for(unsigned i=0;i<2;i++) CHECK(fabsf(hud_translation[i]+1.0f/6)<0.0001f);
    for(unsigned i=2;i<5;i++) CHECK(hud_translation[i]==0);
    MEM32(0x9008)=0xB935A807; MEM32(0x900C)=0xE25F035B;
    /* Top meters use outer corners; bottom meters use the inner divider.
     * Repeated setup must not accumulate offsets or change the gauge size. */
    MEM32(0xA070)=0xA200; MEM32(0xA074)=0xA208; MEM32(0xA200)=0xA400;
    MEM32(0xA408)=0xCBE6B925; MEM32(0xA40C)=0x714DC51D; /* speed */
    for(unsigned i=0;i<4;i++) MEMF(0xA470+i*8)=(i<2 ? 45.0f : 97.0f)/640;
    MEM32(0xA204)=0xA600;
    MEM32(0xA608)=0xB929652E; MEM32(0xA60C)=0x6F01911D; /* health / boost */
    for(unsigned i=0;i<4;i++) MEMF(0xA670+i*8)=(i<2 ? 104.0f : 236.0f)/640;
    for(unsigned player=0;player<4;player++) {
        g_ecx=0xB000; g_esp=stack;
        MEM32(stack+4)=player; MEM32(stack+8)=4; MEM32(stack+12)=0xA000;
        sub_00101900(); CHECK(g_esp==stack+24);
        float center=MEMF(0xA45C)+(MEMF(0xA470)+MEMF(0xA480))*0.5f;
        const float expected_centers[]={50,270,590,370};
        CHECK(fabsf(center*640*0.75f+80-expected_centers[player])<0.0001f);
        float boost_center=(MEMF(0xA670)+MEMF(0xA680))*0.5f;
        CHECK(fabsf(boost_center*480+80-(player<2 ? 160.0f : 480.0f))<0.0001f);
        CHECK(fabsf(MEMF(0xA680)-MEMF(0xA670)-132.0f/640)<0.0001f);
        float saved_boost=MEMF(0xA670);
        float saved=MEMF(0xA470);
        g_esp=stack; sub_00101900(); CHECK(fabsf(MEMF(0xA470)-saved)<0.000001f);
        CHECK(fabsf(MEMF(0xA670)-saved_boost)<0.000001f);
        CHECK(fabsf(MEMF(0xA480)-MEMF(0xA470)-52.0f/640)<0.0001f);
    }
    for(unsigned players=1;players<=2;players++) for(unsigned player=0;player<players;player++) {
        for(unsigned i=0;i<4;i++) MEMF(0xA470+i*8)=(i<2 ? 460.0f : 610.0f)/640;
        g_ecx=0xB000; g_esp=stack;
        MEM32(stack+4)=player; MEM32(stack+8)=players; MEM32(stack+12)=0xA000;
        sub_00101900();
        float center=(MEMF(0xA470)+MEMF(0xA480))*0.5f;
        CHECK(fabsf(center*640*0.75f+80-590.0f)<0.0001f);
        CHECK(fabsf((MEMF(0xA670)+MEMF(0xA680))*240+80-320)<0.0001f);
        CHECK(fabsf(MEMF(0xA480)-MEMF(0xA470)-150.0f/640)<0.0001f);
    }
    MEM32(0x9008)=0; /* A different page with identically named groups. */
    g_ecx=0x9000; g_esp=stack; sub_00156EE0();
    for(unsigned i=0;i<5;i++) CHECK(hud_translation[i]==0 && hud_flags[i]==1);
    MEM32(0x9008)=0xB935A807;
    /* Rear-view rectangle must match the HUD's NDC fit and stay on screen. */
    g_esp=stack;MEM32(stack)=0x43594;
    g_esi=0x5000;MEMF(g_esi+0xA0F0)=0.5f;MEMF(g_esi+0xA0F4)=0.15f;
    MEMF(g_esi+0xA0F8)=0.4f;MEMF(g_esi+0xA0FC)=0.1f;
    MEMF(stack+4)=0.3f;MEMF(stack+8)=-1.0f/30;MEMF(stack+12)=0.7f;MEMF(stack+16)=0.1f;
    sub_001542E0();
    CHECK(g_esp==stack+20);
    CHECK(fabsf(viewport[0]-0.35f)<0.0001f&&fabsf(viewport[1]-0.1f)<0.0001f);
    CHECK(fabsf(viewport[2]-0.65f)<0.0001f&&fabsf(viewport[3]-0.2f)<0.0001f);
    CHECK(MEMF(stack+8)==-1.0f/30); /* caller parameters restored */
    g_esp=stack;MEMF(stack+8)=0;MEMF(g_esi+0xA0F4)=0.125f;MEMF(g_esi+0xA0FC)=0.14f;
    sub_001542E0();CHECK(fabsf(viewport[1]-0.055f)<0.0001f&&fabsf(viewport[3]-0.195f)<0.0001f);
    MEMF(stack+8)=-1.0f/30;
    g_esp=stack;MEM32(stack)=0x123456;sub_001542E0();
    CHECK(viewport[1]==-1.0f/30); /* other viewports unchanged */
    run(0,16.0f/9,1.57079633f,1,16.0f/9,0);
    CHECK(fabsf(captured[0]-0.75f)<0.0001f&&fabsf(captured[5]-4.0f/3)<0.0001f);
    /* A menu hint originally at NDC -1.2 must now be inside the screen. */
    CHECK(-1.2f*captured[5]/(16.0f/9)>-1);
    run(0,16.0f/9,1.8545904f,0.75f,4.0f/3,0);
    CHECK(captured[0]==0.75f&&captured[5]==4.0f/3); /* compensated world */
    run(2,16.0f/9,0,2.0f/640,-2.0f/480,1);
    CHECK(fabsf(captured[0]*640+captured[12]-0.75f)<0.0001f);
    CHECK(fabsf(captured[5]*480+captured[13]+1)<0.0001f);
    CHECK(fabsf(captured[12]+0.75f)<0.0001f&&captured[13]==1);
    /* Both interaction mattes must reach the full frame through the real
     * HUD projection, while repeated draws retain the authored geometry. */
    MEMF(0x3343E4)=640;
    uint32_t authored_x[8];
    for(unsigned i=0;i<8;i++) {
        MEMF(letterbox_addresses[i]) = (i==2||i==3||i==5||i==7) ? 0 : 640;
        MEMF(letterbox_addresses[i]+4)=i<4 ? 480 : 0;
        MEMF(letterbox_addresses[i]+8)=1;
        authored_x[i]=MEM32(letterbox_addresses[i]);
    }
    for(unsigned draw=0;draw<2;draw++) {
        g_esp=stack; sub_00034650(); CHECK(g_esp==stack+4);
        for(unsigned i=0;i<8;i++) {
            float ndc=letterbox_x[i]*captured[0]+captured[12];
            CHECK(fabsf(ndc-((i==2||i==3||i==5||i==7) ? -1 : 1))<0.00001f);
            CHECK(MEM32(letterbox_addresses[i])==authored_x[i]);
            CHECK(MEMF(letterbox_addresses[i]+8)==1);
        }
        CHECK(letterbox_y[4]==426 && letterbox_y[5]==426);
        CHECK(letterbox_y[6]==54 && letterbox_y[7]==54);
    }
    run(1,16.0f/9,0,2,32.0f/9,1);
    CHECK(fabsf(captured[0]*0.5f-0.75f)<0.0001f);
    CHECK(fabsf(captured[5]*0.375f-1)<0.0001f);
    run(0,4.0f/3,1.57079633f,1,4.0f/3,0);
    CHECK(captured[0]==1&&captured[5]==4.0f/3);
    _putenv_s("RECOMP_WIDESCREEN","0");
    cttr_camera_configure();
    g_esp=stack; sub_00034650(); CHECK(g_esp==stack+4);
    for(unsigned i=0;i<8;i++) {
        CHECK(MEM32(letterbox_addresses[i])==authored_x[i]);
        CHECK(letterbox_x[i]==((i==2||i==3||i==5||i==7) ? 0 : 640));
    }
    g_ecx=0xB000; g_esp=stack; MEM32(0xA45C)=0;
    MEM32(stack+4)=0; MEM32(stack+8)=4; MEM32(stack+12)=0xA000;
    float meter_vertex=MEMF(0xA470), boost_vertex=MEMF(0xA670);
    sub_00101900(); CHECK(MEMF(0xA670)==boost_vertex); CHECK(MEM32(0xA45C)==0 && MEMF(0xA470)==meter_vertex && g_esp==stack+24);
    g_ecx=0x9000; g_esp=stack; sub_00156EE0();
    for(unsigned i=0;i<5;i++) CHECK(hud_translation[i]==0 && hud_flags[i]==1);
    g_ecx=0x8000; g_esp=stack;
    float original_center=MEMF(g_ecx+0x5C)+MEMF(g_ecx+0x84)+100.0f/1280;
    sub_00159590(); CHECK(fabsf(preview_center-original_center)<0.0001f);
    run(2,16.0f/9,0,2.0f/640,-2.0f/480,1);
    CHECK(captured[0]==2.0f/640&&captured[12]==-1);
    free(memory);
    puts("Display bridge: four preview centers, quarter-local HUD, centered boost bars, shared map, page isolation, original transforms, world FOV and 4:3 passed");
    return 0;
}
