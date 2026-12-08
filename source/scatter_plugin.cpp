#include "ae_abi.h"
#include "scatter_core.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <new>
#include <windows.h>
#include <string>

namespace {
enum Param {INPUT,TYPE,CENTER,DENSITY,LENGTH,SHARPNESS,CORE,SPEED,EVOLUTION,ROTATION,SEED,BRIGHTNESS,COLOR,CHROMA,GLOW,GLOW_RADIUS,OPACITY,OUTPUT,QUALITY,COUNT};
constexpr int version=(1<<19)|(3<<11)|(3<<9)|4;
constexpr int flags=PF_OutFlag_NON_PARAM_VARY|PF_OutFlag_DEEP_COLOR_AWARE;
// Match the PiPL on both old and new hosts. The renderer can still use its own
// CPU workers. It does not advertise host-level multi-frame rendering.
constexpr int flags2=PF_OutFlag2_SUPPORTS_SMART_RENDER|PF_OutFlag2_FLOAT_COLOR_AWARE|PF_OutFlag2_REVEALS_ZERO_ALPHA;

std::string localized(const char*utf8){
    int n=MultiByteToWideChar(CP_UTF8,0,utf8,-1,nullptr,0);if(n<1)return utf8;
    std::wstring wide(n,L'\0');MultiByteToWideChar(CP_UTF8,0,utf8,-1,wide.data(),n);
    int m=WideCharToMultiByte(CP_ACP,0,wide.data(),-1,nullptr,0,nullptr,nullptr);
    if(m<1)return utf8;std::string out(m,'\0');
    WideCharToMultiByte(CP_ACP,0,wide.data(),-1,out.data(),m,nullptr,nullptr);out.resize(m-1);return out;
}
void init(PF_ParamDef&p,int id,int type,const char*name){p={};p.uu.id=id;p.param_type=type;std::snprintf(p.name_do_not_use_directly,32,"%s",localized(name).c_str());}
PF_Err add_float(PF_InData*in,int id,const char*name,float d,float lo,float hi,float slo,float shi){
    PF_ParamDef p;init(p,id,PF_Param_FLOAT_SLIDER,name);auto&f=p.u.fs_d;
    f.value=f.dephault=d;f.valid_min=lo;f.valid_max=hi;f.slider_min=slo;f.slider_max=shi;f.precision=2;
    return in->inter.add_param(in->effect_ref,-1,&p);
}
PF_Err add_popup(PF_InData*in,int id,const char*name,int value,int count,const char*choices){
    std::string labels=localized(choices);
    PF_ParamDef p;init(p,id,PF_Param_POPUP,name);p.u.pd.value=p.u.pd.dephault=value;p.u.pd.num_choices=count;p.u.pd.u.namesptr=labels.c_str();
    return in->inter.add_param(in->effect_ref,-1,&p);
}
PF_Err setup(PF_InData*in,PF_OutData*out){
    PF_Err e;
    #define CHECK(x) do{e=(x);if(e)return e;}while(0)
    CHECK(add_popup(in,TYPE,"散射类型",1,3,"断续散射|星芒光束|旋涡散射"));
    PF_ParamDef p;init(p,CENTER,PF_Param_POINT,"光源中心");p.u.td.x_dephault=p.u.td.y_dephault=50*65536;p.u.td.restrict_bounds=0;
    CHECK(in->inter.add_param(in->effect_ref,-1,&p));
    CHECK(add_float(in,DENSITY,"光束密度",100,4,160,4,160));
    CHECK(add_float(in,LENGTH,"光束长度",82,1,100,1,100));
    CHECK(add_float(in,SHARPNESS,"光束锐度",64,0,100,0,100));
    CHECK(add_float(in,CORE,"中心空洞 (%)",1,0,80,0,40));
    CHECK(add_float(in,SPEED,"扩散速度",.55f,-10,10,-3,3));
    CHECK(add_float(in,EVOLUTION,"纹理演化",0,-100000,100000,0,360));
    CHECK(add_float(in,ROTATION,"整体旋转",0,-100000,100000,-180,180));
    CHECK(add_float(in,SEED,"随机种子",7,0,100000,0,100));
    CHECK(add_float(in,BRIGHTNESS,"光照强度",1.4f,0,20,0,5));
    init(p,COLOR,PF_Param_COLOR,"光束颜色");p.u.cd.value=p.u.cd.dephault={255,255,255,255};
    CHECK(in->inter.add_param(in->effect_ref,-1,&p));
    CHECK(add_float(in,CHROMA,"色散强度",0,0,100,0,100));
    CHECK(add_float(in,GLOW,"辉光强度",.8f,0,8,0,4));
    CHECK(add_float(in,GLOW_RADIUS,"辉光半径 (1080p)",90,0,1000,0,400));
    CHECK(add_float(in,OPACITY,"效果不透明度 (%)",100,0,100,0,100));
    CHECK(add_popup(in,OUTPUT,"背景模式",1,2,"透明背景|黑色背景"));
    CHECK(add_popup(in,QUALITY,"渲染质量",2,3,"草稿|标准|精细"));
    #undef CHECK
    out->num_params=COUNT;return 0;
}
scatter::Options read(PF_InData*in,PF_ParamDef*const*p){
    auto f=[&](int i){return float(p[i]->u.fs_d.value);};scatter::Options o;
    o.type=p[TYPE]->u.pd.value-1;o.seed=int(f(SEED));o.quality=p[QUALITY]->u.pd.value-1;
    o.transparent=p[OUTPUT]->u.pd.value==1;
    float sx=in->downsample_x.den?float(in->downsample_x.num)/in->downsample_x.den:1;
    float sy=in->downsample_y.den?float(in->downsample_y.num)/in->downsample_y.den:1;
    o.center_x=float(p[CENTER]->u.td.x_value)/65536.f/std::max(1.f,in->width*sx);
    o.center_y=float(p[CENTER]->u.td.y_value)/65536.f/std::max(1.f,in->height*sy);
    o.density=f(DENSITY);o.length=f(LENGTH);o.sharpness=f(SHARPNESS);o.core=f(CORE);
    o.speed=f(SPEED);o.evolution=f(EVOLUTION);o.rotation=f(ROTATION);o.brightness=f(BRIGHTNESS);
    o.color_r=p[COLOR]->u.cd.value.red/255.f;o.color_g=p[COLOR]->u.cd.value.green/255.f;o.color_b=p[COLOR]->u.cd.value.blue/255.f;
    o.chroma=f(CHROMA);o.glow=f(GLOW);o.glow_radius=f(GLOW_RADIUS);o.opacity=f(OPACITY)/100.f;
    o.seconds=in->time_scale?float(in->current_time)/in->time_scale:0;
    return scatter::sanitize(o);
}
float tone(float v){return 1.f-std::exp(-std::max(0.f,v));}
PF_Err render(PF_InData*in,PF_EffectWorld*out,const scatter::Options&o,int depth,int left=0,int top=0){
    if(!out||!out->data||out->width<1||out->height<1)return 0;
    float sx=in->downsample_x.den?float(in->downsample_x.num)/in->downsample_x.den:1;
    float sy=in->downsample_y.den?float(in->downsample_y.num)/in->downsample_y.den:1;
    int w=std::max(1,int(std::ceil(in->width*sx))),h=std::max(1,int(std::ceil(in->height*sy)));
    if(w>16384||h>16384||uint64_t(w)*h>67108864)return 4;
    if(in->inter.abort){auto e=in->inter.abort(in->effect_ref);if(e)return e;}
    auto image=scatter::render(w,h,o);
    for(int y=0;y<out->height;y++){
        if(y%64==0&&in->inter.abort){auto e=in->inter.abort(in->effect_ref);if(e)return e;}
        auto row=reinterpret_cast<uint8_t*>(out->data)+ptrdiff_t(y)*out->rowbytes;
        for(int x=0;x<out->width;x++){
            int xx=x+left,yy=y+top;scatter::RGB c;
            if(xx>=0&&xx<w&&yy>=0&&yy<h)c=image[size_t(yy)*w+xx];
            float a;
            if(depth!=32){c.r=tone(c.r);c.g=tone(c.g);c.b=tone(c.b);}
            a=o.transparent?std::clamp(std::max({c.r,c.g,c.b}),0.f,1.f):1;
            if(depth==32){auto*p=reinterpret_cast<float*>(row)+x*4;p[0]=a;p[1]=c.r;p[2]=c.g;p[3]=c.b;}
            else if(depth==16){auto*p=reinterpret_cast<uint16_t*>(row)+x*4;p[0]=uint16_t(std::lround(a*32768));p[1]=uint16_t(std::lround(c.r*32768));p[2]=uint16_t(std::lround(c.g*32768));p[3]=uint16_t(std::lround(c.b*32768));}
            else {auto*p=row+x*4;p[0]=uint8_t(std::lround(a*255));p[1]=uint8_t(std::lround(c.r*255));p[2]=uint8_t(std::lround(c.g*255));p[3]=uint8_t(std::lround(c.b*255));}
        }
    }
    return 0;
}
}

