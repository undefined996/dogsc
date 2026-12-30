#pragma once
#include <math.h>

typedef struct { int x,y,w,h; } Crop;
static double clamp(double v,double hi){return fmin(hi,fmax(0,v));}
static Crop camera(int w,int h,int cx,int cy,double age){
    double t=clamp(fmin(age/300,(2100-age)/500),1);
    double scale=1+0.55*t*t*(3-2*t);
    int cw=lround(w/scale),ch=lround(h/scale);
    return (Crop){(int)clamp(cx-cw/2,w-cw),(int)clamp(cy-ch/2,h-ch),cw,ch};
}
