/* Rush duel framing. Positions use the game's Z-up coordinate system.
 * Sample fighters during their own update, never retain a guest pointer. */
#pragma once
#include <stdint.h>
#include <math.h>

typedef struct { float x,y,z; } RushPoint;
typedef struct {
    RushPoint pos;
    uint64_t stamp;
    float hp, speed;
    unsigned team;
} RushSubject;
typedef struct {
    RushSubject actors[4];
    uint64_t frame, hit, warp, freeze;
    float power, zoom, side, tilt, crowd, drive, lift, pad;
    RushPoint opponent;
    int locked;
    unsigned frozen;
} RushLens;

static float rush_unit(float x) { return fminf(1,fmaxf(0,x)); }
static float rush_dist(RushPoint a, RushPoint b) {
    float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
    return sqrtf(x*x+y*y+z*z);
}
static float rush_blend(float a,float b,float dt,float tau) {
    return a+(b-a)*(1-expf(-dt/tau));
}
static void rush_sample(RushLens *s,unsigned id,unsigned team,RushPoint p,float hp,uint64_t now) {
    if (id>=4 || !isfinite(hp) || !(fabsf(p.x)+fabsf(p.y)+fabsf(p.z)<1e6f)) return;
    RushSubject *a=&s->actors[id];
    float speed=0;
    if (a->stamp && now-a->stamp<160) {
        float d=rush_dist(a->pos,p);
        if (id==0) {
            float dt=(float)(now-a->stamp)*.001f;
            if (d>300 && dt<.075f) s->warp=now;
            if (dt>0) speed=rush_blend(a->speed,d/dt,dt,.065f);
            else speed=a->speed;
        }
        float damage=a->hp-hp;
        if (damage>0 && (id==0 || (team!=s->actors[0].team &&
            rush_dist(p,s->actors[0].pos)<620)) && (!s->hit || now-s->hit>=145)) {
            s->power=.28f+.72f*rush_unit(damage/2500);
            s->hit=now;
        }
    }
    *a=(RushSubject){p,now,hp,speed,team};
}
/* Measure a fighter in the native camera basis. The pad limits the
 * adjustment to the outer part of the frame. Never track a target behind
 * the camera or steer toward a different opponent in a crowded fight. */
typedef struct {float low,high,width;} RushBounds;
static void rush_include(RushBounds *b,RushPoint pos,RushPoint eye,
                         float ux,float uy,float pitch,float half,float vertical) {
    float x=pos.x-eye.x,y=pos.y-eye.y,forward=x*ux+y*uy;
    if (forward<=45) return;
    float lateral=fabsf(x*uy-y*ux);
    if (lateral>forward*1.8f) return;
    float top=atan2f(pos.z+185-eye.z,forward)-pitch;
    float bottom=atan2f(pos.z+20-eye.z,forward)-pitch;
    b->high=fmaxf(b->high,top-vertical*.84f);
    b->low=fmaxf(b->low,-bottom-vertical*.89f);
    b->width=fmaxf(b->width,atan2f(lateral+50,forward)-half*.86f);
}
/* The native solver owns the eye, collision tests, roll and lock target.
 * Rotate only the line of sight. The caller supplies a fresh pose each tick. */
