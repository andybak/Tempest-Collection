#pragma once
#ifdef _WIN32
#include "photon_field.h"
#include "render_profile.h"
#include <d3d11.h>
#include <wrl/client.h>
namespace t2k_desktop {
    struct D3dPicture final:tempest2000::RasterPicture {
        Microsoft::WRL::ComPtr<ID3D11Device> device;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture,light_texture,raster_texture,web_texture,star_texture;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> light_target,raster_target,web_target,star_target;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
        bool has_light_feed=false,has_raster=false;
        unsigned width=0,height=0;
        DXGI_FORMAT format=DXGI_FORMAT_B8G8R8A8_UNORM;
        void download(std::vector<uint32_t>& rgb)const override{
            D3D11_TEXTURE2D_DESC d;texture->GetDesc(&d);
            d.BindFlags=0;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            Microsoft::WRL::ComPtr<ID3D11Texture2D> read;
            if(FAILED(device->CreateTexture2D(&d,nullptr,&read)))throw std::runtime_error("Scanout staging allocation failed");
            context->CopyResource(read.Get(),texture.Get());D3D11_MAPPED_SUBRESOURCE map{};
            ++tempest2000::profile::gpu_downloads;
            rgb.resize(size_t(d.Width)*d.Height);
            if(FAILED(context->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))throw std::runtime_error("Scanout read failed");
            for(unsigned y=0;y<d.Height;++y){
                const auto* row=reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(map.pData)+y*map.RowPitch);
                for(unsigned x=0;x<d.Width;++x)rgb[size_t(y)*d.Width+x]=row[x]&0xffffff;
            }
            context->Unmap(read.Get(),0);
        }
    };
}
#endif
