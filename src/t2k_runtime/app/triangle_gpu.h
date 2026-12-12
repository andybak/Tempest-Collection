#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "photon_field.h"
#include "render_profile.h"
#include <bit>
#include "object_scanout.h"
#include "d3d_picture.h"
#include "gpu_timer.h"
#include <d3d11_1.h>
#include "shader_compiler.h"   // (collection) Microsoft's compiler under Proton too
#include "vlm_layer.h"         // (collection) T2.5K: the light synth in place of the stars
#include <wrl/client.h>
#include <cmath>
#include <cstring>

namespace t2k_desktop {
class TriangleGpu final:public tempest2000::TriangleRasterizer {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    struct Vertex {float x,y,r,g,b;};
    struct GlowVertex {float x,y,u,v,shade,r,g,b;};
    struct PhotonInstance {float x,y,weight;uint32_t tint;};
    static_assert(sizeof(PhotonInstance)==16);
    std::vector<PhotonInstance> photons_;
    Ptr<ID3D11VertexShader> photon_vs_;
    Ptr<ID3D11InputLayout> photon_layout_;
    Ptr<ID3D11Buffer> photon_buffer_,photon_transform_;
    unsigned photon_capacity_=0;
    Ptr<ID3D11VertexShader> glow_vs_;
    Ptr<ID3D11PixelShader> glow_ps_,solid_ps_;
    Ptr<ID3D11InputLayout> glow_layout_;
    Ptr<ID3D11BlendState> additive_,emissive_blend_;
    Ptr<ID3D11PixelShader> shot_ps_;
    Ptr<ID3D11VertexShader> shot_vs_;
    Ptr<ID3D11SamplerState> shot_sampler_;
    Ptr<ID3D11Buffer> shot_rect_,blade_params_,store_offset_;
    Ptr<ID3D11PixelShader> blade_ps_;
    std::array<Ptr<ID3D11ShaderResourceView>,4> shot_textures_;

public:
    struct Materials {
        bool enhanced_crt=false,remaster=false,bolt_glow=true,light_trails=false;
        float particle=1.4f,spawn=2.5f,bolt=2.f,shot_glow=.5f,shot_size=.5f,power_floor=.7f,power_glow=1.f,line=1.5f;
        unsigned polygon_width=0,polygon_height=0,polygon_samples=4;
        float vlm=0;   // (collection) T2.5K: the light synth's brightness in place of the Remaster stars (0 = stars)
        float web_clear=0;   // (collection) T2.5K: the web's fill this much darker, so more light synth shows through
    } materials;
private:
    Ptr<ID3D11ShaderResourceView> glow_texture_,disc_texture_;
    Ptr<ID3D11SamplerState> beam_sampler_;
    Ptr<ID3D11Buffer> glow_buffer_;
    unsigned glow_capacity_=0;
    std::vector<GlowVertex> glow_vertices_;
    struct Target {
        unsigned width=0,height=0;
        Ptr<ID3D11Texture2D> texture,read;
        Ptr<ID3D11RenderTargetView> view;
        Ptr<ID3D11ShaderResourceView> srv;
    };
    Ptr<ID3D11Device> device_;
    Ptr<ID3D11DeviceContext> context_;
    Ptr<ID3D11VertexShader> vs_;
    Ptr<ID3D11PixelShader> ps_;
    Ptr<ID3D11InputLayout> layout_;
    Ptr<ID3D11RasterizerState> raster_;
    Ptr<ID3D11Buffer> buffer_;
    std::vector<Vertex> vertices_;
    unsigned capacity_=0,samples_=4;

    Ptr<ID3D11DeviceContext1> context1_;
    Ptr<ID3DDeviceContextState> private_state_;
    struct ContextScope {
        TriangleGpu& owner;
        Ptr<ID3DDeviceContextState> previous;
        explicit ContextScope(TriangleGpu& o):owner(o){
            if(o.private_state_)o.context1_->SwapDeviceContextState(o.private_state_.Get(),&previous);
        }
        ~ContextScope(){if(previous)owner.context1_->SwapDeviceContextState(previous.Get(),nullptr);}
    };
    bool attempted_=false,ready_=false;
    bool initialize(){
        const D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
        if(!device_ && FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,&level,1,D3D11_SDK_VERSION,&device_,nullptr,&context_)) &&
           FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,&level,1,D3D11_SDK_VERSION,&device_,nullptr,&context_)))return false;
        context_.As(&context1_);
        unsigned qualities=0;
        for(;samples_>=2;samples_/=2)
            if(SUCCEEDED(device_->CheckMultisampleQualityLevels(DXGI_FORMAT_B8G8R8A8_UNORM,samples_,&qualities)) && qualities)break;

        static constexpr char program[]=R"(