static int rush_frame(RushLens *s,uint64_t now,int free_view,int attack,int stopped,
                      RushPoint eye,RushPoint *aim,float *fov) {
    RushSubject *me=&s->actors[0];
    if (!me->stamp || now-me->stamp>170 || me->hp<=0 || !(*fov>20 && *fov<110)) return 0;
    float dx=aim->x-eye.x,dy=aim->y-eye.y,flat=hypotf(dx,dy),len=rush_dist(eye,*aim);
    if (!(flat>10 && len>40 && len<10000)) return 0;
    float dt=fminf(.0667f,(float)(now-s->frame)*.001f);
    if (!s->frame || now-s->frame>200) {
        s->side=s->tilt=s->zoom=s->crowd=s->drive=s->lift=s->pad=0;
        dt=.03333f;
    }
    s->frame=now;
    if (stopped && !s->frozen) s->freeze=now;
    s->frozen=stopped;
    float proximity=0,group=0;
    for (int i=1;i<4;i++) {
        RushSubject *b=&s->actors[i];
        /* Frozen opponents stop issuing life updates. Keep their last
           position only if it was current when this freeze began. */
        int held=stopped && b->stamp+180>=s->freeze && now-b->stamp<12000;
        if (!b->stamp || (!held && now-b->stamp>180) || b->hp<=0) continue;
        float d=rush_dist(me->pos,b->pos);
        group+=rush_unit((850-d)/430);
        if (me->team!=b->team) proximity=fmaxf(proximity,rush_unit((550-d)/310));
    }
    float crowd=rush_unit((group-1)*.85f);
    s->crowd=rush_blend(s->crowd,crowd,dt,crowd>s->crowd?.10f:.32f);
    float dash=rush_unit((me->speed-690)/780);
    s->drive=rush_blend(s->drive,dash,dt,dash>s->drive?.065f:.21f);
    float warp=s->warp ? rush_unit(1-(float)(now-s->warp)/360) : 0;
    float freeze=stopped ? rush_unit(1-(float)(now-s->freeze)/720) : 0;
    float calm=1-s->crowd;
    float close=proximity*calm*(1-s->drive);
    RushPoint torso=me->pos;
    torso.z+=110;
    float wall=rush_unit((310-rush_dist(eye,torso))/150);
    RushBounds edges={0};
    float pitch=atan2f(aim->z-eye.z,flat),half=*fov*.00872664626f;
    /* The game uses a horizontal field of view on a 16:9 playfield. */
    float vertical=atanf(tanf(half)*(9.0f/16.0f));
    rush_include(&edges,me->pos,eye,dx/flat,dy/flat,pitch,half,vertical);
    int pair=s->locked && !free_view;
    if (pair)
        rush_include(&edges,s->opponent,eye,dx/flat,dy/flat,pitch,half,vertical);
    float spill=fmaxf(edges.width,fmaxf(edges.low,edges.high));
    float pad=(pair?14:8)*rush_unit(spill/.20f);
    /* Push out quickly on a crossing or launch. Let the extra room decay
     * slowly so alternating hits don't pump the zoom. */
    s->pad=rush_blend(s->pad,pad,dt,pad>s->pad?.055f:.26f);
    float lift=fmaxf(-.13f,fminf(.13f,(edges.high-edges.low)*.54f));
    if (free_view) lift*=.32f;
    s->lift=rush_blend(s->lift,lift,dt,.090f);
    float zoom=1+6*s->crowd+5*s->drive+5*warp+6*wall
              +s->pad-(3.0f*close+attack*proximity+2*freeze)*(1-wall)*rush_unit(1-s->pad/8);
    s->zoom=rush_blend(s->zoom,fminf(pair?17:13,zoom),dt,zoom>s->zoom?.075f:.195f);
    float age=s->hit ? (float)(now-s->hit)*.001f : 1;
    float hit=s->power*rush_unit(1-age/.145f);
    *fov=fminf(105,fmaxf(24,*fov+s->zoom-.85f*hit*(1-wall)));
    /* Offset free view toward the right shoulder. Raise the horizon in
       close combat and pitch down a little in a crowd. No lateral eye move. */
    s->side=rush_blend(s->side,free_view?.058f*calm*(1-wall):0,dt,.12f);
    s->tilt=rush_blend(s->tilt,.023f*close-.030f*s->crowd+.058f*freeze,dt,.12f);
    float side=s->side*len/flat;
    aim->x-=dy*side;
    aim->y+=dx*side;
    aim->z+=len*(s->tilt+s->lift+.002f*hit*cosf(46*age));
    return 1;
}
