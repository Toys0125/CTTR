/* CTTR USA v2 Options/Preferences integration. The original Scrooby Text
 * constructor, font references, containers and layout functions own the added
 * widgets, so normal resource teardown releases them with the original page. */
#include "recomp/gen/recomp_funcs.h"
#include "pc_settings.h"
#include <stdio.h>
#include <string.h>

extern void sub_000F32A0_gen(void), sub_0010E940_gen(void);
extern void sub_000F30C0_gen(void), sub_0010E800_gen(void);
extern void sub_000F31B0_gen(void), sub_0010EE40_gen(void);
extern void sub_0003E130_gen(void);
extern void sub_000F3270_gen(void), sub_0010E910_gen(void);

extern int xbox_FramebufferWindowApplySettings(int width, int height, int fullscreen, int scale, int show_fps, int vsync);
extern void xa2_configure_output(int volume, int mute_background);
extern void xbox_InputConfigure(int left, int right, int invert, int keyboard);
extern void cttr_frame_pacing_configure(int fps);

typedef struct {
    uint32_t screen, page, group, entry, heading;
    uint32_t labels[8], values[8], originals[22];
    unsigned char visible[22];
    int active, tab, selected, pending[PC_SETTING_COUNT], save_failed;
} PcMenu;
static PcMenu menus[2];
enum { MENU_UP, MENU_DOWN, MENU_LEFT, MENU_RIGHT };

/* Calls made from a native wrapper must preserve its guest caller's register
 * state. Strings live above the nested call's stack and are copied by Text. */
static uint32_t guest_call(void (*function)(void), uint32_t object, const uint32_t *arguments, unsigned count)
{
    uint32_t registers[] = {g_eax,g_ebx,g_ecx,g_edx,g_esi,g_edi,g_ebp,g_esp,g_seh_ebp};
    uint32_t result;
    for (unsigned i = count; i > 0; i--) PUSH32(g_esp, arguments[i-1]);
    PUSH32(g_esp, 0);
    g_ecx = object;
    function();
    result = g_eax;
    g_eax=registers[0]; g_ebx=registers[1]; g_ecx=registers[2]; g_edx=registers[3];
    g_esi=registers[4]; g_edi=registers[5]; g_ebp=registers[6]; g_esp=registers[7]; g_seh_ebp=registers[8];
    return result;
}

static uint32_t string_call(void (*function)(void), uint32_t object, const char *text)
{
    uint32_t saved_stack = g_esp;
    uint32_t result;
    g_esp -= (uint32_t)((strlen(text) + 4) & ~(size_t)3);
    strcpy((char *)(g_xbox_mem_offset + g_esp), text);
    uint32_t argument = g_esp;
    result = guest_call(function, object, &argument, 1);
    g_esp = saved_stack;
    return result;
}

static PcMenu *find_menu(uint32_t screen)
{
    for (unsigned i=0; i<2; i++) if (menus[i].screen == screen) return &menus[i];
    return NULL;
}

static void visible(uint32_t widget, int show)
{
    if (widget) MEM8(widget+0x6E) = (MEM8(widget+0x6E) & ~1u) | (show != 0);
}

static void color(uint32_t widget, int selected)
{
    uint32_t value = MEM32(selected ? 0x3232FC : 0x323300);
    if (widget && MEM32(widget+0x50) != value)
        guest_call(sub_00158B40, widget, &value, 1);
}

static void text(uint32_t widget, const char *value)
{
    if (widget) string_call(sub_00153170, widget, value);
}

