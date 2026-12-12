#pragma once
#include <SDL3/SDL.h>
#include <memory>
struct ID3D11Texture2D;
class CollectionCrt {
    struct State;
    std::unique_ptr<State> state;
public:
    CollectionCrt();
    ~CollectionCrt();
    void reset();
    float zoom=1;   // (collection) the picture's height / the presentation's (its empty top lines above the window)
    float spill=1;  // (collection) the picture's width / the presentation's (a 4:3 window cuts its sides)
    float fraction=1;  // (collection) Render resolution: the CRT's output at this fraction of the window's size
    SDL_Texture* filter(SDL_Renderer*,SDL_Texture*,ID3D11Texture2D* lights,int mode,int columns,int rows,bool light_layer,bool layered,ID3D11Texture2D* raster_texture,ID3D11Texture2D* web_texture,ID3D11Texture2D* star_texture);
};
