// Minimal host callback harness. Tests actual exported AE entry points, not just the renderer.
#include "ae_abi.h"
#include <windows.h>
#include <array>
#include <vector>
#include <cassert>
#include <cstring>
#include <iostream>
#include <cmath>
static std::array<PF_ParamDef,32> params;
static int n=1,checkouts=0,checkins=0;
static PF_EffectWorld world{};
static PF_Err add(PF_ProgPtr,int,PF_ParamDef*p){assert(p->uu.id==n);params[n++]=*p;return 0;}
static PF_Err checkout(PF_ProgPtr,int i,int,int,unsigned,PF_ParamDef*p){*p=params[i];checkouts++;return 0;}
static PF_Err checkin(PF_ProgPtr,PF_ParamDef*){checkins++;return 0;}
static PF_Err get_output(PF_ProgPtr,PF_EffectWorld**p){*p=&world;return 0;}
static PF_Err cancel(PF_ProgPtr){return 77;}
using Entry=PF_Err(*)(PF_Cmd,PF_InData*,PF_OutData*,PF_ParamDef**,PF_LayerDef*,void*);
int main(int argc,char**argv){
    if(argc<2)return 2;
    auto dll=LoadLibraryA(argv[1]);if(!dll){std::cerr<<"LoadLibrary error "<<GetLastError();return 3;}
    auto run=reinterpret_cast<Entry>(GetProcAddress(dll,"EffectMain"));assert(run);
    // The case-sensitive resource name must be the AE-standard PiPL.
    auto resource=FindResourceA(dll,MAKEINTRESOURCEA(16000),"PiPL");
    if(!resource)resource=FindResourceA(dll,MAKEINTRESOURCEA(16000),"PIPL");
    assert(resource && SizeofResource(dll,resource)>100);
    const auto* resource_bytes=static_cast<const uint8_t*>(LockResource(LoadResource(dll,resource)));
    const size_t resource_size=SizeofResource(dll,resource);
    auto tag_value=[&](const char* reversed_tag){
        for(size_t i=10;i+20<=resource_size;){
            uint32_t size=0;std::memcpy(&size,resource_bytes+i+12,4);
            assert(size<=resource_size-i-16);
            if(std::memcmp(resource_bytes+i+4,reversed_tag,4)==0){
                assert(size==4);uint32_t value;std::memcpy(&value,resource_bytes+i+16,4);return value;
            }
            i+=16+size;
        }
        std::abort();
    };
    assert(tag_value("RVSe")==((16u<<16)|13u));
    PF_InData in{};PF_OutData out{};
    in.width=96;in.height=64;in.time_scale=24;in.time_step=1;
    in.downsample_x={1,1};in.downsample_y={1,1};
    in.inter.add_param=add;in.inter.checkout_param=checkout;in.inter.checkin_param=checkin;
    for(short host_minor:{16,17,18,24,27,29}){
        in.version={13,host_minor};
        assert(run(PF_Cmd_GLOBAL_SETUP,&in,&out,nullptr,nullptr,nullptr)==0);
        assert(uint32_t(out.my_version)==tag_value("REVe"));
        assert(uint32_t(out.out_flags)==tag_value("OLGe"));
        assert(uint32_t(out.out_flags2)==tag_value("2LGe"));
        assert(out.out_flags2&PF_OutFlag2_FLOAT_COLOR_AWARE);
        assert(!(out.out_flags2&(PF_OutFlag2_SUPPORTS_THREADED_RENDERING|PF_OutFlag2_SUPPORTS_GET_FLATTENED_SEQUENCE_DATA)));
    }
    in.version={13,16};
    assert(run(PF_Cmd_PARAMS_SETUP,&in,&out,nullptr,nullptr,nullptr)==0);
    assert(n==19 && out.num_params==19);
    params[2].u.td.x_value=48*65536;params[2].u.td.y_value=32*65536;
    std::array<PF_ParamDef*,32> pp{};for(int i=0;i<n;i++)pp[i]=&params[i];
    int nonzero=0;
    for(int bits:{8,16}){
        int bpp=bits==16?8:4,stride=in.width*bpp+16;
        std::vector<unsigned char> bytes(stride*in.height,0xCD);
        world={};world.width=in.width;world.height=in.height;world.rowbytes=stride;
        world.data=reinterpret_cast<PF_Pixel*>(bytes.data());world.world_flags=bits==16?1:0;
        assert(run(PF_Cmd_RENDER,&in,&out,pp.data(),&world,nullptr)==0);
        for(int y=0;y<in.height;y++)for(int x=in.width*bpp;x<stride;x++)assert(bytes[y*stride+x]==0xCD);
        for(int y=0;y<in.height;y++)for(int x=0;x<in.width;x++){
            if(bits==8){auto*p=&bytes[y*stride+x*4];assert(p[1]<=p[0]&&p[2]<=p[0]&&p[3]<=p[0]);if(p[0])nonzero++;}
            else {auto*p=reinterpret_cast<uint16_t*>(&bytes[y*stride+x*8]);for(int c=0;c<4;c++)assert(p[c]<=32768);}
        }
    }
    assert(nonzero>0);
    PF_PreRenderInput preIn{};PF_PreRenderOutput preOut{};PF_PreRenderExtra pre{&preIn,&preOut,nullptr};
    preIn.output_request.rect={0,0,96,64};
    assert(run(PF_Cmd_SMART_PRE_RENDER,&in,&out,nullptr,nullptr,&pre)==0);
    assert(preOut.result_rect.right==96 && preOut.result_rect.bottom==64);
    auto rect_equal=[](const PF_LRect&a,const PF_LRect&b){return a.left==b.left&&a.top==b.top&&a.right==b.right&&a.bottom==b.bottom;};
    auto test_request=[&](PF_LRect request,PF_LRect expected,int width,int height){
        preIn.output_request.rect=request;preOut={};
        assert(run(PF_Cmd_SMART_PRE_RENDER,&in,&out,nullptr,nullptr,&pre)==0);
        if(!rect_equal(preOut.result_rect,expected)){
            std::cerr<<"PreRender result must be the intersection of request and content bounds. Request: "
                <<request.left<<","<<request.top<<","<<request.right<<","<<request.bottom
                <<"; result: "<<preOut.result_rect.left<<","<<preOut.result_rect.top<<","
                <<preOut.result_rect.right<<","<<preOut.result_rect.bottom<<"\n";
            std::abort();
        }
        assert(rect_equal(preOut.max_result_rect,PF_LRect{0,0,width,height}));
        if(expected.left<expected.right && expected.top<expected.bottom){
            assert(preOut.result_rect.left>=request.left && preOut.result_rect.top>=request.top);
            assert(preOut.result_rect.right<=request.right && preOut.result_rect.bottom<=request.bottom);
        }
    };
    // Bounds must obey SmartFX's contract for ROI, tiles, empty requests and overscan.
    test_request({10,5,30,17},{10,5,30,17},96,64);
    test_request({-10,-5,106,69},{0,0,96,64},96,64);
    test_request({-10,8,20,40},{0,8,20,40},96,64);
    test_request({80,50,120,80},{80,50,96,64},96,64);
    test_request({0,0,0,0},{0,0,0,0},96,64);
    test_request({30,20,30,40},{0,0,0,0},96,64);
    test_request({120,80,140,100},{0,0,0,0},96,64);
    test_request({-30,-20,-10,-5},{0,0,0,0},96,64);
    test_request({96,0,120,64},{0,0,0,0},96,64);
    test_request({95,63,96,64},{95,63,96,64},96,64);
    PF_SmartRenderInput smartIn{};smartIn.bitdepth=32;smartIn.output_request.rect={0,0,96,64};
    PF_SmartRenderCallbacks cb{};cb.checkout_output=get_output;
    PF_SmartRenderExtra smart{&smartIn,&cb};
    std::vector<float> full(96*64*4,-99);world={};world.width=96;world.height=64;world.rowbytes=96*16;world.data=reinterpret_cast<PF_Pixel*>(full.data());
    assert(run(PF_Cmd_SMART_RENDER,&in,&out,nullptr,nullptr,&smart)==0);
    assert(checkouts==checkins);
    // AE requests overscan outside result_rect but clips the actual output to image bounds.
    world.width=96;world.height=64;world.rowbytes=96*16;
    std::vector<float> overscan(96*64*4,-99);world.data=reinterpret_cast<PF_Pixel*>(overscan.data());
    smartIn.output_request.rect={-10,-5,106,69};
    assert(run(PF_Cmd_SMART_RENDER,&in,&out,nullptr,nullptr,&smart)==0);
    assert(overscan==full);
    for(float v:full)assert(std::isfinite(v)&&v>=0);
    // ROI must agree exactly with pixels in the full render.
    std::vector<float> roi(20*12*4,-99);world.width=20;world.height=12;world.rowbytes=20*16;world.data=reinterpret_cast<PF_Pixel*>(roi.data());smartIn.output_request.rect={10,5,30,17};
    assert(run(PF_Cmd_SMART_RENDER,&in,&out,nullptr,nullptr,&smart)==0);
    for(int y=0;y<12;y++)for(int x=0;x<20;x++)for(int c=0;c<4;c++)assert(roi[(y*20+x)*4+c]==full[((y+5)*96+x+10)*4+c]);
    assert(checkouts==checkins);
    // A half-resolution host supplies already-scaled point coordinates.
    in.downsample_x={1,2};in.downsample_y={1,2};params[2].u.td.x_value=24*65536;params[2].u.td.y_value=16*65536;
    test_request({0,0,96,64},{0,0,48,32},48,32);
    test_request({7,9,21,25},{7,9,21,25},48,32);
    test_request({48,0,96,64},{0,0,0,0},48,32);
    test_request({0,0,0,0},{0,0,0,0},48,32);
    // Non-integer downsampling uses the same rounded content bounds as rendering.
    in.width=97;in.height=65;
    test_request({0,0,100,100},{0,0,49,33},49,33);
    test_request({48,32,60,40},{48,32,49,33},49,33);
    in.inter.abort=cancel;
    assert(run(PF_Cmd_RENDER,&in,&out,pp.data(),&world,nullptr)==77);
    FreeLibrary(dll);
    std::cout<<"PASS: PiPL, 18 controls, legacy 8/16bpc, Smart Render 32bpc, stride padding, premultiplied alpha, balanced checkouts, 16 PreRender bounds cases, ROI, downsample, cancellation.\n";
}
