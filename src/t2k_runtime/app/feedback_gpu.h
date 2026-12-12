#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "feedback_pass.h"
#include "gpu_timer.h"
#include "d3d_picture.h"
#include <optional>
#include <d3d11.h>
#include "shader_compiler.h"   // (collection) Microsoft's compiler under Proton too
#include <wrl/client.h>
#include <cstring>

namespace t2k_desktop {
class FeedbackGpu final:public tempest2000::FeedbackShader {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D11Device> device_;
    Ptr<ID3D11DeviceContext> context_;
    Ptr<ID3D11ComputeShader> shader_,menu_shader_;
    Ptr<ID3D11Buffer> constants_;
    Ptr<ID3D11Texture2D> source_,prior_;
    Ptr<ID3D11ShaderResourceView> source_view_,prior_view_;
    unsigned width_=0,height_=0;
    struct ResultSlot {
        std::shared_ptr<D3dPicture> picture;
        Ptr<ID3D11UnorderedAccessView> view;
    };
    std::vector<ResultSlot> results_;
    unsigned menu_lines_height_=0;
    Ptr<ID3D11ShaderResourceView> history_views_[2];
    bool history_bound_=false;
    std::optional<uint64_t> interval_;

    Ptr<ID3D11ComputeShader> logo_shader_;
    Ptr<ID3D11ShaderResourceView> logo_view_;
    unsigned logo_width_=0,logo_height_=0;
    bool failed_=false,menu_texture_loaded_=false;
    bool init(){
        if(shader_)return true;
        D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
        HRESULT hr=device_?S_OK:D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,&level,1,D3D11_SDK_VERSION,
                                     &device_,nullptr,&context_);
        if(FAILED(hr))hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,&level,1,D3D11_SDK_VERSION,
                                         &device_,nullptr,&context_);
        if(FAILED(hr))return false;
        static constexpr char program[]=R"(
Texture2D<float4> historyTexture:register(t0);
Texture2D<float4> priorTexture:register(t1);
uint packed(float4 c){uint3 v=uint3(round(c.rgb*255));return (v.r<<16)|(v.g<<8)|v.b;}
uint historyAt(int2 at){return packed(historyTexture.Load(int3(at,0)));}
uint priorAt(int2 at){return packed(priorTexture.Load(int3(at,0)));}
RWTexture2D<uint> result : register(u0);
cbuffer Transform : register(b0) { float2 rotationScale; float2 shift; uint2 size; float fade; uint cellScale; int2 origin16; int2 column16; int2 row16; float phase; float unused; };
float4 weights(float t){
    float t2=t*t,t3=t2*t;
    return float4(-0.5*t+t2-0.5*t3,1-2.5*t2+1.5*t3,0.5*t+2*t2-1.5*t3,-0.5*t2+0.5*t3);
}
float3 rgb(uint p){return float3((p>>16)&255,(p>>8)&255,p&255);}
uint shaded(float3 colour){
    float peak=max(colour.r,max(colour.g,colour.b));
    uint3 v=uint3(round(colour*clamp(peak+fade,0.0,255.0)/max(peak,0.0001)));
    return (v.r<<16)|(v.g<<8)|v.b;
}
int2 mappedCell(int2 cell){
    return (origin16+cell.x*column16+cell.y*row16)>>16;
}
float2 patchPosition(float2 d){
    // Adjacent destination centres mapped to one source centre start together.
    // Interpolating their positions forms a shared, deforming patch boundary.
    int2 cell=int2(floor(d-.5));
    float2 f=frac(d-.5);
    return .5+lerp(lerp(float2(mappedCell(cell)),float2(mappedCell(cell+int2(1,0))),f.x),
                   lerp(float2(mappedCell(cell+int2(0,1))),float2(mappedCell(cell+1)),f.x),f.y);
}
[numthreads(8,8,1)] void main(uint3 id:SV_DispatchThreadID){
    if(any(id.xy>=size))return;
    float2 p=float2(id.xy)+0.5;
    float2 q=float2(rotationScale.x*p.x-rotationScale.y*p.y,rotationScale.y*p.x+rotationScale.x*p.y)+shift;
    if(cellScale && phase>=1){
        // Retail selects cells at integer destination coordinates. Keep their
        // subpixels intact as those same cells move again on subsequent passes.
        int2 cell=int2(id.xy/cellScale);
        int2 sourceCell=(origin16+cell.x*column16+cell.y*row16)>>16;
        int2 at=sourceCell*int(cellScale)+int2(id.xy%cellScale);
        if(any(at<0) || any(at>=int2(size))){result[id.xy]=priorAt(id.xy);return;}
        result[id.xy]=shaded(rgb(historyAt(at)));
        return;
    }
    if(cellScale){
        // Find the destination patch moving through p. Its smooth affine orbit
        // locates the patch; its integer ROM displacement carries the detail.
        float2 u=p/cellScale;
        float2 cx=column16/65536.0,cy=row16/65536.0;
        float2 ax=lerp(cx,float2(1,0),phase),ay=lerp(cy,float2(0,1),phase);
        float2 v=u-(1-phase)*origin16/65536.0;
        float det=ax.x*ay.y-ay.x*ax.y;
        float2 d=float2(ay.y*v.x-ay.x*v.y,ax.x*v.y-ax.y*v.x)/det;
        [unroll]for(int iteration=0;iteration<3;iteration++){
            float2 error=u-lerp(patchPosition(d),d,phase);
            d+=float2(ay.y*error.x-ay.x*error.y,ax.x*error.y-ax.y*error.x)/det;
        }
        int2 cell=int2(floor(d));
        int2 sourceCell=(origin16+cell.x*column16+cell.y*row16)>>16;
        q=p+phase*float(cellScale)*(sourceCell-cell);
    }
    if(any(q<0) || any(q>=float2(size))){result[id.xy]=priorAt(id.xy);return;}
    q-=0.5;
    int2 anchor=int2(floor(q));
    float4 wx=weights(frac(q.x)),wy=weights(frac(q.y));
    float3 sum=0,lo=255,hi=0;
    [unroll] for(int y=0;y<4;++y) [unroll] for(int x=0;x<4;++x){
        int2 at=clamp(anchor+int2(x-1,y-1),int2(0,0),int2(size)-1);
        float3 c=rgb(historyAt(at));
        sum+=c*(wx[x]*wy[y]);
        if(x>=1 && x<=2 && y>=1 && y<=2){lo=min(lo,c);hi=max(hi,c);}
    }
    float3 colour=clamp(sum,lo,hi);
    result[id.xy]=shaded(colour);
})";
        Ptr<ID3DBlob> blob,errors;
        if(FAILED(D3DCompile(program,sizeof(program)-1,nullptr,nullptr,nullptr,"main","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&blob,&errors)))return false;
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth=64;desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        return SUCCEEDED(device_->CreateBuffer(&desc,nullptr,&constants_)) &&
               SUCCEEDED(device_->CreateComputeShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,&shader_));
    }
    bool menu_input(unsigned w,unsigned h,Ptr<ID3D11Texture2D>& texture,Ptr<ID3D11ShaderResourceView>& view){
        D3D11_TEXTURE2D_DESC d{};
        d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
        d.Format=DXGI_FORMAT_R32_UINT;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        return SUCCEEDED(device_->CreateTexture2D(&d,nullptr,texture.ReleaseAndGetAddressOf())) &&
            SUCCEEDED(device_->CreateShaderResourceView(texture.Get(),nullptr,view.ReleaseAndGetAddressOf()));
    }
public:
    void use_display_device(ID3D11Device* device){device_=device;device_->GetImmediateContext(&context_);}
    bool begin_interval(const tempest2000::FrameImage& source,const tempest2000::FrameImage& prior,uint64_t interval)override{
        if(interval_==interval)return true;
        if(!begin(source,prior))return false;
        interval_=interval;
        return true;
    }
    bool begin(const tempest2000::FrameImage& source,const tempest2000::FrameImage& prior)override{
        interval_.reset();
        if(failed_)return false;
        if(!init()){failed_=true;return false;}
        width_=source.width;height_=source.height;
        if(prior.width!=width_ || prior.height!=height_)return false;
        const tempest2000::FrameImage* images[]={&source,&prior};
        for(int i=0;i<2;++i){
            const auto& frame=*images[i];Ptr<ID3D11Texture2D> texture;
            if(frame.gpu){
                auto* picture=dynamic_cast<const D3dPicture*>(frame.gpu.get());
                if(!picture || picture->format!=DXGI_FORMAT_B8G8R8A8_UNORM)return false;
                texture=picture->texture;
            }else{
                D3D11_TEXTURE2D_DESC d{};
                d.Width=frame.width;d.Height=frame.height;d.ArraySize=d.SampleDesc.Count=d.MipLevels=1;
                d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
                D3D11_SUBRESOURCE_DATA initial{frame.rgb.data(),frame.width*4,0};
                if(FAILED(device_->CreateTexture2D(&d,&initial,&texture)))return false;
            }
            if(FAILED(device_->CreateShaderResourceView(texture.Get(),nullptr,history_views_[i].ReleaseAndGetAddressOf())))return false;
        }
        history_bound_=true;return true;
    }
    bool evaluate(tempest2000::FeedbackMap m,unsigned scale,tempest2000::FrameImage& image)override{
        GPU_TIME(feedback);struct Params {float a,b,x,y;unsigned w,h;float fade;unsigned cellScale;int origin[2],column[2],row[2];float phase,pad;};
        // Title history uses one attenuation per published pass. Previewing a
        // fractional orbit must keep the strength of that history fixed.
        const double fade=m.cartridge_cells?m.fade*m.phase:m.fade;
        const Params params{float(m.real),float(m.imag),float(m.x*scale),float(m.y*scale),width_,height_,float(fade),m.cartridge_cells?scale:0,
            {int(m.x*65536),int(m.y*65536)},{int(m.real*65536),int(m.imag*65536)},{m.row_x,m.row_y},float(m.phase),0};
        return dispatch(shader_.Get(),&params,image);
    }
    bool paint_logo(tempest2000::FrameImage& image,std::span<const uint32_t> logo,unsigned w,unsigned h,
                    double left,double top,double dx,double dy)override{
        auto* dst=dynamic_cast<D3dPicture*>(image.gpu.get());
        if(!dst || dst->format!=DXGI_FORMAT_R32_UINT || dx<=0 || dy<=0)return false;
        if(!logo_shader_){
            constexpr char code[]=R"(
Texture2D<uint> logo:register(t0);RWTexture2D<uint> image:register(u0);
cbuffer Params:register(b0){int2 origin;uint2 end;float2 topLeft;float2 spacing;uint2 logoSize;};
float3 rgb(uint p){return float3((p>>16)&255,(p>>8)&255,p&255);}
[numthreads(8,8,1)]void main(uint3 id:SV_DispatchThreadID){
    uint2 p=origin+id.xy;if(any(p>=end))return;
    float2 uv=(float2(p)+.5-topLeft)/spacing-.5;int2 base=int2(floor(uv));
    float2 f=frac(uv);float3 sum=0;float alpha=0;
    [unroll]for(int j=0;j<2;j++)[unroll]for(int i=0;i<2;i++){
        int2 at=base+int2(i,j);if(any(at<0)||any(at>=int2(logoSize)))continue;
        uint c=logo.Load(int3(at,0));if(!c)continue;
        float weight=(i?f.x:1-f.x)*(j?f.y:1-f.y);sum+=weight*rgb(c);alpha+=weight;
    }
    uint3 colour=uint3(floor(sum+(1-alpha)*rgb(image[p])+.5));
    image[p]=(colour.r<<16)|(colour.g<<8)|colour.b;
})";
            Ptr<ID3DBlob> cs;
            if(FAILED(D3DCompile(code,sizeof(code)-1,nullptr,nullptr,nullptr,"main","cs_5_0",0,0,&cs,nullptr)) ||
               FAILED(device_->CreateComputeShader(cs->GetBufferPointer(),cs->GetBufferSize(),nullptr,&logo_shader_)))return false;
        }
        if(!logo_view_ || w!=logo_width_ || h!=logo_height_){
            Ptr<ID3D11Texture2D> tex;
            D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;d.MipLevels=d.SampleDesc.Count=d.ArraySize=1;
            d.BindFlags=D3D11_BIND_SHADER_RESOURCE;d.Format=DXGI_FORMAT_R32_UINT;d.Usage=D3D11_USAGE_IMMUTABLE;
            D3D11_SUBRESOURCE_DATA init{logo.data(),w*4,0};
            if(FAILED(device_->CreateTexture2D(&d,&init,&tex)) ||
               FAILED(device_->CreateShaderResourceView(tex.Get(),nullptr,logo_view_.ReleaseAndGetAddressOf())))return false;
            logo_width_=w;logo_height_=h;
        }
        struct Params {int x,y,right,bottom;float left,top,dx,dy;unsigned w,h,pad[6];};
        const Params p{std::max(0,int(std::floor(left))),std::max(0,int(std::floor(top))),
            std::min(int(image.width),int(std::ceil(left+w*dx))),std::min(int(image.height),int(std::ceil(top+h*dy))),
            float(left),float(top),float(dx),float(dy),w,h,{}};
        if(p.x>=p.right || p.y>=p.bottom)return true;
        Ptr<ID3D11UnorderedAccessView> target;
        if(FAILED(device_->CreateUnorderedAccessView(dst->texture.Get(),nullptr,&target)))return false;
        context_->UpdateSubresource(constants_.Get(),0,nullptr,&p,0,0);context_->CSSetShader(logo_shader_.Get(),nullptr,0);
        context_->CSSetConstantBuffers(0,1,constants_.GetAddressOf());context_->CSSetShaderResources(0,1,logo_view_.GetAddressOf());
        context_->CSSetUnorderedAccessViews(0,1,target.GetAddressOf(),nullptr);
        context_->Dispatch((p.right-p.x+7)/8,(p.bottom-p.y+7)/8,1);
        ID3D11UnorderedAccessView* none=nullptr;context_->CSSetUnorderedAccessViews(0,1,&none,nullptr);
        return true;
    }
    bool menu_warp(const tempest2000::FrameImage& texture,const tempest2000::FrameImage& lines,unsigned scale,tempest2000::FrameImage& image,int origin=0)override{
        return draw_menu(texture,lines,scale,image,origin,384);
    }
    bool viewport_menu_warp(const tempest2000::FrameImage& texture,const tempest2000::FrameImage& lines,unsigned scale,unsigned margin,tempest2000::FrameImage& image)override{
        return draw_menu(texture,lines,scale,image,-int(margin),384+2*margin);
    }
    bool wide_menu_warp(const tempest2000::FrameImage& texture,const tempest2000::FrameImage& lines,unsigned scale,tempest2000::FrameImage& image)override{
        return draw_menu(texture,lines,scale,image,-192,768);
    }
