/* Bounded diagnostics through the retail OptionManager startup route. */
#include "recomp/gen/recomp_funcs.h"
#include <stdlib.h>
#include <string.h>

extern int cttr_content_enabled(void);
extern void sub_0003A710_gen(void);
extern void sub_0003A6E0_gen(void);
extern void sub_0003A8F0_gen(void);
extern void sub_0003A920_gen(void);
extern void sub_0003AB50_gen(void);

static const char *test_stage(void)
{
    if(!cttr_content_enabled()) return NULL;
    const char *stage=getenv("CTTR_TEST_STAGE");
    if(!stage) return NULL;
    static const char *allowed[]={"bonus11","bonus1_arena","bonus2_arena","egypt_arena","onfoot_tutorial"};
    for(unsigned i=0;i<sizeof(allowed)/sizeof(allowed[0]);i++)
        if(!strcmp(stage,allowed[i])) return allowed[i];
    return NULL;
}

static unsigned test_car_index(void)
{
    const char *name=getenv("CTTR_TEST_CAR");
    static const char *cars[]={"testcar4","ncroadst","pasadenaspeed","cuhalftr","ninacar"};
    if(name) for(unsigned i=0;i<sizeof(cars)/sizeof(cars[0]);i++)
        if(!strcmp(name,cars[i])) return i;
    return 0;
}

void sub_0003A710(void)
{
    sub_0003A710_gen();
    const char *stage=test_stage();
    if(stage && g_eax) strcpy((char *)XBOX_PTR(g_eax),stage);
}

void sub_0003A6E0(void)
{
    sub_0003A6E0_gen();
    if(test_stage()) {
        const char *value=getenv("CTTR_TEST_PLAYERS");
        g_eax=value && value[0]>='1' && value[0]<='4' && !value[1] ? value[0]-'0' : 1;
    }
}

void sub_0003AB50(void)
{
    sub_0003AB50_gen();
    if(test_stage()) g_eax=1;
}

void sub_0003A920(void)
{
    sub_0003A920_gen();
    if(test_stage() && g_eax) {
        static const char *cars[]={"testcar4","ncroadst","pasadenaspeed","cuhalftr","ninacar"};
        strcpy((char *)XBOX_PTR(g_eax),cars[test_car_index()]);
    }
}

void sub_0003A8F0(void)
{
    sub_0003A8F0_gen();
    if(test_stage() && g_eax) {
        static const char *characters[]={"crash","neocortex","pasadena","crunch","nina"};
        const char *character=characters[test_car_index()];
        /* Explicit characters are accepted only when they match the chosen
         * transfer vehicle, so a diagnostic always exercises its real pair. */
        const char *requested=getenv("CTTR_TEST_CHARACTER");
        if(requested && !strcmp(requested,character)) character=requested;
        strcpy((char *)XBOX_PTR(g_eax),character);
    }
}
