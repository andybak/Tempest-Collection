#pragma once
#include "game_memory.h"
#include "web_picture.h"

namespace tempest2000 {
// Left is in cartridge coordinates. Pixels are big-endian CRY, and coverage
// distinguishes a black shadow from a transparent hole.
struct TextSurface {
    int left = 0, width = 0, height = 0;
    std::span<uint8_t> pixels, coverage;
    RasterText* texture=nullptr;
    const uint32_t* palette=nullptr;
    int texture_margin=0;
    void put(int x,unsigned y,uint16_t colour) const{
        if(x>=0 && x<width){
        const auto cell=size_t(y)*width+x;
        pixels[2*cell]=uint8_t(colour>>8);pixels[2*cell+1]=uint8_t(colour);
        if(!coverage.empty())coverage[cell]=1;
        }
        if(texture && x>=-texture_margin && x<width+texture_margin){
            const unsigned tx=unsigned(x+texture_margin);
            auto& bounds=texture->bounds;
            bounds.left=std::min(bounds.left,tx);bounds.top=std::min(bounds.top,y);
            bounds.right=std::max(bounds.right,tx+1);bounds.bottom=std::max(bounds.bottom,y+1);
            texture->pixels[y*texture->pitch+tx]=0xff000000u|palette[colour];
        }
    }
};
void render_text(GameMemory&,GameAddress framebuffer);
void render_text_surface(GameMemory&,TextSurface);
}
