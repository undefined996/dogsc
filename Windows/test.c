#include "camera.h"
#include <assert.h>
int main(void){
    for(int i=0;i<=2400;i++){
        for(int x=0;x<=1920;x+=40){
            Crop c=camera(1920,1080,x,1080-x/2,i);
            assert(c.x>=0 && c.y>=0 && c.x+c.w<=1920 && c.y+c.h<=1080);
            assert(x>=c.x && x<=c.x+c.w);
            if(i==0 || i>=2100)assert(c.w==1920 && c.h==1080);
            if(i==350)assert(c.w==1239);
        }
    }
}
