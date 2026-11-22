/* Enable Pure3D's original aspect-compensated perspective camera.
 * 0014FDB0 uses camera+D2 to choose:
 *   horizontal_fov = 2*atan(tan(authored_fov/2)*0.75*display_aspect).
 * Its remaining code updates the projection and CPU culling frustum together.
 * Keeping the authored horizontal FOV in 16:9 instead crops top and bottom.
 * The separate PDDI UI cameras fit their authored canvas into the view. */
#include "recomp/gen/recomp_funcs.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <windows.h>

extern void sub_0014FDB0_gen(void);
extern void sub_001A4DB0_gen(void);
extern void sub_0024CB10_gen(void);
extern void sub_001542E0_gen(void);
extern void sub_00159590_gen(void);
extern void sub_00156EE0_gen(void);
extern void sub_00101900_gen(void);
extern void sub_00034650_gen(void);
static RECOMP_TLS float ui_aspect;
static RECOMP_TLS uint32_t projection_kind;
static RECOMP_TLS uint32_t projection_camera,projection_caller;
static RECOMP_TLS int hud_players, hud_player=-1;
static int widescreen = 1;
static uint64_t fourplayer_uid, twoplayer_uid, oneplayer_uid;
static uint64_t player_uids[4], clash_uids[4];

void sub_00034650(void)
{
    /* LetterboxPresentationElement draws two animated black quads using
     * pixel-space vertices. The HUD projection fits a 4:3 safe area into
     * 16:9; only these matte vertices must undo that horizontal fit.
     * Keep their vertical animation, colour and the original draw intact. */
    static const uint32_t x_addresses[] = {
        0x3343F0, 0x334400, 0x33440C, 0x334418,
        0x334424, 0x334430, 0x33443C, 0x334448
    };
    uint32_t saved[8];
    if (widescreen) {
        float center = MEMF(0x3343E4) * 0.5f;
        for (unsigned i=0; i<8; i++) {
            saved[i] = MEM32(x_addresses[i]);
            MEMF(x_addresses[i]) = center + (MEMF(x_addresses[i])-center)*(4.0f/3.0f);
        }
    }
    sub_00034650_gen();
    if (widescreen) for (unsigned i=0; i<8; i++) MEM32(x_addresses[i])=saved[i];
}

static uint64_t widget_uid(const char *name)
{
    uint64_t uid=0;
    while(*name) uid=uid*65599u^(unsigned char)*name++;
    return uid;
}

void cttr_camera_configure(void)
{
    static const char *const player_names[] = {"player0", "player1", "player2", "player3"};
    static const char *const clash_names[] = {"clash0", "clash1", "clash2", "clash3"};
    const char *setting = getenv("RECOMP_WIDESCREEN");
    widescreen = !setting || atoi(setting) != 0;
    fourplayer_uid = widget_uid("fourplayer");
    twoplayer_uid = widget_uid("twoplayer");
    oneplayer_uid = widget_uid("oneplayer");
    for (unsigned i = 0; i < 4; i++) {
        player_uids[i] = widget_uid(player_names[i]);
        clash_uids[i] = widget_uid(clash_names[i]);
    }
}

void sub_00156EE0(void)
{
    uint32_t widget=g_ecx;
    uint64_t uid=(uint64_t)MEM32(widget+8)|((uint64_t)MEM32(widget+12)<<32);
    int previous_page=hud_players, previous_player=hud_player;
    uint32_t saved_translation=MEM32(widget+0x40);
    uint8_t saved_flags=MEM8(widget+0x6E);
    int shifted=0;
    if(widescreen) {
        if(uid==fourplayer_uid) hud_players=4;
        else if(uid==twoplayer_uid) hud_players=2;
        else if(uid==oneplayer_uid) hud_players=1;
        if(hud_players) for(int player=0;player<hud_players;player++) {
            if(uid==player_uids[player] || uid==clash_uids[player]) {
                hud_player=player;
                /* UI coordinates are normalized 0..1, with a 0.5 camera
                 * distance. Correcting around each quarter's center needs
                 * a quarter-local correction plus the extra widescreen
                 * corner margin: +/- 1/6 before the 0.75 projection. */
                MEMF(widget+0x40)+=hud_players<3 || player<2 ? -1.0f/6 : 1.0f/6;
                MEM8(widget+0x6E)|=2;
                shifted=1;
                break;
            }
        }
    }
    sub_00156EE0_gen();
    if(shifted) { MEM32(widget+0x40)=saved_translation; MEM8(widget+0x6E)=saved_flags; }
    hud_players=previous_page; hud_player=previous_player;
}