private:
    bool draw_menu(const tempest2000::FrameImage& texture,const tempest2000::FrameImage& lines,unsigned scale,tempest2000::FrameImage& image,int origin,unsigned columns){
        interval_.reset();
        history_bound_=false;
        if(failed_ || !init())return false;
        width_=columns*scale;height_=lines.height;
        if(!source_view_ && !menu_input(texture.width,texture.height,source_,source_view_))return false;
        if(menu_lines_height_!=lines.height){
            if(!menu_input(lines.width,lines.height,prior_,prior_view_))return false;
            menu_lines_height_=lines.height;
        }
        if(!menu_texture_loaded_){
            const D3D11_BOX box{0,0,0,texture.width,texture.height,1};
            context_->UpdateSubresource(source_.Get(),0,&box,texture.rgb.data(),texture.width*4,0);
            menu_texture_loaded_=true;
        }
        const D3D11_BOX line_box{0,0,0,lines.width,lines.height,1};
        context_->UpdateSubresource(prior_.Get(),0,&line_box,lines.rgb.data(),lines.width*4,0);
        if(!menu_shader_){
            static constexpr char menu[]=R"(
Texture2D<uint> tex:register(t0);
Texture2D<uint> lines:register(t1);
RWTexture2D<uint> outImage:register(u0);
cbuffer Menu:register(b0){uint2 size;uint scale;uint rows;int origin;};
float4 weights(float t){
    float t2=t*t,t3=t2*t;
    return float4(-.5*t+t2-.5*t3,1-2.5*t2+1.5*t3,.5*t+2*t2-1.5*t3,-.5*t2+.5*t3);
}
[numthreads(8,8,1)] void main(uint3 id:SV_DispatchThreadID){
    if(any(id.xy>=size))return;
    float start=asfloat(lines[uint2(0,id.y)]),step=asfloat(lines[uint2(1,id.y)]);
    float2 uv=float2(start+(origin+(id.x+.5)/scale-.5)*step,asfloat(lines[uint2(2,id.y)]));
    int2 base=int2(floor(uv));
    float4 wx=weights(frac(uv.x)),wy=weights(frac(uv.y));
    float3 c=0,lo=255,hi=0;
    [unroll]for(int j=0;j<4;j++) [unroll]for(int i=0;i<4;i++){
        // Reflect each bicubic tap in source space so subpixel motion also
        // remains continuous when the scanline crosses a texture edge.
        int tap=(base.x+i-1)%640;
        if(tap<0)tap+=640;
        uint t=tex[int2(min(tap,639-tap),clamp(base.y+j-1,0,int(rows)-1))];
        float3 v=float3(t>>16,(t>>8)&255,t&255);
        c+=v*(wx[i]*wy[j]);
        if(i>=1 && i<=2 && j>=1 && j<=2){lo=min(lo,v);hi=max(hi,v);}
    }
    uint3 rgb=uint3(round(clamp(c,lo,hi)));
    outImage[id.xy]=(rgb.r<<16)|(rgb.g<<8)|rgb.b;
})";
            Ptr<ID3DBlob> blob,errors;
            if(FAILED(D3DCompile(menu,sizeof(menu)-1,nullptr,nullptr,nullptr,"main","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&blob,&errors)) ||
               FAILED(device_->CreateComputeShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,&menu_shader_)))return false;
        }
        unsigned params[16]={width_,height_,scale,240,unsigned(origin)};
        return dispatch(menu_shader_.Get(),params,image);
    }
