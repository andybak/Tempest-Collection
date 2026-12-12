#pragma once
#include "web_picture.h"
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <vector>

namespace tempest2000 {
// The enhanced distance shader indexed its two-lobe light profile in bins
// of 1/64 squared stroke weight. Bake those same levels into the beam atlas.
inline float beam_intensity(float radius_squared){
    if(radius_squared>=16.f)return 0.f;
    const double r2=int(radius_squared*64)/64.;
    return float(.87*std::exp2(-4*r2)+.13*std::exp(-.4*r2));
}
struct Photon { float x,y; uint16_t colour; float weight=1; DrawRole role=DrawRole::other; };
struct FrameImage {
    unsigned width=0,height=0;
    std::vector<uint32_t> rgb;
    std::shared_ptr<RasterPicture> gpu;
    bool empty() const{return rgb.empty() && !gpu;}
};
struct PhotonField {
    WebPicture web;
    unsigned side_margin=0;
    bool glowing_stars=true,enhanced_web=false;
    std::vector<Photon> stars;
    float plane_fraction_x=0,plane_fraction_y=0;
    void reset(){
        web.clear();stars.clear();plane_fraction_x=plane_fraction_y=0;
    }
};
}