void sub_00101900(void)
{
    /* SetupDrivingHud uses an invisible "speed" polygon as the native
     * speedometer's anchor; "health" anchors the boost bar. Move these
     * sources before their bounds are cached rather than moving only the visible Scrooby text. Coordinates outside
     * the 640-wide authored canvas are valid in the widened 16:9 view. */
    unsigned player=MEM32(g_esp+4), players=MEM32(g_esp+8);
    uint32_t group=MEM32(g_esp+12);
    if(widescreen && players>=1 && players<=4 && player<players && group) {
        uint32_t start=MEM32(group+0x70), end=MEM32(group+0x74);
        if(start && end>=start && end-start<=256) for(uint32_t at=start;at<end;at+=4) {
            uint32_t polygon=MEM32(at);
            if(!polygon) continue;
            uint64_t uid=(uint64_t)MEM32(polygon+8)|((uint64_t)MEM32(polygon+12)<<32);
            int boost=uid==widget_uid("health");
            if(boost || uid==widget_uid("speed")) {
                float left=MEMF(polygon+0x70), right=left;
                for(unsigned i=1;i<4;i++) {
                    float x=MEMF(polygon+0x70+i*8);
                    left=fminf(left,x); right=fmaxf(right,x);
                }
                /* Center boost bars in their own viewport. Speedometers keep
                 * a 50-pixel inset from the selected edge. The lower row uses the inner corners beside the divider:
                 * player 2 on its right, player 4 on its left. */
                float original_center=MEMF(polygon+0x5C)+(left+right)*0.5f;
                static const float split_centers[4]={50,270,590,370};
                float pixel_center=boost ? (players>=3 ? (player<2 ? 160.0f : 480.0f) : 320.0f) :
                    (players>=3 ? split_centers[player] : (original_center<0.5f ? 50.0f : 590.0f));
                float center=(pixel_center-80.0f)/480.0f;
                /* +5C is recalculated from parent transforms each frame;
                 * move the authored vertices so the anchor survives that
                 * update. Translating every vertex preserves gauge size. */
                float delta=center-original_center;
                for(unsigned i=0;i<4;i++) MEMF(polygon+0x70+i*8)+=delta;
            }
        }
    }
    sub_00101900_gen();
}

void sub_00159590(void)
{
    /* Scrooby Pure3D widgets bypass the text/sprite projection and set their
     * own viewport from normalized X + pixel width. Fit the viewport CENTER
     * to the same authored canvas, retaining its size and the model's aspect.
     * Scaling the projection again would squeeze or shrink the models. */
    uint32_t widget=g_ecx, saved=MEM32(g_ecx+0x5C);
    if(widescreen) {
        float center=MEMF(widget+0x5C)+MEMF(widget+0x84)+(float)SMEM16(widget+0x58)/1280.0f;
        float canvas_center=hud_player<0 ? 0.5f :
            (hud_players>=3 ? (hud_player<2 ? 0.0f : 1.0f) : (center<0.5f ? 0.0f : 1.0f));
        MEMF(widget+0x5C)+=(canvas_center-center)*0.25f;
    }
    sub_00159590_gen();
    MEM32(widget+0x5C)=saved;
}

void sub_001542E0(void)
{
    /* The rear-view pass builds a normalized viewport for its authored HUD.
     * Fit that rectangle with the same NDC transform as the HUD projection.
     * Otherwise the old vertical compensation pushes its top above zero. */
    uint32_t stack=g_esp, saved[4];
    int mirror=MEM32(stack)==0x00043594 && widescreen;
    if(mirror) {
        /* The original builder clamps before SetWindow. Recover the authored
         * rectangle before that clamp; fitting an already clipped top loses
         * part of the mirror even after bringing it back onto the screen.
         * ESI is the race renderer throughout verified caller 00043210. */
        float cx=0.5f+(MEMF(g_esi+0xA0F0)-0.5f)*0.75f;
        float cy=MEMF(g_esi+0xA0F4);
        float hw=MEMF(g_esi+0xA0F8)*0.375f,hh=MEMF(g_esi+0xA0FC)*0.5f;
        float bounds[4]={cx-hw,cy-hh,cx+hw,cy+hh};
        for(unsigned i=0;i<4;i++) {
            saved[i]=MEM32(stack+4+i*4);
            MEMF(stack+4+i*4)=fmaxf(0,fminf(1,bounds[i]));
        }
        static int reported;
        if(!reported++)fprintf(stderr,"[DISPLAY] rear-view viewport fitted to HUD: %.4f %.4f .. %.4f %.4f\n",
            MEMF(stack+4),MEMF(stack+8),MEMF(stack+12),MEMF(stack+16));
    }
    sub_001542E0_gen();
    if(mirror)for(unsigned i=0;i<4;i++)MEM32(stack+4+i*4)=saved[i];
}

void sub_001A4DB0(void)
{
    /* PDDI also builds fixed-90-degree menu, normalized orthographic and
     * pixel-space UI projections. Carry their aspect to SetTransform while
     * leaving already compensated world cameras unchanged. */
    uint32_t camera=MEM32(g_ecx+0x48);
    float previous=ui_aspect;
    uint32_t previous_kind=projection_kind;
    uint32_t previous_camera=projection_camera,previous_caller=projection_caller;
    projection_kind=MEM32(camera+0x10);
    projection_camera=camera;projection_caller=MEM32(g_esp);
    ui_aspect=widescreen&&
        (projection_kind!=0||fabsf(MEMF(camera+0x2C)-1.57079633f)<0.0001f) ? MEMF(camera+0x30) : 0;
    sub_001A4DB0_gen();
    ui_aspect=previous;
    projection_kind=previous_kind;
    projection_camera=previous_camera;projection_caller=previous_caller;
}