static uint32_t make_text(PcMenu *menu, uint32_t source, const char *name, int x, int y, int width)
{
    uint32_t existing = string_call(sub_00157600, menu->group, name);
    if (existing) return existing;
    uint32_t size = 0xA4;
    uint32_t widget = guest_call(sub_00135EC0, 0, &size, 1);
    if (!widget) return 0;
    uint32_t saved_stack = g_esp;
    g_esp -= 64;
    strcpy((char *)(g_xbox_mem_offset+g_esp), name);
    uint32_t arguments[] = {g_esp, 0, 0};
    guest_call(sub_001534A0, widget, arguments, 3);
    g_esp = saved_stack;
    memcpy((void *)(g_xbox_mem_offset+widget+0x10), (void *)(g_xbox_mem_offset+source+0x10), 0x60);
    uint32_t font = MEM32(source+0x84);
    guest_call(sub_001531F0, widget, &font, 1);
    MEM16(widget+0x58) = (uint16_t)width;
    MEM8(widget+0x6C) = 1; /* left aligned */
    uint32_t position[] = {(uint32_t)x,(uint32_t)y};
    guest_call(sub_00158CA0, widget, position, 2);
    text(widget, "");
    visible(widget, 0);

    /* Grow the original fixed-capacity child array, retaining its references. */
    uint32_t start = MEM32(menu->group+0x70), end = MEM32(menu->group+0x74);
    uint32_t bytes = end-start;
    size = bytes+4;
    uint32_t children = guest_call(sub_00032CE0, 0, &size, 1);
    if (!children) {
        uint32_t deleting = 1;
        guest_call(recomp_lookup(MEM32(MEM32(widget)+8)), widget, &deleting, 1);
        return 0;
    }
    if (bytes) memcpy((void *)(g_xbox_mem_offset+children), (void *)(g_xbox_mem_offset+start), bytes);
    MEM32(menu->group+0x70) = children;
    MEM32(menu->group+0x74) = children+bytes;
    MEM32(menu->group+0x78) = children+size;
    if (start) guest_call(sub_00032D00, 0, &start, 1);
    guest_call(sub_00157530, menu->group, &widget, 1);
    return widget;
}

static const int tab_settings[4][6] = {
    {PC_FULLSCREEN,PC_WINDOW_WIDTH,PC_RENDER_SCALE,PC_WIDESCREEN,-1,-1},
    {PC_MASTER_VOLUME,PC_MUTE_BACKGROUND,-1,-1,-1,-1},
    {PC_LEFT_DEADZONE,PC_RIGHT_DEADZONE,PC_KEYBOARD,PC_INVERT_CAMERA_Y,-1,-1},
    {PC_FRAME_RATE_LIMIT,PC_VSYNC,PC_SHOW_FPS,-1,-1,-1}
};
static const char *tab_labels[4][6] = {
    {"Fullscreen","Window resolution","Render scale","Aspect (restart)","",""},
    {"Master volume","Mute in background","","","",""},
    {"Left deadzone","Right deadzone","Keyboard controls","Invert right stick Y","",""},
    {"Frame rate cap","VSync","Show FPS","","",""}
};
static const int frame_caps[] = {0,30,40,60,75,90,120,144,165,180,240,360,480,1000};
static const int resolutions[][2] = {{640,480},{960,540},{1280,720},{1600,900},{1920,1080},{2560,1440},{3840,2160}};

static int row_enabled(PcMenu *menu, int row)
{
    return row == 0 || row == 7 || tab_settings[menu->tab][row-1] >= 0;
}