struct V {float2 p:POSITION;float3 c:COLOR;};
struct P {float4 p:SV_Position;centroid float3 c:COLOR;};
P vertex(V v){P o;o.p=float4(v.p,0,1);o.c=v.c;return o;}
float4 pixel(P p):SV_Target{return float4(p.c,1);}
)";
        Ptr<ID3DBlob> vertex,pixel;
        if(FAILED(D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,"vertex","vs_5_0",0,0,&vertex,nullptr)) ||
           FAILED(D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,"pixel","ps_5_0",0,0,&pixel,nullptr)))return false;
        const D3D11_INPUT_ELEMENT_DESC elements[]={
            {"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,8,D3D11_INPUT_PER_VERTEX_DATA,0}};
        D3D11_RASTERIZER_DESC raster{};
        raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;
        raster.DepthClipEnable=TRUE;raster.MultisampleEnable=TRUE;
        return SUCCEEDED(device_->CreateVertexShader(vertex->GetBufferPointer(),vertex->GetBufferSize(),nullptr,&vs_)) &&
            SUCCEEDED(device_->CreatePixelShader(pixel->GetBufferPointer(),pixel->GetBufferSize(),nullptr,&ps_)) &&
            SUCCEEDED(device_->CreateInputLayout(elements,2,vertex->GetBufferPointer(),vertex->GetBufferSize(),&layout_)) &&
            SUCCEEDED(device_->CreateRasterizerState(&raster,&raster_));
    }
    bool init_glow(){
        if(additive_)return true;
        static constexpr char program[]=R"(
Texture2D<float> profile:register(t0);
SamplerState beamFilter:register(s0);
struct V{float2 p:POSITION;float2 uv:TEXCOORD;float4 colour:COLOR;};
struct P{float4 p:SV_Position;float2 uv:TEXCOORD;float4 colour:COLOR;nointerpolation uint region:TEXCOORD1;};
P vertex(V v){P o;o.p=float4(v.p,0,1);o.uv=v.uv;o.colour=v.colour;
    o.region=v.uv.x<256?0:(v.uv.x<768?1:2);return o;}
cbuffer PhotonTransform:register(b0){float2 extent;float2 origin;float horizontal;};
struct Photon{float2 centre:POSITION;float weight:TEXCOORD;uint tint:COLOR;};
P photon(Photon instance,uint id:SV_VertexID){
    float2 corner=float2(id&1,id>>1);
    float2 radius=4*abs(instance.weight)*float2(horizontal,1);
    P o;o.p=float4((instance.centre+(2*corner-1)*radius)*extent+origin,0,1);
    o.uv=corner*255.999+float2(0,instance.weight<0?256:0);o.region=instance.weight<0?3:0;
    uint c=instance.tint;o.colour=float4(c>>24,(c>>16)&255,(c>>8)&255,c&255);
    return o;
}
float4 materialPixel(P p){
    float light;
    // (collection) kept inside the star's own 256 x 256 block (3 = the starfield's, below it): a pixel the quad only
    // partly covers took its value outside the quad, and its right edge read the beam column next door - a thin
    // line beside every star (owner, 2026-12-08).
    if(p.region==0 || p.region==3){
        const int base=p.region==3?256:0;
        light=profile.Load(int3(clamp(int2(p.uv),int2(0,base),int2(255,base+255)),0));
    }
    else {
        // Clamp the half-cap inside its own atlas region at the body join.
        float x=p.region==2?768.5:clamp(p.uv.x,256.5,767.5);
        light=profile.SampleLevel(beamFilter,float2(x/769,p.uv.y/1024),0);
    }
    float value=floor(light*p.colour.x+.5);
    return float4(floor(p.colour.yzw*value/255+.00001)/255,light);
}
float4 pixel(P p):SV_Target{return float4(materialPixel(p).rgb,0);}
float4 solidPixel(P p):SV_Target{return materialPixel(p);}
)";
        Ptr<ID3DBlob> vs,ps;
        if(FAILED(D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,"vertex","vs_5_0",0,0,&vs,nullptr)) ||
           FAILED(D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,"pixel","ps_5_0",0,0,&ps,nullptr)))return false;
        const D3D11_INPUT_ELEMENT_DESC desc[]={
            {"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,8,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,16,D3D11_INPUT_PER_VERTEX_DATA,0}};
        D3D11_BLEND_DESC blend{};
        auto& rt=blend.RenderTarget[0];rt.BlendEnable=TRUE;
        rt.SrcBlend=rt.SrcBlendAlpha=D3D11_BLEND_ONE;rt.DestBlend=rt.DestBlendAlpha=D3D11_BLEND_ONE;
        rt.BlendOp=rt.BlendOpAlpha=D3D11_BLEND_OP_ADD;rt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
        // Texel-space atlas: 256-square star, 512x1024 half-cap and one
        // column for the beam's cross-section. Width is applied in geometry.
        constexpr unsigned atlas_width=769, atlas_height=1024;
        std::vector<float> data(atlas_width*atlas_height);
        const auto star_profile=[](float x,float y){
            const double r2=int((x*x+y*y)*64)/64.;
            return r2>=16?0.f:float(.87*std::exp2(-4*r2)+.13*std::exp(-.4*r2));
        };
        for(int y=0;y<256;++y)for(int x=0;x<256;++x)
            data[y*atlas_width+x]=std::round(255*star_profile((x-127.5f)/32,(y-127.5f)/32))/255;
        for(int y=0;y<1024;++y){
            const float v=(y-511.5f)/128;
            for(int x=0;x<512;++x){
                const float u=(x+.5f)/128;
                data[y*atlas_width+256+x]=tempest2000::beam_intensity(u*u+v*v);
            }
            data[y*atlas_width+768]=tempest2000::beam_intensity(v*v);
        }
        D3D11_TEXTURE2D_DESC tex{};
        tex.Width=atlas_width;tex.Height=atlas_height;tex.MipLevels=tex.ArraySize=tex.SampleDesc.Count=1;
        tex.Format=DXGI_FORMAT_R32_FLOAT;tex.Usage=D3D11_USAGE_IMMUTABLE;tex.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA initial{data.data(),atlas_width*sizeof(float),0};
        Ptr<ID3D11Texture2D> texture;
        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter=D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler.ComparisonFunc=D3D11_COMPARISON_NEVER;sampler.MaxAnisotropy=1;
        if(FAILED(device_->CreateSamplerState(&sampler,&beam_sampler_)) ||
           FAILED(device_->CreateTexture2D(&tex,&initial,&texture)) ||
           FAILED(device_->CreateShaderResourceView(texture.Get(),nullptr,&glow_texture_)))return false;
        for(int y=0;y<256;++y)for(int x=0;x<256;++x){
            float dx=(x-127.5f)/32,dy=(y-127.5f)/32;
            data[(y+256)*atlas_width+x]=star_profile(dx,dy);
            data[y*atlas_width+x]=std::clamp(2.f-2*std::hypot(dx,dy),0.f,1.f);
        }
        for(int y=0;y<1024;++y){
            float v=(y-511.5f)/128;
            for(int x=0;x<512;++x)data[y*atlas_width+256+x]=std::clamp(2.f-2*std::hypot((x+.5f)/128,v),0.f,1.f);
            data[y*atlas_width+768]=std::clamp(2.f-2*std::abs(v),0.f,1.f);
        }
        texture.Reset();
        if(FAILED(device_->CreateTexture2D(&tex,&initial,&texture)) ||
           FAILED(device_->CreateShaderResourceView(texture.Get(),nullptr,&disc_texture_)))return false;
        Ptr<ID3DBlob> solid;
        if(FAILED(D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,"solidPixel","ps_5_0",0,0,&solid,nullptr)) ||
           FAILED(device_->CreatePixelShader(solid->GetBufferPointer(),solid->GetBufferSize(),nullptr,&solid_ps_)))return false;
        Ptr<ID3DBlob> photon;
        if(FAILED(D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,"photon","vs_5_0",0,0,&photon,nullptr)))return false;
        const D3D11_INPUT_ELEMENT_DESC instance[]={
            {"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,D3D11_INPUT_PER_INSTANCE_DATA,1},
            {"TEXCOORD",0,DXGI_FORMAT_R32_FLOAT,0,8,D3D11_INPUT_PER_INSTANCE_DATA,1},
            {"COLOR",0,DXGI_FORMAT_R32_UINT,0,12,D3D11_INPUT_PER_INSTANCE_DATA,1}};
        D3D11_BUFFER_DESC transform{};transform.ByteWidth=32;transform.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        if(FAILED(device_->CreateBuffer(&transform,nullptr,&photon_transform_)) ||
           FAILED(device_->CreateInputLayout(instance,3,photon->GetBufferPointer(),photon->GetBufferSize(),&photon_layout_)) ||
           FAILED(device_->CreateVertexShader(photon->GetBufferPointer(),photon->GetBufferSize(),nullptr,&photon_vs_)))return false;
        return SUCCEEDED(device_->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&glow_vs_)) &&
               SUCCEEDED(device_->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&glow_ps_)) &&
               SUCCEEDED(device_->CreateInputLayout(desc,3,vs->GetBufferPointer(),vs->GetBufferSize(),&glow_layout_)) &&
               SUCCEEDED(device_->CreateBlendState(&blend,&additive_));
    }
    template<class V> bool upload(const std::vector<V>& vertices,Ptr<ID3D11Buffer>& buffer,unsigned& capacity){
        if(vertices.empty())return true;
        if(vertices.size()>capacity){
            D3D11_BUFFER_DESC d{};d.ByteWidth=unsigned(std::bit_ceil(std::max<size_t>(vertices.size(),192))*sizeof(V));
            d.BindFlags=D3D11_BIND_VERTEX_BUFFER;d.Usage=D3D11_USAGE_DYNAMIC;d.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
            if(FAILED(device_->CreateBuffer(&d,nullptr,buffer.ReleaseAndGetAddressOf()))){capacity=0;return false;}
            capacity=d.ByteWidth/sizeof(V);
        }
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(FAILED(context_->Map(buffer.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped)))return false;
        std::memcpy(mapped.pData,vertices.data(),vertices.size()*sizeof(V));context_->Unmap(buffer.Get(),0);
        return true;
    }
    bool allocate(Target& t,unsigned w,unsigned h){
        if(w<=t.width && h<=t.height)return true;
        Target next;
        next.width=std::max(t.width,(w+31)&~31u);next.height=std::max(t.height,(h+31)&~31u);
        D3D11_TEXTURE2D_DESC d{};
        d.Width=next.width;d.Height=next.height;d.ArraySize=d.MipLevels=1;
        d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;d.SampleDesc.Count=1;
        d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        if(FAILED(device_->CreateTexture2D(&d,nullptr,&next.texture)) ||
           FAILED(device_->CreateRenderTargetView(next.texture.Get(),nullptr,&next.view)) ||
           FAILED(device_->CreateShaderResourceView(next.texture.Get(),nullptr,&next.srv)))return false;
        t=std::move(next);return true;
    }
    Ptr<ID3D11PixelShader> erase_ps_;
    Ptr<ID3D11Texture2D> erase_texture_;
    Ptr<ID3D11ShaderResourceView> erase_srv_;
    std::vector<uint8_t> erase_mask_;
    // (collection) unit = the areas' pixels per cell, scale = the target's (a half-scale light page differs).
    bool erase_many(Target& target,unsigned unit,unsigned scale,unsigned padding,std::span<const tempest2000::PageRect> areas){
        if(!erase_ps_){
            constexpr char shader[]=R"(Texture2D<uint> mask:register(t0);
float4 main(float4 p:SV_Position):SV_Target{
    uint s=mask.Load(int3(0,280,0));uint2 cell=uint2(p.xy)/s;cell.x-=mask.Load(int3(1,280,0));if(!mask.Load(int3(cell,0)))discard;return 0;
})";
            Ptr<ID3DBlob> ps;D3D11_TEXTURE2D_DESC d{};
            d.Width=384;d.Height=281;d.ArraySize=d.SampleDesc.Count=d.MipLevels=1;
            d.Format=DXGI_FORMAT_R8_UINT;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            if(!fullscreen_vertex() || FAILED(device_->CreateTexture2D(&d,nullptr,&erase_texture_)) ||
               FAILED(device_->CreateShaderResourceView(erase_texture_.Get(),nullptr,&erase_srv_)) ||
               FAILED(D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,&ps,nullptr)) ||
               FAILED(device_->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&erase_ps_)))return false;
        }
        // A CPU span writer can visit the same cell many times. Union all of
        // those writes at cartridge resolution and clear each sample once.
        erase_mask_.assign(384*281,0);
        tempest2000::PageRect bounds{384,280,0,0};
        for(auto r:areas){
            const unsigned l=r.left/unit,t=r.top/unit,h=std::min(r.bottom/unit,280u),w=std::min(r.right/unit,384u)-std::min(l,384u);
            if(l>=384 || t>=h)continue;
            for(unsigned y=t;y<h;++y)std::fill_n(erase_mask_.data()+384*y+l,w,uint8_t(1));
            bounds.left=std::min(bounds.left,l);bounds.top=std::min(bounds.top,t);
            bounds.right=std::max(bounds.right,l+w);bounds.bottom=std::max(bounds.bottom,h);
        }
        erase_mask_[384*280]=uint8_t(scale);erase_mask_[384*280+1]=uint8_t(padding);
        context_->UpdateSubresource(erase_texture_.Get(),0,nullptr,erase_mask_.data(),384,0);
        ContextScope scope(*this);
        const D3D11_VIEWPORT viewport{float((bounds.left+padding)*scale),float(bounds.top*scale),
            float((bounds.right-bounds.left)*scale),float((bounds.bottom-bounds.top)*scale),0,1};
        context_->RSSetViewports(1,&viewport);context_->RSSetState(raster_.Get());
        context_->OMSetRenderTargets(1,target.view.GetAddressOf(),nullptr);context_->OMSetBlendState(nullptr,nullptr,~0u);
        context_->IASetInputLayout(nullptr);context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->VSSetShader(scan_vs_.Get(),nullptr,0);context_->PSSetShader(erase_ps_.Get(),nullptr,0);
        context_->PSSetShaderResources(0,1,erase_srv_.GetAddressOf());context_->Draw(3,0);
        ID3D11ShaderResourceView* none=nullptr;context_->PSSetShaderResources(0,1,&none);context_->OMSetRenderTargets(0,nullptr,nullptr);
        return true;
    }
    struct TextTexture {
        Ptr<ID3D11Texture2D> texture;
        Ptr<ID3D11ShaderResourceView> view;
        unsigned width=0,height=0;
    };
    struct MappedText final:tempest2000::RasterText {
        std::shared_ptr<TextTexture> target;
        Ptr<ID3D11DeviceContext> context;
        void unmap(){
            if(pixels){context->Unmap(target->texture.Get(),0);pixels=nullptr;}
        }
        ~MappedText(){unmap();}
    };
    std::vector<std::shared_ptr<TextTexture>> text_pool_;
    Ptr<ID3D11PixelShader> text_ps_;
    Ptr<ID3D11Buffer> text_where_;
    std::shared_ptr<MappedText> map_text(unsigned w,unsigned h){
        if(!text_ps_){
            // (collection) where.y = the target page's scale (a light page is drawn smaller: light_scale)
            constexpr char shader[]=R"(Texture2D<float4> ink:register(t0);
cbuffer Where:register(b0){int4 where;};
float4 main(float4 pos:SV_Position):SV_Target{
    float4 c=ink.Load(int3(uint2(pos.xy)/uint(where.y),0));if(c.a==0)discard;return c;
})";
            Ptr<ID3DBlob> ps;
            if(!fullscreen_vertex() || FAILED(D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,&ps,nullptr)) ||
               FAILED(device_->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&text_ps_)))return {};
        }
        auto free=std::find_if(text_pool_.begin(),text_pool_.end(),[&](const auto& t){
            return t.use_count()==1 && t->width==w && t->height==h;
        });
        if(free==text_pool_.end()){
            auto t=std::make_shared<TextTexture>();t->width=w;t->height=h;
            D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h+1;d.ArraySize=d.MipLevels=d.SampleDesc.Count=1;
            d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            d.Usage=D3D11_USAGE_DYNAMIC;d.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
            if(FAILED(device_->CreateTexture2D(&d,nullptr,&t->texture)) ||
               FAILED(device_->CreateShaderResourceView(t->texture.Get(),nullptr,&t->view)))return {};
            text_pool_.push_back(std::move(t));free=std::prev(text_pool_.end());
        }
        auto mapped=std::make_shared<MappedText>();
        D3D11_MAPPED_SUBRESOURCE dst{};
        if(FAILED(context_->Map((*free)->texture.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&dst)))return {};
        mapped->target=*free;mapped->context=context_;mapped->pixels=static_cast<uint32_t*>(dst.pData);
        mapped->pitch=dst.RowPitch/4;mapped->bounds={w,h,0,0};
        std::memset(dst.pData,0,size_t(dst.RowPitch)*h);
        return mapped;
    }
    struct Page final:tempest2000::RasterPage {
        TriangleGpu& owner;
        std::shared_ptr<Target> storage;
        Target& target;
        std::shared_ptr<Page> lights,raster,web,starfield;
        std::shared_ptr<TextTexture> ink;
        tempest2000::PageRect ink_bounds{};
        unsigned scale,bottom=0,padding=0;
        // (collection) unit = the scale the game's rectangles (PageRect) come in: the page's own, but for a light page
        // drawn smaller (light_scale) its parent's. own() = such a rectangle in this page's pixels, rounded outwards.
        unsigned unit=0;
        tempest2000::PageRect own(tempest2000::PageRect r)const{
            if(unit==scale)return r;
            return {r.left*scale/unit,r.top*scale/unit,(r.right*scale+unit-1)/unit,(r.bottom*scale+unit-1)/unit,r.viewport_width};
        }
        unsigned margin()const override{return padding;}
        bool wide_ink=false;   // (collection) drawn into the margin since the last whole clear (margin_used)
        bool margin_used()const override{return padding && wide_ink;}
        void mark(float left,float right){if(padding && (left<0 || right>384))wide_ink=true;}   // cells, 0 = the 4:3 edge
        unsigned columns()const{return 384+2*padding;}
        void flatten_text(){
            if(ink){
                owner.draw_text(*this,*ink,ink_bounds);
                if(owner.materials.enhanced_crt){
                    if(raster)owner.draw_text(*raster,*ink,ink_bounds);
                    if(!lights)lights=owner.new_light_page(*this);
                    owner.draw_text(*lights,*ink,ink_bounds);
                }
                ink.reset();
            }
        }
        unsigned drawn_rows()const override{return bottom;}

        Page(TriangleGpu& o,unsigned s,std::shared_ptr<Target> t):owner(o),storage(std::move(t)),target(*storage),scale(s),unit(s){}
        std::shared_ptr<RasterPage> reframe(unsigned margin)override{
            flatten_text();
            auto result=owner.new_page(scale,nullptr,nullptr,margin);result->unit=unit;
            const unsigned overlap=std::min(padding,margin);
            const unsigned left=(padding-overlap)*scale;
            const D3D11_BOX region{left,0,0,left+(384+2*overlap)*scale,280*scale,1};
            owner.context_->CopySubresourceRegion(result->target.texture.Get(),0,(margin-overlap)*scale,0,0,target.texture.Get(),0,&region);
            auto resize_layer=[&](const std::shared_ptr<Page>& layer){
                return layer?std::static_pointer_cast<Page>(layer->reframe(margin)):nullptr;
            };
            result->web=resize_layer(web);result->starfield=resize_layer(starfield);
            result->lights=resize_layer(lights);result->raster=resize_layer(raster);
            result->bottom=bottom;result->wide_ink=wide_ink && margin;
            return result;
        }
        std::shared_ptr<RasterPage> clone()override{
            auto copy=owner.new_page(scale,target.texture.Get(),nullptr,padding);copy->unit=unit;
            if(web)copy->web=std::static_pointer_cast<Page>(web->clone());
            if(starfield)copy->starfield=std::static_pointer_cast<Page>(starfield->clone());
            if(raster)copy->raster=std::static_pointer_cast<Page>(raster->clone());
            if(lights)copy->lights=std::static_pointer_cast<Page>(lights->clone());
            copy->bottom=bottom;copy->ink=ink;copy->ink_bounds=ink_bounds;copy->wide_ink=wide_ink;return copy;
        }
        std::shared_ptr<RasterPage> clone_clearing_rows(tempest2000::PageRect band)override{
            if(ink || (padding && !band.viewport_width) || band.left!=0 || band.right!=384*unit || band.top>=band.bottom || band.bottom>280*unit)
                return RasterPage::clone_clearing_rows(band);
            const auto mine=own(band);   // (collection) a smaller light page: the rows the band only partly covers too
            auto copy=owner.new_page(scale,target.texture.Get(),&mine,padding);copy->unit=unit;
            auto clone_layer=[&](const std::shared_ptr<Page>& layer){
                return layer?std::static_pointer_cast<Page>(layer->clone_clearing_rows(band)):nullptr;
            };
            copy->web=clone_layer(web);copy->starfield=clone_layer(starfield);
            copy->raster=clone_layer(raster);copy->lights=clone_layer(lights);
            copy->bottom=bottom;copy->wide_ink=wide_ink;
            return copy;
        }
        std::shared_ptr<tempest2000::RasterText> begin_text(unsigned w,unsigned h)override{
            return owner.map_text(w,h);
        }
        void finish_text(tempest2000::RasterText& text)override{
            auto& layer=static_cast<MappedText&>(text);
            layer.pixels[layer.target->height*layer.pitch]=scale<<24;
            layer.unmap();
            if(layer.bounds.right<=layer.bounds.left)return;
            flatten_text();
            ink=layer.target;ink_bounds=layer.bounds;
            bottom=std::max(bottom,ink_bounds.bottom*scale);
            mark(float(ink_bounds.left)-float(padding),float(ink_bounds.right)-float(padding));
        }
        void erase(std::span<const tempest2000::PageRect> areas)override{
            flatten_text();
            for(const auto& r:areas)if(r.viewport_width && r.top==0 && r.bottom>=280*unit)wide_ink=false;
            if(web)web->erase(areas);
            if(starfield)starfield->erase(areas);
            if(lights)lights->erase(areas);
            if(raster)raster->erase(areas);
            GPU_TIME(erase);
            if(areas.size()>8 && std::none_of(areas.begin(),areas.end(),[](auto r){return r.viewport_width;}) &&
               owner.erase_many(target,unit,scale,padding,areas))return;
            const float blank[4]{};
            std::vector<D3D11_RECT> rects;
            rects.reserve(areas.size());
            for(auto area:areas)if(const auto r=own(area);true)rects.push_back({LONG(r.viewport_width?0:r.left+padding*scale),LONG(r.top),LONG(r.viewport_width?columns()*scale:r.right+padding*scale),LONG(r.bottom)});
            // (collection) In batches: DXVK (the Steam Deck) crashed on one ClearView of ~1900 rectangles (a light
            // page in the bonus round, 2026-12-09).
            for(size_t at=0;at<rects.size();at+=64)
                owner.context1_->ClearView(target.view.Get(),blank,rects.data()+at,UINT(std::min<size_t>(64,rects.size()-at)));
        }
        void read(const std::function<void(const uint32_t*,size_t)>& consume)override{
            flatten_text();
            if(!target.read){
                D3D11_TEXTURE2D_DESC d;target.texture->GetDesc(&d);
                d.Usage=D3D11_USAGE_STAGING;d.BindFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
                if(FAILED(owner.device_->CreateTexture2D(&d,nullptr,&target.read)))throw std::runtime_error("Framebuffer staging allocation failed");
            }
            owner.context_->CopyResource(target.read.Get(),target.texture.Get());
            ++tempest2000::profile::gpu_reads;
            D3D11_MAPPED_SUBRESOURCE mapped{};
            if(FAILED(owner.context_->Map(target.read.Get(),0,D3D11_MAP_READ,0,&mapped)))throw std::runtime_error("GPU framebuffer read failed");
            try{consume(static_cast<const uint32_t*>(mapped.pData)+padding*scale,mapped.RowPitch/4);}
            catch(...){owner.context_->Unmap(target.read.Get(),0);throw;}
            owner.context_->Unmap(target.read.Get(),0);
        }
    };

    std::vector<std::shared_ptr<Target>> page_pool_;
    void draw_text(Page& page,const TextTexture& target,const tempest2000::PageRect& r){
        GPU_TIME(text);ContextScope scope(*this);
        const D3D11_VIEWPORT viewport{float(r.left*page.scale),float(r.top*page.scale),
            float((r.right-r.left)*page.scale),float((r.bottom-r.top)*page.scale),0,1};
        context_->RSSetViewports(1,&viewport);context_->RSSetState(raster_.Get());
        context_->OMSetRenderTargets(1,page.target.view.GetAddressOf(),nullptr);context_->OMSetBlendState(nullptr,nullptr,~0u);
        context_->IASetInputLayout(nullptr);context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        if(!text_where_){
            D3D11_BUFFER_DESC desc{};desc.ByteWidth=16;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
            if(FAILED(device_->CreateBuffer(&desc,nullptr,&text_where_)))return;
        }
        const int where[4]={0,int(page.scale)};
        context_->UpdateSubresource(text_where_.Get(),0,nullptr,where,0,0);context_->PSSetConstantBuffers(0,1,text_where_.GetAddressOf());
        context_->VSSetShader(scan_vs_.Get(),nullptr,0);context_->PSSetShader(text_ps_.Get(),nullptr,0);
        context_->PSSetShaderResources(0,1,target.view.GetAddressOf());context_->Draw(3,0);
        ID3D11ShaderResourceView* none=nullptr;context_->PSSetShaderResources(0,1,&none);context_->OMSetRenderTargets(0,nullptr,nullptr);
        page.bottom=std::max(page.bottom,r.bottom*page.scale);
    }
    // (collection) light pages only feed the CRT++ trails, blurred at 1280 x 800: in Remaster drawn at about half the
    // page's scale (T2KN_LIGHT_FULL=1: full scale). Enhanced's layered CRT++ keeps them whole.
    unsigned light_scale(unsigned scale)const{
        static const bool full=std::getenv("T2KN_LIGHT_FULL")!=nullptr;
        return full || materials.enhanced_crt?scale:std::max(1u,(scale+1)/2);
    }
    std::shared_ptr<Page> new_light_page(const Page& page){
        auto p=new_page(light_scale(page.scale),nullptr,nullptr,page.padding);p->unit=page.scale;return p;
    }
    std::shared_ptr<Page> new_page(unsigned scale,ID3D11Texture2D* source=nullptr,const tempest2000::PageRect* band=nullptr,unsigned padding=0){
        const unsigned columns=384+2*padding;
        const unsigned w=(columns*scale+31)&~31u,h=(280*scale+31)&~31u;
        auto free=std::find_if(page_pool_.begin(),page_pool_.end(),[&](const auto& t){
            return t.use_count()==1 && t->width==w && t->height==h;
        });
        // (collection) any spare one only once 64 are kept: light pages are smaller, and taking any spare one
        // reallocated a texture on nearly every copy (1920 x 1080: 120 -> 15 pictures a second)
        if(free==page_pool_.end() && page_pool_.size()>=64)
            free=std::find_if(page_pool_.begin(),page_pool_.end(),[](const auto& t){return t.use_count()==1;});
        if(free==page_pool_.end()){page_pool_.push_back(std::make_shared<Target>());free=std::prev(page_pool_.end());}
        if((*free)->width!=w || (*free)->height!=((280*scale+31)&~31u))**free=Target{};
        auto p=std::make_shared<Page>(*this,scale,*free);
        p->padding=padding;
        if(!allocate(p->target,columns*scale,280*scale))throw std::runtime_error("GPU framebuffer allocation failed");
        if(band){
            GPU_TIME(clone);
            auto copy_rows=[&](unsigned top,unsigned bottom){
                if(top==bottom)return;
                const D3D11_BOX rows{0,top,0,w,bottom,1};
                context_->CopySubresourceRegion(p->target.texture.Get(),0,0,top,0,source,0,&rows);
            };
            copy_rows(0,band->top);
            copy_rows(band->bottom,h);
            const float blank[4]{};
            const D3D11_RECT rect{0,LONG(band->top),LONG(w),LONG(band->bottom)};
            context1_->ClearView(p->target.view.Get(),blank,&rect,1);
        }else if(source){GPU_TIME(clone);context_->CopyResource(p->target.texture.Get(),source);}
        else {GPU_TIME(clear);
            const float blank[4]{};
            context_->ClearRenderTargetView(p->target.view.Get(),blank);
        }
        return p;
    }
    using Picture=D3dPicture;
    std::vector<std::shared_ptr<Picture>> picture_pool_;
    Ptr<ID3D11PixelShader> scan_ps_,store_ps_,ground_ps_;
    Ptr<ID3D11VertexShader> ground_vs_;
    Ptr<ID3D11Buffer> ground_params_;

    Ptr<ID3D11ShaderResourceView> ground_srv_;
    const uint8_t* ground_source_=nullptr;
    Ptr<ID3D11VertexShader> scan_vs_;
    Ptr<ID3D11Texture2D> map_texture_;
    Ptr<ID3D11ShaderResourceView> map_srv_;
    unsigned map_w_=0,map_h_=0;