extern "C" __declspec(dllexport) PF_Err EffectMain(PF_Cmd cmd,PF_InData*in,PF_OutData*out,PF_ParamDef**params,PF_LayerDef*output,void*extra){
    try {
        switch(cmd){
        case PF_Cmd_ABOUT: std::snprintf(out->return_msg,256,"%s",localized("散射光 Scatter Light 1.0.3\rAE CC 2019 兼容版\rCPU 多线程，8/16/32 位，无外部特效依赖。").c_str());return 0;
        case PF_Cmd_GLOBAL_SETUP:out->my_version=version;out->out_flags=flags;out->out_flags2=flags2;return 0;
        case PF_Cmd_PARAMS_SETUP:return setup(in,out);
        case PF_Cmd_RENDER:return render(in,output,read(in,params),(output->world_flags&PF_WorldFlag_DEEP)?16:8);
        case PF_Cmd_SMART_PRE_RENDER:{
            auto*x=static_cast<PF_PreRenderExtra*>(extra);if(!x||!x->input||!x->output)return PF_Err_BAD_CALLBACK_PARAM;
            // Generator: result does not depend on the source image.
            float sx=in->downsample_x.den?float(in->downsample_x.num)/in->downsample_x.den:1;
            float sy=in->downsample_y.den?float(in->downsample_y.num)/in->downsample_y.den:1;
            // Content bounds are independent of AE's current request. The actual result
            // must be clipped to that request, including bounds-only (empty) requests.
            const PF_LRect bounds{0,0,int(std::ceil(in->width*sx)),int(std::ceil(in->height*sy))};
            const auto&request=x->input->output_request.rect;
            PF_LRect result{std::max(bounds.left,request.left),std::max(bounds.top,request.top),
                std::min(bounds.right,request.right),std::min(bounds.bottom,request.bottom)};
            if(result.left>=result.right || result.top>=result.bottom)result={0,0,0,0};
            x->output->max_result_rect=bounds;
            x->output->result_rect=result;
            return 0;
        }
        case PF_Cmd_SMART_RENDER:{
            auto*x=static_cast<PF_SmartRenderExtra*>(extra);if(!x||!x->input||!x->cb)return PF_Err_BAD_CALLBACK_PARAM;
            PF_ParamDef defs[COUNT]{};PF_ParamDef*p[COUNT]{};int checked=0;PF_Err err=0;
            for(int i=1;i<COUNT;i++){
                err=in->inter.checkout_param(in->effect_ref,i,in->current_time,in->time_step,in->time_scale,&defs[i]);
                if(err)break;p[i]=&defs[i];checked=i;
            }
            scatter::Options o;if(!err)o=read(in,p);
            for(int i=1;i<=checked;i++){auto e=in->inter.checkin_param(in->effect_ref,&defs[i]);if(!err)err=e;}
            if(err)return err;
            PF_EffectWorld*world=nullptr;err=x->cb->checkout_output(in->effect_ref,&world);if(err)return err;
            if(!world)return 0;
            int depth=x->input->bitdepth;
            if(depth!=8&&depth!=16&&depth!=32)return PF_Err_BAD_CALLBACK_PARAM;
            // AE clips the requested rect to result_rect when checking out the output.
            // Overscan requests may have negative origins even when the actual buffer starts at zero.
            return render(in,world,o,depth,std::max(0,x->input->output_request.rect.left),std::max(0,x->input->output_request.rect.top));
        }
        default:return 0;
        }
    }catch(const std::bad_alloc&){if(out)std::snprintf(out->return_msg,256,"Scatter Light: insufficient memory for this frame.");return 4;}
     catch(...){if(out)std::snprintf(out->return_msg,256,"Scatter Light: invalid frame or rendering error.");return PF_Err_BAD_CALLBACK_PARAM;}
}

// The preview/testing entry point invokes the exact same standalone renderer as AE.
extern "C" __declspec(dllexport) int ScatterLight_TestRender(int w,int h,const scatter::Options*o,float*rgba){
    if(!o||!rgba)return 1;
    try{auto settings=scatter::sanitize(*o);auto im=scatter::render(w,h,settings);
        for(size_t i=0;i<im.size();i++){rgba[i*4]=im[i].r;rgba[i*4+1]=im[i].g;rgba[i*4+2]=im[i].b;rgba[i*4+3]=settings.transparent?std::clamp(std::max({im[i].r,im[i].g,im[i].b}),0.f,1.f):1;}
        return 0;
    }catch(...){return 1;}
}