static void refresh(PcMenu *menu, int strings)
{
    if (!menu || !menu->entry) return;
    visible(menu->entry, !menu->active);
    color(menu->entry, MEM32(menu->screen+0x78) == 7);
    if (!menu->active) return;
    for (unsigned i=0; i<22; i++) visible(menu->originals[i], 0);
    visible(menu->heading, 1);
    for (int row=0; row<8; row++) {
        int enabled = row_enabled(menu,row);
        visible(menu->labels[row],enabled);
        visible(menu->values[row],enabled && row != 7);
        color(menu->labels[row],menu->selected==row);
        color(menu->values[row],menu->selected==row);
        if (!strings || !enabled) continue;
        char value[64] = "";
        const char *label;
        if (row == 0) {
            static const char *tabs[] = {"< Display >","< Audio >","< Controls >","< Performance >"};
            label="Page";
            strcpy(value,tabs[menu->tab]);
        } else if (row == 7) label=menu->save_failed ? "Save failed - try again" : "Apply and back";
        else {
            int index=tab_settings[menu->tab][row-1], number=menu->pending[index];
            label=tab_labels[menu->tab][row-1];
            if (index==PC_WINDOW_WIDTH) snprintf(value,sizeof value,"%d x %d",number,menu->pending[PC_WINDOW_HEIGHT]);
            else if (index==PC_RENDER_SCALE) {
                if (number) snprintf(value,sizeof value,"%dx",number);
                else strcpy(value,"Auto");
            } else if (index==PC_WIDESCREEN) strcpy(value,number ? "16:9" : "4:3");
            else if (index==PC_FRAME_RATE_LIMIT) {
                if (number) snprintf(value,sizeof value,"%d FPS",number);
                else strcpy(value,"Unlimited");
            }
            else if (index==PC_MASTER_VOLUME || index==PC_LEFT_DEADZONE || index==PC_RIGHT_DEADZONE)
                snprintf(value,sizeof value,"%d%%",number);
            else strcpy(value,number ? "On" : "Off");
        }
        text(menu->labels[row],label);
        text(menu->values[row],value);
    }
}

static void close_page(PcMenu *menu)
{
    menu->active=0;
    for (unsigned i=0; i<22; i++) visible(menu->originals[i],menu->visible[i]);
    for (unsigned i=0; i<8; i++) { visible(menu->labels[i],0); visible(menu->values[i],0); }
    visible(menu->heading,0);
    MEM32(menu->screen+0x78)=7;
    MEM8(menu->screen+0x60)&=~0x40u;
    refresh(menu,0);
}

static void open_page(PcMenu *menu)
{
    for (unsigned i=0; i<PC_SETTING_COUNT; i++) menu->pending[i]=cttr_pc_settings_get(i);
    for (unsigned i=0; i<22; i++) menu->visible[i]=menu->originals[i] && (MEM8(menu->originals[i]+0x6E)&1);
    menu->active=1; menu->tab=0; menu->selected=0; menu->save_failed=0;
    refresh(menu,1);
}

static void load_menu(uint32_t screen, int pause)
{
    PcMenu *menu=&menus[pause];
    memset(menu,0,sizeof *menu);
    menu->screen=screen;
    menu->page=string_call(sub_00157B70,MEM32(screen+0x14),pause ? "pausepreferences" : "advanced");
    if (!menu->page) return;
    menu->group=string_call(sub_00157560,menu->page,"hudmap");
    if (!menu->group) return;
    uint32_t source=MEM32(screen+0x7C);
    if (!source || !MEM32(source+0x84)) return;
    for (unsigned row=0; row<7; row++) for (unsigned part=0; part<3; part++)
        menu->originals[row*3+part]=MEM32(screen+0x7C+row*16+part*4);
    menu->originals[21]=string_call(sub_00157600,menu->page,"title");
    /* Text positions use the game's 640-unit canvas. Append one row below
     * the authored rear-view row in each layout. */
    int entry_y=(int)(MEMF(menu->originals[18]+0x60)*640.0f+0.5f)-30;
    menu->entry=make_text(menu,source,"cttr_pc_entry",170,entry_y,200);
    for (unsigned row=0; row<8; row++) {
        char name[32];
        snprintf(name,sizeof name,"cttr_pc_label%u",row);
        menu->labels[row]=make_text(menu,source,name,100,330-(int)row*30,260);
        snprintf(name,sizeof name,"cttr_pc_value%u",row);
        menu->values[row]=make_text(menu,source,name,380,330-(int)row*30,200);
        if (menu->values[row]) MEM8(menu->values[row]+0x6C)=4;
    }
    uint32_t heading_source=menu->originals[21] ? menu->originals[21] : source;
    menu->heading=make_text(menu,heading_source,"cttr_pc_heading",170,375,400);
    for (unsigned i=0; i<8; i++) if (!menu->labels[i] || !menu->values[i]) { menu->entry=0; return; }
    text(menu->entry,"PC Settings");
    text(menu->heading,"PC SETTINGS");
    refresh(menu,0);
    fprintf(stderr,"[PC MENU] %s Preferences extended with PC Settings\n",pause ? "pause" : "frontend");
}

