#include "recomp/gen/recomp_funcs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

RECOMP_TLS uint32_t g_eax,g_ecx,g_esp;
ptrdiff_t g_xbox_mem_offset;
static int installed;
int cttr_content_enabled(void) { return installed; }
void sub_0003A710_gen(void) { g_eax=g_ecx+0x3E0; g_esp+=4; }
void sub_0003A6E0_gen(void) { g_eax=2; g_esp+=4; }
void sub_0003A8F0_gen(void) { g_eax=g_ecx+0x420; g_esp+=4; }
void sub_0003A920_gen(void) { g_eax=g_ecx+0x460; g_esp+=4; }
void sub_0003AB50_gen(void) { g_eax=0xCAFEBA00; g_esp+=4; }
#define CHECK(c) do { if(!(c)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c); exit(1); } } while(0)
static const uint32_t manager=0x2000,stack=0x4000;
static void call(void (*function)(void))
{
    g_eax=0xDEADBEEF; g_ecx=manager; g_esp=stack;
    function();
    CHECK(g_esp==stack+4 && g_ecx==manager);
}
static void originals(void)
{
    strcpy((char *)XBOX_PTR(manager+0x3E0),"frontend");
    strcpy((char *)XBOX_PTR(manager+0x420),"coco");
    strcpy((char *)XBOX_PTR(manager+0x460),"cocoster");
}
static void unchanged(void)
{
    originals();
    call(sub_0003A710); CHECK(g_eax==manager+0x3E0 && !strcmp((char *)XBOX_PTR(g_eax),"frontend"));
    call(sub_0003A8F0); CHECK(g_eax==manager+0x420 && !strcmp((char *)XBOX_PTR(g_eax),"coco"));
    call(sub_0003A920); CHECK(g_eax==manager+0x460 && !strcmp((char *)XBOX_PTR(g_eax),"cocoster"));
    call(sub_0003A6E0); CHECK(g_eax==2);
    call(sub_0003AB50); CHECK(g_eax==0xCAFEBA00);
}
int main(void)
{
    void *memory=calloc(1,0x10000); CHECK(memory); g_xbox_mem_offset=(ptrdiff_t)memory;
    _putenv_s("CTTR_TEST_STAGE",""); _putenv_s("CTTR_TEST_PLAYERS","");
    _putenv_s("CTTR_TEST_CAR",""); _putenv_s("CTTR_TEST_CHARACTER","");
    installed=1; unchanged();
    _putenv_s("CTTR_TEST_STAGE","../bonus11"); unchanged();
    _putenv_s("CTTR_TEST_STAGE","bonus11"); installed=0; unchanged(); installed=1;
    const char *stages[]={"bonus11","bonus1_arena","bonus2_arena","egypt_arena","onfoot_tutorial"};
    for(unsigned i=0;i<5;i++) {
        _putenv_s("CTTR_TEST_STAGE",stages[i]); originals();
        call(sub_0003A710); CHECK(!strcmp((char *)XBOX_PTR(g_eax),stages[i]));
        call(sub_0003AB50); CHECK(g_eax==1);
    }
    call(sub_0003A6E0); CHECK(g_eax==1);
    _putenv_s("CTTR_TEST_PLAYERS","4"); call(sub_0003A6E0); CHECK(g_eax==4);
    _putenv_s("CTTR_TEST_PLAYERS","4x"); call(sub_0003A6E0); CHECK(g_eax==1);
    const char *cars[]={"testcar4","ncroadst","pasadenaspeed","cuhalftr","ninacar"};
    const char *characters[]={"crash","neocortex","pasadena","crunch","nina"};
    for(unsigned i=0;i<5;i++) {
        _putenv_s("CTTR_TEST_CAR",cars[i]);
        call(sub_0003A920); CHECK(!strcmp((char *)XBOX_PTR(g_eax),cars[i]));
        call(sub_0003A8F0); CHECK(!strcmp((char *)XBOX_PTR(g_eax),characters[i]));
    }
    _putenv_s("CTTR_TEST_CAR","unsupported");
    _putenv_s("CTTR_TEST_CHARACTER","coco");
    call(sub_0003A920); CHECK(!strcmp((char *)XBOX_PTR(g_eax),"testcar4"));
    call(sub_0003A8F0); CHECK(!strcmp((char *)XBOX_PTR(g_eax),"crash"));
    free(memory);
    puts("Content diagnostics: retail getter ABI, disabled/invalid stage isolation, player bounds and five vehicle pairs passed");
    return 0;
}
