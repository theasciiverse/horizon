#include <SDL2/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdint.h>

#define W 1280
#define H 720

typedef struct { float x,y,z; } V3;

static inline V3 v3(float x,float y,float z){V3 v={x,y,z};return v;}
static inline V3 add(V3 a,V3 b){return v3(a.x+b.x,a.y+b.y,a.z+b.z);}
static inline V3 sub(V3 a,V3 b){return v3(a.x-b.x,a.y-b.y,a.z-b.z);}
static inline V3 mul(V3 a,float s){return v3(a.x*s,a.y*s,a.z*s);}
static inline float dot(V3 a,V3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static inline float len(V3 a){return sqrtf(dot(a,a));}
static inline V3 norm(V3 a){float l=len(a); return mul(a,1.0f/l);}
static inline V3 cross(V3 a,V3 b){
    return v3(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x);
}

static float RS=1.0f;
static float EH=1.1f;
static float DIN=2.5f;
static float DOUT=8.0f;

static inline float fractf(float x){ return x-floorf(x); }

static V3 sky(V3 d){
    float t=0.5f*(d.y+1.0f);
    V3 c=v3(0.01f+0.04f*t,0.01f+0.02f*t,0.04f+0.08f*t);

    float h=sinf(d.x*91+d.y*37+d.z*53)*43758.5f;
    h=fractf(h);
    if(h>0.9985f) return v3(4,4,4);
    if(h>0.997f) return v3(1.5f,1.5f,2.5f);

    return c;
}

static V3 disk(float r,float phi){
    float t=(r-DIN)/(DOUT-DIN);
    if(t<0)t=0;
    if(t>1)t=1;

    V3 hot=v3(6.0f,5.0f,4.0f);
    V3 cool=v3(1.5f,0.25f,0.05f);

    V3 c=v3(
        hot.x*(1-t)+cool.x*t,
        hot.y*(1-t)+cool.y*t,
        hot.z*(1-t)+cool.z*t
    );

    float spiral=0.65f+0.35f*sinf(phi*10+r*3);
    return mul(c,spiral);
}

static V3 trace(V3 pos,V3 dir){

    float py=pos.y;
    V3 prev=pos;

    for(int i=0;i<320;i++){

        float r=len(pos);

        if(r<EH) return v3(0,0,0);

        if(r>60) return sky(dir);

        float r3=r*r*r;
        V3 accel=mul(pos,-1.5f*RS/r3);

        dir=norm(add(dir,mul(accel,0.12f)));

        prev=pos;
        py=pos.y;

        pos=add(pos,mul(dir,0.12f));

        if(py*pos.y<0.0f){

            float t=py/(py-pos.y);

            V3 hit=add(prev,mul(sub(pos,prev),t));

            float rr=sqrtf(hit.x*hit.x+hit.z*hit.z);

            if(rr>=DIN && rr<=DOUT){

                float phi=atan2f(hit.z,hit.x);

                float doppler=0.7f+0.8f*(dir.x*hit.z-dir.z*hit.x)/rr;

                if(doppler<0.3f)doppler=0.3f;

                return mul(disk(rr,phi),doppler);
            }
        }
    }

    return v3(0,0,0);
}

int main(){

    SDL_Init(SDL_INIT_VIDEO);

    SDL_Window *win=SDL_CreateWindow(
        "CPU Black Hole",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        W,H,0);

    SDL_Renderer *ren=SDL_CreateRenderer(win,-1,SDL_RENDERER_ACCELERATED);

    SDL_Texture *tex=SDL_CreateTexture(
        ren,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING,
        W,H);

    uint32_t *pixels=(uint32_t*)malloc(W*H*4);

    float angle=0;

    int running=1;

    while(running){

        SDL_Event e;
        while(SDL_PollEvent(&e)){
            if(e.type==SDL_QUIT) running=0;
        }

        V3 cam=v3(10*cosf(angle),1.8f,10*sinf(angle));

        V3 fwd=norm(mul(cam,-1));
        V3 right=norm(cross(fwd,v3(0,1,0)));
        V3 up=cross(right,fwd);

        float fov=1.0f;

        for(int y=0;y<H;y++){

            for(int x=0;x<W;x++){

                float u=(2.0f*x-W)/(float)H;
                float v=(H-2.0f*y)/(float)H;

                V3 dir=norm(add(add(
                    mul(right,u*fov),
                    mul(up,v*fov)),
                    fwd));

                V3 c=trace(cam,dir);

                c.x=c.x/(1+c.x);
                c.y=c.y/(1+c.y);
                c.z=c.z/(1+c.z);

                c.x=powf(c.x,1.0f/2.2f);
                c.y=powf(c.y,1.0f/2.2f);
                c.z=powf(c.z,1.0f/2.2f);

                int r=(int)(255*c.x);
                int g=(int)(255*c.y);
                int b=(int)(255*c.z);

                if(r>255)r=255;
                if(g>255)g=255;
                if(b>255)b=255;

                pixels[y*W+x]=
                    (255<<24)|(r<<16)|(g<<8)|b;
            }
        }

        SDL_UpdateTexture(tex,NULL,pixels,W*4);

        SDL_RenderClear(ren);
        SDL_RenderCopy(ren,tex,NULL,NULL);
        SDL_RenderPresent(ren);

        angle+=0.01f;
    }

    free(pixels);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();

    return 0;
}