static void change_value(PcMenu *menu, int direction)
{
    if (menu->selected==0) menu->tab=(menu->tab+direction+4)%4;
    else if (menu->selected<7) {
        int index=tab_settings[menu->tab][menu->selected-1];
        int *value=&menu->pending[index];
        if (index==PC_WINDOW_WIDTH) {
            unsigned selected=0;
            for (unsigned i=0; i<sizeof resolutions/sizeof resolutions[0]; i++)
                if (resolutions[i][0]==*value && resolutions[i][1]==menu->pending[PC_WINDOW_HEIGHT]) selected=i;
            selected=(selected+direction+7)%7;
            *value=resolutions[selected][0]; menu->pending[PC_WINDOW_HEIGHT]=resolutions[selected][1];
        } else if (index==PC_FRAME_RATE_LIMIT) {
            int next=direction>0 ? frame_caps[0] : frame_caps[sizeof frame_caps/sizeof frame_caps[0]-1];
            if (direction>0) {
                for (unsigned i=0;i<sizeof frame_caps/sizeof frame_caps[0];i++)
                    if (frame_caps[i]>*value) { next=frame_caps[i]; break; }
            } else {
                for (unsigned i=0;i<sizeof frame_caps/sizeof frame_caps[0];i++)
                    if (frame_caps[i]<*value) next=frame_caps[i];
            }
            *value=next;
        } else if (index==PC_RENDER_SCALE) *value=(*value+direction+5)%5;
        else if (index==PC_MASTER_VOLUME || index==PC_LEFT_DEADZONE || index==PC_RIGHT_DEADZONE) {
            int maximum=index==PC_MASTER_VOLUME ? 100 : 95;
            *value+=direction*5;
            if (*value<0) *value=0;
            if (*value>maximum) *value=maximum;
        } else *value=!*value;
    }
    menu->save_failed=0;
    refresh(menu,1);
}

static int direction_input(PcMenu *menu, unsigned direction)
{
    if (!menu || !menu->entry || direction>3) return 0;
    if (menu->active) {
        if (direction>=MENU_LEFT) change_value(menu,direction==MENU_LEFT ? -1 : 1);
        else {
            do { menu->selected=(menu->selected+(direction==MENU_UP ? 7 : 1))%8; }
            while (!row_enabled(menu,menu->selected));
            refresh(menu,0);
        }
        return 1;
    }
    unsigned selected=MEM32(menu->screen+0x78);
    if (selected==7) {
        if (direction>=MENU_LEFT) open_page(menu);
        else {
            unsigned row=direction==MENU_UP ? 6 : 0;
            while (!MEM8(menu->screen+0x89+row*16)) row=direction==MENU_UP ? (row+6)%7 : (row+1)%7;
            MEM32(menu->screen+0x78)=row;
        }
        return 1;
    }
    if ((direction==MENU_UP && selected==0) || (direction==MENU_DOWN && selected==6)) {
        MEM32(menu->screen+0x78)=7;
        return 1;
    }
    return 0;
}

