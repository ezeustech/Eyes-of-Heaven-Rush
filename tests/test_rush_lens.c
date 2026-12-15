/* clang -std=c11 -Isrc tests/test_rush_lens.c -o out/test_rush_lens.exe */
#include "rush_lens.h"
#include <assert.h>
#include <stdio.h>

static float scene(int rate,int count,int motion,int stopped) {
    RushLens s={0};
    float fov=70;
    for (int i=0;i<=rate;i++) {
        uint64_t now=1000+1000*i/rate;
        float x=motion*1600.0f*i/rate;
        rush_sample(&s,0,0,(RushPoint){x,0,0},5000,now);
        for (int j=1;j<=count;j++)
            rush_sample(&s,j,j&1,(RushPoint){x+120*j,0,0},5000,now);
        RushPoint aim={x,0,140},eye={x-450,0,190};
        fov=70;
        assert(rush_frame(&s,now,1,0,stopped,eye,&aim,&fov));
        assert(fov>=60 && fov<=82 && isfinite(aim.z));
    }
    return fov;
}
int main(void) {
    float close_view=scene(30,1,0,0), crowd=scene(30,3,0,0), dash=scene(30,1,1,0);
    assert(close_view<70 && crowd>74 && dash>74);
    assert(fabsf(dash-scene(120,1,1,0))<.1f);
    assert(fabsf(close_view-scene(30,1,0,1))<1);
    RushLens s={0};
    RushPoint eye={-400,0,120}, aim={0,0,100};
    float fov=70;
    assert(!rush_frame(&s,300,0,0,0,eye,&aim,&fov));
    rush_sample(&s,0,0,(RushPoint){0},5000,400);
    rush_sample(&s,0,0,(RushPoint){0},3500,433);
    assert(s.hit==433 && s.power>0);
    assert(rush_frame(&s,433,0,0,0,eye,&aim,&fov) && fov<70);
    rush_sample(&s,0,0,(RushPoint){800,0,0},3500,466);
    assert(s.warp==466);
    assert(!rush_frame(&s,475,0,0,0,aim,&aim,&fov));
    assert(!rush_frame(&s,950,0,0,0,eye,&aim,&fov));
    RushLens freeze={0};
    rush_sample(&freeze,0,0,(RushPoint){0},1000,1000);
    rush_sample(&freeze,2,1,(RushPoint){200,0,0},1000,1000);
    rush_sample(&freeze,3,1,(RushPoint){220,0,0},1000,1000);
    for (unsigned i=1000;i<1800;i+=33) {
        rush_sample(&freeze,0,0,(RushPoint){0},1000,i);
        aim=(RushPoint){0,0,100};
        fov=70;
        assert(rush_frame(&freeze,i,0,0,1,eye,&aim,&fov));
    }
    assert(freeze.crowd>.8f);
    /* Launch, cross-up, and return to the ground. The selected target
       gets room at the edge, with no steering toward a target behind us. */
    RushLens pair={.locked=1,.opponent={200,0,650}};
    for (unsigned i=1000;i<2700;i+=33) {
        rush_sample(&pair,0,0,(RushPoint){0},1000,i);
        aim=(RushPoint){0,0,100}; fov=70;
        assert(rush_frame(&pair,i,0,0,0,eye,&aim,&fov));
        assert(isfinite(fov) && fov<88 && fabsf(aim.y)<.01f);
        if (i==1330) {
            assert(aim.z>115 && fov>79);
            pair.opponent=(RushPoint){-800,0,800};
        }
    }
    assert(pair.pad<.1f && fabsf(pair.lift)<.001f);
    pair.opponent=(RushPoint){200,0,800};
    for (unsigned i=2700;i<3300;i+=33) {
        rush_sample(&pair,0,0,(RushPoint){0},1000,i);
        aim=(RushPoint){0,0,100}; fov=70;
        assert(rush_frame(&pair,i,1,0,0,eye,&aim,&fov));
        assert(pair.pad<.1f && fabsf(pair.lift)<.001f);
    }
    for (unsigned i=3300;i<3900;i+=33) {
        rush_sample(&pair,0,0,(RushPoint){0},1000,i);
        aim=(RushPoint){0,0,100}; fov=70;
        assert(rush_frame(&pair,i,1,0,0,(RushPoint){-130,0,105},&aim,&fov));
    }
    assert(fov>75 && fabsf(aim.y)<1);
    /* Reproduce a lock from the mansion floor to the balcony. */
    RushLens stairs={.locked=1,.opponent={-803,468,952}};
    for (unsigned i=1000;i<2000;i+=33) {
        rush_sample(&stairs,0,0,(RushPoint){-1177,-81,0},1000,i);
        eye=(RushPoint){-1439,-428,149};
        aim=(RushPoint){-1082,239,347}; fov=70;
        assert(rush_frame(&stairs,i,0,0,0,eye,&aim,&fov));
    }
    assert(fov>82 && fov<88 && aim.z<347);
    printf("Balcony FOV %.2f, look height %.1f\n",fov,aim.z);
    printf("Duel %.2f, crowd %.2f, dash %.2f\n",close_view,crowd,dash);
}
