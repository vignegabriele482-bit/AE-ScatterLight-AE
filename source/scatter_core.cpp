#include "scatter_core.h"
#include <algorithm>
#include <cmath>
#include <thread>
#include <stdexcept>

namespace scatter {
static float bounded(float x,float lo,float hi,float fallback=0) {
    return std::isfinite(x)?std::clamp(x,lo,hi):fallback;
}
Options sanitize(Options o) {
    o.type=std::clamp(o.type,0,2);o.quality=std::clamp(o.quality,0,2);
    o.transparent=o.transparent?1:0;
    o.center_x=bounded(o.center_x,-6,6,.5f);o.center_y=bounded(o.center_y,-6,6,.5f);
    o.density=bounded(o.density,4,160,100);o.length=bounded(o.length,1,100,82);
    o.sharpness=bounded(o.sharpness,0,100,64);o.core=bounded(o.core,0,80,1);
    o.speed=bounded(o.speed,-10,10,.55f);o.evolution=bounded(o.evolution,-100000,100000);
    o.rotation=bounded(o.rotation,-100000,100000);o.brightness=bounded(o.brightness,0,20,1.4f);
    o.color_r=bounded(o.color_r,0,1,1);o.color_g=bounded(o.color_g,0,1,1);o.color_b=bounded(o.color_b,0,1,1);
    o.chroma=bounded(o.chroma,0,100);o.glow=bounded(o.glow,0,8,.8f);
    o.glow_radius=bounded(o.glow_radius,0,1000,90);o.opacity=bounded(o.opacity,0,1,1);
    o.seconds=bounded(o.seconds,-100000,100000);
    return o;
}
static uint32_t hash(uint32_t x) {x^=x>>16;x*=0x7feb352dU;x^=x>>15;x*=0x846ca68bU;x^=x>>16;return x;}
static int wrap(int x,int n) {int r=x%n;return r<0?r+n:r;}
static float random2(int x,int y,int period,uint32_t seed) {
    return (hash(uint32_t(wrap(x,period))*0x9e3779b9U ^ uint32_t(y)*0x85ebca6bU ^ seed)>>8)*(1.f/16777215.f);
}
static float mix(float a,float b,float t){return a+(b-a)*t;}
static float smooth(float a,float b,float x){float t=std::clamp((x-a)/(b-a),0.f,1.f);return t*t*(3-2*t);}
static float noise(float u,float v,int period,uint32_t seed) {
    int x=int(std::floor(u)),y=int(std::floor(v));
    float fx=u-x,fy=v-y;fx=fx*fx*(3-2*fx);fy=fy*fy*(3-2*fy);
    return mix(mix(random2(x,y,period,seed),random2(x+1,y,period,seed),fx),
               mix(random2(x,y+1,period,seed),random2(x+1,y+1,period,seed),fx),fy);
}
static float field(float theta,float radius,const Options&o,float channel_offset) {
    constexpr float tau=6.28318530718f;
    int period=int(std::round(o.density));
    float angular=theta/tau+o.rotation/360.f;
    if(o.type==2)angular+=.12f*std::log(radius+.04f)+o.seconds*o.speed*.025f;
    float u=angular*period+channel_offset;
    float freq=1.5f+(100-o.length)*.055f;
    float v=std::log(radius+.035f)*freq-o.seconds*o.speed+o.evolution/90.f;
    float n=.66f*noise(u,v,period,uint32_t(o.seed))
           +.24f*noise(u*2,v*2,period*2,uint32_t(o.seed)+117)
           +.10f*noise(u*4,v*4,period*4,uint32_t(o.seed)+419);
    if(o.quality==2)n=.96f*n+.04f*noise(u*8,v*8,period*8,uint32_t(o.seed)+707);
    if(o.type==1) {
        float stripe=noise(u,1.37f,period,uint32_t(o.seed)+801);
        n=.72f*stripe+.28f*n;
    }
    float threshold=.49f+o.sharpness*.0022f;
    float value=std::max(0.f,(n-threshold)/(1-threshold));
    value=value*value*(3-2*std::min(value,1.f));
    float center=smooth(o.core/100.f,o.core/100.f+.10f,radius);
    return value*center*(.9f+std::sqrt(radius+.001f)*.65f)*12.f*o.brightness;
}
template<class F> static void rows(int height,F fn) {
    int n=std::clamp(int(std::thread::hardware_concurrency()),1,12);
    if(height<128)n=1;
    std::vector<std::thread> ts;
    try {
        for(int k=1;k<n;k++)ts.emplace_back([&,k]{for(int y=k;y<height;y+=n)fn(y);});
        for(int y=0;y<height;y+=n)fn(y);
    } catch(...) {for(auto&t:ts)if(t.joinable())t.join();throw;}
    for(auto&t:ts)t.join();
}
static RGB sample(const std::vector<RGB>&a,int w,int h,float x,float y) {
    x=std::clamp(x,0.f,float(w-1));y=std::clamp(y,0.f,float(h-1));
    int x0=int(x),y0=int(y),x1=std::min(x0+1,w-1),y1=std::min(y0+1,h-1);
    float tx=x-x0,ty=y-y0;RGB z;
    for(int c=0;c<3;c++)((&z.r)[c])=mix(mix((&a[y0*w+x0].r)[c],(&a[y0*w+x1].r)[c],tx),mix((&a[y1*w+x0].r)[c],(&a[y1*w+x1].r)[c],tx),ty);
    return z;
}
static void blur(std::vector<RGB>&a,int w,int h,int radius) {
    if(radius<1)return;radius=std::min(radius,512);
    std::vector<RGB>b(a.size());
    rows(h,[&](int y){
        RGB sum;
        for(int x=-radius;x<=radius;x++){auto&p=a[y*w+std::clamp(x,0,w-1)];sum.r+=p.r;sum.g+=p.g;sum.b+=p.b;}
        float div=1.f/(radius*2+1);
        for(int x=0;x<w;x++){
            b[y*w+x]={sum.r*div,sum.g*div,sum.b*div};
            auto&old=a[y*w+std::clamp(x-radius,0,w-1)];auto&next=a[y*w+std::clamp(x+radius+1,0,w-1)];
            sum.r+=next.r-old.r;sum.g+=next.g-old.g;sum.b+=next.b-old.b;
        }
    });
    for(int x=0;x<w;x++){
        RGB sum;
        for(int y=-radius;y<=radius;y++){auto&p=b[std::clamp(y,0,h-1)*w+x];sum.r+=p.r;sum.g+=p.g;sum.b+=p.b;}
        float div=1.f/(radius*2+1);
        for(int y=0;y<h;y++){
            a[y*w+x]={sum.r*div,sum.g*div,sum.b*div};
            auto&old=b[std::clamp(y-radius,0,h-1)*w+x];auto&next=b[std::clamp(y+radius+1,0,h-1)*w+x];
            sum.r+=next.r-old.r;sum.g+=next.g-old.g;sum.b+=next.b-old.b;
        }
    }
}
std::vector<RGB> render(int width,int height,const Options&options) {
    if(width<1||height<1||width>16384||height>16384||uint64_t(width)*height>67108864)throw std::runtime_error("Unsupported frame dimensions");
    Options o=sanitize(options);
    int step=o.quality==0?2:1,w=(width+step-1)/step,h=(height+step-1)/step;
    std::vector<RGB>a(size_t(w)*h);
    float norm=2.f/std::min(width,height);
    rows(h,[&](int y){for(int x=0;x<w;x++){
        float px=(x*step+.5f-o.center_x*width)*norm,py=(y*step+.5f-o.center_y*height)*norm;
        float radius=std::sqrt(px*px+py*py),theta=std::atan2(py,px);
        float shift=o.chroma*.003f*(.3f+radius);
        float g=field(theta,radius,o,0);
        a[y*w+x]={o.color_r*(shift==0?g:field(theta,radius,o,-shift)),o.color_g*g,o.color_b*(shift==0?g:field(theta,radius,o,shift))};
    }});
    int gw=std::max(1,(w+3)/4),gh=std::max(1,(h+3)/4);
    std::vector<RGB>glow;
    if(o.glow>0 && o.glow_radius>0){
        glow.resize(size_t(gw)*gh);
        for(int y=0;y<gh;y++)for(int x=0;x<gw;x++){
            RGB s;int count=0;
            for(int j=0;j<4;j++)for(int i=0;i<4;i++)if(x*4+i<w&&y*4+j<h){auto&p=a[(y*4+j)*w+x*4+i];s.r+=p.r;s.g+=p.g;s.b+=p.b;count++;}
            glow[y*gw+x]={s.r/count,s.g/count,s.b/count};
        }
        int r=std::max(1,int(o.glow_radius*std::min(width,height)/1080.f/(step*4)*.45f));
        blur(glow,gw,gh,r);blur(glow,gw,gh,r);
    }
    std::vector<RGB>out(size_t(width)*height);
    rows(height,[&](int y){for(int x=0;x<width;x++){
        RGB p=sample(a,w,h,(x+.5f)/step-.5f,(y+.5f)/step-.5f);
        if(!glow.empty()){
            RGB g=sample(glow,gw,gh,(x+.5f)/(step*4)-.5f,(y+.5f)/(step*4)-.5f);
            p.r+=g.r*o.glow;p.g+=g.g*o.glow;p.b+=g.b*o.glow;
        }
        p.r=bounded(p.r,0,64)*o.opacity;p.g=bounded(p.g,0,64)*o.opacity;p.b=bounded(p.b,0,64)*o.opacity;
        out[size_t(y)*width+x]=p;
    }});
    return out;
}
}