void sub_000F32A0(void) { uint32_t screen=g_ecx; sub_000F32A0_gen(); load_menu(screen,0); }
void sub_0010E940(void) { uint32_t screen=g_ecx; sub_0010E940_gen(); load_menu(screen,1); }
void sub_000F30C0(void)
{
    PcMenu *menu=find_menu(g_ecx);
    unsigned direction=MEM32(g_esp+4), before=menu ? MEM32(menu->screen+0x78) : 0;
    if (direction_input(menu,direction)) g_esp+=8;
    else {
        sub_000F30C0_gen();
        if (menu && menu->entry && direction==MENU_DOWN && MEM32(menu->screen+0x78)<before)
            MEM32(menu->screen+0x78)=7;
    }
}
void sub_0010E800(void)
{
    PcMenu *menu=find_menu(g_ecx);
    unsigned direction=MEM32(g_esp+4), before=menu ? MEM32(menu->screen+0x78) : 0;
    uint32_t presentation=MEM32(0x335688);
    if (direction>3 || MEM32(presentation+0x21C+direction*4)!=MEM32(0x34C838)) {
        sub_0010E800_gen();
        return;
    }
    if (direction_input(menu,direction)) g_esp+=8;
    else {
        sub_0010E800_gen();
        if (menu && menu->entry && direction==MENU_DOWN && MEM32(menu->screen+0x78)<before)
            MEM32(menu->screen+0x78)=7;
    }
}
void sub_000F3270(void)
{
    PcMenu *menu=find_menu(g_ecx);
    if (menu) { if (menu->active) close_page(menu); menu->screen=0; }
    sub_000F3270_gen();
}
void sub_0010E910(void)
{
    PcMenu *menu=find_menu(g_ecx);
    if (menu) { if (menu->active) close_page(menu); menu->screen=0; }
    sub_0010E910_gen();
}
void sub_000F31B0(void)
{
    PcMenu *menu=find_menu(g_ecx);
    if (!menu || !menu->active) sub_000F31B0_gen();
    else g_esp+=4;
    refresh(menu,0);
}
void sub_0010EE40(void)
{
    PcMenu *menu=find_menu(g_ecx);
    sub_0010EE40_gen();
    refresh(menu,0);
}

void sub_0003E130(void)
{
    PcMenu *menu=find_menu(g_ecx);
    if (menu && menu->entry && MEM32(menu->screen+0x30)==2) {
        int back=(MEM8(menu->screen+0x60)&0x40)!=0;
        if (menu->active) {
            if (back) close_page(menu);
            else if (menu->selected==7) {
                static const unsigned display_settings[] = {PC_WINDOW_WIDTH,PC_WINDOW_HEIGHT,PC_FULLSCREEN,PC_RENDER_SCALE,PC_SHOW_FPS,PC_VSYNC};
                int display_changed=0;
                int resolution_changed=menu->pending[PC_WINDOW_WIDTH]!=cttr_pc_settings_get(PC_WINDOW_WIDTH) ||
                    menu->pending[PC_WINDOW_HEIGHT]!=cttr_pc_settings_get(PC_WINDOW_HEIGHT);
                for (unsigned i=0; i<sizeof display_settings/sizeof display_settings[0]; i++)
                    if (menu->pending[display_settings[i]]!=cttr_pc_settings_get(display_settings[i])) display_changed=1;
                if (cttr_pc_settings_save(menu->pending)) {
                    cttr_frame_pacing_configure(menu->pending[PC_FRAME_RATE_LIMIT]);
                    if (display_changed)
                        xbox_FramebufferWindowApplySettings(resolution_changed ? menu->pending[PC_WINDOW_WIDTH] : 0,
                            resolution_changed ? menu->pending[PC_WINDOW_HEIGHT] : 0,
                            menu->pending[PC_FULLSCREEN],menu->pending[PC_RENDER_SCALE],menu->pending[PC_SHOW_FPS],menu->pending[PC_VSYNC]);
                    xa2_configure_output(menu->pending[PC_MASTER_VOLUME],menu->pending[PC_MUTE_BACKGROUND]);
                    xbox_InputConfigure(menu->pending[PC_LEFT_DEADZONE],menu->pending[PC_RIGHT_DEADZONE],
                        menu->pending[PC_INVERT_CAMERA_Y],menu->pending[PC_KEYBOARD]);
                    close_page(menu);
                } else { menu->save_failed=1; refresh(menu,1); }
            } else change_value(menu,1);
            g_esp+=4;
            return;
        }
        if (!back && MEM32(menu->screen+0x78)==7) {
            open_page(menu);
            g_esp+=4;
            return;
        }
    }
    sub_0003E130_gen();
}
