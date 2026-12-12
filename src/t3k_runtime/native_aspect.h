#pragma once
#include "../settings.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <string>
namespace tempest_native {
// "auto" (the default since 2026-12-03, a player's request) follows the window / display: its own shape, between 4:3
// (narrower screens get bars, as before) and 21:9 (the widest checked).
inline std::string native_aspect_choice(){
 auto value=settings::Str("native_aspect","");
 if(value=="auto"||value=="4:3"||value=="16:10"||value=="16:9"||value=="21:9")return value;
 return settings::Num("widescreen",1)==0?"4:3":"auto";
}
inline float native_aspect_ratio(float output_width,float output_height){
 auto value=native_aspect_choice();
 if(value=="auto")return output_width>0&&output_height>0?std::clamp(output_width/output_height,4.f/3,21.f/9):16.f/9;
 return value=="21:9"?21.f/9:value=="16:9"?16.f/9:value=="16:10"?16.f/10:4.f/3;
}
inline SDL_FRect native_aspect_fit(float width,float height,float ratio){
 if(!(width>0&&height>0&&ratio>0))return {};
 float h=(std::min)(height,width/ratio),w=h*ratio;
 return {(width-w)/2,(height-h)/2,w,h};
}
}