public:
    ID3D11Device* open_private_device(D3D_DRIVER_TYPE driver){
        const D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
        if(FAILED(D3D11CreateDevice(nullptr,driver,nullptr,0,&level,1,D3D11_SDK_VERSION,&device_,nullptr,&context_)))return nullptr;
        attempted_=true;
        ready_=initialize() && context1_ && init_glow();
        return ready_?device_.Get():nullptr;
    }
    bool use_display_device(ID3D11Device* device){
        if(!device || attempted_)return false;
        Ptr<ID3D11Device1> d;
        Ptr<ID3D11DeviceContext> ctx;device->GetImmediateContext(&ctx);
        const D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
        if(FAILED(device->QueryInterface(IID_PPV_ARGS(&d))) || FAILED(ctx.As(&context1_)) ||
           FAILED(d->CreateDeviceContextState(device->GetCreationFlags()&D3D11_CREATE_DEVICE_SINGLETHREADED,&level,1,D3D11_SDK_VERSION,__uuidof(ID3D11Device),nullptr,&private_state_)))return false;
        device_=device;context_=ctx;attempted_=true;ready_=initialize() && init_glow();return ready_;
    }
    bool copy_picture(const tempest2000::RasterPicture& image,ID3D11Texture2D* dst){
        auto* p=dynamic_cast<const Picture*>(&image);
        if(!p || !dst)return false;
        D3D11_TEXTURE2D_DESC srcDesc{},dstDesc{};p->texture->GetDesc(&srcDesc);dst->GetDesc(&dstDesc);
        Ptr<ID3D11Device> srcDevice,dstDevice;p->texture->GetDevice(&srcDevice);dst->GetDevice(&dstDevice);
        if(srcDevice.Get()!=dstDevice.Get() || srcDesc.Width!=dstDesc.Width || srcDesc.Height!=dstDesc.Height ||
           srcDesc.Format!=dstDesc.Format || srcDesc.SampleDesc.Count!=dstDesc.SampleDesc.Count)return false;
        context_->CopySubresourceRegion(dst,0,0,0,0,p->texture.Get(),0,nullptr);return true;
    }
    std::shared_ptr<tempest2000::RasterPage> create_page(unsigned scale)override{
        return create_viewport_page(scale,0);
    }
    bool wide_pages()const override{return true;}
    std::shared_ptr<tempest2000::RasterPage> create_viewport_page(unsigned scale,unsigned margin)override{
        if(!attempted_){attempted_=true;ready_=initialize();}
        if(!ready_ || !context1_)return {};
        return new_page(scale,nullptr,nullptr,margin);
    }
    bool groups_adjacent_faces()const override{return true;}
    bool nested_layers()const override{return true;}
    bool layered_crt()const override{return materials.enhanced_crt;}
    bool draw_page(tempest2000::RasterPage& raw,const tempest2000::PhotonField& f,unsigned scale,float horizontal)override{
        auto& page=static_cast<Page&>(raw);page.flatten_text();
        if(materials.enhanced_crt){
            if(!page.raster && (!f.stars.empty() || !f.web.beams.empty()))page.raster=new_page(scale,page.target.texture.Get(),nullptr,page.padding);
        }else page.raster.reset();
        if(materials.light_trails && !page.lights && (!f.stars.empty() || !f.web.beams.empty()))
            page.lights=new_light_page(page);

        return draw(page,f.web.triangles,f.stars,f.web.beams,scale,horizontal);
    }
    std::shared_ptr<tempest2000::RasterPicture> scan_pages(const std::array<tempest2000::RasterPage*,3>& layers,
            std::span<const uint32_t> map,unsigned w,unsigned h,unsigned scale)override{
        GPU_TIME(scan);ContextScope restore(*this);
        if(!scan_ps_){
            static constexpr char program[]=R"(
Texture2D<uint2> mapping:register(t0);
Texture2D<float4> a:register(t1);
Texture2D<float4> b:register(t2);
Texture2D<float4> c:register(t3);
Texture2D<float4> inkA:register(t4);
Texture2D<float4> inkB:register(t5);
Texture2D<float4> inkC:register(t6);

uint2 recordAt(uint i,uint w){return mapping.Load(int3(i%w,i/w,0));}
float3 rgb24(uint rgb){return float3(rgb>>16,(rgb>>8)&255,rgb&255)/255.;}
float4 layer(uint2 m,uint2 sub,uint scale,uint inkPages,uint w){
    bool lights=(inkPages&0x80000000u)!=0;
    bool scoreArt=(m.y&0x02000000u) && (inkPages&0x40000000u);
    float3 base=lights && !scoreArt?0:rgb24(m.x);
    if(m.y&0x40000000u)sub.x=scale-1-sub.x;
    if(m.y&0x18000000u){
        uint k=sub.y*scale+sub.x;
        uint block=(m.y&0x08000000u)?m.x:(m.y&0xfffffff);
        uint2 packed=recordAt(block+(k>>1),w);
        if(!lights || scoreArt)base=rgb24((k&1)?packed.y:packed.x);
        if(m.y&0x10000000u)return float4(base,1);
    }
    uint token=m.y,page=(token>>20)&3,index=token&0xfffff;
    int col=int(index%384);
    if(token&0x04000000u){
        uint side=(token>>20)&7;
        page=1+side/2;
        col+=side%2?192:-192;
    }
    if(page==0)return float4(base,1);
    int pad=int((inkPages>>(4+8*(page-1)))&255);
    if(col < -pad || col >= 384+pad)return float4(base,1);
    int3 native=int3(col+pad,index/384,0);
    if(inkPages & (1u<<page)){
        float4 ink=page==1?inkA.Load(native):page==2?inkB.Load(native):inkC.Load(native);
        if(ink.a>0)return lights && !(inkPages&0x40000000u)?float4(0,0,0,1):ink;
    }
    int3 at=int3(native.xy*scale+sub,0);
    float4 over=page==1?a.Load(at):page==2?b.Load(at):c.Load(at);
    return float4(over.rgb+base*(1-over.a),1);
}
float4 pixel(float4 p:SV_Position):SV_Target{
    uint w,h;mapping.GetDimensions(w,h);
    uint2 info=mapping.Load(int3(0,h-1,0));
    uint2 pos=uint2(p.xy),sub=pos%info.x;
    uint2 m=mapping.Load(int3(pos/info.x,0));
    [loop]for(uint depth=0;depth<4 && (m.y&0x20000000u);++depth){
        uint index=m.y&0x1fffffff;
        float4 top=layer(recordAt(index+1,w),sub,info.x,info.y,w);
        if(any(top.rgb>0))return top;
        m=recordAt(index,w);
    }
    return layer(m,sub,info.x,info.y,w);
})";
            Ptr<ID3DBlob> ps;
            if(!fullscreen_vertex() ||
               FAILED(D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,"pixel","ps_5_0",0,0,&ps,nullptr)) ||
               FAILED(device_->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&scan_ps_)))return {};
        }
        D3D11_TEXTURE2D_DESC d{};const unsigned fullRows=unsigned(map.size()/2/w);
        const unsigned tail=unsigned(map.size()/2%w);
        const unsigned needed=fullRows+(tail?1:0)+1;
        if(needed>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)return {};
        d.Width=w;d.Height=needed;d.Format=DXGI_FORMAT_R32G32_UINT;
        d.ArraySize=d.MipLevels=d.SampleDesc.Count=1;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        if(map_w_!=w || map_h_<needed){
            if(FAILED(device_->CreateTexture2D(&d,nullptr,map_texture_.ReleaseAndGetAddressOf())) ||
               FAILED(device_->CreateShaderResourceView(map_texture_.Get(),nullptr,map_srv_.ReleaseAndGetAddressOf())))return {};
            map_w_=w;map_h_=needed;
        }
        D3D11_BOX area{0,0,0,w,fullRows,1};context_->UpdateSubresource(map_texture_.Get(),0,&area,map.data(),w*8,0);
        if(tail){
            D3D11_BOX remainder{0,fullRows,0,tail,fullRows+1,1};
            context_->UpdateSubresource(map_texture_.Get(),0,&remainder,map.data()+size_t(fullRows)*w*2,tail*8,0);
        }
        unsigned ink_pages=0;
        for(unsigned i=0;i<3;++i)if(layers[i])ink_pages|=layers[i]->margin()<<(4+8*i);
        for(unsigned i=0;i<3;++i)if(layers[i] && static_cast<Page*>(layers[i])->ink)ink_pages|=2u<<i;
        const unsigned info[2]={scale,ink_pages};D3D11_BOX meta{0,map_h_-1,0,1,map_h_,1};
        context_->UpdateSubresource(map_texture_.Get(),0,&meta,info,8,0);
        auto free=std::find_if(picture_pool_.begin(),picture_pool_.end(),[](const auto& t){return t.use_count()==1;});
        if(free==picture_pool_.end()){picture_pool_.push_back(std::make_shared<Picture>());free=std::prev(picture_pool_.end());}
        auto picture=*free;picture->device=device_;picture->context=context_;
        d.Width=w*scale;d.Height=h*scale;d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        if(picture->width!=d.Width || picture->height!=d.Height){
            picture->web_target.Reset();picture->web_texture.Reset();
            picture->star_target.Reset();picture->star_texture.Reset();
            picture->raster_target.Reset();picture->raster_texture.Reset();
            picture->light_target.Reset();picture->light_texture.Reset();
            if(FAILED(device_->CreateTexture2D(&d,nullptr,picture->texture.ReleaseAndGetAddressOf())) ||
               FAILED(device_->CreateRenderTargetView(picture->texture.Get(),nullptr,picture->rtv.ReleaseAndGetAddressOf())))return {};
            picture->width=d.Width;picture->height=d.Height;
        }
        ID3D11ShaderResourceView* srvs[7]={map_srv_.Get()};

        for(unsigned i=0;i<3;++i)if(layers[i]){
            auto* page=static_cast<Page*>(layers[i]);srvs[i+1]=page->target.srv.Get();
            if(page->ink)srvs[i+4]=page->ink->view.Get();
        }
        D3D11_VIEWPORT viewport{0,0,float(d.Width),float(d.Height),0,1};
        context_->RSSetState(raster_.Get());context_->RSSetViewports(1,&viewport);
        context_->OMSetRenderTargets(1,picture->rtv.GetAddressOf(),nullptr);context_->OMSetBlendState(nullptr,nullptr,~0u);
        context_->IASetInputLayout(nullptr);context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->VSSetShader(scan_vs_.Get(),nullptr,0);context_->PSSetShader(scan_ps_.Get(),nullptr,0);
        context_->PSSetShaderResources(0,7,srvs);context_->Draw(3,0);
        if(!draw_vlm(*picture,d))return {};
        picture->has_raster=materials.enhanced_crt;
        if(materials.enhanced_crt){
            if(!picture->raster_texture && (FAILED(device_->CreateTexture2D(&d,nullptr,&picture->raster_texture)) ||
               FAILED(device_->CreateRenderTargetView(picture->raster_texture.Get(),nullptr,&picture->raster_target))))return {};
            for(unsigned i=0;i<3;++i){
                auto* page=static_cast<Page*>(layers[i]);
                if(page && page->raster){

                    srvs[i+1]=page->raster->target.srv.Get();
                }
            }
            context_->OMSetRenderTargets(1,picture->raster_target.GetAddressOf(),nullptr);
            context_->PSSetShaderResources(0,7,srvs);context_->Draw(3,0);
        }
        picture->has_light_feed=materials.light_trails || materials.enhanced_crt;
        if(picture->has_light_feed){
            // (collection) the light picture at the light pages' scale (light_scale)
            const unsigned ls=light_scale(scale);
            auto ld=d;ld.Width=w*ls;ld.Height=h*ls;
            if(picture->light_texture){D3D11_TEXTURE2D_DESC have;picture->light_texture->GetDesc(&have);
                if(have.Width!=ld.Width || have.Height!=ld.Height){picture->light_texture.Reset();picture->light_target.Reset();}}
            if(!picture->light_texture && (FAILED(device_->CreateTexture2D(&ld,nullptr,&picture->light_texture)) ||
               FAILED(device_->CreateRenderTargetView(picture->light_texture.Get(),nullptr,&picture->light_target))))return {};
            for(unsigned i=0;i<3;++i){
                auto* page=static_cast<Page*>(layers[i]);
                auto& view=srvs[i+1];
                view=nullptr;
                if(page && page->lights){view=page->lights->target.srv.Get();}
            }
            const unsigned light_info[]={ls,ink_pages|(materials.enhanced_crt?0xc0000000u:0x80000000u)};
            context_->UpdateSubresource(map_texture_.Get(),0,&meta,light_info,8,0);
            const D3D11_VIEWPORT lv{0,0,float(ld.Width),float(ld.Height),0,1};context_->RSSetViewports(1,&lv);
            context_->OMSetRenderTargets(1,picture->light_target.GetAddressOf(),nullptr);
            context_->PSSetShaderResources(0,7,srvs);context_->Draw(3,0);
            context_->RSSetViewports(1,&viewport);
        }
        if(materials.enhanced_crt){
            const auto scan_feed=[&](auto member,auto& texture,auto& target){
                if(!texture && (FAILED(device_->CreateTexture2D(&d,nullptr,&texture)) ||
                   FAILED(device_->CreateRenderTargetView(texture.Get(),nullptr,&target))))return false;
                for(unsigned i=0;i<3;++i){
                    auto* page=static_cast<Page*>(layers[i]);
                    auto& view=srvs[i+1];view=nullptr;
                    if(page && (page->*member)){view=(page->*member)->target.srv.Get();}
                }
                const unsigned web_info[]={scale,ink_pages|0x80000000u};
                context_->UpdateSubresource(map_texture_.Get(),0,&meta,web_info,8,0);
                context_->OMSetRenderTargets(1,target.GetAddressOf(),nullptr);
                context_->PSSetShaderResources(0,7,srvs);context_->Draw(3,0);
                return true;
            };
            if(!scan_feed(&Page::web,picture->web_texture,picture->web_target) ||
               !scan_feed(&Page::starfield,picture->star_texture,picture->star_target))return {};
        }
        ID3D11ShaderResourceView* empty[7]{};context_->PSSetShaderResources(0,7,empty);context_->OMSetRenderTargets(0,nullptr,nullptr);
        return picture;
    }
    bool init_emissive_blend(){
        if(emissive_blend_)return true;
        D3D11_BLEND_DESC blend{};auto& rt=blend.RenderTarget[0];rt.BlendEnable=true;
        rt.SrcBlend=rt.SrcBlendAlpha=D3D11_BLEND_ONE;rt.DestBlend=rt.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;
        rt.BlendOp=rt.BlendOpAlpha=D3D11_BLEND_OP_ADD;rt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
        return SUCCEEDED(device_->CreateBlendState(&blend,&emissive_blend_));
    }
    bool draw_blade(tempest2000::RasterPage& raw,const tempest2000::HeatedBlade& blade)override{
        GPU_TIME(special);struct Params{float points[6][4],hues[2][4],heat[4];} p{};
        if(!blade_params_){
            constexpr char program[]=R"(
cbuffer Material:register(b0){float4 points[6];float4 hues[2];float4 heat;};
float cross2(float2 a,float2 b){return a.x*b.y-a.y*b.x;}
float2 outsideEdge(float2 p,float2 a,float2 b){
    float2 e=b-a;
    return p-a-e*saturate(dot(p-a,e)/max(dot(e,e),1e-8));
}
float4 pixel(float4 pos:SV_Position):SV_Target{
    float2 p=pos.xy/heat.w-.5;
    float3 core=0;float coverage=0,emission=0;
    [unroll]for(int f=0;f<2;f++){
        float4 a=points[f*3],b=points[f*3+1],c=points[f*3+2];
        float area=cross2(b.xy-a.xy,c.xy-a.xy);
        if(abs(area)<1e-6)continue;
        float3 weights=float3(cross2(b.xy-p,c.xy-p),cross2(c.xy-p,a.xy-p),cross2(a.xy-p,b.xy-p))/area;
        float2 d0=outsideEdge(p,a.xy,b.xy),d1=outsideEdge(p,b.xy,c.xy),d2=outsideEdge(p,c.xy,a.xy);
        float2 d=dot(d0,d0)<dot(d1,d1)?d0:d1;
        if(dot(d2,d2)<dot(d,d))d=d2;
        bool inside=min(weights.x,min(weights.y,weights.z))>=0;
        float cov=saturate(.5+(inside?1:-1)*length(d)*heat.w);
        float shade=saturate(dot(weights,float3(a.z,b.z,c.z)));
        core=lerp(core,hues[f].rgb*shade,cov/max(coverage+cov,1e-6));
        coverage=saturate(coverage+cov);
        // Stretch the falloff in the direction this face just travelled from.
        float lag=length(heat.xy);float2 dir=heat.xy/max(lag,.0001);
        float along=max(0,dot(d,dir));
        float2 spread=d-dir*along*(lag/(lag+heat.z));
        emission=max(emission,exp2(-dot(spread,spread)/(heat.z*heat.z)));
    }
    float3 glow=float3(.55,.145,.014)*emission*(1-coverage)*hues[0].w;
    if(hues[1].w>0)return float4(glow,0);
    return float4(core*coverage+glow,coverage);
})";
            Ptr<ID3DBlob> ps;D3D11_BUFFER_DESC desc{};desc.ByteWidth=sizeof(p);desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
            if(!fullscreen_vertex() || !init_emissive_blend() ||
               FAILED(D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,"pixel","ps_5_0",0,0,&ps,nullptr)) ||
               FAILED(device_->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&blade_ps_)) ||
               FAILED(device_->CreateBuffer(&desc,nullptr,&blade_params_)))return false;
        }
        auto& page=static_cast<Page&>(raw);page.flatten_text();
        if(materials.enhanced_crt && page.raster && !draw_blade(*page.raster,blade))return false;

        float left=384,top=280,right=0,bottom=0;
        for(unsigned f=0;f<2;++f){
            const auto& face=blade.faces[f];const auto hue=tempest2000::decode_jaguar_colour(uint16_t(face.chroma*256+255));
            p.hues[f][0]=hue.red/255.f;p.hues[f][1]=hue.green/255.f;p.hues[f][2]=hue.blue/255.f;
            for(unsigned i=0;i<3;++i){
                const auto& v=face.points[i];auto* point=p.points[f*3+i];
                point[0]=v.x+page.padding;point[1]=v.y;point[2]=v.shade/255.f;
                left=std::min(left,point[0]);right=std::max(right,point[0]);top=std::min(top,v.y);bottom=std::max(bottom,v.y);
            }
        }
        p.hues[0][3]=materials.remaster?materials.shot_glow:1.f;
        if(materials.remaster){
            const float cx=(left+right)*.5f,cy=(top+bottom)*.5f;
            for(auto& point:p.points){
                const float dx=point[0]-cx,dy=point[1]-cy,d=std::max(.001f,std::hypot(dx,dy));
                point[0]+=materials.shot_size*dx/d;point[1]+=materials.shot_size*dy/d;
            }
            left-=materials.shot_size;right+=materials.shot_size;top-=materials.shot_size;bottom+=materials.shot_size;
        }
        p.heat[0]=blade.lag_x;p.heat[1]=blade.lag_y;p.heat[2]=blade.radius;p.heat[3]=float(page.scale);
        const float margin=1+3*(blade.radius+std::hypot(blade.lag_x,blade.lag_y));
        left=std::clamp(std::floor(left-margin),0.f,float(page.columns()));right=std::clamp(std::ceil(right+margin),0.f,float(page.columns()));
        top=std::clamp(std::floor(top-margin),0.f,280.f);bottom=std::clamp(std::ceil(bottom+margin),0.f,280.f);
        if(right<=left || bottom<=top)return true;
        page.mark(left-float(page.padding),right-float(page.padding));
        page.flatten_text();ContextScope restore(*this);
        D3D11_VIEWPORT vp{left*page.scale,top*page.scale,(right-left)*page.scale,(bottom-top)*page.scale,0,1};
        context_->RSSetViewports(1,&vp);context_->RSSetState(raster_.Get());
        context_->IASetInputLayout(nullptr);context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->VSSetShader(scan_vs_.Get(),nullptr,0);context_->PSSetShader(blade_ps_.Get(),nullptr,0);
        context_->UpdateSubresource(blade_params_.Get(),0,nullptr,&p,0,0);context_->PSSetConstantBuffers(0,1,blade_params_.GetAddressOf());
        context_->OMSetRenderTargets(1,page.target.view.GetAddressOf(),nullptr);context_->OMSetBlendState(emissive_blend_.Get(),nullptr,~0u);
        context_->Draw(3,0);
        if(materials.light_trails && materials.shot_glow>0){
            if(!page.lights)page.lights=new_light_page(page);
            p.hues[1][3]=1;
            const float ls=float(page.lights->scale);p.heat[3]=ls;   // (collection) the light page's own scale
            const D3D11_VIEWPORT lvp{left*ls,top*ls,(right-left)*ls,(bottom-top)*ls,0,1};
            context_->RSSetViewports(1,&lvp);
            context_->UpdateSubresource(blade_params_.Get(),0,nullptr,&p,0,0);
            context_->OMSetRenderTargets(1,page.lights->target.view.GetAddressOf(),nullptr);
            context_->Draw(3,0);
        }
        page.bottom=std::max(page.bottom,unsigned(bottom)*page.scale);return true;
    }
    bool draw_shot(tempest2000::RasterPage& raw,std::span<const uint8_t> art,unsigned variant,
                   float cx,float cy,float spacing)override{
        GPU_TIME(special);constexpr int side=26,pad=5;
        if(variant>=2)return false;
        if(!init_emissive_blend())return false;
        if(!shot_rect_){
            constexpr char program[]=R"(
cbuffer Bounds:register(b0){float4 rect;};
Texture2D<float4> art:register(t0);SamplerState smoothArt:register(s0);
struct P{float4 pos:SV_Position;float2 uv:TEXCOORD;};
P vertex(uint id:SV_VertexID){P p;p.uv=float2(id&1,id>>1);p.pos=float4(rect.xy+p.uv*rect.zw,0,1);return p;}
float4 pixel(P p):SV_Target{return art.Sample(smoothArt,p.uv);}
)";
            Ptr<ID3DBlob> vs,ps;
            D3D11_SAMPLER_DESC sampler{};sampler.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
            sampler.MaxLOD=D3D11_FLOAT32_MAX;sampler.MaxAnisotropy=1;sampler.ComparisonFunc=D3D11_COMPARISON_NEVER;
            D3D11_BUFFER_DESC buf{};buf.ByteWidth=16;buf.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
            if(FAILED(D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,"vertex","vs_5_0",0,0,&vs,nullptr)) ||
               FAILED(D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,"pixel","ps_5_0",0,0,&ps,nullptr)) ||
               FAILED(device_->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&shot_vs_)) ||
               FAILED(device_->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&shot_ps_)) ||
               FAILED(device_->CreateSamplerState(&sampler,&shot_sampler_)) || FAILED(device_->CreateBuffer(&buf,nullptr,&shot_rect_)))return false;
        }
        auto& texture=shot_textures_[variant+(materials.remaster?2:0)];
        if(!texture){
            std::array<uint32_t,side*side> pixels{};
            std::array<std::array<float,3>,side*side> halo{};
            for(int y=0;y<16;++y)for(int x=0;x<16;++x){
                const auto pos=2*(320*y+x);
                const uint16_t cry=uint16_t(art[pos]*256+art[pos+1]);
                if(!cry)continue;
                const auto c=tempest2000::decode_jaguar_colour(cry);
                pixels[(pad+y)*side+pad+x]=0xff000000u|(c.blue<<16)|(c.green<<8)|c.red;
                if(materials.remaster)continue;
                for(int j=-pad;j<=pad;++j)for(int i=-pad;i<=pad;++i){
                    const float light=.025f*std::exp(-(i*i+j*j)/8.f);
                    auto& glow=halo[(pad+y+j)*side+pad+x+i];
                    glow[0]+=light*c.red;glow[1]+=light*c.green;glow[2]+=light*c.blue;
                }
            }
            for(size_t i=0;i<pixels.size();++i)if(!pixels[i]){
                const auto& c=halo[i];
                const auto r=unsigned(std::lround(c[0])),g=unsigned(std::lround(c[1])),b=unsigned(std::lround(c[2]));
                pixels[i]=r|(g<<8)|(b<<16)|(std::max({r,g,b})<<24);
            }
            D3D11_TEXTURE2D_DESC d{};d.Width=d.Height=side;d.ArraySize=d.SampleDesc.Count=1;
            d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
            d.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
            Ptr<ID3D11Texture2D> tex;
            if(FAILED(device_->CreateTexture2D(&d,nullptr,&tex)) || FAILED(device_->CreateShaderResourceView(tex.Get(),nullptr,&texture)))return false;
            context_->UpdateSubresource(tex.Get(),0,nullptr,pixels.data(),side*4,0);
            context_->GenerateMips(texture.Get());
        }
        auto& page=static_cast<Page&>(raw);page.flatten_text();
        if(materials.enhanced_crt && page.raster && !draw_shot(*page.raster,art,variant,cx,cy,spacing))return false;
        ContextScope restore(*this);
        const float size=side*spacing,left=cx+.5f-size/2,top=cy+.5f-size/2;
        page.mark(left,left+size);
        const float bounds[]={2*(left+page.padding)/page.columns()-1,1-top/140,2*size/page.columns(),-size/140};
        D3D11_VIEWPORT viewport{0,0,float(page.scale*page.columns()),float(page.scale*280),0,1};
        context_->UpdateSubresource(shot_rect_.Get(),0,nullptr,bounds,0,0);
        context_->RSSetState(raster_.Get());context_->RSSetViewports(1,&viewport);
        context_->IASetInputLayout(nullptr);context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        context_->VSSetShader(shot_vs_.Get(),nullptr,0);context_->VSSetConstantBuffers(0,1,shot_rect_.GetAddressOf());
        context_->PSSetShader(shot_ps_.Get(),nullptr,0);context_->PSSetSamplers(0,1,shot_sampler_.GetAddressOf());
        context_->PSSetShaderResources(0,1,texture.GetAddressOf());context_->OMSetRenderTargets(1,page.target.view.GetAddressOf(),nullptr);
        context_->OMSetBlendState(emissive_blend_.Get(),nullptr,~0u);context_->Draw(4,0);
        page.bottom=std::max(page.bottom,unsigned(std::clamp(std::ceil(top+size),0.f,280.f))*page.scale);
        return true;
    }
    bool ground_plane(tempest2000::RasterPage& raw,std::span<const uint8_t> art,std::span<const tempest2000::GroundRow> rows,
                      unsigned scale,unsigned height,bool from_top)override{
        GPU_TIME(special);
        if(!ground_ps_){
            constexpr char program[]=R"(
Texture2D<uint2> art:register(t0);
cbuffer Rows:register(b0){int4 lines[128];uint scale;uint height;uint top;uint smoothGround;uint4 hues[64];int origin;};
float4 vertex(uint id:SV_VertexID):SV_Position{return float4(id&1?1:-1,id&2?-1:1,0,1);}
float3 groundColour(int2 cell,int light){
    uint2 texel=art.Load(int3(clamp(cell,int2(0,0),int2(319,127)),0));
    uint hue=hues[texel.x/4][texel.x%4];
    uint v=clamp(int(texel.y)+light,0,255);
    return (uint3(hue>>16,(hue>>8)&255,hue&255)*v/255)/255.;
}
float4 pixel(float4 p:SV_Position):SV_Target{
    float x=p.x/scale-.5+origin,y=top?p.y/scale-.5:height-.5-p.y/scale;
    uint rowIndex=clamp(int(floor(y+.5)),0,127);int4 r=lines[rowIndex];if(r.w==256)discard;
    int phase=r.z&0xffffff;
    float2 uv;
    if(scale==1){
        int fixedX=asint(asuint(r.x)+asuint(int(x))*asuint(r.y));
        int sx=fixedX>>16;if(sx<0 || sx>=320)discard;
        return float4(groundColour(int2(sx,abs(phase-8388607)>>16),r.w),1);
    }else{
        uint other=clamp(int(rowIndex)+(y<rowIndex?-1:1),0,127);int4 n=lines[other];
        float t=n.w==256?0:abs(y-rowIndex)*(128.-other)/(128.-y);
        int delta=asint(asuint(n.z)-asuint(r.z));
        float row=frac((phase+t*delta)/16777216.)*16777216.;
        uv=float2(lerp(float(r.x),float(n.x),t)+x*lerp(float(r.y),float(n.y),t),abs(row-8388607.))/65536.;
    }
    if(uv.x<0 || uv.x>=320)discard;
    if(!smoothGround)return float4(groundColour(int2(uv),r.w),1);
    float2 centered=uv-.5;
    int2 i=int2(floor(centered));float2 f=frac(centered);
    return float4(lerp(lerp(groundColour(i,r.w),groundColour(i+int2(1,0),r.w),f.x),
                       lerp(groundColour(i+int2(0,1),r.w),groundColour(i+1,r.w),f.x),f.y),1);
})";
            Ptr<ID3DBlob> vs,ps;
            D3D11_BUFFER_DESC d{};d.ByteWidth=128*16+16+256*4+16;d.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
            if(FAILED(D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,"vertex","vs_5_0",0,0,&vs,nullptr)) ||
               FAILED(D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,"pixel","ps_5_0",0,0,&ps,nullptr)) ||
               FAILED(device_->CreateBuffer(&d,nullptr,&ground_params_)) ||
               FAILED(device_->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&ground_vs_)) ||
               FAILED(device_->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&ground_ps_)))return false;
        }
        if(art.data()!=ground_source_ || !ground_srv_){
            D3D11_TEXTURE2D_DESC d{};d.Width=320;d.Height=128;d.ArraySize=d.MipLevels=d.SampleDesc.Count=1;
            d.Format=DXGI_FORMAT_R8G8_UINT;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;d.Usage=D3D11_USAGE_IMMUTABLE;
            D3D11_SUBRESOURCE_DATA data{art.data(),640,0};Ptr<ID3D11Texture2D> texture;
            if(FAILED(device_->CreateTexture2D(&d,&data,&texture)) ||
               FAILED(device_->CreateShaderResourceView(texture.Get(),nullptr,ground_srv_.ReleaseAndGetAddressOf())))return false;
            ground_source_=art.data();
        }
        struct Params {std::array<tempest2000::GroundRow,128> rows;unsigned scale,height,top,pad;std::array<unsigned,256> hues;int origin[4];};
        static const auto hues=[]{
            std::array<unsigned,256> result{};
            for(unsigned i=0;i<256;++i){
                const auto c=tempest2000::decode_jaguar_colour(uint16_t(i*256+255));
                result[i]=(c.red<<16)|(c.green<<8)|c.blue;
            }
            return result;
        }();
        Params p{{},scale,height,unsigned(from_top),unsigned(!materials.remaster && scale>1),hues};std::copy(rows.begin(),rows.end(),p.rows.begin());
        auto& page=static_cast<Page&>(raw);
        page.flatten_text();
        if(materials.enhanced_crt && page.raster)page.raster->flatten_text();
        page.wide_ink=page.padding!=0;   // (collection) the plane spans the margin
        p.origin[0]=-int(page.padding);
        ContextScope scope(*this);
        D3D11_VIEWPORT viewport{0,float((from_top?0:height-128)*scale),float(page.columns()*scale),float(128*scale),0,1};
        context_->RSSetState(raster_.Get());context_->RSSetViewports(1,&viewport);
        context_->IASetInputLayout(nullptr);context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        context_->OMSetBlendState(nullptr,nullptr,~0u);
        context_->UpdateSubresource(ground_params_.Get(),0,nullptr,&p,0,0);
        context_->VSSetShader(ground_vs_.Get(),nullptr,0);context_->PSSetShader(ground_ps_.Get(),nullptr,0);
        context_->PSSetConstantBuffers(0,1,ground_params_.GetAddressOf());context_->PSSetShaderResources(0,1,ground_srv_.GetAddressOf());
        auto draw=[&](Page& dest){
            context_->OMSetRenderTargets(1,dest.target.view.GetAddressOf(),nullptr);
            context_->Draw(4,0);
            dest.bottom=std::max(dest.bottom,(from_top?128:height)*scale);
        };
        draw(page);
        if(materials.enhanced_crt && page.raster)draw(*page.raster);
        context_->OMSetRenderTargets(0,nullptr,nullptr);
        return true;
    }
    bool store_page(tempest2000::RasterPage& raw,const tempest2000::RasterPicture& source,unsigned w,unsigned h,unsigned source_x=0)override{
        GPU_TIME(special);const auto* image=dynamic_cast<const Picture*>(&source);
        if(!image || image->format!=DXGI_FORMAT_R32_UINT)return false;
        ContextScope scope(*this);
        if(!store_ps_){
            constexpr char program[]=R"(Texture2D<uint> tex:register(t0);
cbuffer Window:register(b0){int2 offset;};
float4 main(float4 pos:SV_Position):SV_Target{uint c=tex.Load(int3(int2(pos.xy)+offset,0));return float4(float3(c>>16,(c>>8)&255,c&255)/255,1);})";
            Ptr<ID3DBlob> ps;
            if(FAILED(D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,&ps,nullptr)) ||
               FAILED(device_->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&store_ps_)))return false;
        }
        if(!fullscreen_vertex())return false;
        Ptr<ID3D11ShaderResourceView> srv;
        if(FAILED(device_->CreateShaderResourceView(image->texture.Get(),nullptr,&srv)))return false;
        auto& page=static_cast<Page&>(raw);page.flatten_text();
        if(materials.enhanced_crt && page.raster && !store_page(*page.raster,source,w,h,source_x))return false;

        const unsigned inset=page.padding*page.scale;
        page.wide_ink=inset && source_x>=inset;
        w+=2*inset;
        D3D11_VIEWPORT viewport{0,0,float(w),float(h),0,1};
        context_->RSSetViewports(1,&viewport);context_->RSSetState(raster_.Get());
        context_->OMSetRenderTargets(1,page.target.view.GetAddressOf(),nullptr);context_->OMSetBlendState(nullptr,nullptr,~0u);
        context_->IASetInputLayout(nullptr);context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        if(!store_offset_){
            D3D11_BUFFER_DESC desc{};desc.ByteWidth=16;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
            if(FAILED(device_->CreateBuffer(&desc,nullptr,&store_offset_)))return false;
        }
        const unsigned offset[4]={source_x-inset};
        context_->UpdateSubresource(store_offset_.Get(),0,nullptr,offset,0,0);
        context_->PSSetConstantBuffers(0,1,store_offset_.GetAddressOf());
        context_->VSSetShader(scan_vs_.Get(),nullptr,0);context_->PSSetShader(store_ps_.Get(),nullptr,0);
        context_->PSSetShaderResources(0,1,srv.GetAddressOf());context_->Draw(3,0);
        ID3D11ShaderResourceView* none=nullptr;context_->PSSetShaderResources(0,1,&none);context_->OMSetRenderTargets(0,nullptr,nullptr);
        if(page.web){
            const D3D11_RECT replaced{0,0,LONG(w),LONG(h)};const float black[4]{};
            context1_->ClearView(page.web->target.view.Get(),black,&replaced,1);
        }
        if(page.starfield){
            const D3D11_RECT replaced{0,0,LONG(w),LONG(h)};const float black[4]{};
            context1_->ClearView(page.starfield->target.view.Get(),black,&replaced,1);
        }
        if(page.lights){
            // Copied framebuffer history replaces these pixels without emitting new light.
            const unsigned ls=page.lights->scale,s=page.scale;   // (collection) its own scale
            const D3D11_RECT replaced{0,0,LONG((w*ls+s-1)/s),LONG((h*ls+s-1)/s)};
            const float black[4]{};
            context1_->ClearView(page.lights->target.view.Get(),black,&replaced,1);
        }
        page.bottom=std::max(page.bottom,h);return true;
    }