private:
    bool dispatch(ID3D11ComputeShader* shader,const void* params,tempest2000::FrameImage& image){
        auto slot=std::find_if(results_.begin(),results_.end(),[](const auto& r){return r.picture.use_count()==1;});
        if(slot==results_.end()){results_.push_back({std::make_shared<D3dPicture>(),{}});slot=std::prev(results_.end());}
        auto result=slot->picture;
        if(result->width!=width_ || result->height!=height_){
            D3D11_TEXTURE2D_DESC d{};d.Width=width_;d.Height=height_;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
            d.Format=DXGI_FORMAT_R32_UINT;d.BindFlags=D3D11_BIND_UNORDERED_ACCESS|D3D11_BIND_SHADER_RESOURCE;
            if(FAILED(device_->CreateTexture2D(&d,nullptr,result->texture.ReleaseAndGetAddressOf())) ||
               FAILED(device_->CreateUnorderedAccessView(result->texture.Get(),nullptr,slot->view.ReleaseAndGetAddressOf())))return false;
            result->device=device_;result->context=context_;result->format=d.Format;result->width=width_;result->height=height_;
        }
        context_->UpdateSubresource(constants_.Get(),0,nullptr,params,0,0);
        ID3D11ShaderResourceView* inputs[]={history_bound_?history_views_[0].Get():source_view_.Get(),history_bound_?history_views_[1].Get():prior_view_.Get()};
        context_->CSSetShader(shader,nullptr,0);
        context_->CSSetConstantBuffers(0,1,constants_.GetAddressOf());
        context_->CSSetShaderResources(0,2,inputs);
        context_->CSSetUnorderedAccessViews(0,1,slot->view.GetAddressOf(),nullptr);
        context_->Dispatch((width_+7)/8,(height_+7)/8,1);
        ID3D11UnorderedAccessView* unbound=nullptr;
        context_->CSSetUnorderedAccessViews(0,1,&unbound,nullptr);
        ID3D11ShaderResourceView* empty[2]{};context_->CSSetShaderResources(0,2,empty);
        image.width=width_;image.height=height_;image.rgb.clear();image.gpu=std::move(result);return true;
    }
};
}
#endif
