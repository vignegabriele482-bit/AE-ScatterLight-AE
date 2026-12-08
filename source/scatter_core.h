#pragma once
#include <vector>
#include <cstdint>

namespace scatter {
struct RGB { float r=0,g=0,b=0; };
struct Options {
    int32_t type=0, seed=7, transparent=1, quality=1;
    float center_x=.5f, center_y=.5f;
    float density=100, length=82, sharpness=64, core=1;
    float speed=.55f, evolution=0, rotation=0;
    float brightness=1.4f, color_r=1, color_g=1, color_b=1;
    float chroma=0, glow=.8f, glow_radius=90, opacity=1, seconds=0;
};
Options sanitize(Options o);
std::vector<RGB> render(int width,int height,const Options &options);
}