private:
    // (collection) T2.5K: the light synth's newest picture laid under the scanned picture: it shows only where the
    // game's picture is dark (a copy of it read back in the pass), so the web, enemies, HUD and the bonus ground stay
    // as they are. Faded in while stars are being hidden and out when they stop (the title).
    Ptr<ID3D11Texture2D> vlm_texture_,vlm_under_;Ptr<ID3D11ShaderResourceView> vlm_srv_,vlm_under_srv_;
    Ptr<ID3D11PixelShader> vlm_ps_;Ptr<ID3D11SamplerState> vlm_sampler_;
    Ptr<ID3D11Buffer> vlm_params_;
    uint64_t vlm_version_=0;int vlm_width_=0;float vlm_fade_=0,vlm_pull_=0,vlm_bend_=0,vlm_slam_=-1,vlm_slam_from_=0;long long vlm_last_ns_=0;
    bool draw_vlm(Picture& picture,const D3D11_TEXTURE2D_DESC& desc){
        const unsigned width=desc.Width,height=desc.Height;
        auto& layer=t2k_vlm::layer();
        const long long now=t2k_vlm::now_ns();
        const float dt=vlm_last_ns_?float(std::min(now-vlm_last_ns_,100000000ll))/1e9f:0;vlm_last_ns_=now;
        const bool want=materials.vlm>0 && layer.running && !layer.bonus && (now-layer.last_stars_ns<250000000ll || layer.arriving);
        vlm_fade_=std::clamp(vlm_fade_+(want?dt:-dt)/.4f,0.f,1.f);
        if(materials.vlm<=0 || !layer.running)vlm_fade_=0;
        // (owner) leaving a web: the light synth falls into a black hole (k.w below) - in over 2.5 s (owner: "see it
        // transform"); when the next web comes it slams back in 0.3 s from wherever it got to, a little past (the
        // picture bulges out for a moment, k.w < 0) and settling ("slamming back into this reality")
        if(layer.warping){vlm_pull_=std::min(1.f,vlm_pull_+dt/2.5f);vlm_slam_=-1;
            vlm_bend_=vlm_pull_*vlm_pull_*(3-2*vlm_pull_);}
        else if(vlm_pull_>0){vlm_slam_=0;vlm_slam_from_=vlm_bend_;vlm_pull_=0;}
        if(vlm_slam_>=0){
            vlm_slam_+=dt/.3f;
            const float t=std::min(vlm_slam_,1.f);
            vlm_bend_=vlm_slam_from_*std::cos(1.5f*3.14159265f*t)*(1-t)*(1-t);
            if(vlm_slam_>=1){vlm_slam_=-1;vlm_bend_=0;}
        }
        if(vlm_fade_<=0)return true;
        if(!vlm_ps_){
            // under = the game's light: max channel; the synth fades out over the first quarter of brightness
            constexpr char program[]=R"(
Texture2D vlm:register(t0);Texture2D game:register(t1);SamplerState s:register(s0);
cbuffer Params:register(b0){float4 k;float4 v;};
float4 pixel(float4 pos:SV_Position):SV_Target{
    float4 g=game.Load(int3(pos.xy,0));
    float light=max(g.r,max(g.g,g.b));
    float under=saturate(1-light*4);under*=under;
    float2 uv=pos.xy/k.yz;
    // (owner) leaving a web, a black hole (k.w 0..1, eased): the edges stay where they are and the picture is drawn
    // straight in towards the centre - each point shows what lies further out along its own line (radius^(1-0.5p);
    // the radius 1 all round the screen's edge, so no edge moves and nothing is read from beyond it; no swirl). Kept granular (owner: the smear was too clean): stretched at most 2x along a line
    // (0.85 was 7x at the edges), and the light synth's own pixels shown unsmoothed as it goes in
    float p=k.w;   // eased on the CPU; < 0 = bulging out (the slam back)
    float2 aspect=float2(k.y/k.z,1);
    float2 d=uv-.5;
    float r=2*max(abs(d.x),abs(d.y));
    float3 c=vlm.Sample(s,uv).rgb;
    if(p!=0 && r>0){
        d*=pow(r,-.5*p);
        uv=.5+d;
        float w,h;vlm.GetDimensions(w,h);
        float3 grain=vlm.Load(int3(clamp(int2(uv*float2(w,h)),0,int2(w,h)-1),0)).rgb;
        c=lerp(vlm.Sample(s,uv).rgb,grain,saturate(abs(p)*2));
    }
    return float4(g.rgb+c*k.x*under,g.a);
})";
            Ptr<ID3DBlob> ps;
            D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sd.MaxLOD=D3D11_FLOAT32_MAX;
            D3D11_BUFFER_DESC bd{};bd.ByteWidth=32;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
            if(!fullscreen_vertex() ||
               FAILED(D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,"pixel","ps_5_0",0,0,&ps,nullptr)) ||
               FAILED(device_->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&vlm_ps_)) ||
               FAILED(device_->CreateSamplerState(&sd,&vlm_sampler_)) ||
               FAILED(device_->CreateBuffer(&bd,nullptr,&vlm_params_)))return false;
        }
        {
            std::lock_guard lock(layer.picture_mutex);
            if(layer.version!=vlm_version_ && layer.width>0 && layer.picture.size()>=size_t(layer.width)*240){
                if(layer.width!=vlm_width_){
                    D3D11_TEXTURE2D_DESC t{};t.Width=unsigned(layer.width);t.Height=240;t.MipLevels=t.ArraySize=1;
                    t.Format=DXGI_FORMAT_B8G8R8X8_UNORM;t.SampleDesc.Count=1;t.BindFlags=D3D11_BIND_SHADER_RESOURCE;
                    if(FAILED(device_->CreateTexture2D(&t,nullptr,vlm_texture_.ReleaseAndGetAddressOf())) ||
                       FAILED(device_->CreateShaderResourceView(vlm_texture_.Get(),nullptr,vlm_srv_.ReleaseAndGetAddressOf())))return false;
                    vlm_width_=layer.width;
                }
                context_->UpdateSubresource(vlm_texture_.Get(),0,nullptr,layer.picture.data(),unsigned(layer.width)*4,0);
                vlm_version_=layer.version;
            }
        }
        if(!vlm_srv_)return true;
        if(vlm_under_){D3D11_TEXTURE2D_DESC have;vlm_under_->GetDesc(&have);
            if(have.Width!=width || have.Height!=height){vlm_under_.Reset();vlm_under_srv_.Reset();}}
        if(!vlm_under_){
            auto u=desc;u.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            if(FAILED(device_->CreateTexture2D(&u,nullptr,&vlm_under_)) ||
               FAILED(device_->CreateShaderResourceView(vlm_under_.Get(),nullptr,&vlm_under_srv_)))return false;
        }
        context_->OMSetRenderTargets(0,nullptr,nullptr);
        context_->CopyResource(vlm_under_.Get(),picture.texture.Get());
        context_->OMSetRenderTargets(1,picture.rtv.GetAddressOf(),nullptr);
        const float params[8]={materials.vlm*vlm_fade_,float(width),float(height),vlm_bend_,0,0,0,0};
        context_->UpdateSubresource(vlm_params_.Get(),0,nullptr,params,0,0);
        ID3D11ShaderResourceView* none[7]{};context_->PSSetShaderResources(0,7,none);
        context_->PSSetShader(vlm_ps_.Get(),nullptr,0);
        context_->PSSetConstantBuffers(0,1,vlm_params_.GetAddressOf());
        context_->PSSetSamplers(0,1,vlm_sampler_.GetAddressOf());
        ID3D11ShaderResourceView* both[2]={vlm_srv_.Get(),vlm_under_srv_.Get()};
        context_->PSSetShaderResources(0,2,both);
        context_->Draw(3,0);
        context_->PSSetShaderResources(0,7,none);
        context_->PSSetShader(scan_ps_.Get(),nullptr,0);
        return true;
    }
    bool fullscreen_vertex(){
        if(scan_vs_)return true;
        constexpr char source[]="float4 main(uint id:SV_VertexID):SV_Position{return float4(id==1?3:-1,id==2?-3:1,0,1);}";
        Ptr<ID3DBlob> vs;
        return SUCCEEDED(D3DCompile(source,sizeof(source)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,&vs,nullptr)) &&
               SUCCEEDED(device_->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&scan_vs_));
    }
    Ptr<ID3D11RenderTargetView> polygon_target_;
    Ptr<ID3D11ShaderResourceView> polygon_texture_;
    Ptr<ID3D11PixelShader> polygon_copy_;
    Ptr<ID3D11Buffer> polygon_scale_;
    unsigned polygon_width_=0,polygon_height_=0,polygon_samples_=0;
    bool native_polygon_target(unsigned w,unsigned h,unsigned samples){
        if(polygon_copy_ && w==polygon_width_ && h==polygon_height_ && samples==polygon_samples_)return true;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=w;desc.Height=h;desc.MipLevels=desc.ArraySize=1;desc.SampleDesc.Count=samples;
        desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        Ptr<ID3D11Texture2D> texture;
        constexpr char single[]=R"(Texture2D faces;cbuffer Scale{float2 ratio;};
            float4 main(float4 p:SV_Position):SV_Target{return faces.Load(int3(uint2(p.xy*ratio),0));})";
        constexpr char multi[]=R"(Texture2DMS<float4> faces;cbuffer Scale{float2 ratio;};
            float4 main(float4 p:SV_Position):SV_Target{
                uint w,h,n;faces.GetDimensions(w,h,n);
                int2 pos=int2(p.xy*ratio);float4 sum=0;
                for(uint i=0;i<n;++i)sum+=faces.Load(pos,i);
                return sum/n;
            })";
        Ptr<ID3DBlob> code;D3D11_BUFFER_DESC buffer{};buffer.ByteWidth=16;buffer.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        Ptr<ID3D11RenderTargetView> target;Ptr<ID3D11ShaderResourceView> srv;
        if(FAILED(device_->CreateTexture2D(&desc,nullptr,&texture)) ||
           FAILED(device_->CreateRenderTargetView(texture.Get(),nullptr,&target)) ||
           FAILED(device_->CreateShaderResourceView(texture.Get(),nullptr,&srv)))return false;
        polygon_target_=std::move(target);polygon_texture_=std::move(srv);polygon_width_=w;polygon_height_=h;
        polygon_samples_=samples;
        const char* shader=samples>1?multi:single;
        polygon_copy_.Reset();polygon_scale_.Reset();
        return init_emissive_blend() && fullscreen_vertex() &&
            SUCCEEDED(device_->CreateBuffer(&buffer,nullptr,&polygon_scale_)) &&
            SUCCEEDED(D3DCompile(shader,std::char_traits<char>::length(shader),nullptr,nullptr,nullptr,"main","ps_5_0",0,0,&code,nullptr)) &&
            SUCCEEDED(device_->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&polygon_copy_));
    }
    bool draw(Page& page,std::span<const tempest2000::WebTriangle> triangles,std::span<const tempest2000::Photon> stars,
              std::span<const tempest2000::WebBeam> beams,unsigned scale,float horizontal){
        GPU_TIME(draw);ContextScope context_scope(*this);
        const float width=float(page.columns()),height=280;
        float bottom=0,left=width,right=0,top=height;
        if(page.padding && !page.wide_ink){   // (collection) margin_used
            for(const auto& t:triangles)for(const auto& q:t.points)page.mark(q.x,q.x+1);
            for(const auto& q:stars){const float r=4*std::abs(q.weight)+4;page.mark(q.x-r,q.x+r);}
            for(const auto& b:beams){const float r=4*b.weight*horizontal+4;
                page.mark(std::min(b.first.x,b.last.x)-r,std::max(b.first.x,b.last.x)+r);}
        }
        vertices_.clear();
        for(const auto& tri:triangles){
            for(unsigned i=0;i<3;++i){
                const auto& p=tri.points[i];
                bottom=std::max(bottom,p.y+.5f);left=std::min(left,p.x+page.padding);right=std::max(right,p.x+page.padding+1);top=std::min(top,p.y);
                const auto chroma=tri.multicolour?tri.vertex_chroma[i]:tri.chroma;
                const auto hue=tempest2000::decode_jaguar_colour((unsigned(chroma)<<8)|255);
                float value=p.shade/(255.f*255.f);
                if(materials.vlm>0 && tri.role==tempest2000::DrawRole::web)value*=1-materials.web_clear;
                vertices_.push_back({2*(p.x+page.padding+.5f)/width-1,1-2*(p.y+.5f)/height,
                                     hue.red*value,hue.green*value,hue.blue*value});
            }
        }
        const float face_bottom=bottom+1;
        glow_vertices_.clear();
        const auto append=[&](tempest2000::WebPoint a,tempest2000::WebPoint b,unsigned chroma,float weight){
            const auto hue=tempest2000::decode_jaguar_colour(uint16_t((chroma<<8)|255));
            const float dx=(b.x-a.x)/horizontal,dy=b.y-a.y,len=std::hypot(dx,dy);
            const float ux=len?dx/len:1,uy=len?dy/len:0,r=4*weight;
            bottom=std::max(bottom,std::max(a.y,b.y)+.5f+r);
            const auto quad=[&](float from,float to,float tex0,float tex1,float top,float bottom,float shade0,float shade1){
                for(int corner:{0,1,2,2,1,3}){
                    const bool end=corner&1,lower=corner&2;
                    const float u=end?to:from,v=lower?r:-r;
                    const float x=a.x+(u*ux-v*uy)*horizontal,y=a.y+u*uy+v*ux;
                    glow_vertices_.push_back({2*(x+page.padding+.5f)/width-1,1-2*(y+.5f)/height,
                        end?tex1:tex0,lower?bottom:top,end?shade1:shade0,float(hue.red),float(hue.green),float(hue.blue)});
                }
            };
            quad(-r,0,767.999f,256,0,1023.999f,a.shade,a.shade);
            if(len>0)quad(0,len,768.5f,768.5f,0,1023.999f,a.shade,b.shade);
            const float cap_shade=len?b.shade:a.shade;
            quad(len,len+r,256,767.999f,0,1023.999f,cap_shade,cap_shade);
        };
        static const auto palette=[]{
            std::array<uint32_t,256> colours{};
            for(unsigned i=0;i<256;++i){
                const auto hue=tempest2000::decode_jaguar_colour((i<<8)|255);
                colours[i]=(hue.red<<16)|(hue.green<<8)|hue.blue;
            }
            return colours;
        }();
        using tempest2000::DrawRole;
        if(materials.remaster && !init_emissive_blend())return false;
        std::vector<std::pair<unsigned,unsigned>> star_ranges;
        photons_.clear();photons_.reserve(stars.size());
        bool hid_stars=false;
        for(const auto& p:stars){
            float weight=p.weight;
            unsigned shade=p.colour&255;
            const auto colour=palette[p.colour>>8];
            // (collection) T2.5K: the stars hidden, the light synth shown where they were (vlm_layer.h)
            if(materials.remaster && materials.vlm>0 && !t2k_vlm::layer().bonus && (p.role==DrawRole::starfield || p.role==DrawRole::star_plane)){hid_stars=true;continue;}
            if(materials.remaster){
                if(p.role==DrawRole::starfield)weight=-weight;
                else{
                    weight*=materials.particle*.65f;
                    if(p.role==DrawRole::spawn)weight*=materials.spawn*(2.f/3)*std::clamp(shade/255.f,.3f,1.f);
                    if(p.role==DrawRole::power_up){
                        shade=std::max(shade,unsigned(materials.power_floor*255));
                        if(materials.power_glow>0)photons_.push_back({p.x,p.y,-(1.f+materials.power_glow),colour|(unsigned(std::min(255.f,90*materials.power_glow))<<24)});
                    }
                }
            }
            bottom=std::max(bottom,p.y+.5f+4*std::abs(weight));
            if(materials.enhanced_crt && (p.role==DrawRole::starfield || p.role==DrawRole::star_plane)){
                const auto index=unsigned(photons_.size());
                if(!star_ranges.empty() && star_ranges.back().second==index)++star_ranges.back().second;
                else star_ranges.emplace_back(index,index+1);
            }
            photons_.push_back({p.x,p.y,weight,colour|(shade<<24)});
        }
        if(hid_stars)t2k_vlm::layer().last_stars_ns=t2k_vlm::now_ns();
        std::vector<std::pair<unsigned,unsigned>> web_ranges;
        for(const auto& b:beams){
            const unsigned first=unsigned(glow_vertices_.size());
            float weight=b.weight;
            if(materials.remaster){
                weight*=materials.line*.5f;
                if(b.role==DrawRole::bolt){
                    if(materials.bolt>0)weight=materials.bolt*.5f;
                    if(materials.bolt_glow){
                        auto a=b.first,z=b.last;a.shade*=.25f;z.shade*=.25f;
                        append(a,z,b.chroma,weight*2);
                    }
                }
            }
            if(materials.enhanced_crt){
                auto a=b.first,z=b.last;a.shade*=.18f;z.shade*=.18f;
                append(a,z,b.chroma,1.75f*weight);
            }
            append(b.first,b.last,b.chroma,weight);
            if(materials.enhanced_crt && b.role==DrawRole::web){
                const unsigned end=unsigned(glow_vertices_.size());
                if(!web_ranges.empty() && web_ranges.back().second==first)web_ranges.back().second=end;
                else web_ranges.emplace_back(first,end);
            }
        }
        if((!stars.empty() || !beams.empty()) && !init_glow())return false;
        if(!upload(photons_,photon_buffer_,photon_capacity_) || !upload(vertices_,buffer_,capacity_) || !upload(glow_vertices_,glow_buffer_,glow_capacity_))return false;
        const unsigned stride=sizeof(Vertex),glow_stride=sizeof(GlowVertex),offset=0;
        const D3D11_VIEWPORT viewport{0,0,width*scale,height*scale,0,1};
        // (collection) a light page: its own scale
        const auto light_view=[&]{
            const float ls=float(page.lights->scale);
            const D3D11_VIEWPORT v{0,0,width*ls,height*ls,0,1};context_->RSSetViewports(1,&v);
        };
        context_->RSSetState(raster_.Get());context_->RSSetViewports(1,&viewport);
        context_->OMSetRenderTargets(1,page.target.view.GetAddressOf(),nullptr);
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        const auto bind_glow=[&]{
            context_->PSSetShaderResources(0,1,(materials.remaster?disc_texture_:glow_texture_).GetAddressOf());
            context_->PSSetSamplers(0,1,beam_sampler_.GetAddressOf());
            context_->OMSetBlendState(materials.remaster?emissive_blend_.Get():additive_.Get(),nullptr,~0u);
            context_->PSSetShader(materials.remaster?solid_ps_.Get():glow_ps_.Get(),nullptr,0);
        };
        if(!photons_.empty()){
            const float transform[]={2.f/width,-2.f/height,(1.f+2*page.padding)/width-1,1-1.f/height,horizontal,0,0,0};
            context_->UpdateSubresource(photon_transform_.Get(),0,nullptr,transform,0,0);
            context_->VSSetConstantBuffers(0,1,photon_transform_.GetAddressOf());
            const unsigned instance_stride=sizeof(PhotonInstance);
            bind_glow();
            context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
            context_->IASetInputLayout(photon_layout_.Get());
            context_->IASetVertexBuffers(0,1,photon_buffer_.GetAddressOf(),&instance_stride,&offset);
            context_->VSSetShader(photon_vs_.Get(),nullptr,0);
            context_->DrawInstanced(4,unsigned(photons_.size()),0,0);
            if(!star_ranges.empty()){
                if(!page.starfield)page.starfield=new_page(scale,nullptr,nullptr,page.padding);

                context_->OMSetRenderTargets(1,page.starfield->target.view.GetAddressOf(),nullptr);
                for(auto [first,end]:star_ranges)context_->DrawInstanced(4,end-first,0,first);
                context_->OMSetRenderTargets(1,page.target.view.GetAddressOf(),nullptr);
            }
            if(materials.light_trails && page.lights){
                light_view();
                context_->OMSetRenderTargets(1,page.lights->target.view.GetAddressOf(),nullptr);
                context_->DrawInstanced(4,unsigned(photons_.size()),0,0);
                context_->OMSetRenderTargets(1,page.target.view.GetAddressOf(),nullptr);
                context_->RSSetViewports(1,&viewport);
            }
            context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            if(tempest2000::profile::active){
                ++tempest2000::profile::counters.instance_draws;
                tempest2000::profile::counters.instance_count+=unsigned(photons_.size());
            }
        }
        if(!vertices_.empty()){
            D3D11_RECT box{LONG(std::clamp(std::floor(left),0.f,width)),LONG(std::clamp(std::floor(top),0.f,height)),
                           LONG(std::clamp(std::ceil(right),0.f,width)),LONG(std::clamp(std::ceil(face_bottom),0.f,height))};
            const unsigned samples=std::min(samples_,materials.polygon_samples);
            const bool separate=materials.enhanced_crt || samples>1;
            if(separate){
                const unsigned w=materials.enhanced_crt && materials.polygon_width?unsigned(std::lround(materials.polygon_width*width/384)):unsigned(width)*scale;
                const unsigned h=materials.enhanced_crt && materials.polygon_height?materials.polygon_height:unsigned(height)*scale;
                if(!native_polygon_target(w,h,samples))return false;
                const float sx=polygon_width_/width,sy=polygon_height_/height;
                const D3D11_RECT region{LONG(std::floor(box.left*sx)),LONG(std::floor(box.top*sy)),
                    LONG(std::ceil(box.right*sx)),LONG(std::ceil(box.bottom*sy))};
                const float black[4]{};context1_->ClearView(polygon_target_.Get(),black,&region,1);
                const D3D11_VIEWPORT native{0,0,float(polygon_width_),float(polygon_height_),0,1};
                context_->RSSetViewports(1,&native);
                context_->OMSetRenderTargets(1,polygon_target_.GetAddressOf(),nullptr);
            }
            context_->OMSetBlendState(nullptr,nullptr,~0u);
            context_->IASetInputLayout(layout_.Get());context_->IASetVertexBuffers(0,1,buffer_.GetAddressOf(),&stride,&offset);
            context_->VSSetShader(vs_.Get(),nullptr,0);context_->PSSetShader(ps_.Get(),nullptr,0);
            context_->Draw(unsigned(vertices_.size()),0);
            if(separate){
                context_->OMSetBlendState(emissive_blend_.Get(),nullptr,~0u);
                if(box.right>box.left && box.bottom>box.top){
                    const D3D11_VIEWPORT area{float(box.left*scale),float(box.top*scale),
                        float((box.right-box.left)*scale),float((box.bottom-box.top)*scale),0,1};
                    context_->RSSetViewports(1,&area);
                    context_->OMSetRenderTargets(1,page.target.view.GetAddressOf(),nullptr);
                    context_->IASetInputLayout(nullptr);context_->VSSetShader(scan_vs_.Get(),nullptr,0);
                    context_->PSSetShader(polygon_copy_.Get(),nullptr,0);
                    const float params[4]={polygon_width_/(width*scale),polygon_height_/(height*scale)};context_->UpdateSubresource(polygon_scale_.Get(),0,nullptr,params,0,0);
                    context_->PSSetConstantBuffers(0,1,polygon_scale_.GetAddressOf());
                    context_->PSSetShaderResources(0,1,polygon_texture_.GetAddressOf());context_->Draw(3,0);
                    if(page.raster){
                        context_->OMSetRenderTargets(1,page.raster->target.view.GetAddressOf(),nullptr);
                        context_->Draw(3,0);
                    }
                    ID3D11ShaderResourceView* empty=nullptr;context_->PSSetShaderResources(0,1,&empty);
                }
                context_->RSSetViewports(1,&viewport);context_->OMSetRenderTargets(1,page.target.view.GetAddressOf(),nullptr);
            }
        }
        if(!glow_vertices_.empty()){
            bind_glow();
            context_->IASetInputLayout(glow_layout_.Get());context_->IASetVertexBuffers(0,1,glow_buffer_.GetAddressOf(),&glow_stride,&offset);
            context_->VSSetShader(glow_vs_.Get(),nullptr,0);
            context_->Draw(unsigned(glow_vertices_.size()),0);
            if(!web_ranges.empty()){
                if(!page.web)page.web=new_page(scale,nullptr,nullptr,page.padding);

                context_->OMSetRenderTargets(1,page.web->target.view.GetAddressOf(),nullptr);
                for(auto [first,end]:web_ranges)context_->Draw(end-first,first);
            }
            if(materials.light_trails && page.lights){
                light_view();
                context_->OMSetRenderTargets(1,page.lights->target.view.GetAddressOf(),nullptr);
                context_->Draw(unsigned(glow_vertices_.size()),0);
                context_->RSSetViewports(1,&viewport);
            }
        }
        context_->OMSetRenderTargets(0,nullptr,nullptr);
        page.bottom=std::max(page.bottom,unsigned(std::ceil(std::clamp(bottom,0.f,height)*scale)));
        return true;
    }
};
}
#endif