void sub_0024CB10(void)
{
    static int diagnostic_paths_initialized;
    static const char *trace_path,*diagnostic_path;
    if(!diagnostic_paths_initialized) {
        trace_path=getenv("RECOMP_FRAME_TRACE");
        diagnostic_path=getenv("RECOMP_RENDER_DIAG");
        diagnostic_paths_initialized=1;
    }
    uint32_t matrix=MEM32(g_esp+8);
    float saved[16];
    int fitted=0;
    if(MEM32(g_esp+4)==1) {
        const char *flag=trace_path;
        if(flag) {
            FILE *trace=fopen(flag,"rb");
            if(trace) {
                fclose(trace);
                static struct {uint32_t camera,caller,kind,hash;} seen[256];
                static unsigned count;
                uint32_t hash=0;
                for(unsigned j=0;j<16;j++)hash=hash*33+MEM32(matrix+j*4);
                unsigned i;
                for(i=0;i<count;i++)if(seen[i].camera==projection_camera&&seen[i].caller==projection_caller&&seen[i].kind==projection_kind&&seen[i].hash==hash)break;
                if(i==count&&count<256) {
                    seen[count].camera=projection_camera;seen[count].caller=projection_caller;seen[count].hash=hash;seen[count++].kind=projection_kind;
                    fprintf(stderr,"[CAMERA TRACE] camera=%08X caller=%08X kind=%u aspect=%g raw_aspect=%g fov=%g matrix=",projection_camera,projection_caller,projection_kind,ui_aspect,MEMF(projection_camera+0x30),MEMF(projection_camera+0x2C));
                    for(unsigned j=0;j<16;j++)fprintf(stderr," %g",MEMF(matrix+j*4));
                    fputc('\n',stderr);
                }
            }
        }
    }
    unsigned diagnostic=0;
    if(diagnostic_path) {
        /* SetTransform runs for every mesh. Diagnostic controls must not
         * reopen a file thousands of times per frame during benchmarks. */
        static ULONGLONG checked_at;
        static unsigned cached;
        ULONGLONG now=GetTickCount64();
        if(!checked_at||now-checked_at>=250) {
            FILE *f=fopen(diagnostic_path,"r");
            if(f){fscanf(f,"%u",&cached);fclose(f);}
            checked_at=now;
        }
        diagnostic=cached;
    }
    if(!(diagnostic&4)&&ui_aspect>1.34f&&MEM32(g_esp+4)==1&&
       ((projection_kind==0&&fabsf(MEMF(matrix)-1.0f)<0.001f&&fabsf(MEMF(matrix+20)-ui_aspect)<0.001f)||
        (projection_kind==1&&fabsf(MEMF(matrix)-2.0f)<0.001f&&fabsf(MEMF(matrix+20)-2.0f*ui_aspect)<0.001f)||
        (projection_kind==2&&MEMF(matrix)>0&&MEMF(matrix+20)<0&&fabsf(MEMF(matrix+60)-1)<0.001f))) {
        for(unsigned i=0;i<16;i++)saved[i]=MEMF(matrix+i*4);
        float factor=(4.0f/3.0f)/ui_aspect;
        for(unsigned row=0;row<4;row++) {
            MEMF(matrix+row*16)=saved[row*4]*factor;
            if(projection_kind!=2)MEMF(matrix+row*16+4)=saved[row*4+1]*factor;
        }
        if(projection_kind==2) {
            /* Pixel canvas: preserve its top edge. X is centered in the
             * 4:3 safe area; Y maps the original 640x480 bounds into view. */
            float width=2.0f/saved[0],height=-2.0f/saved[5];
            float yfactor=height/(width*0.75f);
            for(unsigned row=0;row<3;row++)MEMF(matrix+row*16+4)=saved[row*4+1]*yfactor;
        }
        fitted=1;
        static unsigned reported;
        if(!(reported&(1u<<projection_kind))) {
            reported|=1u<<projection_kind;
            fprintf(stderr,"[DISPLAY] UI canvas fitted inside 16:9; original vertical bounds retained (kind %u, basis %.5f %.5f)\n",projection_kind,saved[0],saved[5]);
        }
    }
    sub_0024CB10_gen();
    if(fitted)for(unsigned i=0;i<16;i++)MEMF(matrix+i*4)=saved[i];
}

void sub_0014FDB0(void)
{
    static unsigned reports;
    uint32_t camera=g_ecx;
    float authored=MEMF(g_esp+4);
    if(widescreen)MEM8(camera+0xD2)=1;
    sub_0014FDB0_gen();
    if(widescreen&&reports<3) {
        reports++;
        fprintf(stderr,"[DISPLAY] camera aspect compensation: authored FOV %.4f -> horizontal %.4f radians\n",authored,MEMF(camera+0x10));
    }
}
